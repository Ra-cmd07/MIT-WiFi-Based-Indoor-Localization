#!/usr/bin/env python3
"""
Simple WebSocket test server - if this works, we know the issue is Flask-Sock
"""

from flask import Flask
from flask_sock import Sock
from flask_cors import CORS
import json
import time

app = Flask(__name__)
CORS(app, resources={r"/*": {"origins": "*"}})
sock = Sock(app)

@app.route('/')
def index():
    return """
    <html>
    <head><title>WebSocket Test</title></head>
    <body>
        <h1>Simple WebSocket Test</h1>
        <div id="status">Connecting...</div>
        <div id="messages"></div>
        <script>
            const ws = new WebSocket('ws://192.168.137.1:8081/test');
            const status = document.getElementById('status');
            const messages = document.getElementById('messages');
            
            ws.onopen = () => {
                status.textContent = '✅ CONNECTED!';
                status.style.color = 'green';
            };
            
            ws.onmessage = (e) => {
                messages.innerHTML += '<p>' + e.data + '</p>';
            };
            
            ws.onerror = (e) => {
                status.textContent = '❌ ERROR: ' + e;
                status.style.color = 'red';
            };
            
            ws.onclose = () => {
                status.textContent = '🔌 CLOSED';
                status.style.color = 'orange';
            };
        </script>
    </body>
    </html>
    """

@sock.route('/test')
def test_websocket(ws):
    print("[TEST WS] ✅ Client connected!")
    try:
        # Send a test message every second
        for i in range(10):
            message = f"Test message #{i+1} at {time.strftime('%H:%M:%S')}"
            ws.send(message)
            print(f"[TEST WS] Sent: {message}")
            time.sleep(1)
    except Exception as e:
        print(f"[TEST WS] ❌ Error: {e}")
    finally:
        print("[TEST WS] 🔌 Client disconnected")

if __name__ == '__main__':
    print("=" * 60)
    print("  🧪 Simple WebSocket Test Server")
    print("  Open: http://192.168.137.1:8081")
    print("=" * 60)
    app.run(host='0.0.0.0', port=8081, debug=False, threaded=True)
