FROM python:3.11-slim

WORKDIR /app

# System libs required by OpenCV headless + ultralytics
RUN apt-get update && apt-get install -y --no-install-recommends \
        libglib2.0-0 \
        libgomp1 \
        libxcb1 \
        libgl1 \
        wget \
    && rm -rf /var/lib/apt/lists/*

# Prevent matplotlib / OpenCV from looking for a display
ENV MPLBACKEND=Agg
ENV OPENCV_IO_ENABLE_OPENEXR=0

# Install Python deps first (layer cache)
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# Pre-download YOLOv8n weights directly (no display needed, no OpenCV import)
RUN wget -q -O /root/.config/Ultralytics/yolov8n.pt \
    https://github.com/ultralytics/assets/releases/download/v8.2.0/yolov8n.pt \
    || true

# Copy application code
COPY . .

# Persistent data lives in /app/data (mount a volume here in Dokploy)
RUN mkdir -p /app/data /app/images

EXPOSE 8000

CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
