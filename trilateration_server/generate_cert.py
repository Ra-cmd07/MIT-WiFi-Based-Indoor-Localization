#!/usr/bin/env python3
"""
Generate self-signed SSL certificate for Python Flask server
"""

from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.backends import default_backend
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.hazmat.primitives import serialization
import datetime

# Generate private key
private_key = rsa.generate_private_key(
    public_exponent=65537,
    key_size=2048,
    backend=default_backend()
)

# Write private key to file
with open("key.pem", "wb") as f:
    f.write(private_key.private_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PrivateFormat.TraditionalOpenSSL,
        encryption_algorithm=serialization.NoEncryption()
    ))

# Create certificate
subject = issuer = x509.Name([
    x509.NameAttribute(NameOID.COUNTRY_NAME, u"PH"),
    x509.NameAttribute(NameOID.STATE_OR_PROVINCE_NAME, u"Misamis Oriental"),
    x509.NameAttribute(NameOID.LOCALITY_NAME, u"Cagayan de Oro"),
    x509.NameAttribute(NameOID.ORGANIZATION_NAME, u"GUARD Capstone"),
    x509.NameAttribute(NameOID.COMMON_NAME, u"192.168.137.1"),
])

cert = x509.CertificateBuilder().subject_name(
    subject
).issuer_name(
    issuer
).public_key(
    private_key.public_key()
).serial_number(
    x509.random_serial_number()
).not_valid_before(
    datetime.datetime.utcnow()
).not_valid_after(
    datetime.datetime.utcnow() + datetime.timedelta(days=365)
).add_extension(
    x509.SubjectAlternativeName([
        x509.DNSName(u"localhost"),
        x509.IPAddress(x509.general_name.ipaddress.IPv4Address(u"192.168.137.1")),
        x509.IPAddress(x509.general_name.ipaddress.IPv4Address(u"127.0.0.1")),
    ]),
    critical=False,
).sign(private_key, hashes.SHA256(), default_backend())

# Write certificate to file
with open("cert.pem", "wb") as f:
    f.write(cert.public_bytes(serialization.Encoding.PEM))

print("✅ SSL certificate generated successfully!")
print("   - cert.pem (certificate)")
print("   - key.pem (private key)")
