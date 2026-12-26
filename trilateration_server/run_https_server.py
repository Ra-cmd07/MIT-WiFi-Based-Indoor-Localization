#!/usr/bin/env python3
"""
HTTPS Server Runner for Wi-Fi Trilateration
Uses werkzeug's built-in development server with proper SSL context
"""

import os
import sys

# Check if SSL certificates exist
if not os.path.exists('cert.pem') or not os.path.exists('key.pem'):
    print("=" * 60)
    print("⚠️  SSL Certificates not found!")
    print("=" * 60)
    print("Generating self-signed certificates...")
    
    import subprocess
    result = subprocess.run([sys.executable, 'generate_cert.py'], capture_output=True, text=True)
    
    if result.returncode != 0:
        print("❌ Failed to generate certificates:")
        print(result.stderr)
        sys.exit(1)
    
    print("✅ Certificates generated successfully!")
    print()

# Import the Flask app
from wifi_trilateration_server import app

if __name__ == '__main__':
    print("=" * 60)
    print("  🔒 Starting HTTPS Server")
    print("=" * 60)
    print("  Server: https://192.168.137.1:8081")
    print("  Certificate: Self-signed (accept in browser)")
    print("=" * 60)
    
    # Run with SSL context
    app.run(
        host='0.0.0.0',
        port=8081,
        debug=False,
        ssl_context=('cert.pem', 'key.pem'),
        threaded=True,
        use_reloader=False
    )
