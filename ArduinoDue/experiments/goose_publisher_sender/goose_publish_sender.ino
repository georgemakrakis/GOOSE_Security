#include <SPI.h>
#include <Ethernet2.h>

#include "goose_frame.h"
#include "goose_auth.h"

// --------------------------------------------------
// Authentication choice
//
// Uncomment ONE.
// --------------------------------------------------

// #define AUTH_ALGORITHM GOOSE_AUTH_NONE
#define AUTH_ALGORITHM GOOSE_AUTH_HMAC_SHA256
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2b
// #define AUTH_ALGORITHM GOOSE_AUTH_BLAKE2s
// #define AUTH_ALGORITHM GOOSE_AUTH_ASCON 

#define RAW_SOCKET 0

byte mac[] = {
    0xA8, 0x61, 0x0A, 0xAF, 0x16, 0x34
};

IPAddress ip(192, 168, 0, 5);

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

uint8_t frame[600];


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

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("GOOSE Authentication Experiment");
    Serial.println("================================");

    Ethernet.begin(mac, ip, 77);

    Serial.println("Ethernet/W5500 initialized");

    // --------------------------------------------------
    // Configure MACRAW socket
    // --------------------------------------------------

    w5500.execCmdSn(RAW_SOCKET, Sock_CLOSE);

    w5500.writeSnMR(RAW_SOCKET, SnMR::MACRAW);

    w5500.execCmdSn(RAW_SOCKET, Sock_OPEN);

    uint8_t status = w5500.readSnSR(RAW_SOCKET);

    if (status != SnSR::MACRAW) {
        Serial.println("ERROR: MACRAW socket failed");
        return;
    }

    Serial.println("MACRAW socket ready");

    // --------------------------------------------------
    // GOOSE configuration
    // --------------------------------------------------

    GOOSEConfig gooseConfig;

    uint8_t destinationMAC[] = {
        0x01, 0x0C, 0xCD,
        0x01, 0x00, 0x01
    };

    memcpy(gooseConfig.destinationMAC, destinationMAC, 6);
    memcpy(gooseConfig.sourceMAC, mac, 6);

    gooseConfig.appId = 0x03e8;
    int useVlanTag = 0;
    gooseConfig.vlanId = 0;
    gooseConfig.vlanPriority = 4;

    // --------------------------------------------------
    // Create normal GOOSE frame
    // --------------------------------------------------

    uint16_t frameLength = createGOOSEFrame(frame, sizeof(frame), gooseConfig, useVlanTag);

    if (frameLength == 0) {
        Serial.println("ERROR: GOOSE frame creation failed");
        return;
    }

    Serial.print("GOOSE frame before authentication: ");
    Serial.println(frameLength);

    // --------------------------------------------------
    // Authentication configuration
    // --------------------------------------------------

    GooseAuthConfig authConfig;

    authConfig.algorithm = AUTH_ALGORITHM;

    authConfig.key = key;
    authConfig.keyLength = sizeof(key);

    GooseAuthResult authResult =
        addGooseAuthentication(frame, frameLength, sizeof(frame), authConfig, useVlanTag);

    if (!authResult.success) {

        Serial.println("ERROR: Authentication failed");

        return;
    }

    frameLength += authResult.extensionLength;

    Serial.print("GOOSE frame AFTER authentication: ");
    Serial.println(frameLength);

    Serial.print("Extension offset: ");
    Serial.println(authResult.extensionOffset);

    Serial.print("Extension length: ");
    Serial.println(authResult.extensionLength);

    Serial.print("Authentication value offset: ");
    Serial.println(authResult.authenticationValueOffset);

    Serial.print("Authentication value length: ");
    Serial.println(authResult.authenticationValueLength);

    // --------------------------------------------------
    // Send
    // --------------------------------------------------

    if (sendEthernetFrame(frame, frameLength))
        Serial.println("GOOSE sent successfully");
    else
        Serial.println("GOOSE transmission failed");

    // --------------------------------------------------
    // Debug
    // --------------------------------------------------

    Serial.println("Frame:");

    for (uint16_t i = 0; i < frameLength; i++) {

        if (frame[i] < 0x10)
            Serial.print("0");

        Serial.print(frame[i], HEX);
        Serial.print(" ");

        if ((i + 1) % 16 == 0)
            Serial.println();
    }

    Serial.println();
}

void loop()
{
}