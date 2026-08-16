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

/*
Helper functions for the BER encoding
*/ 
uint16_t writeBERLength(uint8_t *buffer, uint16_t length) {
  if (length < 128) {
    buffer[0] = (uint8_t)length;
    return 1;
  }

  if (length <= 0xFF) {
    buffer[0] = 0x81;
    buffer[1] = (uint8_t)length;
    return 2;
  }

  buffer[0] = 0x82;
  buffer[1] = (uint8_t)(length >> 8);
  buffer[2] = (uint8_t)(length & 0xFF);

  return 3;
}

uint16_t writeTLV( uint8_t *buffer, uint8_t tag, const uint8_t *value, uint16_t length) {
  uint16_t pos = 0;

  buffer[pos++] = tag;

  pos += writeBERLength( buffer + pos, length);

  memcpy( buffer + pos, value, length);

  pos += length;

  return pos;
}

/*
Helper functions for the types in goose format
*/ 
uint16_t writeGOOSEString(uint8_t *buffer, uint8_t tag, const char *str) {
  return writeTLV(buffer, tag, (const uint8_t *)str, strlen(str));
}

uint16_t writeGOOSEInteger( uint8_t *buffer, uint8_t tag, uint32_t value) {
  uint8_t temp[4];

  temp[0] = (value >> 24) & 0xFF;
  temp[1] = (value >> 16) & 0xFF;
  temp[2] = (value >> 8) & 0xFF;
  temp[3] = value & 0xFF;

  // Remove unnecessary leading zeroes.
  uint8_t start = 0;

  while (start < 3 && temp[start] == 0){
    start++;
  }

  return writeTLV(buffer, tag, temp + start, 4 - start);
}

uint16_t createGOOSEPayload(uint8_t *payload)
{
  uint8_t pdu[512];
  uint16_t p = 0;


  // ------------------------------------------------------
  // gocbRef
  // [0x80]
  // ------------------------------------------------------

  p += writeGOOSEString(pdu + p, 0x80, "ArduinoDue/LLN0$GO$gcb1");


  // ------------------------------------------------------
  // timeAllowedToLive
  // [0x81]
  // ------------------------------------------------------

  p += writeGOOSEInteger(pdu + p, 0x81, 1000);


  // ------------------------------------------------------
  // datSet
  // [0x82]
  // ------------------------------------------------------

  p += writeGOOSEString(pdu + p, 0x82,"ArduinoDue/LLN0$DS1");


  // ------------------------------------------------------
  // goID
  // [0x83]
  // ------------------------------------------------------

  p += writeGOOSEString(pdu + p,0x83,"ArduinoDue");


  // ------------------------------------------------------
  // timestamp
  // [0x84]
  //
  // GOOSE timestamp is 8 bytes:
  //
  // 4 bytes seconds
  // 3 bytes fraction
  // 1 byte flags
  // ------------------------------------------------------

  uint8_t timestamp[8];

  uint32_t milliseconds = millis();

  uint32_t seconds = milliseconds / 1000;

  timestamp[0] = (seconds >> 24) & 0xFF;
  timestamp[1] = (seconds >> 16) & 0xFF;
  timestamp[2] = (seconds >> 8) & 0xFF;
  timestamp[3] = seconds & 0xFF;

  // Fraction of second.
  uint32_t remainder = milliseconds % 1000;

  uint32_t fraction =
      ((uint64_t)remainder * 0x100000000ULL) / 1000;

  timestamp[4] = (fraction >> 16) & 0xFF;
  timestamp[5] = (fraction >> 8) & 0xFF;
  timestamp[6] = fraction & 0xFF;

  // Quality / flags.
  timestamp[7] = 0x00;

  p += writeTLV(pdu + p, 0x84, timestamp, 8);

  // ------------------------------------------------------
  // stNum
  // [0x85]
  // ------------------------------------------------------

  p += writeGOOSEInteger( pdu + p, 0x85, 1);

  // ------------------------------------------------------
  // sqNum
  // [0x86]
  // ------------------------------------------------------

  p += writeGOOSEInteger(pdu + p, 0x86, 0);

  // ------------------------------------------------------
  // test
  // [0x87]
  // ------------------------------------------------------

  uint8_t test = 0;

  p += writeTLV(pdu + p, 0x87, &test, 1);

  // ------------------------------------------------------
  // confRev
  // [0x88]
  // ------------------------------------------------------

  p += writeGOOSEInteger( pdu + p, 0x88, 1);

  // ------------------------------------------------------
  // ndsCom
  // [0x89]
  // ------------------------------------------------------

  uint8_t ndsCom = 0;

  p += writeTLV( pdu + p,0x89, &ndsCom, 1);

  // ------------------------------------------------------
  // numDatSetEntries
  // [0x8A]
  //
  // We have three values.
  // ------------------------------------------------------

  p += writeGOOSEInteger(pdu + p, 0x8A, 3);

  // ------------------------------------------------------
  // allData
  // [0xAB]
  //
  // This contains the three MMS values.
  // ------------------------------------------------------

  uint8_t allData[128];
  uint16_t a = 0;


  // INTEGER 1234
  //
  // MMS INTEGER -> tag 0x85
  //
  // 1234 = 0x04D2
  //

  uint8_t integer1234[] = {
    0x04,
    0xD2
  };

  a += writeTLV(allData + a, 0x85, integer1234, sizeof(integer1234));


  // ------------------------------------------------------
  // BinaryTime
  //
  // For this first experiment we use an 8-byte timestamp.
  // ------------------------------------------------------

  uint8_t binaryTime[8];

  uint64_t now = millis();

  for (int i = 7; i >= 0; i--) {
    binaryTime[i] = now & 0xFF;
    now >>= 8;
  }

  a += writeTLV(allData + a, 0x91,binaryTime, 8);


  // ------------------------------------------------------
  // INTEGER 5678
  //
  // 5678 = 0x162E
  // ------------------------------------------------------

  uint8_t integer5678[] = {
    0x16,
    0x2E
  };

  a += writeTLV(allData + a, 0x85, integer5678, sizeof(integer5678));


  // Wrap allData.
  p += writeTLV( pdu + p, 0xAB, allData, a);


  // ------------------------------------------------------
  // Now wrap everything in the GOOSE PDU:
  //
  // 0x61 = GOOSE PDU
  // ------------------------------------------------------

  uint16_t pos = 0;

  payload[pos++] = 0x61;

  pos += writeBERLength(payload + pos, p);

  memcpy(payload + pos, pdu, p);

  pos += p;

  return pos;
}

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

bool sendEthernetFrame(uint8_t *frame, uint16_t length) {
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
  // Construct raw Ethernet frame that will include GOOSE example
  // -------------------------------------------------------

  uint8_t frame[600];

  // Destination MAC = multicast
  frame[0] = 0x01;
  frame[1] = 0x0C;
  frame[2] = 0xCD;
  frame[3] = 0x01;
  frame[4] = 0x00;
  frame[5] = 0x01;

  // Destination MAC = broadcast
//   frame[0] = 0xFF;
//   frame[1] = 0xFF;
//   frame[2] = 0xFF;
//   frame[3] = 0xFF;
//   frame[4] = 0xFF;
//   frame[5] = 0xFF;

  // Source MAC
  frame[6]  = mac[0];
  frame[7]  = mac[1];
  frame[8]  = mac[2];
  frame[9]  = mac[3];
  frame[10] = mac[4];
  frame[11] = mac[5];

  // -------------------------------------------------------
  // 802.1Q VLAN tag
  //
  // TPID = 0x8100
  // -------------------------------------------------------

  frame[12] = 0x81;
  frame[13] = 0x00;


  // -------------------------------------------------------
  // TCI
  //
  // Priority = 4
  // DEI      = 0
  // VLAN ID  = 0
  //
  // 4 << 13 = 0x8000
  // -------------------------------------------------------

  frame[14] = 0x80;
  frame[15] = 0x00;


  // -------------------------------------------------------
  // EtherType = IEC 61850 GOOSE
  // -------------------------------------------------------

  frame[16] = 0x88;
  frame[17] = 0xB8;

  // -------------------------------------------------------
// GOOSE header
// -------------------------------------------------------

// APPID = 0x1000
frame[18] = 0x10;
frame[19] = 0x00;

// We will fill Length after creating the PDU.

// Reserved 1
frame[22] = 0x00;
frame[23] = 0x00;

// Reserved 2
frame[24] = 0x00;
frame[25] = 0x00;


// -------------------------------------------------------
// Create actual GOOSE PDU
// -------------------------------------------------------

uint16_t pduLength = createGOOSEPayload(frame + 26);


// -------------------------------------------------------
// GOOSE Length field
//
// Length is the length of:
// APPID + Length + Reserved1 + Reserved2 + PDU
//
// i.e. 8 + PDU length
// -------------------------------------------------------

uint16_t gooseLength = 8 + pduLength;

frame[20] = (gooseLength >> 8) & 0xFF;
frame[21] = gooseLength & 0xFF;


// -------------------------------------------------------
// Complete Ethernet frame
// -------------------------------------------------------

uint16_t frameLength = 26 + pduLength;


  // pad our raw frame to the minimum length if necessary.

  if (frameLength < 60) {
    memset(frame + frameLength, 0, 60 - frameLength );
    frameLength = 60;
  }

  Serial.println("Sending GOOSE...");

  bool result = sendEthernetFrame(
    frame,
    // sizeof(frame)
    frameLength
  );

  if (result) {
    Serial.println("RAW Ethernet frame sent!");

    // Debugging
    Serial.println("Frame:");
    for (uint16_t i = 0; i < min(frameLength, (uint16_t)60); i++) {

        if (frame[i] < 0x10)
            Serial.print("0");

        Serial.print(frame[i], HEX);
        Serial.print(" ");

        if ((i + 1) % 16 == 0)
            Serial.println();
    }

    Serial.println();
  }
  else {
    Serial.println("RAW Ethernet frame FAILED!");
  }


  
}

void loop()
{
}
