#include <SPI.h>
#include <Ethernet2.h>
#include <EthernetUdp2.h>

// MAC address (back of board)
byte mac[] = {0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34};
IPAddress ip(192, 168, 0, 5);

IPAddress remote_ip(192, 168, 0, 2);


char  ReplyBuffer[] = "acknowledged";       // a string to send back

// An EthernetUDP instance to let us send and receive packets over UDP
EthernetUDP Udp;

void setup() {
  Serial.begin(115200);
  Serial.println("Setting up...");
  
  Ethernet.begin(mac, ip, 77); // CS pin = 77
  Serial.println("Ethernet initialized!");

  Udp.begin(8888);
  

  // --- Create a raw Ethernet frame (64 bytes total) ---
  uint8_t frame[64] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, // Destination MAC (broadcast)
    0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34, // Source MAC (shield's MAC)
    0x08, 0x00,                         // Ethernet type (IPv4, but we're sending raw)
    // Payload (46 bytes to meet minimum Ethernet frame size)
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
    0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14,
    0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E,
    0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
    0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E
  };

  // --- Open Socket 0 in MACRAW mode (0x04) ---
  // Ethernet.socket(0, 0x04, 0, 0); // 0x04 = MACRAW mode

  // --- Write the frame to Socket 0's TX buffer ---
  // Ethernet.socketWrite(0, frame, sizeof(frame));

  // --- Send the frame ---
  // Ethernet.socketSend(0);
  // Serial.println("Raw Ethernet frame sent!");

  Udp.beginPacket(remote_ip, 9999);
  Udp.write(ReplyBuffer);
  Udp.endPacket();
}

void loop()
{
}
