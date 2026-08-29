#include <SPI.h>
#include <Ethernet2.h>

#include "goose_frame.h"
#include "goose_auth.h"

#define RAW_SOCKET 0

#define ETH_HEADER_LENGTH 14
#define VLAN_HEADER_LENGTH 4
#define GOOSE_HEADER_LENGTH 8

#define GOOSE_ETHERTYPE 0x88B8
#define GOOSE_PDU_TAG 0x61

#define GOOSE_PDU_OFFSET 26

#define MAX_FRAME_SIZE 600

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

// {
//     0x00, 0x01, 0x02, 0x03,
//     0x04, 0x05, 0x06, 0x07,
//     0x08, 0x09, 0x0A, 0x0B,
//     0x0C, 0x0D, 0x0E, 0x0F,
//     0x10, 0x11, 0x12, 0x13,
//     0x14, 0x15, 0x16, 0x17,
//     0x18, 0x19, 0x1A, 0x1B,
//     0x1C, 0x1D, 0x1E, 0x1F
// };

#define KEY_LENGTH sizeof(key)

// --------------------------------------------------
// Authentication choice
//
// Uncomment ONE.
// --------------------------------------------------

// #define AUTH_ALGORITHM GOOSE_AUTH_NONE
// #define AUTH_ALGORITHM GOOSE_AUTH_HMAC_SHA256
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2b
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2s
#define AUTH_ALGORITHM GOOSE_AUTH_ASCON 


// --------------------------------------------------
// RX buffer
// --------------------------------------------------

uint8_t frame[GOOSE_MAX_FRAME_SIZE];


void printFrame20(uint8_t *frame){
    
    if (frame[2] == 0x01 && frame[3] == 0x0C) {
        for (int i = 0; i < 20; i++) {
            if (frame[i] < 0x10) {
                Serial.print("0"); // Leading zero for single-digit hex
            }
            Serial.print(frame[i], HEX);
        }
        Serial.println();
        Serial.println("NO MAC_RAW received-frame-length prefix");
        for (int i = 2; i < 22; i++) {
            if (frame[i] < 0x10) {
                Serial.print("0"); // Leading zero for single-digit hex
            }
            Serial.print(frame[i], HEX);
        }
        Serial.println("");
    }

    return;
}

// --------------------------------------------------
// Receive one Ethernet frame from W5500 MACRAW
// --------------------------------------------------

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

    // Serial.print("Length bytes = ");
    // Serial.print(lengthBuffer[0], HEX);
    // Serial.print(" ");
    // Serial.println(lengthBuffer[1], HEX);

    uint16_t rxSizeAfterLength = w5500.getRXReceivedSize(RAW_SOCKET);

    // Serial.print("rxSize after reading length = ");
    // Serial.println(rxSizeAfterLength);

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

// --------------------------------------------------
// Check destination MAC
// --------------------------------------------------

bool destinationMACMatches(const uint8_t *frame)
{   
    // To remove the leading 00 42 from the frame, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    
    frame = frame + 2;

    for (uint8_t i = 0; i < 6; i++) {
        if (frame[i] != expectedDestinationMAC[i]){
            return false;
        }
    }

    return true;
}


// --------------------------------------------------
// Print frame header
// --------------------------------------------------

void printEthernetHeader(const uint8_t *frame)
{
    // To remove the leading 00 42 from the frame, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    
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

    Serial.println();
    Serial.println("Waiting for GOOSE...");
}


// --------------------------------------------------
// Main receive loop
// --------------------------------------------------

void loop()
{
    uint16_t frameLength = 0;

    if (!receiveEthernetFrame(
            frame,
            &frameLength))
        return;

    // --------------------------------------------------
    // Basic frame check
    // --------------------------------------------------

    if (frameLength < GOOSE_PDU_OFFSET + 2)
        return;

    // --------------------------------------------------
    // Destination MAC filter
    // --------------------------------------------------

    if (!destinationMACMatches(frame)) {
        return;
    }

    // Serial.println("Match !!!");

    // --------------------------------------------------
    // GOOSE parser
    // --------------------------------------------------

    GOOSEFrame goose;

    // To remove the leading 00 42 from the frame len, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    frameLength -= 2;

    int useVlanTag = 0;
    if (!parseGOOSEFrame(frame, frameLength, &goose, useVlanTag)) {
        Serial.println("NO VALID DATA, INVESTIGATE");
        // return;
    }

    Serial.print("FRAME LEN: ");
    Serial.println(frameLength);

    // --------------------------------------------------
    // APPID filter
    // --------------------------------------------------

    if (goose.appId != EXPECTED_APP_ID){
        Serial.print("APPID ISSUE, CURRENT ONE: ");
        Serial.println(goose.appId);
        return;
    }

    // --------------------------------------------------
    // Print Ethernet information
    // --------------------------------------------------

    printEthernetHeader(frame);

    // --------------------------------------------------
    // Print GOOSE information and allData
    // --------------------------------------------------

    printGOOSEFrame(goose);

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

        Serial.print("Authentication: ");

        if (authResult.authenticated)
            Serial.println("VALID");
        else
            Serial.println("INVALID");

        Serial.print("Tag/MAC input offset: ");
        Serial.println(
            authResult.authenticationInputOffset
        );

        Serial.print("Tag input length: ");
        Serial.println(
            authResult.authenticationInputLength
        );
    }

    Serial.println();
}