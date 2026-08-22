#include <SPI.h>
#include <Ethernet2.h>

#define RAW_SOCKET 0

#define ETH_HEADER_LENGTH 14
#define VLAN_HEADER_LENGTH 4
#define GOOSE_HEADER_LENGTH 8

#define GOOSE_ETHERTYPE 0x88B8
#define GOOSE_PDU_TAG 0x61

#define GOOSE_PDU_OFFSET 26

#define MAX_FRAME_SIZE 600


// ------------------------------------------------------
// Configuration
// ------------------------------------------------------

byte mac[] = {
    0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34
};

IPAddress ip(192, 168, 0, 4);


// The GOOSE multicast address we are interested in.

const uint8_t gooseDestinationMAC[6] = {
    0x01, 0x0C, 0xCD, 0x01, 0x00, 0x01
};


// APPID from our publisher.

const uint16_t gooseAppId = 0x1000;


// ------------------------------------------------------
// Utility
// ------------------------------------------------------

void printHex(uint8_t *data, uint16_t length)
{
    for (uint16_t i = 0; i < length; i++) {

        if (data[i] < 0x10)
            Serial.print("0");

        Serial.print(data[i], HEX);
        Serial.print(" ");

        if ((i + 1) % 16 == 0)
            Serial.println();
    }

    if (length % 16 != 0)
        Serial.println();
}


// ------------------------------------------------------
// Compare MAC addresses
// ------------------------------------------------------

bool macEqual(const uint8_t *a, const uint8_t *b)
{   
    //Debugging, should remove
    Serial.println("Received from MAC Address:");
    for (int i = 0; i < 6; i++) {
        if (a[i] < 0x10) {
            Serial.print("0"); // Leading zero for single-digit hex
        }
        Serial.print(a[i], HEX);
        if (i < 5) {
            Serial.print(":");
        }
    }
    Serial.println(); // Newline

    for (int i = 0; i < 6; i++) {

        if (a[i] != b[i])
            return false;
    }

    return true;
}


// ------------------------------------------------------
// Read big-endian uint16
// ------------------------------------------------------

uint16_t readUint16(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) |
           data[1];
}


// ------------------------------------------------------
// Read big-endian uint32
// ------------------------------------------------------

uint32_t readUint32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) |
           ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) |
           data[3];
}


// ------------------------------------------------------
// BER length decoder
//
// Returns:
//   number of bytes used by the length field
//
// length:
//   decoded length
// ------------------------------------------------------

uint8_t readBERLength(const uint8_t *data, uint16_t *length)
{
    uint8_t first = data[0];

    if ((first & 0x80) == 0) {

        *length = first;

        return 1;
    }

    uint8_t numBytes = first & 0x7F;

    if (numBytes == 0 || numBytes > 2)
        return 0;

    uint16_t value = 0;

    for (uint8_t i = 0; i < numBytes; i++) {
        value = (value << 8) | data[1 + i];
    }

    *length = value;

    return 1 + numBytes;
}


// ------------------------------------------------------
// Print a GOOSE string field
// ------------------------------------------------------

void printGOOSEString(const char *name, const uint8_t *data, uint16_t length)
{
    Serial.print("  ");
    Serial.print(name);
    Serial.print(": ");

    for (uint16_t i = 0; i < length; i++)
        Serial.print((char)data[i]);

    Serial.println();
}


// ------------------------------------------------------
// Parse allData
// ------------------------------------------------------

void parseAllData(const uint8_t *data, uint16_t length)
{
    Serial.println();
    Serial.println("  allData:");

    uint16_t pos = 0;
    uint8_t valueIndex = 0;

    while (pos < length) {

        if (pos + 2 > length) {
            Serial.println("    ERROR: incomplete TLV");
            return;
        }

        uint8_t tag = data[pos++];

        uint16_t valueLength;
        uint8_t lengthBytes = readBERLength(data + pos, &valueLength);

        if (lengthBytes == 0) {
            Serial.println("    ERROR: invalid BER length");
            return;
        }

        pos += lengthBytes;

        if (pos + valueLength > length) {
            Serial.println("    ERROR: TLV exceeds allData");
            return;
        }


        Serial.print("    value ");
        Serial.print(valueIndex);
        Serial.print(": tag=0x");

        if (tag < 0x10)
            Serial.print("0");

        Serial.print(tag, HEX);

        Serial.print(" length=");
        Serial.println(valueLength);


        Serial.print("      bytes: ");

        for (uint16_t i = 0; i < valueLength; i++) {

            if (data[pos + i] < 0x10)
                Serial.print("0");

            Serial.print(data[pos + i], HEX);
            Serial.print(" ");
        }

        Serial.println();


        // --------------------------------------------------
        // Try to interpret the values we currently generate
        // --------------------------------------------------

        if (tag == 0x85 && valueLength == 2) {

            uint16_t value = readUint16(data + pos);

            Serial.print("      INTEGER: ");
            Serial.println(value);
        }
        else if (tag == 0x91 && valueLength == 8) {

            Serial.println("      BinaryTime: 8 bytes");
        }


        pos += valueLength;
        valueIndex++;
    }
}


// ------------------------------------------------------
// Parse GOOSE PDU
// ------------------------------------------------------

void parseGOOSEPDU(const uint8_t *pdu, uint16_t pduLength)
{
    if (pduLength < 2) {
        Serial.println("ERROR: GOOSE PDU too short");
        return;
    }

    if (pdu[0] != GOOSE_PDU_TAG) {
        Serial.println("ERROR: GOOSE PDU does not start with 0x61");
        return;
    }

    uint16_t outerLength;
    uint8_t lengthBytes = readBERLength(pdu + 1, &outerLength);

    if (lengthBytes == 0) {
        Serial.println("ERROR: Invalid GOOSE BER length");
        return;
    }

    uint16_t pos = 1 + lengthBytes;

    uint16_t end = pos + outerLength;

    if (end > pduLength) {
        Serial.println("ERROR: GOOSE PDU length exceeds frame");
        return;
    }


    Serial.println();
    Serial.println("GOOSE PDU");


    while (pos < end) {

        uint8_t tag = pdu[pos++];

        uint16_t fieldLength;
        uint8_t fieldLengthBytes =
            readBERLength(pdu + pos, &fieldLength);

        if (fieldLengthBytes == 0) {
            Serial.println("ERROR: Invalid field BER length");
            return;
        }

        pos += fieldLengthBytes;

        if (pos + fieldLength > end) {
            Serial.println("ERROR: Field exceeds PDU");
            return;
        }


        switch (tag) {

            case 0x80:
                printGOOSEString(
                    "gocbRef",
                    pdu + pos,
                    fieldLength
                );
                break;


            case 0x81:

                if (fieldLength == 4) {

                    uint32_t ttl =
                        readUint32(pdu + pos);

                    Serial.print("  timeAllowedToLive: ");
                    Serial.println(ttl);
                }

                break;


            case 0x82:
                printGOOSEString(
                    "datSet",
                    pdu + pos,
                    fieldLength
                );
                break;


            case 0x83:
                printGOOSEString(
                    "goID",
                    pdu + pos,
                    fieldLength
                );
                break;


            case 0x84:

                Serial.print("  timestamp: ");

                for (uint16_t i = 0; i < fieldLength; i++) {

                    if (pdu[pos + i] < 0x10)
                        Serial.print("0");

                    Serial.print(
                        pdu[pos + i],
                        HEX
                    );

                    Serial.print(" ");
                }

                Serial.println();

                break;


            case 0x85:

                if (fieldLength <= 4) {

                    uint32_t stNum = 0;

                    for (uint16_t i = 0; i < fieldLength; i++)
                        stNum = (stNum << 8) | pdu[pos + i];

                    Serial.print("  stNum: ");
                    Serial.println(stNum);
                }

                break;


            case 0x86:

                if (fieldLength <= 4) {

                    uint32_t sqNum = 0;

                    for (uint16_t i = 0; i < fieldLength; i++)
                        sqNum = (sqNum << 8) | pdu[pos + i];

                    Serial.print("  sqNum: ");
                    Serial.println(sqNum);
                }

                break;


            case 0x87:

                Serial.print("  test: ");
                Serial.println(pdu[pos] ? "true" : "false");

                break;


            case 0x88:

                Serial.print("  confRev: ");

                if (fieldLength <= 4) {

                    uint32_t confRev = 0;

                    for (uint16_t i = 0; i < fieldLength; i++)
                        confRev = (confRev << 8) | pdu[pos + i];

                    Serial.println(confRev);
                }

                break;


            case 0x89:

                Serial.print("  ndsCom: ");
                Serial.println(pdu[pos] ? "true" : "false");

                break;


            case 0x8A:

                if (fieldLength <= 4) {

                    uint32_t numEntries = 0;

                    for (uint16_t i = 0; i < fieldLength; i++)
                        numEntries = (numEntries << 8) | pdu[pos + i];

                    Serial.print("  numDatSetEntries: ");
                    Serial.println(numEntries);
                }

                break;


            case 0xAB:

                parseAllData(
                    pdu + pos,
                    fieldLength
                );

                break;


            default:

                Serial.print("  Unknown GOOSE tag: 0x");

                if (tag < 0x10)
                    Serial.print("0");

                Serial.println(tag, HEX);

                break;
        }

        pos += fieldLength;
    }
}


// ------------------------------------------------------
// Process one Ethernet frame
// ------------------------------------------------------

void processEthernetFrame(uint8_t *frame, uint16_t frameLength)
{
    if (frameLength < 26){
        Serial.println("Shorter than GOOSE !!!");
        return;
    }

    // To remove the leading 00 42 from the frame, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    
    frame = frame + 2;

    // Serial.println("Start of frame");
    // for (int i = 0; i < 20; i++) {
    //     if (frame[i] < 0x10) {
    //         Serial.print("0"); // Leading zero for single-digit hex
    //     }
    //     Serial.print(frame[i], HEX);
    // }
    // Serial.println("");

    // const uint8_t *frame_offset = frame + 2;

    // Serial.println("Start of frame NEW");
    // for (int i = 0; i < 20; i++) {
    //     if (frame_offset[i] < 0x10) {
    //         Serial.print("0"); // Leading zero for single-digit hex
    //     }
    //     Serial.print(frame_offset[i], HEX);
    // }
    // Serial.println("");




    // --------------------------------------------------
    // Destination MAC
    // --------------------------------------------------

    if (!macEqual(frame, gooseDestinationMAC)){
        return;
    }

    Serial.print("MAC EQUAL, PROCEED");

    // --------------------------------------------------
    // EtherType
    //
    // Ethernet + VLAN:
    //
    // 0-11   MAC addresses
    // 12-13  0x8100
    // 14-15  VLAN TCI
    // 16-17  0x88B8
    // --------------------------------------------------

    uint16_t etherType = readUint16(frame + 16);

    Serial.print("Ethermet Frame Type:");
    Serial.println(etherType);

    if (etherType != GOOSE_ETHERTYPE)
    {
        Serial.println("NO GOOSE_ETHERTYPE");
        return;
    }
    else{
        Serial.println("GOOSE_ETHERTYPE");
    }


    // --------------------------------------------------
    // VLAN
    // --------------------------------------------------

    uint16_t vlanTCI =
        readUint16(frame + 14);

    uint8_t vlanPriority =
        (vlanTCI >> 13) & 0x07;

    uint16_t vlanId =
        vlanTCI & 0x0FFF;


    // --------------------------------------------------
    // GOOSE header
    // --------------------------------------------------

    uint16_t appId =
        readUint16(frame + 18);

    uint16_t gooseLength =
        readUint16(frame + 20);


    Serial.println();
    Serial.println("================================");
    Serial.println("GOOSE frame received");
    Serial.println("================================");

    Serial.print("VLAN Priority: ");
    Serial.println(vlanPriority);

    Serial.print("VLAN ID: ");
    Serial.println(vlanId);

    Serial.print("APPID: 0x");

    if (appId < 0x1000)
        Serial.print("0");

    Serial.println(appId, HEX);

    Serial.print("GOOSE Length: ");
    Serial.println(gooseLength);


    if (appId != gooseAppId) {
        Serial.println("APPID does not match");
        return;
    }


    // --------------------------------------------------
    // GOOSE PDU
    // --------------------------------------------------

    uint16_t pduLength = frameLength - GOOSE_PDU_OFFSET;

    parseGOOSEPDU(
        frame + GOOSE_PDU_OFFSET,
        pduLength
    );
}


// ------------------------------------------------------
// Receive one frame from W5500 MACRAW
// ------------------------------------------------------

bool receiveEthernetFrame(uint8_t *frame, uint16_t *frameLength)
{
    uint16_t rxSize =
        w5500.getRXReceivedSize(RAW_SOCKET);

    if (rxSize == 0)
        return false;


    // --------------------------------------------------
    // In MACRAW mode the first two bytes are the
    // received frame length.
    // --------------------------------------------------

    uint8_t lengthBuffer[2];

    w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);

    Serial.print("Length bytes = ");
    Serial.print(lengthBuffer[0], HEX);
    Serial.print(" ");
    Serial.println(lengthBuffer[1], HEX);

    uint16_t rxSizeAfterLength = w5500.getRXReceivedSize(RAW_SOCKET);

    Serial.print("rxSize after reading length = ");
    Serial.println(rxSizeAfterLength);

    uint16_t receivedLength =
        ((uint16_t)lengthBuffer[0] << 8) |
        lengthBuffer[1];


    if (receivedLength > MAX_FRAME_SIZE) {

        Serial.print("ERROR: Frame too large: ");
        Serial.println(receivedLength);

        // We still need to consume the frame.
        uint8_t dummy[32];

        uint16_t remaining =
            receivedLength;

        while (remaining > 0) {

            uint16_t chunk =
                min(remaining, (uint16_t)sizeof(dummy));

            w5500.recv_data_processing(
                RAW_SOCKET,
                dummy,
                chunk
            );

            remaining -= chunk;
        }

        w5500.execCmdSn(
            RAW_SOCKET,
            Sock_RECV
        );

        return false;
    }


    w5500.recv_data_processing(
        RAW_SOCKET,
        frame,
        receivedLength
    );


    // Tell W5500 that the RX data has been consumed.

    w5500.execCmdSn(
        RAW_SOCKET,
        Sock_RECV
    );


    *frameLength = receivedLength;

    return true;
}


// ------------------------------------------------------
// Setup W5500 MACRAW
// ------------------------------------------------------

bool setupMACRAW()
{
    Serial.println("Configuring W5500 MACRAW...");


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


    Serial.print("Socket 0 status = 0x");
    Serial.println(status, HEX);


    if (status != SnSR::MACRAW) {

        Serial.println(
            "ERROR: Socket 0 is not MACRAW"
        );

        return false;
    }


    Serial.println(
        "Socket 0 is in MACRAW mode"
    );

    return true;
}


// ------------------------------------------------------
// Setup
// ------------------------------------------------------

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("Arduino Due GOOSE Subscriber");
    Serial.println("================================");


    // --------------------------------------------------
    // Initialize Ethernet
    // --------------------------------------------------

    Ethernet.begin(mac, ip, 77);

    Serial.println("Ethernet/W5500 initialized");


    // --------------------------------------------------
    // Configure MACRAW
    // --------------------------------------------------

    if (!setupMACRAW())
        return;


    Serial.println();
    Serial.println("Waiting for GOOSE frames...");
}


// ------------------------------------------------------
// Main loop
// ------------------------------------------------------

void loop()
{
    uint8_t frame[MAX_FRAME_SIZE];

    uint16_t frameLength;


    if (receiveEthernetFrame(frame, &frameLength)){

        // for (int i = 0; i < 20; i++) {
        //     if (frame[i] < 0x10) {
        //         Serial.print("0"); // Leading zero for single-digit hex
        //     }
        //     Serial.print(frame[i], HEX);
        // }
        // Serial.println("");


        processEthernetFrame(frame, frameLength);
    }
}