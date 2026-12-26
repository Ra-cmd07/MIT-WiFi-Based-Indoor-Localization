#!/usr/bin/env python3
"""
Wi-Fi Multi-Device Trilateration Server
High-accuracy indoor positioning using Wi-Fi RSSI measurements

Features:
- Tracks multiple devices connected to Wi-Fi hotspot
- Separate Kalman filter per student
- WebSocket broadcasts all positions
- Different colors per student
- NO SMS notifications (Wi-Fi demonstration only)
"""

from flask import Flask, request, jsonify, send_from_directory
from flask_sock import Sock
from flask_cors import CORS
import json
import time
import math
from collections import defaultdict, deque
from dataclasses import dataclass, asdict
from typing import Dict, List, Optional, Tuple
import threading
import requests
import urllib3
import mysql.connector
from mysql.connector import Error
import logging

# Suppress ALL Flask/werkzeug logging BEFORE creating app
logging.basicConfig(level=logging.ERROR)
logging.getLogger('werkzeug').setLevel(logging.ERROR)
logging.getLogger('werkzeug').disabled = True

# Suppress SSL warnings for self-signed certificates
urllib3.disable_warnings(urllib3.exceptions.InsecureRequestWarning)

app = Flask(__name__, static_folder='static')
app.logger.disabled = True
CORS(app, resources={r"/*": {"origins": "*"}})
sock = Sock(app)

# ==================== CONFIGURATION ====================

# Database configuration for dynamic student loading
DB_CONFIG = {
    'host': 'localhost',
    'user': 'root',
    'password': '',
    'database': 'attendbox_db'
}

# In-memory student cache (replaces hardcoded STUDENTS dictionary)
student_cache = {}  # {wifi_mac: {id, name, lrn, mac, color}}
cache_lock = threading.Lock()

# Backend API configuration
BACKEND_API_URL = "http://localhost:5000/api/location/trilateration-update"  # HTTP not HTTPS
ENABLE_BACKEND_SYNC = True
ENABLE_BLE_PROXIMITY_SMS = False  # DISABLED for Wi-Fi (no SMS notifications)
DB_UPDATE_INTERVAL = 5.0
SAVE_ON_ZONE_CHANGE = False  # Not needed for Wi-Fi

# Anchor positions (GPS coordinates: latitude, longitude)
# Equilateral triangle formation with 3-meter sides
# Base coordinates: ORER Memorial Hall area (8.48486754, 124.65686580)
# GPS conversions: 1m lat ≈ 0.000009°, 1m lng ≈ 0.000011°
ANCHOR_POSITIONS = {
    1: (8.48486754, 124.65686580),                                              # ESP32 Anchor 1 - Base left (new location)
    2: (8.48486754, 124.65686580 + (3 * 0.000011)),                            # ESP32 Anchor 2 - Base right (3m east)
    3: (8.48486754 + (2.598 * 0.000009), 124.65686580 + (1.5 * 0.000011)),    # ESP32 Anchor 3 - Apex (1.5m E, 2.598m N)
}

# Anchor location names
ANCHOR_LOCATIONS = {
    1: "Anchor 1",
    2: "Anchor 2",
    3: "Anchor 3",
}

# Student/Target definitions - NOW LOADED FROM DATABASE
# No longer hardcoded - students are preloaded from wifi_mac_address column at startup

# ==================== DATABASE FUNCTIONS ====================

def get_db_connection():
    """Create database connection."""
    try:
        connection = mysql.connector.connect(**DB_CONFIG)
        if connection.is_connected():
            return connection
    except Error as e:
        print(f"❌ Database connection error: {e}")
        return None

def generate_color(student_id):
    """Generate unique color per student based on ID."""
    colors = ["#4285f4", "#ea4335", "#34a853", "#fbbc04", "#9c27b0", "#00bcd4", "#ff5722"]
    return colors[student_id % len(colors)]

def preload_students():
    """
    Load all active students from database into memory at startup.
    Uses wifi_mac_address column (separate from BLE mac_address).
    Zero performance impact during operation - all data cached in RAM.
    """
    connection = get_db_connection()
    if not connection:
        print("❌ Cannot preload students: database connection failed")
        return
    
    try:
        cursor = connection.cursor(dictionary=True)
        
        # Query all active students with WiFi MAC addresses
        # NOTE: Uses wifi_mac_address column (not mac_address - that's for BLE)
        query = """
            SELECT id, lrn, name, wifi_mac_address
            FROM students
            WHERE is_active = 1 
            AND wifi_mac_address IS NOT NULL 
            AND wifi_mac_address != ''
        """
        cursor.execute(query)
        results = cursor.fetchall()
        
        with cache_lock:
            student_cache.clear()
            
            for row in results:
                # Normalize MAC address (lowercase, strip whitespace)
                mac = row['wifi_mac_address'].lower().strip()
                
                # Store in cache
                student_cache[mac] = {
                    'id': row['id'],
                    'lrn': row['lrn'],
                    'name': row['name'],
                    'mac': mac,
                    'color': generate_color(row['id'])
                }
        
        print(f"[OK] Preloaded {len(student_cache)} active students into cache")
        
        # Debug: Show first 5 students
        for i, (mac, student) in enumerate(list(student_cache.items())[:5]):
            print(f"   • {student['name']} (MAC: {mac})")
        
    except Error as e:
        print(f"❌ Preload error: {e}")
    finally:
        if connection and connection.is_connected():
            cursor.close()
            connection.close()

def refresh_student_cache():
    """Reload students from database (called hourly or manually)."""
    print("⟳ Refreshing student cache from database...")
    preload_students()

def auto_refresh_cache():
    """Background thread that refreshes cache every hour."""
    while True:
        time.sleep(3600)  # 1 hour
        refresh_student_cache()

def lookup_student_by_mac(mac_address):
    """
    Look up student by WiFi MAC address from in-memory cache.
    Zero database queries during operation (instant lookup).
    
    Args:
        mac_address: WiFi MAC address string (any format)
    
    Returns:
        dict with student info if found, None if not registered
    """
    mac = mac_address.lower().strip()
    
    with cache_lock:
        return student_cache.get(mac)

# ==================== DATA STRUCTURES ====================

MIN_ANCHORS = 2  # Minimum 2 anchors for position calculation
BROADCAST_INTERVAL = 0.1  # Update map every 0.1s (10 Hz)
MEASUREMENT_TIMEOUT = 10.0
COAST_TIMEOUT = 5.0
MEDIAN_WINDOW = 3
KALMAN_Q = 5.0   # Process noise
KALMAN_R = 0.5   # Measurement noise
POSITIONING_MODE = "trilateration"  # "trilateration" or "proximity"

# ==================== DATA STRUCTURES ====================

@dataclass
class AnchorReading:
    anchor_id: int
    distance: float
    rssi: int
    timestamp: float
    raw_distance: float
    proximity_zone: str = "WITHIN_RANGE"

@dataclass
class Position:
    target_id: int
    target_name: str
    target_color: str
    lat: float
    lng: float
    accuracy_m: float
    speed_mps: float
    heading_deg: Optional[float]
    raw_residual_m: float
    anchors_used: int
    anchors: List[Dict]
    warming_up: bool
    timestamp: float
    coasting: bool = False
    proximity_status: str = "WITHIN_RANGE"

# Global state - PER TARGET
anchor_readings: Dict[int, Dict[int, deque]] = defaultdict(lambda: defaultdict(lambda: deque(maxlen=MEDIAN_WINDOW)))
last_positions: Dict[int, Optional[Position]] = {}
last_db_save_time: Dict[int, float] = {}
kalman_states: Dict[int, Dict] = {}
websocket_clients = []
lock = threading.Lock()
db_write_queue = []
db_write_lock = threading.Lock()

# ==================== UTILITIES ====================

def haversine_distance(lat1: float, lng1: float, lat2: float, lng2: float) -> float:
    """Calculate distance between two GPS coordinates in meters"""
    R = 6371000  # Earth radius in meters
    phi1, phi2 = math.radians(lat1), math.radians(lat2)
    dphi = math.radians(lat2 - lat1)
    dlambda = math.radians(lng2 - lng1)
    
    a = math.sin(dphi/2)**2 + math.cos(phi1) * math.cos(phi2) * math.sin(dlambda/2)**2
    c = 2 * math.atan2(math.sqrt(a), math.sqrt(1-a))
    
    return R * c

def calculate_speed_and_heading(pos1: Position, pos2: Position) -> Tuple[float, Optional[float]]:
    """Calculate speed and heading between two positions"""
    dt = pos2.timestamp - pos1.timestamp
    if dt <= 0:
        return 0.0, None
    
    dist = haversine_distance(pos1.lat, pos1.lng, pos2.lat, pos2.lng)
    speed = dist / dt
    
    if dist > 0.5:
        dlng = math.radians(pos2.lng - pos1.lng)
        lat1, lat2 = math.radians(pos1.lat), math.radians(pos2.lat)
        
        x = math.sin(dlng) * math.cos(lat2)
        y = math.cos(lat1) * math.sin(lat2) - math.sin(lat1) * math.cos(lat2) * math.cos(dlng)
        heading = (math.degrees(math.atan2(x, y)) + 360) % 360
        return speed, heading
    
    return speed, None

# ==================== TRILATERATION ====================

def trilaterate(anchors: List[AnchorReading]) -> Optional[Tuple[float, float, float]]:
    """
    Weighted trilateration algorithm - closer anchors have more influence
    
    Uses inverse distance weighting: anchors reporting smaller distances
    have exponentially more weight in the final position calculation.
    
    This fixes issues where a very close anchor (e.g., 0.2m) is ignored
    because other anchors report conflicting distances.
    """
    if len(anchors) < 2:
        return None
    
    # Calculate weights: inverse distance (closer = higher weight)
    # Using squared inverse to amplify the effect of close anchors
    weights = []
    total_weight = 0.0
    for anchor in anchors:
        # Prevent division by zero, use minimum distance of 0.1m
        dist = max(anchor.distance, 0.1)
        weight = 1.0 / (dist * dist)  # Inverse square weighting
        weights.append(weight)
        total_weight += weight
    
    # Normalize weights
    weights = [w / total_weight for w in weights]
    
    # Log weights for debugging
    weight_info = ", ".join([f"A{a.anchor_id}:{a.distance:.1f}m (w={w:.3f})" 
                             for a, w in zip(anchors, weights)])
    print(f"[WEIGHTED TRILATERATE] {weight_info}")
    
    # Special case: 2 anchors - use weighted midpoint
    if len(anchors) == 2:
        anchor1_pos = ANCHOR_POSITIONS[anchors[0].anchor_id]
        anchor2_pos = ANCHOR_POSITIONS[anchors[1].anchor_id]
        
        # Use calculated weights instead of simple distance ratio
        w1, w2 = weights[0], weights[1]
        
        result_lat = anchor1_pos[0] * w1 + anchor2_pos[0] * w2
        result_lng = anchor1_pos[1] * w1 + anchor2_pos[1] * w2
        
        dist_between = haversine_distance(anchor1_pos[0], anchor1_pos[1], anchor2_pos[0], anchor2_pos[1])
        residual = dist_between / 4.0
        
        print(f"[TRILATERATE] 2-anchor weighted midpoint (residual: {residual:.2f}m)")
        return result_lat, result_lng, residual
    
    # Normal case: 3+ anchors - weighted trilateration
    ref_lat = ANCHOR_POSITIONS[1][0]
    ref_lng = ANCHOR_POSITIONS[1][1]
    
    # Convert anchor positions to local XY coordinates
    positions = []
    distances = []
    
    for reading in anchors:
        anchor_lat, anchor_lng = ANCHOR_POSITIONS[reading.anchor_id]
        
        x = haversine_distance(ref_lat, ref_lng, ref_lat, anchor_lng)
        if anchor_lng < ref_lng:
            x = -x
        
        y = haversine_distance(ref_lat, ref_lng, anchor_lat, ref_lng)
        if anchor_lat < ref_lat:
            y = -y
        
        positions.append((x, y))
        distances.append(reading.distance)
    
    try:
        # Weighted least squares trilateration
        # Build weighted system of equations
        A = []
        b = []
        equation_weights = []
        
        for i in range(1, len(positions)):
            x1, y1 = positions[0]
            x2, y2 = positions[i]
            d1, d2 = distances[0], distances[i]
            
            # Weight for this equation is average of two anchor weights
            eq_weight = (weights[0] + weights[i]) / 2.0
            equation_weights.append(eq_weight)
            
            A.append([2*(x2 - x1), 2*(y2 - y1)])
            b.append([d1**2 - d2**2 - x1**2 + x2**2 - y1**2 + y2**2])
        
        if len(A) >= 2:
            # Apply weights to equations (multiply by sqrt of weight for proper least squares)
            for i in range(len(A)):
                weight_factor = math.sqrt(equation_weights[i])
                A[i][0] *= weight_factor
                A[i][1] *= weight_factor
                b[i][0] *= weight_factor
            
            a11, a12 = A[0]
            a21, a22 = A[1]
            b1, b2 = b[0][0], b[1][0]
            
            det = a11*a22 - a12*a21
            if abs(det) < 1e-10:
                # Singular matrix - fall back to weighted centroid
                print("[TRILATERATE] Singular matrix, using weighted centroid")
                x = sum(px * w for (px, py), w in zip(positions, weights))
                y = sum(py * w for (px, py), w in zip(positions, weights))
            else:
                x = (a22*b1 - a12*b2) / det
                y = (a11*b2 - a21*b1) / det
            
            # Calculate weighted residual
            residual = 0
            for (px, py), d, w in zip(positions, distances, weights):
                calculated_dist = math.sqrt((x - px)**2 + (y - py)**2)
                residual += w * abs(calculated_dist - d)
            
            result_lat = ref_lat + (y / 111320.0)
            result_lng = ref_lng + (x / (111320.0 * math.cos(math.radians(ref_lat))))
            
            print(f"[TRILATERATE] Weighted 3+ anchor solution (residual: {residual:.2f}m)")
            print(f"               ↳ Calculated position: ({result_lat:.8f}, {result_lng:.8f})")
            return result_lat, result_lng, residual
    
    except Exception as e:
        print(f"[ERROR] Weighted trilateration failed: {e}")
    
    return None

# ==================== FILTERING ====================

def apply_median_filter(readings: deque) -> float:
    """Apply median filter to smooth noisy measurements"""
    if not readings:
        return 0.0
    sorted_readings = sorted([r.distance for r in readings])
    mid = len(sorted_readings) // 2
    return sorted_readings[mid] if len(sorted_readings) % 2 == 1 else \
           (sorted_readings[mid-1] + sorted_readings[mid]) / 2

def apply_kalman_filter(measurement_lat: float, measurement_lng: float, target_id: int) -> Tuple[float, float]:
    """Apply Kalman filter for smooth position tracking"""
    global kalman_states
    
    if target_id not in kalman_states:
        kalman_states[target_id] = {
            'lat': None, 'lng': None,
            'lat_var': 1.0, 'lng_var': 1.0,
            'last_update': None
        }
    
    kalman_state = kalman_states[target_id]
    now = time.time()
    
    if kalman_state['lat'] is None:
        kalman_state['lat'] = measurement_lat
        kalman_state['lng'] = measurement_lng
        kalman_state['last_update'] = now
        return measurement_lat, measurement_lng
    
    dt = now - kalman_state['last_update']
    kalman_state['last_update'] = now
    
    kalman_state['lat_var'] += KALMAN_Q * dt
    kalman_state['lng_var'] += KALMAN_Q * dt
    
    K_lat = kalman_state['lat_var'] / (kalman_state['lat_var'] + KALMAN_R)
    K_lng = kalman_state['lng_var'] / (kalman_state['lng_var'] + KALMAN_R)
    
    kalman_state['lat'] = kalman_state['lat'] + K_lat * (measurement_lat - kalman_state['lat'])
    kalman_state['lng'] = kalman_state['lng'] + K_lng * (measurement_lng - kalman_state['lng'])
    
    kalman_state['lat_var'] = (1 - K_lat) * kalman_state['lat_var']
    kalman_state['lng_var'] = (1 - K_lng) * kalman_state['lng_var']
    
    return kalman_state['lat'], kalman_state['lng']

# ==================== POSITION CALCULATION ====================

def calculate_position_for_target(target_id: int) -> Optional[Position]:
    """Calculate position for ONE specific target using Wi-Fi measurements"""
    # Find student info from cache by target_id
    student_info = None
    with cache_lock:
        for mac, student in student_cache.items():
            if student['id'] == target_id:
                student_info = student
                break
    
    if not student_info:
        return None
    
    now = time.time()
    
    # Get fresh readings for THIS target
    fresh_anchors = []
    target_readings = anchor_readings[target_id]
    
    for anchor_id, readings in target_readings.items():
        if readings and (now - readings[-1].timestamp) < MEASUREMENT_TIMEOUT:
            filtered_distance = apply_median_filter(readings)
            fresh_anchors.append(AnchorReading(
                anchor_id=anchor_id,
                distance=filtered_distance,
                rssi=readings[-1].rssi,
                timestamp=readings[-1].timestamp,
                raw_distance=readings[-1].raw_distance,
                proximity_zone=readings[-1].proximity_zone
            ))
    
    # Check if we have enough anchors
    if len(fresh_anchors) < MIN_ANCHORS:
        # Coasting mode - use last known position
        if target_id in last_positions and last_positions[target_id]:
            last_pos = last_positions[target_id]
            if (now - last_pos.timestamp) < COAST_TIMEOUT:
                return Position(
                    target_id=target_id,
                    target_name=student_info['name'],
                    target_color=student_info['color'],
                    lat=last_pos.lat,
                    lng=last_pos.lng,
                    accuracy_m=last_pos.accuracy_m * 1.5,
                    speed_mps=0.0,
                    heading_deg=None,
                    raw_residual_m=last_pos.raw_residual_m,
                    anchors_used=len(fresh_anchors),
                    anchors=[{
                        'id': a.anchor_id,
                        'lat': ANCHOR_POSITIONS[a.anchor_id][0],
                        'lng': ANCHOR_POSITIONS[a.anchor_id][1],
                        'distance': round(a.distance, 2),
                        'raw_distance': round(a.raw_distance, 2),
                        'rssi': a.rssi,
                        'proximity_zone': a.proximity_zone
                    } for a in fresh_anchors],
                    warming_up=False,
                    timestamp=now,
                    coasting=True,
                    proximity_status="WITHIN_RANGE"
                )
        return None
    
    # Trilateration calculation
    result = trilaterate(fresh_anchors)
    if not result:
        return None
    
    raw_lat, raw_lng, residual = result
    
    # Apply Kalman filter
    filtered_lat, filtered_lng = apply_kalman_filter(raw_lat, raw_lng, target_id)
    
    # Calculate speed and heading
    speed, heading = 0.0, None
    if target_id in last_positions and last_positions[target_id]:
        speed, heading = calculate_speed_and_heading(
            last_positions[target_id],
            Position(
                target_id=target_id,
                target_name=student_info['name'],
                target_color=student_info['color'],
                lat=filtered_lat,
                lng=filtered_lng,
                accuracy_m=0,
                speed_mps=0,
                heading_deg=None,
                raw_residual_m=residual,
                anchors_used=len(fresh_anchors),
                anchors=[],
                warming_up=False,
                timestamp=now
            )
        )
    
    accuracy = max(1.0, residual) * (4.0 / len(fresh_anchors))
    warming_up = target_id not in last_positions or last_positions[target_id] is None
    
    position = Position(
        target_id=target_id,
        target_name=student_info['name'],
        target_color=student_info['color'],
        lat=filtered_lat,
        lng=filtered_lng,
        accuracy_m=round(accuracy, 1),
        speed_mps=round(speed, 2),
        heading_deg=round(heading, 1) if heading is not None else None,
        raw_residual_m=round(residual, 2),
        anchors_used=len(fresh_anchors),
        anchors=[{
            'id': a.anchor_id,
            'lat': ANCHOR_POSITIONS[a.anchor_id][0],
            'lng': ANCHOR_POSITIONS[a.anchor_id][1],
            'distance': round(a.distance, 2),
            'raw_distance': round(a.raw_distance, 2),
            'rssi': a.rssi,
            'proximity_zone': a.proximity_zone
        } for a in fresh_anchors],
        warming_up=warming_up,
        timestamp=now,
        coasting=False,
        proximity_status="WITHIN_RANGE"
    )
    
    return position

# ==================== DATABASE SYNC ====================

def database_writer_thread():
    """Background thread that processes database write queue"""
    while True:
        try:
            time.sleep(0.1)
            
            with db_write_lock:
                if not db_write_queue:
                    continue
                
                position = db_write_queue.pop(0)
            
            # Perform HTTP POST to backend
            try:
                # Find student info from cache by target_id
                student_data = None
                with cache_lock:
                    for mac, student in student_cache.items():
                        if student['id'] == position.target_id:
                            student_data = student
                            break
                
                if not student_data:
                    continue
                
                db_student_id = position.target_id
                
                location_name = "Wi-Fi Tracking"
                if position.anchors and len(position.anchors) > 0:
                    nearest_anchor = min(position.anchors, key=lambda a: a["distance"])
                    nearest_anchor_id = nearest_anchor["id"]
                    anchor_location = ANCHOR_LOCATIONS.get(nearest_anchor_id, f"Anchor {nearest_anchor_id}")
                    location_name = f"{anchor_location} (Wi-Fi)"
                
                payload = {
                    "studentId": db_student_id,
                    "studentName": position.target_name,
                    "mac": student_data["mac"],
                    "latitude": position.lat,
                    "longitude": position.lng,
                    "accuracy": position.accuracy_m,
                    "locationName": location_name,
                    "locationType": "wifi_tracking",
                    "distance": position.anchors[0]["distance"] if position.anchors else 0,
                    "zone": position.proximity_status
                }
                
                response = requests.post(BACKEND_API_URL, json=payload, timeout=2, verify=False)
                if response.status_code == 200:
                    print(f"[DB] ✓ Saved {position.target_name} to database: {location_name}")
                else:
                    print(f"[DB] ✗ Failed to save {position.target_name}: HTTP {response.status_code}")
                    
            except requests.exceptions.Timeout:
                print(f"[DB] ✗ Timeout saving {position.target_name} to database")
            except Exception as e:
                print(f"[DB] ✗ Error saving to database: {e}")
                
        except Exception as e:
            print(f"[DB Writer] Error: {e}")
            time.sleep(1)

def should_save_to_database(position: Position) -> bool:
    """Determine if this position should be saved to database"""
    target_id = position.target_id
    now = time.time()
    
    # First position always saves
    if target_id not in last_db_save_time:
        last_db_save_time[target_id] = now
        return True
    
    # Check if enough time has passed
    time_since_last_save = now - last_db_save_time[target_id]
    if time_since_last_save >= DB_UPDATE_INTERVAL:
        print(f"[DB] Time interval reached for {position.target_name} ({time_since_last_save:.1f}s)")
        last_db_save_time[target_id] = now
        return True
    
    return False

def send_to_backend_api_async(position: Position):
    """NON-BLOCKING: Add position to queue for background database save"""
    if not ENABLE_BACKEND_SYNC:
        return
    
    with db_write_lock:
        db_write_queue.append(position)

# ==================== BROADCASTING ====================

def broadcast_positions():
    """Calculate and broadcast ALL student positions via WebSocket"""
    while True:
        time.sleep(BROADCAST_INTERVAL)
        
        with lock:
            positions = []
            
            # Calculate position for EACH target that has recent anchor readings
            # Fixed: Don't use nested loops - just iterate through anchor_readings once
            for target_id, readings in anchor_readings.items():
                # Only calculate if we have recent data
                position = calculate_position_for_target(target_id)
                if position:
                    last_positions[target_id] = position
                    positions.append(asdict(position))
                    
                    # Check if we should save to database
                    if should_save_to_database(position):
                        send_to_backend_api_async(position)
            
            # Broadcast to all WebSocket clients
            if positions:
                message = json.dumps({
                    'type': 'positions',
                    'students': positions
                })
                
                # Safely iterate and remove disconnected clients
                disconnected = []
                for client in websocket_clients[:]:
                    try:
                        client.send(message)
                    except:
                        disconnected.append(client)
                
                for client in disconnected:
                    try:
                        websocket_clients.remove(client)
                    except ValueError:
                        pass

# ==================== HTTP ENDPOINTS ====================

@app.route('/upload', methods=['POST'])
def upload():
    """Receive WiFi RSSI measurement from ESP32 anchor
    
    Expected format:
    {
        "mac_address": "42:77:0e:94:20:dd",
        "anchor_id": 1,
        "distance": 2.5,
        "rssi": -65,
        "proximity_zone": "WITHIN_RANGE"
    }
    """
    data = request.form.to_dict() if request.form else request.json
    
    try:
        anchor_id = int(data['anchor_id'])
        distance = float(data.get('distance', 0))
        rssi = int(data.get('rssi', -100))
        proximity_zone = data.get('proximity_zone', 'WITHIN_RANGE')
        
        # ✅ NEW: Get WiFi MAC address from ESP32
        mac_address = data.get('mac_address', '').lower().strip()
        
        if not mac_address:
            return jsonify({'error': 'Missing mac_address'}), 400
        
        if anchor_id not in ANCHOR_POSITIONS:
            return jsonify({'error': f'Unknown anchor ID: {anchor_id}'}), 400
        
        # ✅ NEW: Look up student in cache (INSTANT - zero database query)
        student = lookup_student_by_mac(mac_address)
        
        if not student:
            # WiFi MAC not registered or inactive - ignore silently
            return jsonify({'status': 'ignored', 'message': 'MAC not registered'}), 200
        
        # ✅ NEW: Use student data from cache
        target_id = student['id']
        target_name = student['name']
        target_color = student['color']
        
        print(f"[WIFI] ✓ {target_name} | anchor={anchor_id} distance={distance:.2f}m rssi={rssi}dBm")
        
        if distance > 0:
            with lock:
                anchor_readings[target_id][anchor_id].append(AnchorReading(
                    anchor_id=anchor_id,
                    distance=distance,
                    rssi=rssi,
                    timestamp=time.time(),
                    raw_distance=distance,
                    proximity_zone=proximity_zone
                ))
        
        return jsonify({'status': 'ok', 'message': 'Distance recorded', 'student': target_name})
    
    except Exception as e:
        print(f"[ERROR] Failed to process upload: {e}")
        return jsonify({'error': str(e)}), 400

@app.route('/')
def index():
    return send_from_directory('static', 'map_wifi.html')

@app.route('/<path:filename>')
def serve_static(filename):
    return send_from_directory('static', filename)

@app.route('/admin/refresh_cache', methods=['POST'])
def refresh_cache_endpoint():
    """
    Admin endpoint to manually refresh student cache.
    Backend calls this after saving student.
    
    Usage: POST http://192.168.137.1:8081/admin/refresh_cache
    """
    refresh_student_cache()
    
    return jsonify({
        "status": "success",
        "message": "Student cache refreshed",
        "count": len(student_cache),
        "students": list(student_cache.keys())
    }), 200

@app.route('/student/status/<mac_address>', methods=['GET'])
def check_student_status(mac_address):
    """
    Check if a specific MAC is currently tracked.
    Used by frontend to show "Already Tracked" indicator.
    """
    student = lookup_student_by_mac(mac_address)
    
    return jsonify({
        "tracked": student is not None,
        "student": student
    }), 200

@app.route('/status')
def status():
    with lock:
        now = time.time()
        students_status = {}
        
        for target_id, student_info in STUDENTS.items():
            active_anchors = {}
            target_readings = anchor_readings[target_id]
            
            for anchor_id, readings in target_readings.items():
                if readings and (now - readings[-1].timestamp) < MEASUREMENT_TIMEOUT:
                    active_anchors[anchor_id] = {
                        'distance': readings[-1].distance,
                        'rssi': readings[-1].rssi,
                        'age': now - readings[-1].timestamp
                    }
            
            students_status[target_id] = {
                'name': student_info['name'],
                'color': student_info['color'],
                'active_anchors': len(active_anchors),
                'anchors': active_anchors,
                'has_fix': target_id in last_positions and last_positions[target_id] is not None,
                'last_position': asdict(last_positions[target_id]) if target_id in last_positions and last_positions[target_id] else None
            }
        
        return jsonify({
            'students': students_status,
            'connected_clients': len(websocket_clients)
        })

# ==================== WEBSOCKET ====================

@sock.route('/ws')
def websocket(ws):
    print(f"[WS] Client connected from {request.remote_addr}")
    websocket_clients.append(ws)
    
    try:
        # Send initial positions if available
        with lock:
            positions = []
            # Fixed: use last_positions instead of STUDENTS (dynamic mode)
            for target_id in last_positions.keys():
                if last_positions[target_id]:
                    positions.append(asdict(last_positions[target_id]))
            
            if positions:
                ws.send(json.dumps({
                    'type': 'positions',
                    'students': positions
                }))
        
        # Keep connection alive
        while True:
            data = ws.receive()
            if data is None:
                break
    except:
        pass
    finally:
        try:
            if ws in websocket_clients:
                websocket_clients.remove(ws)
        except ValueError:
            pass
        print(f"[WS] Client disconnected")

# ==================== MAIN ====================

if __name__ == '__main__':
    print("=" * 60)
    print("  Wi-Fi Trilateration Server - DYNAMIC MODE")
    print("=" * 60)
    
    # ✅ Preload students at startup
    preload_students()
    
    # ✅ Start auto-refresh background thread
    refresh_thread = threading.Thread(target=auto_refresh_cache, daemon=True)
    refresh_thread.start()
    print("✅ Auto-refresh thread started (hourly cache updates)")
    
    print("=" * 60)
    print(f"  POST /upload                    ← ESP32 anchors (WiFi RSSI)")
    print(f"  POST /admin/refresh_cache       ← Manual cache refresh")
    print(f"  GET  /student/status/<mac>      ← Status check")
    print(f"  WS   /ws                        ← Real-time position updates")
    print(f"  GET  /status                    ← System status")
    print(f"  Preparing HTTPS server...")
    print("=" * 60)
    print(f"  ⚡ DYNAMIC TRACKING ENABLED:")
    print(f"    • Students loaded from database: {len(student_cache)}")
    print(f"    • Column: wifi_mac_address (separate from BLE)")
    print(f"    • Cache refreshes automatically every hour")
    print(f"    • Manual refresh: POST /admin/refresh_cache")
    print(f"    • Zero performance impact (all data in RAM)")
    print(f"    • WebSocket broadcast: Every {BROADCAST_INTERVAL}s")
    print(f"    • Database writes: Every {DB_UPDATE_INTERVAL}s")
    print("=" * 60)
    
    # Start background database writer thread
    db_writer = threading.Thread(target=database_writer_thread, daemon=True)
    db_writer.start()
    print("[DB Writer] ✓ Background database writer started")
    
    # Start background broadcaster
    broadcaster = threading.Thread(target=broadcast_positions, daemon=True)
    broadcaster.start()
    print("[Broadcaster] ✓ Position broadcaster started")

    # Start Flask server on port 8081 (HTTP mode for Windows compatibility)
    # HTTPS disabled: Windows has SSL binding issues with Flask
    print("=" * 60)
    print("  HTTP Server Starting (HTTPS disabled for Windows)")
    print("  Admin portal: http://192.168.137.1:8081")
    print("  ESP32 anchors: http://192.168.137.1:8081")
    print("  Flask logging DISABLED to prevent HTTP 400 spam")
    print("=" * 60)
    
    app.run(host='0.0.0.0', port=8081, debug=False, threaded=True, use_reloader=False)
