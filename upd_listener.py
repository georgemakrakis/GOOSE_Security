import socket

# Create a UDP socket
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

# Bind to IP 192.168.1.3 and port 5000
sock.bind(('192.168.0.3', 5000))

print("Listening on UDP 192.168.0.3:5000 (Press Ctrl+C to stop)...")

try:
    while True:
        sock.recvfrom(1024)  # Discard all received data
except KeyboardInterrupt:
    print("\nStopping gracefully...")
    sock.close()
