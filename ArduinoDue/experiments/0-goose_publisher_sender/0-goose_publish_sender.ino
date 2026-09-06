// #define AUTH_ALGORITHM GOOSE_AUTH_NONE
// #define AUTH_ALGORITHM GOOSE_AUTH_HMAC_SHA256
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2b
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2s
#define AUTH_ALGORITHM GOOSE_AUTH_ASCON

#include <SPI.h>
#include <Ethernet2.h>

#include "1-goose_frame.h"
#include "1-goose_auth.h"

// --------------------------------------------------
// W5500
// --------------------------------------------------

#define RAW_SOCKET 0

#define UDP_PORT 5000

#define NTP_SERVER_IP IPAddress(192, 168, 0, 2)
#define NTP_PORT 123
#define NTP_LOCAL_PORT 49152
#define NTP_SYNC_INTERVAL 60000UL

#define MAX_RESULTS 100

struct ExperimentResult {
    double time_spent;
    uint64_t t_us;
};

ExperimentResult results[MAX_RESULTS];
uint16_t resultCount = 0;

// --------------------------------------------------
// Arduino Due Ethernet MAC
// --------------------------------------------------

uint8_t mac[] = {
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

GOOSEConfig gooseConfig;

// --------------------------------------------------
// Authentication key
// --------------------------------------------------

uint8_t key[] = {
    0xB2, 0x60, 0x74, 0x47,
    0x91, 0xFC, 0x34, 0x90,
    0xF8, 0xCE, 0x45, 0x53,
    0x45, 0xE1, 0xEB, 0x9D,
    0x16, 0x72, 0x3E, 0x79,
    0x9A, 0x6E, 0xBC, 0xCC,
    0x6F, 0x7B, 0x63, 0x0F,
    0x14, 0xCC, 0xDF, 0x5B
};

// --------------------------------------------------
// VLAN
//
// 0 = no VLAN
// 1 = 802.1Q VLAN
// --------------------------------------------------

#define USE_VLAN_TAG 0

// --------------------------------------------------
// Frame buffer
// --------------------------------------------------

uint8_t frame[600];

// --------------------------------------------------
// UDP
// --------------------------------------------------

EthernetUDP udp;
EthernetUDP ntpUdp;

// --------------------------------------------------
// NTP state
// --------------------------------------------------

uint64_t ntpEpochUs = 0;
uint32_t ntpMicros = 0;
bool ntpSynchronized = false;
uint32_t lastNtpSync = 0;

// --------------------------------------------------
// GOOSE state
// --------------------------------------------------

uint8_t sqNum = 0;
int count = 0;
unsigned long lastSend = 0;

// --------------------------------------------------
// Send raw Ethernet frame
// --------------------------------------------------

bool sendEthernetFrame(uint8_t *frame, uint16_t length)
{
    if (length < 60) {

        Serial.println("ERROR: Ethernet frame must be >= 60 bytes");

        return false;
    }

    uint16_t freeSize =
        w5500.getTXFreeSize(RAW_SOCKET);

    if (freeSize < length) {

        Serial.println("ERROR: Not enough TX buffer space");

        return false;
    }

    w5500.send_data_processing(
        RAW_SOCKET,
        frame,
        length
    );

    w5500.execCmdSn(
        RAW_SOCKET,
        Sock_SEND_MAC
    );

    while (true) {

        uint8_t ir =
            w5500.readSnIR(RAW_SOCKET);

        if (ir & SnIR::SEND_OK) {

            w5500.writeSnIR(
                RAW_SOCKET,
                SnIR::SEND_OK
            );

            return true;
        }

        if (ir & SnIR::TIMEOUT) {

            Serial.println(
                "ERROR: W5500 transmission timeout"
            );

            w5500.writeSnIR(
                RAW_SOCKET,
                SnIR::SEND_OK | SnIR::TIMEOUT
            );

            return false;
        }
    }
}

// --------------------------------------------------
// Print uint64
// --------------------------------------------------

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

// --------------------------------------------------
// Get synchronized epoch time in microseconds
// --------------------------------------------------

uint64_t getTimeUs()
{
    if (!ntpSynchronized)
        return 0;

    return ntpEpochUs +
           (uint32_t)(micros() - ntpMicros);
}

// --------------------------------------------------
// NTP synchronization
// --------------------------------------------------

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

        const uint32_t NTP_UNIX_OFFSET =
            2208988800UL;

        if (seconds < NTP_UNIX_OFFSET)
            return false;

        uint64_t unixSeconds =
            (uint64_t)seconds - NTP_UNIX_OFFSET;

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

// --------------------------------------------------
// Periodic NTP synchronization
// --------------------------------------------------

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

// --------------------------------------------------
// Print frame
// --------------------------------------------------

void printFrame(uint8_t *frame, uint16_t length)
{
    Serial.println();
    Serial.print("Frame length: ");
    Serial.println(length);

    for (uint16_t i = 0; i < length; i++) {

        if (frame[i] < 0x10)
            Serial.print("0");

        Serial.print(frame[i], HEX);
        Serial.print(" ");

        if ((i + 1) % 16 == 0)
            Serial.println();
    }

    Serial.println();
}

// --------------------------------------------------
// Configure GOOSE
// --------------------------------------------------

void configureGOOSE()
{
    gooseConfig.destinationMAC[0] = 0x01;
    gooseConfig.destinationMAC[1] = 0x0C;
    gooseConfig.destinationMAC[2] = 0xCD;
    gooseConfig.destinationMAC[3] = 0x01;
    gooseConfig.destinationMAC[4] = 0x00;
    gooseConfig.destinationMAC[5] = 0x01;

    memcpy(
        gooseConfig.sourceMAC,
        mac,
        6
    );

    gooseConfig.appId = 0x03E8;

    gooseConfig.useVlanTag =
        USE_VLAN_TAG;

    gooseConfig.vlanPriority = 4;
    gooseConfig.vlanId = 0;
}

// --------------------------------------------------
// Authentication configuration
// --------------------------------------------------

GooseAuthConfig createAuthConfig()
{
    GooseAuthConfig authConfig;

    authConfig.algorithm =
        AUTH_ALGORITHM;

    authConfig.key =
        key;

    authConfig.keyLength =
        sizeof(key);

    return authConfig;
}

// --------------------------------------------------
// Build, authenticate and send one GOOSE frame
// --------------------------------------------------

bool sendGOOSE()
{
    uint32_t start = micros();

    GooseAuthConfig authConfig =
        createAuthConfig();
        
    GOOSEFrame goose =
        createGOOSEFrame(
            frame,
            sizeof(frame),
            gooseConfig,
            USE_VLAN_TAG,
            sqNum,
            authConfig.algorithm
        );

    if (goose.frameLength == 0) {

        Serial.println(
            "ERROR: Failed to create GOOSE frame"
        );

        return false;
    }

    GooseAuthResult authResult =
        addGooseAuthentication(
            frame,
            goose.frameLength,
            sizeof(frame),
            authConfig,
            USE_VLAN_TAG
        );

    if (!authResult.success) {

        Serial.println(
            "ERROR: Failed to add authentication"
        );

        return false;
    }

    uint16_t frameLength =
        goose.frameLength;

    if (AUTH_ALGORITHM != GOOSE_AUTH_NONE) {

        frameLength =
            authResult.extensionOffset +
            authResult.extensionLength;
    }

    if (frameLength < 60) {

        memset(
            frame + frameLength,
            0,
            60 - frameLength
        );

        frameLength = 60;
    }

    uint32_t end = micros();

    uint32_t elapsedUs =
        end - start;

    if (resultCount < MAX_RESULTS) {

        results[resultCount].time_spent =
            elapsedUs / 1000.0;

        results[resultCount].t_us =
            getTimeUs();

        resultCount++;
    }

    // Serial.print("SqNum: ");
    // Serial.println(sqNum);

    // Serial.print("GOOSE generation time: ");
    // Serial.print(elapsedUs);
    // Serial.println(" us");

    // Serial.print("Publisher timestamp: ");
    // printUint64(getTimeUs());
    // Serial.println();

    // Serial.print("Frame length: ");
    // Serial.println(frameLength);
    
    sqNum++;

    return sendEthernetFrame(frame, frameLength);
}

// --------------------------------------------------
// Log experiment results
// --------------------------------------------------

void logResults()
{
    Serial.println("generation_time_msec,timestamp_publisher_usec_epoch");

    for (uint16_t i = 0; i < resultCount; i++) {

        Serial.print(results[i].time_spent, 8);

        Serial.print(",");

        printUint64(results[i].t_us);

        Serial.println();
    }
}

// --------------------------------------------------
// Setup
// --------------------------------------------------

void setup()
{
    Serial.begin(115200);

    // --------------------------------------------------
    // DO NOT CHANGE THIS DELAY
    // --------------------------------------------------

    // delay(1000);
    delay(360000); // Delay on purpose ~6 min for the millis time to run a bit, and avoid the small value issue.

    Serial.println();
    Serial.println(
        "================================"
    );
    Serial.println(
        "Arduino Due GOOSE Publisher"
    );
    Serial.println(
        "================================"
    );

    // --------------------------------------------------
    // Initialize Ethernet
    // --------------------------------------------------

    Ethernet.begin(
        mac,
        ip,
        77
    );

    Serial.println(
        "Ethernet/W5500 initialized"
    );

    // --------------------------------------------------
    // Configure Socket 0 as MACRAW
    // --------------------------------------------------

    Serial.println(
        "Configuring Socket 0 as MACRAW..."
    );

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

    Serial.print(
        "Socket 0 status = 0x"
    );

    Serial.println(
        status,
        HEX
    );

    if (status != SnSR::MACRAW) {

        Serial.println(
            "ERROR: Socket 0 is NOT in MACRAW mode"
        );

        return;
    }

    Serial.println(
        "Socket 0 is in MACRAW mode"
    );

    // --------------------------------------------------
    // Configure NTP
    // --------------------------------------------------

    ntpUdp.begin(NTP_LOCAL_PORT);

    Serial.println(
        "Synchronizing NTP..."
    );

    if (synchronizeNTP()) {

        lastNtpSync = millis();

        Serial.println(
            "NTP synchronized"
        );
    }
    else {

        Serial.println(
            "NTP synchronization FAILED"
        );
    }

    // --------------------------------------------------
    // Configure UDP
    // --------------------------------------------------

    Serial.print(
        "Starting UDP on port "
    );

    Serial.println(
        UDP_PORT
    );

    if (!udp.begin(UDP_PORT)) {

        Serial.println(
            "ERROR: UDP initialization failed"
        );

        return;
    }

    Serial.println(
        "UDP initialized"
    );

    // --------------------------------------------------
    // Configure GOOSE
    // --------------------------------------------------

    configureGOOSE();

    // --------------------------------------------------
    // Send first GOOSE frame
    // --------------------------------------------------

    // Serial.println(
    //     "Sending initial GOOSE frame..."
    // );

    // if (!sendGOOSE()) {

    //     Serial.println("GOOSE frame transmission failed");
    // }

    Serial.println("Publisher ready.");
    Serial.println();
}

// --------------------------------------------------
// Loop
// --------------------------------------------------

void loop()
{
    if(count >= MAX_RESULTS){

        logResults();

        while (1) {

        };
    }

    // synchronizeNTPIfNeeded();

    if (millis() - lastSend >= 500) {

        lastSend = millis();

        if (!sendGOOSE()) {
            Serial.println("GOOSE frame transmission failed");
        }

        count += 1;
    }
    
}