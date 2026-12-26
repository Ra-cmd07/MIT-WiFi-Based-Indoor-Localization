# MIT WiFi-Based Indoor Localization

WiFi-based indoor positioning system for school attendance tracking using ESP32 anchors and trilateration algorithms.

## 🎯 Project Overview

This system tracks students' indoor positions using WiFi signal strength (RSSI) from their smartphones, detected by 3 ESP32 anchor devices. The Python server calculates positions using trilateration and displays them on a real-time Campus Map with floor plan visualization.

## 📁 Repository Structure

```
MIT-WiFi-Based-Indoor-Localization/
├── GUARD---CAPSTONE-guard-backend/     # Node.js/Express backend API
├── GUARD---CAPSTONE-guard-frontend/    # React frontend web application
├── localization-main/                  # ESP32 anchor firmware (Arduino)
└── trilateration_server/               # Python trilateration server
```

## 🚀 Components

### 1. Backend (`GUARD---CAPSTONE-guard-backend/`)
- **Tech Stack:** Node.js, Express, TypeScript, MySQL
- **Port:** 5000
- **Purpose:** REST API for student management, authentication, attendance records

### 2. Frontend (`GUARD---CAPSTONE-guard-frontend/`)
- **Tech Stack:** React, TypeScript, Leaflet.js
- **Port:** 3000
- **Purpose:** Web interface for Campus Map, student tracking, floor plan visualization

### 3. ESP32 Firmware (`localization-main/`)
- **Tech Stack:** Arduino C++, ESP32
- **Purpose:** WiFi scanning anchors that detect student devices and send RSSI data
- **Files:**
  - `STABLE_wifi_anchor1.ino` - Anchor 1 firmware
  - `STABLE_wifi_anchor2.ino` - Anchor 2 firmware
  - `STABLE_wifi_anchor3.ino` - Anchor 3 firmware

### 4. Trilateration Server (`trilateration_server/`)
- **Tech Stack:** Python, Flask, Flask-Sock (WebSocket)
- **Port:** 8081
- **Purpose:** Receives RSSI data, calculates positions using trilateration, broadcasts via WebSocket

## 🛠️ System Architecture

```
[Student Phone (WiFi)] 
       ↓ (RSSI signals)
[ESP32 Anchor 1, 2, 3] 
       ↓ (HTTP POST)
[Python Trilateration Server] (Port 8081)
       ↓ (WebSocket)
[React Frontend] (Port 3000)
       ↓ (REST API)
[Node.js Backend] (Port 5000)
       ↓
[MySQL Database]
```

## 📡 Network Configuration

- **WiFi Hotspot:** SSID `JAYR`, Password `12355555`
- **Host IP:** `192.168.137.1`
- **Backend API:** `http://192.168.137.1:5000`
- **Frontend:** `http://192.168.137.1:3000`
- **Trilateration Server:** `http://192.168.137.1:8081`
- **WebSocket:** `ws://192.168.137.1:8081/ws`

## 🏗️ Setup Instructions

### Prerequisites
- Node.js 18+
- Python 3.8+
- MySQL 8.0+
- Arduino IDE (for ESP32 firmware)
- ESP32 boards (3 units)

### 1. Backend Setup
```bash
cd GUARD---CAPSTONE-guard-backend
npm install
npm run dev
```

### 2. Frontend Setup
```bash
cd GUARD---CAPSTONE-guard-frontend
npm install
npm start
```

### 3. Trilateration Server Setup
```bash
cd trilateration_server
pip install -r requirements.txt
python wifi_trilateration_server.py
```

### 4. ESP32 Firmware Upload
1. Open Arduino IDE
2. Load `localization-main/STABLE_wifi_anchor1.ino`
3. Select ESP32 board
4. Upload to Anchor 1
5. Repeat for Anchors 2 and 3

## 📊 Database

**Database Name:** `attendbox_db`
- **Students:** 105 students
- **Currently Tracked:** Bernie Alonzo (ID=1), Adriana B (ID=2)

## 🗺️ Anchor Positions

```
Anchor 1: 8.48486754°N, 124.65686580°E (Base left)
Anchor 2: 8.48486754°N, 124.65689910°E (Base right, 3m east)
Anchor 3: 8.48489090°N, 124.65688245°E (Apex, 1.5m E, 2.598m N)
```

## 🎨 Features

### Campus Map
- Real-time student position tracking
- Blue pin markers for students
- Green dartboard circles around anchors
- Distance lines and labels
- Zoom levels: 19-22 for indoor view

### Floor Plan Modal
- Opens at zoom 19+ or on student pin click
- Shows multiple students simultaneously
- Live position updates
- Connection lines to anchors
- Distance labels (meters)

### Position Diagnostics Sidebar
- Real-time student list
- RSSI values per anchor
- Proximity zones (CLOSE, WITHIN_RANGE)
- Connection status indicator

## 🔧 Development Branches

- `main` - Stable production releases
- `backend-dev` - Backend development
- `frontend-dev` - Frontend development
- `localization-main-dev` - ESP32 firmware development
- `trilateration-server-dev` - Trilateration server development

## 📝 Recent Fixes

### Floor Plan Multiple Students Fix (2025-01-26)
- **Issue:** Floor plan only showed 1 student when 2 pins existed on map
- **Fix:** Changed from single-student storage to multi-student object storage
- **Result:** Floor plan now displays ALL tracked students

### Live Tracking Fix (2025-01-26)
- **Issue:** Student positions not updating in real-time on floor plan
- **Fix:** Rewrote `updateFloorPlanElements()` to handle multiple students with name-based IDs
- **Result:** Smooth live tracking for all students

## 🐛 Known Issues

- ESP32 occasionally resets (Guru Meditation Error) - mitigated with watchdog timer
- HTTP 400 errors if ESP32 sends wrong JSON format - fixed with individual reading format

## 📄 Documentation

- `FLOOR_PLAN_FIX.md` - Multi-student floor plan rendering fix
- `LIVE_TRACKING_FIX.md` - Real-time position update fix
- `START_SERVER.bat` - Quick start script for trilateration server
- `RUN_SERVER.md` - Server startup documentation

## 👥 Authors

- **GitHub:** Ra-cmd07
- **Project:** GUARD CAPSTONE - WiFi Indoor Positioning System

## 📜 License

MIT License - See LICENSE file for details

## 🙏 Acknowledgments

- ESP32 WiFi scanning capabilities
- Leaflet.js for mapping
- Flask-Sock for WebSocket support
- OpenStreetMap for base map tiles

---

**Last Updated:** January 26, 2025  
**Version:** 1.0.0
