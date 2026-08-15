#include <Crypto.h>
#include <BLAKE2s.h>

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

const char MESSAGE[] = "Hello from Arduino Due!";

uint8_t tag[BLAKE2s::HASH_SIZE];

bool constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t len) {
  uint8_t diff = 0;

  for (size_t i = 0; i < len; i++)
    diff |= a[i] ^ b[i];

  return diff == 0;
}

void printTag(const uint8_t *tag, size_t len) {
  for (size_t i = 0; i < len; i++) {
    if (tag[i] < 0x10)
      Serial.print("0");

    Serial.print(tag[i], HEX);
  }

  Serial.println();
}

void generateBLAKE2s(const uint8_t *message, size_t messageLength, uint8_t *output) {
  BLAKE2s blake;

  // Native BLAKE2 keyed mode.
  blake.reset(
    KEY,
    sizeof(KEY),
    BLAKE2s::HASH_SIZE
  );

  blake.update(
    message,
    messageLength
  );

  blake.finalize(
    output,
    BLAKE2s::HASH_SIZE
  );
}

void setup()
{
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=== BLAKE2s keyed MAC test ===");

  size_t messageLength = strlen(MESSAGE);

  generateBLAKE2s(
    (const uint8_t *)MESSAGE,
    messageLength,
    tag
  );

  Serial.print("Message: ");
  Serial.println(MESSAGE);

  Serial.print("BLAKE2s: ");
  printTag(tag, sizeof(tag));

  uint8_t verificationTag[BLAKE2s::HASH_SIZE];

  generateBLAKE2s(
    (const uint8_t *)MESSAGE,
    messageLength,
    verificationTag
  );

  bool valid = constantTimeEqual(
    tag,
    verificationTag,
    sizeof(tag)
  );

  Serial.print("Original verification: ");
  Serial.println(valid ? "PASS" : "FAIL");

  char modifiedMessage[sizeof(MESSAGE)];

  strcpy(modifiedMessage, MESSAGE);
  modifiedMessage[0] = 'h';

  generateBLAKE2s(
    (const uint8_t *)modifiedMessage,
    strlen(modifiedMessage),
    verificationTag
  );

  valid = constantTimeEqual(
    tag,
    verificationTag,
    sizeof(tag)
  );

  Serial.print("Modified message: ");
  Serial.println(modifiedMessage);

  Serial.print("BLAKE2s New Tag: ");
  printTag(verificationTag, sizeof(verificationTag));

  Serial.print("Modified verification: ");
  Serial.println(valid ? "PASS (ERROR!)" : "FAIL (expected)");
}

void loop()
{
}