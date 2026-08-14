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

#define RAW_SOCKET 0

void send_UDP() {
  Serial.begin(115200);
  Serial.println("Setting up...");
  
  Ethernet.begin(mac, ip, 77); // CS pin = 77
  Serial.println("Ethernet initialized!");

  Udp.begin(8888);

  // // --- Create a raw Ethernet frame (64 bytes total) ---
  // uint8_t frame[64] = {
  //   0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, // Destination MAC (broadcast)
  //   0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34, // Source MAC (shield's MAC)
  //   0x08, 0xB5,                         // Ethernet type (IPv4, but we're sending raw)
  //   // Payload (46 bytes to meet minimum Ethernet frame size)
  //   0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
  //   0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14,
  //   0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E,
  //   0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
  //   0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E
  // };

  Udp.beginPacket(remote_ip, 9999);
  Udp.write(ReplyBuffer);
  Udp.endPacket();

  Serial.println("UDP Sent");
}

bool sendRawEthernetFrame(uint8_t *frame, uint16_t length) {
   // Ethernet frame must be at least 60 bytes
  // (not including the 4-byte FCS)
  if (length < 60) {
    Serial.println("ERROR: Ethernet frame must be >= 60 bytes");
    return false;
  }

  // Check that enough TX buffer space is available
  uint16_t freeSize = w5500.getTXFreeSize(RAW_SOCKET);

  Serial.print("TX free space: ");
  Serial.println(freeSize);

  if (freeSize < length) {
    Serial.println("ERROR: Not enough TX buffer space");
    return false;
  }

  // Copy frame into W5500 TX buffer
  w5500.send_data_processing(
    RAW_SOCKET,
    frame,
    length
  );

  // SEND_MAC = 0x21
  w5500.execCmdSn(
    RAW_SOCKET,
    Sock_SEND_MAC
  );

  // Wait until transmission completes
  while (true) {

    uint8_t ir = w5500.readSnIR(RAW_SOCKET);

    if (ir & SnIR::SEND_OK) {

      // Clear SEND_OK interrupt
      w5500.writeSnIR(
        RAW_SOCKET,
        SnIR::SEND_OK
      );

      return true;
    }

    if (ir & SnIR::TIMEOUT) {

      Serial.println("ERROR: W5500 transmission timeout");

      // Clear SEND_OK + TIMEOUT
      w5500.writeSnIR(
        RAW_SOCKET,
        SnIR::SEND_OK | SnIR::TIMEOUT
      );

      return false;
    }
  }
}

void setup() {
  Serial.begin(115200);

  // send_UDP();

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println("W5500 RAW Ethernet test");
  Serial.println("================================");

  // Initialize W5500.
  //
  // 77 is the CS pin that you already found
  // works with your Due + Ethernet Shield 2.
  Ethernet.begin(mac, ip, 77);

  Serial.println("Ethernet/W5500 initialized");

  // -------------------------------------------------------
  // Configure Socket 0 for MACRAW
  // -------------------------------------------------------

  Serial.println("Configuring Socket 0 as MACRAW...");

  // Make sure socket is closed first
  w5500.execCmdSn(
    RAW_SOCKET,
    Sock_CLOSE
  );

  // MACRAW mode = 0x04
  w5500.writeSnMR(
    RAW_SOCKET,
    SnMR::MACRAW
  );

  // Open socket
  w5500.execCmdSn(
    RAW_SOCKET,
    Sock_OPEN
  );

  // Check status
  uint8_t status = w5500.readSnSR(RAW_SOCKET);

  Serial.print("Socket 0 status = 0x");
  Serial.println(status, HEX);

  if (status != SnSR::MACRAW) {

    Serial.println("ERROR: Socket 0 is NOT in MACRAW mode");

    return;
  }

  Serial.println("Socket 0 is in MACRAW mode");


  // -------------------------------------------------------
  // Construct raw Ethernet frame
  // -------------------------------------------------------

  uint8_t frame[60];

  // Destination MAC = broadcast
  frame[0] = 0xFF;
  frame[1] = 0xFF;
  frame[2] = 0xFF;
  frame[3] = 0xFF;
  frame[4] = 0xFF;
  frame[5] = 0xFF;

  // Source MAC
  frame[6]  = mac[0];
  frame[7]  = mac[1];
  frame[8]  = mac[2];
  frame[9]  = mac[3];
  frame[10] = mac[4];
  frame[11] = mac[5];

  // Experimental EtherType
  //
  // 0x88B5 is useful here because we don't want Wireshark
  // to interpret the payload as IPv4/UDP/etc.
  frame[12] = 0x88;
  frame[13] = 0xB5;

  // Payload = 46 bytes
  for (int i = 0; i < 46; i++) {
    frame[14 + i] = i + 1;
  }

  Serial.println("Sending raw Ethernet frame...");

  bool result = sendRawEthernetFrame(
    frame,
    sizeof(frame)
  );

  if (result) {
    Serial.println("RAW Ethernet frame sent!");
  }
  else {
    Serial.println("RAW Ethernet frame FAILED!");
  }


  
}

void loop()
{
}
