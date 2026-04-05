import numpy as np
import cv2
from ultralytics import YOLO

_model = None


def _get_model() -> YOLO:
    global _model
    if _model is None:
        # yolov8n.pt is downloaded automatically (~6 MB) on first call
        _model = YOLO("yolov8n.pt")
    return _model


def detect_human(image_bytes: bytes) -> bool:
    """
    Run YOLOv8n person detection on raw JPEG/PNG bytes.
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
