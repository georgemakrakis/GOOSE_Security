#include <SPI.h>
#include <Ethernet2.h>
#include <EthernetUdp2.h>

#include "1-goose_frame.h"
#include "1-goose_auth.h"

#define RAW_SOCKET 0
#define UDP_SOCKET 1

#define ETH_HEADER_LENGTH 14
#define VLAN_HEADER_LENGTH 4
#define GOOSE_HEADER_LENGTH 8

#define GOOSE_ETHERTYPE 0x88B8
#define GOOSE_PDU_TAG 0x61

#define GOOSE_PDU_OFFSET 26

#define MAX_FRAME_SIZE 600

#define UDP_PORT 5000

#define NTP_SERVER_IP IPAddress(192, 168, 0, 2)
#define NTP_PORT 123
#define NTP_LOCAL_PORT 49152
#define NTP_SYNC_INTERVAL 60000UL

#define MAX_RESULTS 100

struct ExperimentResult {
    double time_spent;
    long long t_us;
};

ExperimentResult results[MAX_RESULTS];
uint16_t resultCount = 0;


// --------------------------------------------------
// Arduino Due + Ethernet Shield 2
// --------------------------------------------------

byte mac[] = {
    0xA8,
    0x61,
    0x0A,
    0xAF,
    0x16,
    0x34
};

IPAddress ip(192, 168, 0, 4);

// --------------------------------------------------
// GOOSE configuration
// --------------------------------------------------

#define EXPECTED_APP_ID 0x03E8

uint8_t expectedDestinationMAC[6] = {
    0x01,
    0x0C,
    0xCD,
    0x01,
    0x00,
    0x01
};

// --------------------------------------------------
// HMAC key
//
// Same key as the publisher.
// --------------------------------------------------

const uint8_t key[] = {
    0xb2, 0x60, 0x74, 0x47,
    0x91, 0xfc, 0x34, 0x90,
    0xf8, 0xce, 0x45, 0x53,
    0x45, 0xe1, 0xeb, 0x9d,
    0x16, 0x72, 0x3e, 0x79,
    0x9a, 0x6e, 0xbc, 0xcc,
    0x6f, 0x7b, 0x63, 0x0f,
    0x14, 0xcc, 0xdf, 0x5b
};

#define KEY_LENGTH sizeof(key)

// --------------------------------------------------
// Authentication choice
//
// Uncomment ONE.
// --------------------------------------------------

// #define AUTH_ALGORITHM GOOSE_AUTH_NONE
// #define AUTH_ALGORITHM GOOSE_AUTH_HMAC_SHA256
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2b
#define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2s
// #define AUTH_ALGORITHM GOOSE_AUTH_ASCON

// --------------------------------------------------
// RX buffer
// --------------------------------------------------

uint8_t frame[GOOSE_MAX_FRAME_SIZE];


void printUint64(uint64_t value)
{
    if (value == 0) {
        Serial.print("0");
        return;
    }

    char buffer[21];
    int i = 20;

    buffer[i] = '\0';

    while (value > 0) {
        buffer[--i] = '0' + (value % 10);
        value /= 10;
    }

    Serial.print(&buffer[i]);
}

void logResults(){
    Serial.println("generation_time_msec,timestamp_publisher_usec_epoch");

    for (uint16_t i = 0; i < resultCount; i++) {

        Serial.print(results[i].time_spent, 8);
        Serial.print(",");
        printUint64(results[i].t_us);
        
        Serial.println();
    }
}

// --------------------------------------------------
// UDP
// --------------------------------------------------

EthernetUDP udp;

EthernetUDP ntpUdp;

uint64_t ntpEpochUs = 0;
uint32_t ntpMicros = 0;
bool ntpSynchronized = false;
uint32_t lastNtpSync = 0;

bool synchronizeNTP()
{
    uint8_t packet[48];

    memset(packet, 0, sizeof(packet));

    // LI = 0
    // Version = 4
    // Mode = 3 (client)
    packet[0] = 0x23;

    if (!ntpUdp.beginPacket(NTP_SERVER_IP, NTP_PORT))
        return false;

    ntpUdp.write(packet, sizeof(packet));

    if (!ntpUdp.endPacket())
        return false;

    uint32_t start = millis();

    while (millis() - start < 2000) {

        int packetSize = ntpUdp.parsePacket();

        if (packetSize < 48)
            continue;

        ntpUdp.read(packet, sizeof(packet));

        uint32_t seconds =
            ((uint32_t)packet[40] << 24) |
            ((uint32_t)packet[41] << 16) |
            ((uint32_t)packet[42] << 8) |
            ((uint32_t)packet[43]);

        uint32_t fraction =
            ((uint32_t)packet[44] << 24) |
            ((uint32_t)packet[45] << 16) |
            ((uint32_t)packet[46] << 8) |
            ((uint32_t)packet[47]);

        // NTP epoch starts in 1900.
        // Unix epoch starts in 1970.
        const uint32_t NTP_UNIX_OFFSET = 2208988800UL;

        if (seconds < NTP_UNIX_OFFSET)
            return false;

        uint64_t unixSeconds =
            (uint64_t)seconds - NTP_UNIX_OFFSET;

        // Convert NTP fractional seconds to microseconds.
        uint64_t fractionUs =
            ((uint64_t)fraction * 1000000ULL) >> 32;

        uint64_t currentEpochUs =
            unixSeconds * 1000000ULL +
            fractionUs;

        ntpEpochUs = currentEpochUs;
        ntpMicros = micros();

        ntpSynchronized = true;

        return true;
    }

    return false;
}

void synchronizeNTPIfNeeded()
{
    if (!ntpSynchronized ||
        millis() - lastNtpSync >= NTP_SYNC_INTERVAL) {

        if (synchronizeNTP()) {

            lastNtpSync = millis();

            Serial.println("NTP synchronized");
        }
    }
}

uint64_t getTimeUs()
{
    if (!ntpSynchronized)
        return 0;

    return ntpEpochUs +
           (uint32_t)(micros() - ntpMicros);
}

// --------------------------------------------------
// Receive one Ethernet frame from W5500 MACRAW
// --------------------------------------------------

bool receiveEthernetFrame(uint8_t *frame, uint16_t *frameLength)
{
    uint16_t rxSize = w5500.getRXReceivedSize(RAW_SOCKET);

    if (rxSize == 0)
        return false;

    // --------------------------------------------------
    // In MACRAW mode the first two bytes are the
    // received frame length.
    //
    // Reading them here consumes them from the RX buffer.
    // Therefore 'frame' below starts directly with the
    // destination MAC address.
    // --------------------------------------------------

    uint8_t lengthBuffer[2];

    w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);

    uint16_t receivedLength =
        ((uint16_t)lengthBuffer[0] << 8) |
        lengthBuffer[1];

    if (receivedLength > MAX_FRAME_SIZE) {

        Serial.print("ERROR: Frame too large: ");
        Serial.println(receivedLength);

        // Consume the rest of the frame.
        uint8_t dummy[32];

        uint16_t remaining = receivedLength;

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

    // --------------------------------------------------
    // Read the actual Ethernet frame.
    // --------------------------------------------------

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


// --------------------------------------------------
// Check destination MAC
// --------------------------------------------------

bool destinationMACMatches(const uint8_t *frame)
{
    frame = frame + 2;
    for (uint8_t i = 0; i < 6; i++) {

        if (frame[i] != expectedDestinationMAC[i])
            return false;
    }

    return true;
}


// --------------------------------------------------
// Print frame header
// --------------------------------------------------

void printEthernetHeader(const uint8_t *frame)
{
    frame = frame + 2;
    Serial.print("Destination MAC: ");

    for (uint8_t i = 0; i < 6; i++) {

        if (frame[i] < 0x10)
            Serial.print("0");

        Serial.print(frame[i], HEX);

        if (i < 5)
            Serial.print(":");
    }

    Serial.println();

    Serial.print("Source MAC: ");

    for (uint8_t i = 6; i < 12; i++) {

        if (frame[i] < 0x10)
            Serial.print("0");

        Serial.print(frame[i], HEX);

        if (i < 11)
            Serial.print(":");
    }

    Serial.println();
}


// --------------------------------------------------
// Receive UDP traffic on port 5000
//
// Packets are simply read and discarded.
// Nothing is printed.
// --------------------------------------------------

void receiveUDP()
{
    int packetSize = udp.parsePacket();

    if (packetSize <= 0)
        return;

    uint8_t buffer[256];
    int bytesRead = 0;
    while (packetSize > 0) {

        int bytesToRead = packetSize;

        if (bytesToRead > (int)sizeof(buffer))
            bytesToRead = sizeof(buffer);

        bytesRead = udp.read(
            buffer,
            bytesToRead
        );

        if (bytesRead <= 0)
            break;

        packetSize -= bytesRead;
    }

    // Serial.print("Bytes Read Final: ");
    // Serial.println(bytesRead);
}


// --------------------------------------------------
// Receive and process GOOSE
// --------------------------------------------------

void receiveGOOSE()
{
    uint16_t frameLength = 0;

    // start measuring here

    if (!receiveEthernetFrame(
            frame,
            &frameLength))
        return;
    
    uint64_t t_us = getTimeUs();

    // TODO: or start measuring here?

    // --------------------------------------------------
    // Basic frame check
    // --------------------------------------------------

    if (frameLength < GOOSE_PDU_OFFSET + 2)
        return;

    // --------------------------------------------------
    // Destination MAC filter
    // --------------------------------------------------

    if (!destinationMACMatches(frame))
        return;

    // --------------------------------------------------
    // GOOSE parser
    // --------------------------------------------------
    
    // TODO: or start measuring here?
    unsigned long start = micros();


    GOOSEFrame goose;
    
    // To remove the leading 00 42 from the frame len, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    frameLength -= 2;

    int useVlanTag = 0;

    if (!parseGOOSEFrame(
            frame,
            frameLength,
            &goose,
            useVlanTag)) {

        Serial.println("NO VALID DATA, INVESTIGATE");

        return;
    }

    // Serial.print("FRAME LEN: ");
    // Serial.println(frameLength);

    // --------------------------------------------------
    // APPID filter
    // --------------------------------------------------

    if (goose.appId != EXPECTED_APP_ID) {

        Serial.print("APPID ISSUE, CURRENT ONE: ");
        Serial.println(goose.appId);

        return;
    }

    // --------------------------------------------------
    // Print Ethernet information
    // --------------------------------------------------

    // printEthernetHeader(frame);

    // --------------------------------------------------
    // Print GOOSE information and allData
    // --------------------------------------------------

    // printGOOSEFrame(goose);

    // --------------------------------------------------
    // Authentication
    // --------------------------------------------------

    GooseAuthConfig authConfig;

    authConfig.algorithm =
        AUTH_ALGORITHM;

    authConfig.key =
        key;

    authConfig.keyLength =
        KEY_LENGTH;

    GooseAuthResult authResult =
        verifyGooseAuthentication(
            goose,
            authConfig,
            useVlanTag
        );

    if (AUTH_ALGORITHM != GOOSE_AUTH_NONE) {

        

        if (!authResult.authenticated){
            Serial.print("Authentication: ");
            Serial.println("INVALID");
        }
        // else{
        //     Serial.print("Authentication: ");
        //     Serial.println("VALID");
        // }

        // Serial.print("Tag/MAC input offset: ");
        // Serial.println(
        //     authResult.authenticationInputOffset
        // );

        // Serial.print("Tag input length: ");
        // Serial.println(
        //     authResult.authenticationInputLength
        // );
    }

    // Serial.println();
    unsigned long end = micros();
    uint32_t elapsed_us = end - start;

    double time_spent = elapsed_us / 1000.0;
    results[resultCount].time_spent = time_spent;

    // TODO: Static for now, needs to change with time from NTP (millis or micros)
    results[resultCount].t_us = 1786209226422095LL;
    results[resultCount].t_us = t_us;

    resultCount += 1;
    return;
}


// --------------------------------------------------
// Setup
// --------------------------------------------------

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("Arduino Due GOOSE Subscriber");
    Serial.println("================================");

    // --------------------------------------------------
    // Initialize W5500
    // --------------------------------------------------

    Ethernet.begin(mac, ip, 77);

    Serial.println("Ethernet/W5500 initialized");

    // --------------------------------------------------
    // Configure Socket 0 as MACRAW
    // --------------------------------------------------

    Serial.println("Configuring Socket 0 as MACRAW...");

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
            "ERROR: Socket 0 is NOT in MACRAW mode"
        );

        return;
    }

    Serial.println(
        "Socket 0 is in MACRAW mode"
    );

    ntpUdp.begin(NTP_LOCAL_PORT);

    Serial.println("Synchronizing NTP...");

    if (synchronizeNTP())
        Serial.println("NTP synchronized");
    else
        Serial.println("NTP synchronization FAILED");

    // --------------------------------------------------
    // Configure UDP
    //
    // EthernetUDP will use another available W5500
    // socket because Socket 0 is already occupied by
    // MACRAW.
    // --------------------------------------------------

    Serial.print("Starting UDP on port ");
    Serial.println(UDP_PORT);

    if (!udp.begin(UDP_PORT)) {

        Serial.println(
            "ERROR: UDP initialization failed"
        );

        return;
    }

    Serial.println("UDP initialized");

    Serial.println();
    Serial.println("Waiting for GOOSE and UDP...");
}


// --------------------------------------------------
// Main loop
// --------------------------------------------------

void loop()
{
    receiveGOOSE();

    receiveUDP();

    // synchronizeNTPIfNeeded();

    if(resultCount == MAX_RESULTS){

        Serial.println("verification_time_msec,timestamp_publisher_usec_epoch");
        for (uint16_t i = 0; i < resultCount; i++) {
            Serial.print(results[i].time_spent, 8);
            Serial.print(",");
            printUint64(results[i].t_us);
        
            Serial.println();
        }

        while (1) {

        };
    }
}