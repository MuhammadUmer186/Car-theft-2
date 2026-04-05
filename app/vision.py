import os
import numpy as np
import cv2
from ultralytics import YOLO

# Disable any GUI/display attempt by OpenCV
os.environ.setdefault("MPLBACKEND", "Agg")

_model = None

# Pre-downloaded path (set in Dockerfile); falls back to auto-download
_WEIGHTS = os.getenv(
    "YOLO_WEIGHTS",
    "/root/.config/Ultralytics/yolov8n.pt"
)


def _get_model() -> YOLO:
    global _model
    if _model is None:
        path = _WEIGHTS if os.path.exists(_WEIGHTS) else "yolov8n.pt"
        _model = YOLO(path)
    return _model


def detect_human(image_bytes: bytes) -> bool:
    """
    Run YOLOv8n person detection on raw JPEG bytes.
    Returns True if at least one person is detected, False otherwise.
    """
    model = _get_model()

    nparr = np.frombuffer(image_bytes, np.uint8)
    img = cv2.imdecode(nparr, cv2.IMREAD_COLOR)
    if img is None:
        return False

    results = model(img, verbose=False)

    for result in results:
        for cls_id in result.boxes.cls.tolist():
            if int(cls_id) == 0:   # COCO class 0 = person
                return True

    return False
