from fastapi import FastAPI, Depends, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from sqlalchemy.orm import Session

from .database import Base, engine
from .models import User, Vehicle, Alert
from .auth import hash_password, verify_password, create_access_token
from .deps import get_db, get_current_user

Base.metadata.create_all(bind=engine)

app = FastAPI(title="Solar Lock Backend")

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)

@app.get("/")
def root():
    return {"message": "Solar Lock backend running"}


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
    return {"access_token": token}


@app.post("/auth/login")
def login(data: dict, db: Session = Depends(get_db)):
    user = db.query(User).filter(User.email == data["email"]).first()

    if not user or not verify_password(data["password"], user.password_hash):
        raise HTTPException(status_code=401, detail="Invalid credentials")

    token = create_access_token({"sub": str(user.id)})
    return {"access_token": token}


@app.get("/dashboard")
def dashboard(user=Depends(get_current_user), db: Session = Depends(get_db)):
    vehicle = db.query(Vehicle).filter(Vehicle.user_id == user.id).first()
    alerts = db.query(Alert).filter(Alert.user_id == user.id).all()

    return {
        "user": user.full_name,
        "vehicle": vehicle.car_name if vehicle else None,
        "alerts": len(alerts)
    }