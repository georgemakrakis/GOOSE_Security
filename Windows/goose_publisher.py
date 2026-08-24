import struct
from scapy.all import Ether, sendp, get_if_list, Dot1Q

# 1. Define Parameters
dst_mac = "01:0c:cd:01:00:01"  # Multicast MAC target
goose_ethertype = 0x88B8       # IEC 61850 GOOSE EtherType
app_id = 0x1000                # APPID requested

# 2. Build GOOSE Header & Minimal APDU (ASN.1 BER encoded)
# Structure: APPID (2 bytes) + Length (2 bytes) + Reserved1 (2 bytes) + Reserved2 (2 bytes) + Payload
reserved = b"\x00\x00\x00\x00"

# Minimal dummy IEC 61850 GOOSE PDU (ASN.1 tag 0x61 = IEC 61850 GOOSE PDU)
# Modifying parameters like gocbRef or datSet requires updating this ASN.1 payload
goose_pdu = (
    b"\x61\x10"
    b"\x80\x09TestGoose"
    b"\x81\x03\x00\x00\x00"
)

# Static Extension part for GOOSE Auth
raw_extension = b""

# Calculate Total Length (APPID 2b + Length 2b + Reserved 4b + PDU)
total_length = 2 + 2 + 4 + len(goose_pdu) + len(raw_extension)

# Pack binary header: > (Big Endian), H (unsigned short)
header = struct.pack(">HH", app_id, total_length) + reserved
goose_frame_payload = header + goose_pdu

goose_frame_payload = goose_frame_payload + raw_extension

# 3. Construct Layer 2 Frame
src_mac = "34:29:8F:73:05:8F"
eth_frame = (Ether(src=src_mac, dst=dst_mac, type=0x8100) / Dot1Q(prio=4, vlan=0, type=goose_ethertype) / goose_frame_payload )

# 4. Select Network Interface & Send
# List available interfaces to identify your Ethernet/Wi-Fi adapter name
#print("Available interfaces:", get_if_list())

# Example interface selection (Replace with your specific interface name if needed, e.g., "Ethernet")
interface_name = "Ethernet 2"

# Fallback approach (if Scapy fails to bind to friendly name):
# interface_name = r"\\Device\\NPF_{3A49E39E-F69A-43D6-8B00-917CB4BDE3D4}"

print(f"Sending GOOSE packet to {dst_mac} with APPID {hex(app_id)}...")
eth_frame.show()
sendp(eth_frame, iface=interface_name, verbose=True)