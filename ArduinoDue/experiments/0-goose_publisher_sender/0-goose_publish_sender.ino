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

IPAddress ip(192, 168, 0, 5);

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
// Select VLAN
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
// Send raw Ethernet frame
// --------------------------------------------------

bool sendEthernetFrame(uint8_t *frame, uint16_t length)
{
    if (length < 60) {

        Serial.println(
            "ERROR: Ethernet frame must be >= 60 bytes"
        );

        return false;
    }

    uint16_t freeSize =
        w5500.getTXFreeSize(
            RAW_SOCKET
        );

    if (freeSize < length) {

        Serial.println(
            "ERROR: Not enough TX buffer space"
        );

        return false;
    }

    // --------------------------------------------------
    // Copy frame into W5500 TX buffer
    // --------------------------------------------------

    w5500.send_data_processing(
        RAW_SOCKET,
        frame,
        length
    );

    // --------------------------------------------------
    // Send MACRAW frame
    // --------------------------------------------------

    w5500.execCmdSn(
        RAW_SOCKET,
        Sock_SEND_MAC
    );

    // --------------------------------------------------
    // Wait for result
    // --------------------------------------------------

    while (true) {

        uint8_t ir =
            w5500.readSnIR(
                RAW_SOCKET
            );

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
                SnIR::SEND_OK |
                SnIR::TIMEOUT
            );

            return false;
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

        Serial.print(
            frame[i],
            HEX
        );

        Serial.print(" ");

        if ((i + 1) % 16 == 0)
            Serial.println();
    }

    Serial.println();
}

// --------------------------------------------------
// Setup
// --------------------------------------------------

uint8_t sqNum = 0;

void setup()
{
    Serial.begin(115200);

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
    // Configure MACRAW socket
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
        w5500.readSnSR(
            RAW_SOCKET
        );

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
    // GOOSE configuration
    // --------------------------------------------------

    // Destination multicast MAC
    gooseConfig.destinationMAC[0] = 0x01;
    gooseConfig.destinationMAC[1] = 0x0C;
    gooseConfig.destinationMAC[2] = 0xCD;
    gooseConfig.destinationMAC[3] = 0x01;
    gooseConfig.destinationMAC[4] = 0x00;
    gooseConfig.destinationMAC[5] = 0x01;

    // Source MAC
    memcpy(
        gooseConfig.sourceMAC,
        mac,
        6
    );

    // APPID = 1000
    gooseConfig.appId = 0x03e8;

    // VLAN
    gooseConfig.useVlanTag = USE_VLAN_TAG;
    int useVlanTag = gooseConfig.useVlanTag;

    gooseConfig.vlanPriority = 4;

    gooseConfig.vlanId = 0;

    // --------------------------------------------------
    // Authentication configuration
    // --------------------------------------------------

    GooseAuthConfig authConfig;

    authConfig.algorithm =
        AUTH_ALGORITHM;

    authConfig.key =
        key;

    authConfig.keyLength =
        sizeof(key);

    // --------------------------------------------------
    // Construct GOOSE frame
    // --------------------------------------------------

    GOOSEFrame goose =
        createGOOSEFrame(
            frame,
            sizeof(frame),
            gooseConfig,
            useVlanTag,
            sqNum
        );

    if (goose.frameLength == 0) {

        Serial.println(
            "ERROR: Failed to create GOOSE frame"
        );

        return;
    }

    // --------------------------------------------------
    // Add authentication extension
    // --------------------------------------------------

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

        return;
    }

    // --------------------------------------------------
    // Update final frame length
    // --------------------------------------------------

    uint16_t frameLength =
        goose.frameLength;

    if (AUTH_ALGORITHM != GOOSE_AUTH_NONE) {

        frameLength =
            authResult.extensionOffset +
            authResult.extensionLength;
    }

    // --------------------------------------------------
    // Ethernet minimum frame size
    // --------------------------------------------------

    if (frameLength < 60) {

        memset(
            frame + frameLength,
            0,
            60 - frameLength
        );

        frameLength = 60;
    }

    // --------------------------------------------------
    // Debug information
    // --------------------------------------------------

    Serial.print(
        "GOOSE PDU length: "
    );

    Serial.println(
        goose.pduLength
    );

    Serial.print(
        "Authentication extension length: "
    );

    Serial.println(
        authResult.extensionLength
    );

    Serial.print(
        "Final frame length: "
    );

    Serial.println(
        frameLength
    );

    // --------------------------------------------------
    // Print frame
    // --------------------------------------------------

    printFrame(
        frame,
        frameLength
    );

    // --------------------------------------------------
    // Send
    // --------------------------------------------------

    if (sendEthernetFrame(
            frame,
            frameLength
        )) {

        Serial.println(
            "GOOSE frame sent"
        );
    }
    else {

        Serial.println(
            "GOOSE frame transmission failed"
        );
    }
}

// --------------------------------------------------
// Loop
// --------------------------------------------------
int count = 10;

void loop()
{  

  while (count > 0){
    int useVlanTag = 0;
    static unsigned long lastSend = 0;
    // Send once per second for now.
    if (millis() - lastSend >= 1000) {
    // if (millis() - lastSend >= 100000) {

      sqNum += 1;
      
      Serial.print("SqNum: ");
      Serial.println(sqNum);

      lastSend = millis();

      // Rebuild timestamp/allData every time.
      // Authentication is also recalculated.

      GOOSEFrame goose =
          createGOOSEFrame(
              frame,
              sizeof(frame),
              gooseConfig,
              useVlanTag,
              sqNum
          );

      if (goose.frameLength == 0)
          return;

      GooseAuthConfig authConfig;

      authConfig.algorithm =
          AUTH_ALGORITHM;

      authConfig.key =
          key;

      authConfig.keyLength =
          sizeof(key);

      GooseAuthResult authResult =
          addGooseAuthentication(
              frame,
              goose.frameLength,
              sizeof(frame),
              authConfig,
              USE_VLAN_TAG
          );

      if (!authResult.success)
          return;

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

      sendEthernetFrame(frame, frameLength);

      count -= 1 ;
    }
    
  }
}