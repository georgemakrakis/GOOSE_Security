import struct
from scapy.all import Ether, sendp, get_if_list, Dot1Q

# 1. Define Parameters
dst_mac = "01:0c:cd:01:00:01"  # Multicast MAC target
goose_ethertype = 0x88B8       # IEC 61850 GOOSE EtherType
app_id = 0x03E8                # APPID requested

# 2. Build GOOSE Header & Minimal APDU (ASN.1 BER encoded)
# Structure: APPID (2 bytes) + Length (2 bytes) + Reserved1 (2 bytes) + Reserved2 (2 bytes) + Payload
reserved = b"\x00\x38\x00\x00"

# Minimal dummy IEC 61850 GOOSE PDU (ASN.1 tag 0x61 = IEC 61850 GOOSE PDU)
# Modifying parameters like gocbRef or datSet requires updating this ASN.1 payload
# goose_pdu = (
#     b"\x61\x81\xad"
# )

hex_stream_goose_pdu = "6181ad802973696d706c65494f47656e65726963494f2f4c4c4e3024474f24676362416e616c6f6756616c756573810201f4822373696d706c65494f47656e65726963494f2f4c4c4e3024416e616c6f6756616c756573832973696d706c65494f47656e65726963494f2f4c4c4e3024474f24676362416e616c6f6756616c75657384086a8867d7b581060a8501018601008701008801018901008a0103ab10850204d28c060000000000008502162e"
goose_pdu = bytes.fromhex(hex_stream_goose_pdu)

# Static Extension part for GOOSE Auth
hex_stream_extension = "3036a4348b01018c046a8867d88d01008e04414141418f206953edca3ea76a8b1c7cac10b788a9d95e3d960d464a58e6373bf96a16bb06ea"
raw_extension = bytes.fromhex(hex_stream_extension)

# raw_extension = b""

# Calculate Total Length (APPID 2b + Length 2b + Reserved 4b + PDU)
total_length = 2 + 2 + 4 + len(goose_pdu) + len(raw_extension)

# Pack binary header: > (Big Endian), H (unsigned short)
header = struct.pack(">HH", app_id, total_length) + reserved
goose_frame_payload = header + goose_pdu

goose_frame_payload = goose_frame_payload + raw_extension

# 3. Construct Layer 2 Frame
# src_mac = "34:29:8F:73:05:8F" # Linux
src_mac = "00:15:5d:6d:f6:4e" # Windows
# eth_frame = (Ether(src=src_mac, dst=dst_mac, type=0x8100) / Dot1Q(prio=4, vlan=0, type=goose_ethertype) / goose_frame_payload )
eth_frame = (Ether(src=src_mac, dst=dst_mac, type=0x88b8) / goose_frame_payload )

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