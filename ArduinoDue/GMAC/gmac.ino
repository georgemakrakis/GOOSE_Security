#include <Crypto.h>
#include <AES.h>
#include <GCM.h>

GCM<AES256> gcm;

const uint8_t KEY[32] = {
  0x00, 0x01, 0x02, 0x03,
  0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0A, 0x0B,
  0x0C, 0x0D, 0x0E, 0x0F,
  0x10, 0x11, 0x12, 0x13,
  0x14, 0x15, 0x16, 0x17,
  0x18, 0x19, 0x1A, 0x1B,
  0x1C, 0x1D, 0x1E, 0x1F
};

// 96-bit GCM nonce.
const uint8_t NONCE[12] = {
  0x00, 0x01, 0x02, 0x03,
  0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0A, 0x0B
};

const char MESSAGE[] = "Hello from Arduino Due!";

uint8_t tag[16];

void printTag(const uint8_t *tag, size_t len) {
  for (size_t i = 0; i < len; i++) {
    if (tag[i] < 0x10)
      Serial.print("0");

    Serial.print(tag[i], HEX);
  }

  Serial.println();
}

void generateGMAC(const uint8_t *message, size_t messageLength, uint8_t *output) {
  GCM<AES256> gcm;

  gcm.setKey(KEY, sizeof(KEY));
  gcm.setIV(NONCE, sizeof(NONCE));

  // GMAC authenticates the message as AAD.
  gcm.addAuthData(message, messageLength);

  // No plaintext is encrypted.
  gcm.computeTag(output, 16);
}

bool verifyGMAC(const uint8_t *message, size_t messageLength, const uint8_t *receivedTag) {
  GCM<AES256> gcm;

  gcm.setKey(KEY, sizeof(KEY));
  gcm.setIV(NONCE, sizeof(NONCE));

  gcm.addAuthData(message, messageLength);

  return gcm.checkTag(receivedTag, 16);
}

void setup()
{
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=== GMAC-AES256 test ===");

  size_t messageLength = strlen(MESSAGE);
  

  // Generate GMAC.
  generateGMAC(
    (const uint8_t *)MESSAGE,
    messageLength,
    tag
  );

  Serial.print("Message: ");
  Serial.println(MESSAGE);

  Serial.print("GMAC-AES256: ");
  printTag(tag, sizeof(tag));

  // Verify original.
  bool valid = verifyGMAC(
    (const uint8_t *)MESSAGE,
    messageLength,
    tag
  );

  Serial.print("Original verification: ");
  Serial.println(valid ? "PASS" : "FAIL");

  // Modify message.
  char modifiedMessage[sizeof(MESSAGE)];

  strcpy(modifiedMessage, MESSAGE);
  modifiedMessage[0] = 'h';

  // Only for printing the different Tag, not used.
  uint8_t verificationTag[16];
  generateGMAC(
    (const uint8_t *)modifiedMessage,
    sizeof(MESSAGE),
    verificationTag
  );

  valid = verifyGMAC(
    (const uint8_t *)modifiedMessage,
    strlen(modifiedMessage),
    tag
  );

  Serial.print("Modified message: ");
  Serial.println(modifiedMessage);

  Serial.print("GMAC-AES256 New Tag: ");
  printTag(verificationTag, sizeof(verificationTag));

  Serial.print("Modified verification: ");
  Serial.println(valid ? "PASS (ERROR!)" : "FAIL (expected)");
}

void loop()
{
}