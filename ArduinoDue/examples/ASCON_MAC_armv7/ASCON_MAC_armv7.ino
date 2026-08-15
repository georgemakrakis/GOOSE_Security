#include <Arduino.h>

extern "C" {
#include "api.h"
#include "crypto_auth.h"
}

const uint8_t KEY[CRYPTO_KEYBYTES] = {
  0x00, 0x01, 0x02, 0x03,
  0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0A, 0x0B,
  0x0C, 0x0D, 0x0E, 0x0F
};

const char MESSAGE[] = "Hello from Arduino Due!";

uint8_t tag[CRYPTO_BYTES];

void printTag(const uint8_t *tag, size_t len) {
  for (size_t i = 0; i < len; i++) {
    if (tag[i] < 0x10)
      Serial.print("0");

    Serial.print(tag[i], HEX);
  }

  Serial.println();
}

void setup()
{
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=== Ascon-Mac v1.3 ARMV7 test ===");

  size_t messageLength = strlen(MESSAGE);

  // -------------------------------------------------
  // Generate authentication tag
  // -------------------------------------------------

  int result = crypto_auth(
    tag,
    (const unsigned char *)MESSAGE,
    messageLength,
    KEY
  );

  Serial.print("crypto_auth() result: ");
  Serial.println(result);

  Serial.print("Message: ");
  Serial.println(MESSAGE);

  Serial.print("Ascon-Mac ARMV7 tag: ");
  printTag(tag, CRYPTO_BYTES);

  // -------------------------------------------------
  // Verify original message
  // -------------------------------------------------

  result = crypto_auth_verify(
    tag,
    (const unsigned char *)MESSAGE,
    messageLength,
    KEY
  );

  Serial.print("Original verification: ");

  if (result == 0)
    Serial.println("PASS");
  else
    Serial.println("FAIL");

  // -------------------------------------------------
  // Modify message
  // -------------------------------------------------

  char modifiedMessage[sizeof(MESSAGE)];

  strcpy(modifiedMessage, MESSAGE);

  modifiedMessage[0] = 'h';

  // -------------------------------------------------
  // Verify modified message with original tag
  // -------------------------------------------------

  // Only for printing the different Tag, not used.
  uint8_t verificationTag[CRYPTO_BYTES];
  int result_mod = crypto_auth(
    verificationTag,
    (const unsigned char *)modifiedMessage,
    sizeof(MESSAGE),
    KEY
  );

  result = crypto_auth_verify(
    tag,
    (const unsigned char *)modifiedMessage,
    strlen(modifiedMessage),
    KEY
  );

  Serial.print("Modified message: ");
  Serial.println(modifiedMessage);

  Serial.print("Ascon-Mac ARMV7 New Tag: ");
  printTag(verificationTag, sizeof(verificationTag));

  Serial.print("Modified verification: ");

  if (result == 0)
    Serial.println("PASS (ERROR!)");
  else
    Serial.println("FAIL (expected)");
}

void loop()
{
}