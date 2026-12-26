#!/usr/bin/env python3
"""
Run trilateration server with gevent-websocket for proper WebSocket support
"""

from gevent import monkey
monkey.patch_all()

from wifi_trilateration_server_http import app
from gevent.pywsgi import WSGIServer
from geventwebsocket.handler import WebSocketHandler

if __name__ == '__main__':
    print("=" * 60)
    print("  🚀 Starting server with gevent (proper WebSocket support)")
    print("  URL: http://192.168.137.1:8081")
    print("=" * 60)
    
    server = WSGIServer(
        ('0.0.0.0', 8081),
        app,
        handler_class=WebSocketHandler
    )
    
    try:
        print("✅ Server started. Press Ctrl+C to stop.")
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n👋 Server stopped")
