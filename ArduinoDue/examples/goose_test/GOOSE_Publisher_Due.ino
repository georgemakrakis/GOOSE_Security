#include <SPI.h>
#include <Ethernet2.h>


// MAC address (back of board)
byte mac[] = {0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34};
IPAddress ip(192, 168, 0, 5);

IPAddress remote_ip(192, 168, 0, 2);

char  ReplyBuffer[] = "acknowledged";       // a string to send back
#define RAW_SOCKET 0

#define GOOSE_HEADER_LENGTH 8
#define GOOSE_ETHERNET_HEADER_LENGTH 18
#define GOOSE_PDU_OFFSET 26


struct GOOSEConfig {

    // Ethernet
    uint8_t destinationMAC[6];
    uint8_t sourceMAC[6];

    // 802.1Q
    uint8_t vlanPriority;
    uint16_t vlanId;

    // GOOSE
    uint16_t appId;

    const char *gocbRef;
    const char *datSet;
    const char *goID;

    uint32_t timeAllowedToLive;

    uint32_t stNum;
    uint32_t sqNum;

    bool test;
    uint32_t confRev;
    bool ndsCom;
};

struct GOOSEFrame {
    uint8_t *frame;
    uint16_t frameLength;

    uint16_t goosePduOffset;
    uint16_t goosePduLength;
};

struct GOOSEPayload {
    uint16_t length;

    uint16_t allDataOffset;
    uint16_t allDataLength;
};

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

GOOSEPayload createGOOSEPayload(uint8_t *payload, const GOOSEConfig &config)
{
    GOOSEPayload result = {};

    uint8_t pdu[512];
    uint16_t p = 0;

    // ------------------------------------------------------
    // gocbRef
    // [0x80]
    // ------------------------------------------------------

    p += writeGOOSEString(pdu + p, 0x80, config.gocbRef);


    // ------------------------------------------------------
    // timeAllowedToLive
    // [0x81]
    // ------------------------------------------------------

    p += writeGOOSEInteger(pdu + p, 0x81, config.timeAllowedToLive);


    // ------------------------------------------------------
    // datSet
    // [0x82]
    // ------------------------------------------------------

    p += writeGOOSEString(pdu + p, 0x82, config.datSet);


    // ------------------------------------------------------
    // goID
    // [0x83]
    // ------------------------------------------------------

    p += writeGOOSEString(pdu + p, 0x83, config.goID);


    // ------------------------------------------------------
    // timestamp
    // [0x84]
    // ------------------------------------------------------

    uint8_t timestamp[8];

    uint32_t milliseconds = millis();
    uint32_t seconds = milliseconds / 1000;

    timestamp[0] = (seconds >> 24) & 0xFF;
    timestamp[1] = (seconds >> 16) & 0xFF;
    timestamp[2] = (seconds >> 8) & 0xFF;
    timestamp[3] = seconds & 0xFF;

    uint32_t remainder = milliseconds % 1000;

    uint32_t fraction = ((uint64_t)remainder * 0x100000000ULL) / 1000;

    timestamp[4] = (fraction >> 16) & 0xFF;
    timestamp[5] = (fraction >> 8) & 0xFF;
    timestamp[6] = fraction & 0xFF;

    timestamp[7] = 0x00;

    p += writeTLV(pdu + p, 0x84, timestamp, 8);


    // ------------------------------------------------------
    // stNum
    // [0x85]
    // ------------------------------------------------------

    p += writeGOOSEInteger(pdu + p, 0x85, config.stNum);


    // ------------------------------------------------------
    // sqNum
    // [0x86]
    // ------------------------------------------------------

    p += writeGOOSEInteger(pdu + p, 0x86, config.sqNum);


    // ------------------------------------------------------
    // test
    // [0x87]
    // ------------------------------------------------------

    uint8_t test = config.test ? 1 : 0;

    p += writeTLV(pdu + p, 0x87, &test, 1);


    // ------------------------------------------------------
    // confRev
    // [0x88]
    // ------------------------------------------------------

    p += writeGOOSEInteger(pdu + p, 0x88, config.confRev);


    // ------------------------------------------------------
    // ndsCom
    // [0x89]
    // ------------------------------------------------------

    uint8_t ndsCom = config.ndsCom ? 1 : 0;

    p += writeTLV(pdu + p, 0x89, &ndsCom, 1);


    // ------------------------------------------------------
    // numDatSetEntries
    // [0x8A]
    // ------------------------------------------------------

    p += writeGOOSEInteger(pdu + p, 0x8A, 3);


    // ------------------------------------------------------
    // allData
    // [0xAB]
    // ------------------------------------------------------

    uint16_t allDataOffset = p;

    uint8_t allData[128];
    uint16_t a = 0;


    // INTEGER 1234

    uint8_t integer1234[] = {
        0x04,
        0xD2
    };

    a += writeTLV(allData + a, 0x85, integer1234, sizeof(integer1234));


    // BinaryTime

    uint8_t binaryTime[8];

    uint64_t now = millis();

    for (int i = 7; i >= 0; i--) {
        binaryTime[i] = now & 0xFF;
        now >>= 8;
    }

    a += writeTLV(allData + a, 0x91, binaryTime, 8);


    // INTEGER 5678

    uint8_t integer5678[] = {
        0x16,
        0x2E
    };

    a += writeTLV(allData + a, 0x85, integer5678, sizeof(integer5678));


    // Wrap allData

    p += writeTLV(pdu + p, 0xAB, allData, a);


    // ------------------------------------------------------
    // GOOSE PDU
    // ------------------------------------------------------

    uint16_t pos = 0;

    payload[pos++] = 0x61;

    pos += writeBERLength(payload + pos, p);

    memcpy(payload + pos, pdu, p);

    pos += p;


    // ------------------------------------------------------
    // Fill result structure
    // ------------------------------------------------------

    result.length = pos;

    result.allDataOffset = GOOSE_PDU_OFFSET + allDataOffset;
    result.allDataLength = a;

    return result;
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

void setEthernetHeader(uint8_t *frame, const uint8_t *destinationMAC, const uint8_t *sourceMAC) {
    memcpy(frame, destinationMAC, 6);
    memcpy(frame + 6, sourceMAC, 6);
}

void setVLANHeader(uint8_t *frame, uint8_t priority, uint16_t vlanId) {
    // TPID = 0x8100
    frame[12] = 0x81;
    frame[13] = 0x00;

    // TCI
    uint16_t tci =
        ((uint16_t)(priority & 0x07) << 13) |
        (vlanId & 0x0FFF);

    frame[14] = (tci >> 8) & 0xFF;
    frame[15] = tci & 0xFF;

    // EtherType = IEC 61850 GOOSE
    frame[16] = 0x88;
    frame[17] = 0xB8;
}

uint16_t setGOOSEHeader(uint8_t *frame, uint16_t appId, uint16_t pduLength) {
    // APPID
    frame[18] = (appId >> 8) & 0xFF;
    frame[19] = appId & 0xFF;

    // Length
    //
    // Length includes:
    // APPID (2)
    // Length (2)
    // Reserved1 (2)
    // Reserved2 (2)
    // PDU
    //
    uint16_t gooseLength =
        GOOSE_HEADER_LENGTH + pduLength;

    frame[20] = (gooseLength >> 8) & 0xFF;
    frame[21] = gooseLength & 0xFF;

    // Reserved 1
    frame[22] = 0x00;
    frame[23] = 0x00;

    // Reserved 2
    frame[24] = 0x00;
    frame[25] = 0x00;

    return gooseLength;
}

GOOSEFrame createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config)
{
    GOOSEFrame result = {};

    if (frameBufferSize < 60)
        return result;

    // --------------------------------------------------
    // Ethernet + VLAN
    // --------------------------------------------------

    setEthernetHeader(frame, config.destinationMAC, config.sourceMAC);

    setVLANHeader(frame, config.vlanPriority, config.vlanId);


    // --------------------------------------------------
    // GOOSE PDU
    // --------------------------------------------------

    GOOSEPayload payload = createGOOSEPayload(frame + GOOSE_PDU_OFFSET, config);


    // --------------------------------------------------
    // GOOSE header
    // --------------------------------------------------

    setGOOSEHeader(frame, config.appId, payload.length);


    // --------------------------------------------------
    // Complete frame length
    // --------------------------------------------------

    uint16_t frameLength = GOOSE_PDU_OFFSET + payload.length;

    if (frameLength < 60) {
        memset(frame + frameLength, 0, 60 - frameLength);
        frameLength = 60;
    }

    if (frameLength > frameBufferSize)
        return result;

    result.frame = frame;
    result.frameLength = frameLength;
    result.goosePduOffset = GOOSE_PDU_OFFSET;
    result.goosePduLength = payload.length;

    return result;
}

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("Arduino Due GOOSE test");
    Serial.println("================================");


    // --------------------------------------------------
    // Initialize Ethernet/W5500
    // --------------------------------------------------

    Ethernet.begin(mac, ip, 77);

    Serial.println("Ethernet/W5500 initialized");


    // --------------------------------------------------
    // Configure W5500 MACRAW
    // --------------------------------------------------

    w5500.execCmdSn(
        RAW_SOCKET,
        Sock_CLOSE
    );

    w5500.writeSnMR(
        RAW_SOCKET,
        SnMR::MACRAW
    );

    w5500.execCmdSn(
        RAW_SOCKET,
        Sock_OPEN
    );


    uint8_t status =
        w5500.readSnSR(RAW_SOCKET);

    if (status != SnSR::MACRAW) {

        Serial.println("ERROR: Socket 0 is NOT in MACRAW mode");

        return;
    }


    // --------------------------------------------------
    // Configure GOOSE
    // --------------------------------------------------

    GOOSEConfig config = {

        // Multicast address
        {0x01, 0x0C, 0xCD, 0x01, 0x00, 0x01},

        // MAC Address of Due
        {0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34},

        4,
        0,

        0x1000,

        "ArduinoDue/LLN0$GO$gcb1",
        "ArduinoDue/LLN0$DS1",
        "ArduinoDue",

        1000,

        1,
        0,

        false,

        1,

        false
    };


    // --------------------------------------------------
    // Construct frame
    // --------------------------------------------------

    uint8_t frame[600];

    GOOSEFrame gooseFrame = createGOOSEFrame(frame, sizeof(frame), config);

    if (gooseFrame.frame == nullptr) {
        Serial.println("ERROR: Failed to create GOOSE frame");
        return;
    }

    Serial.print("GOOSE frame length = ");
    Serial.println(gooseFrame.frameLength);

    if (sendEthernetFrame(gooseFrame.frame, gooseFrame.frameLength)) {
        Serial.println("GOOSE frame sent!");
    }
    else {
        Serial.println("GOOSE frame transmission failed!");
    }
}

void loop()
{
}
