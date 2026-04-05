from sqlalchemy import Column, Integer, String, Boolean, DateTime, ForeignKey
from sqlalchemy.orm import relationship
from datetime import datetime
from .database import Base


class User(Base):
    __tablename__ = "users"

    id = Column(Integer, primary_key=True, index=True)
    full_name = Column(String, nullable=False)
    email = Column(String, unique=True, index=True, nullable=False)
    phone = Column(String, nullable=True)
    password_hash = Column(String, nullable=False)
    created_at = Column(DateTime, default=datetime.utcnow)

    vehicle = relationship("Vehicle", back_populates="owner", uselist=False, cascade="all, delete")
    alerts = relationship("Alert", back_populates="user", cascade="all, delete")


class Vehicle(Base):
    __tablename__ = "vehicles"

    id = Column(Integer, primary_key=True, index=True)
    user_id = Column(Integer, ForeignKey("users.id"), unique=True)
    car_name = Column(String, default="KIA SPORTAGE 2019")
    battery = Column(Integer, default=85)
    signal = Column(Integer, default=4)
    charging = Column(Boolean, default=True)
    stage = Column(String, default="strong")
    system_armed = Column(Boolean, default=True)
    updated_at = Column(DateTime, default=datetime.utcnow)

    # VPS deployment: ESPCam polls these instead of backend calling ESPCam directly
    needs_capture = Column(Boolean, default=False)   # set True when ESP32 sends "m"
    pending_command = Column(String, default="NONE") # NONE | PROCESSING | HUMAN | CLEAR

    owner = relationship("User", back_populates="vehicle")


class Alert(Base):
    __tablename__ = "alerts"

    id = Column(Integer, primary_key=True, index=True)
    user_id = Column(Integer, ForeignKey("users.id"))
    title = Column(String, nullable=False)
    subtitle = Column(String, nullable=False)
    stage = Column(String, nullable=False)
    is_read = Column(Boolean, default=False)
    created_at = Column(DateTime, default=datetime.utcnow)

    user = relationship("User", back_populates="alerts")
