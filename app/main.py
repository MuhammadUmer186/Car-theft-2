import os
from datetime import datetime

from fastapi import FastAPI, Depends, HTTPException, Request
from fastapi.middleware.cors import CORSMiddleware
from sqlalchemy.orm import Session
from dotenv import load_dotenv

from .database import Base, engine
from .models import User, Vehicle, Alert
from .auth import hash_password, verify_password, create_access_token
from .deps import get_db, get_current_user

load_dotenv()

Base.metadata.create_all(bind=engine)

app = FastAPI(title="Solar Lock Backend")

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)

# ── Config ────────────────────────────────────────────────────────────────────
DEVICE_SECRET = os.getenv("DEVICE_SECRET", "solarlock123")


# ── Helpers ───────────────────────────────────────────────────────────────────
def _check_device(secret: str):
    if secret != DEVICE_SECRET:
        raise HTTPException(status_code=401, detail="Invalid device secret")


def _set_stage(vehicle: Vehicle, stage: str, db: Session):
    vehicle.stage = stage
    vehicle.updated_at = datetime.utcnow()
    db.commit()


def _add_alert(user_id: int, title: str, subtitle: str, stage: str, db: Session):
    alert = Alert(user_id=user_id, title=title, subtitle=subtitle, stage=stage)
    db.add(alert)
    db.commit()


def _vehicle_dict(v: Vehicle) -> dict:
    return {
        "car_name": v.car_name,
        "stage":    v.stage,
        "battery":  v.battery,
        "signal":   v.signal,
        "charging": v.charging,
    }


# ── Root ──────────────────────────────────────────────────────────────────────
@app.get("/")
def root():
    return {"message": "Solar Lock backend running"}


# ── Auth ──────────────────────────────────────────────────────────────────────
@app.post("/auth/signup")
def signup(data: dict, db: Session = Depends(get_db)):
    if db.query(User).filter(User.email == data["email"]).first():
        raise HTTPException(status_code=400, detail="Email already exists")

    user = User(
        full_name=data["full_name"],
        email=data["email"],
        phone=data.get("phone"),
        password_hash=hash_password(data["password"])
    )
    db.add(user)
    db.commit()
    db.refresh(user)

    vehicle = Vehicle(user_id=user.id)
    db.add(vehicle)
    db.commit()

    token = create_access_token({"sub": str(user.id)})
    return {"access_token": token, "user_id": user.id, "email": user.email}


@app.post("/auth/login")
def login(data: dict, db: Session = Depends(get_db)):
    user = db.query(User).filter(User.email == data["email"]).first()
    if not user or not verify_password(data["password"], user.password_hash):
        raise HTTPException(status_code=401, detail="Invalid credentials")

    token = create_access_token({"sub": str(user.id)})
    return {"access_token": token, "user_id": user.id, "email": user.email}


# ── Dashboard (Flutter polls every 3 s) ──────────────────────────────────────
@app.get("/dashboard")
def dashboard(user=Depends(get_current_user), db: Session = Depends(get_db)):
    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user.id).first()
    alert_count = db.query(Alert).filter(Alert.user_id == user.id).count()
    return {
        "user":    user.full_name,
        "vehicle": _vehicle_dict(vehicle) if vehicle else None,
        "alerts":  alert_count,
    }


# ── Alerts ────────────────────────────────────────────────────────────────────
@app.get("/alerts")
def get_alerts(user=Depends(get_current_user), db: Session = Depends(get_db)):
    alerts = (
        db.query(Alert)
        .filter(Alert.user_id == user.id)
        .order_by(Alert.created_at.desc())
        .all()
    )
    return [
        {
            "id":         a.id,
            "title":      a.title,
            "subtitle":   a.subtitle,
            "stage":      a.stage,
            "is_read":    a.is_read,
            "created_at": a.created_at.isoformat(),
        }
        for a in alerts
    ]


@app.delete("/alerts/{alert_id}")
def delete_alert(alert_id: int, user=Depends(get_current_user), db: Session = Depends(get_db)):
    alert = db.query(Alert).filter(Alert.id == alert_id, Alert.user_id == user.id).first()
    if not alert:
        raise HTTPException(status_code=404, detail="Alert not found")
    db.delete(alert)
    db.commit()
    return {"detail": "deleted"}


# ── Vehicle status ────────────────────────────────────────────────────────────
@app.get("/vehicle/status")
def vehicle_status(user=Depends(get_current_user), db: Session = Depends(get_db)):
    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user.id).first()
    if not vehicle:
        raise HTTPException(status_code=404, detail="Vehicle not found")
    return {
        "stage":      vehicle.stage,
        "updated_at": vehicle.updated_at.isoformat() if vehicle.updated_at else None,
    }


# ── ESP32 → backend  (reports sensor signal) ─────────────────────────────────
@app.post("/esp32/status")
def esp32_status(data: dict, db: Session = Depends(get_db)):
    """
    ESP32 POSTs here every few seconds.

    Body: { "signal": "OK"|"m", "user_id": 1, "device_secret": "..." }

    "OK" → stage = "strong",   command = "NONE"
    "m"  → stage = "moderate", command = "WAIT"
             ESPCam will capture + upload asynchronously.
             ESP32 should then poll GET /esp32/command to get the final result.
    """
    _check_device(data.get("device_secret", ""))

    user_id    = data.get("user_id")
    signal     = data.get("signal", "").strip()
    prev_stage = None

    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user_id).first()
    if not vehicle:
        raise HTTPException(status_code=404, detail="Vehicle not found")

    prev_stage = vehicle.stage
    command    = "NONE"

    if signal == "OK":
        _set_stage(vehicle, "strong", db)
        vehicle.needs_capture   = False
        vehicle.pending_command = "NONE"
        db.commit()
        if prev_stage != "strong":
            _add_alert(user_id, "System Clear", "Security restored to strong", "strong", db)

    elif signal == "m":
        _set_stage(vehicle, "moderate", db)
        if prev_stage == "strong":
            _add_alert(user_id, "Motion Detected", "Checking camera for threats…", "moderate", db)
        # Signal ESPCam to capture (it polls /espcam/check)
        vehicle.needs_capture   = True
        vehicle.pending_command = "PROCESSING"
        db.commit()
        command = "WAIT"   # ESP32 should poll /esp32/command for the final result

    else:
        raise HTTPException(status_code=400, detail=f"Unknown signal: {signal!r}")

    db.refresh(vehicle)
    return {"status": "ok", "command": command, "stage": vehicle.stage}


# ── ESP32 → backend  (polls for final HUMAN/CLEAR result) ────────────────────
@app.get("/esp32/command")
def esp32_command(user_id: int, device_secret: str, db: Session = Depends(get_db)):
    """
    ESP32 polls this after receiving "WAIT" from /esp32/status.
    Returns "PROCESSING" until ESPCam has uploaded and CV has run.
    Once HUMAN or CLEAR is ready, returns it and resets the flag.
    """
    _check_device(device_secret)

    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user_id).first()
    if not vehicle:
        raise HTTPException(status_code=404, detail="Vehicle not found")

    command = vehicle.pending_command   # PROCESSING | HUMAN | CLEAR | NONE

    # Reset once ESP32 has acknowledged the final result
    if command in ("HUMAN", "CLEAR"):
        vehicle.pending_command = "NONE"
        db.commit()

    return {"command": command, "stage": vehicle.stage}


# ── ESPCam → backend  (polls for capture trigger) ────────────────────────────
@app.get("/espcam/check")
def espcam_check(user_id: int, device_secret: str, db: Session = Depends(get_db)):
    """
    ESPCam polls this every 2 seconds.
    Returns {"action": "CAPTURE"} when a snapshot is needed,
    otherwise {"action": "IDLE"}.
    """
    _check_device(device_secret)

    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user_id).first()
    if not vehicle:
        raise HTTPException(status_code=404, detail="Vehicle not found")

    if vehicle.needs_capture:
        # Clear the flag so ESPCam doesn't capture twice
        vehicle.needs_capture = False
        db.commit()
        return {"action": "CAPTURE"}

    return {"action": "IDLE"}


# ── ESPCam → backend  (uploads JPEG after capture) ───────────────────────────
@app.post("/espcam/upload")
async def espcam_upload(
    request: Request,
    user_id: int,
    device_secret: str,
    db: Session = Depends(get_db)
):
    """
    ESPCam POSTs raw JPEG bytes here.
    Headers: Content-Type: image/jpeg
    Query params: user_id=1&device_secret=solarlock123

    Runs YOLOv8n, updates stage, sets pending_command for ESP32 to read.
    """
    _check_device(device_secret)

    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user_id).first()
    if not vehicle:
        raise HTTPException(status_code=404, detail="Vehicle not found")

    image_bytes = await request.body()
    if not image_bytes:
        raise HTTPException(status_code=400, detail="Empty image body")

    # Save image for debugging (optional)
    os.makedirs("images", exist_ok=True)
    img_path = f"images/capture_{datetime.utcnow().strftime('%Y%m%d_%H%M%S')}.jpg"
    with open(img_path, "wb") as f:
        f.write(image_bytes)

    # Run YOLOv8n person detection
    from .vision import detect_human
    human_detected = detect_human(image_bytes)

    if human_detected:
        _set_stage(vehicle, "risk", db)
        vehicle.pending_command = "HUMAN"
        _add_alert(user_id, "Human Detected!", "A person is near your vehicle.", "risk", db)
    else:
        # Stage stays moderate
        vehicle.pending_command = "CLEAR"
        _add_alert(user_id, "Area Clear", "No person detected near vehicle.", "moderate", db)

    db.commit()
    return {"result": vehicle.pending_command, "stage": vehicle.stage}
