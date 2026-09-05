#include "1-Blake2s_Auth.h"

#include <Crypto.h>
#include <BLAKE2s.h>

bool constantTimeEqual_BLAKE2s(const uint8_t *a, const uint8_t *b, size_t len) {
  uint8_t diff = 0;

  for (size_t i = 0; i < len; i++)
    diff |= a[i] ^ b[i];

  return diff == 0;
}


bool calculateBLAKE2s(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag)
{
    BLAKE2s blake;

    blake.reset(
        key,
        keyLength,
        BLAKE2S_AUTH_TAG_SIZE
    );

    blake.update(
        data,
        dataLength
    );

    blake.finalize(
        tag,
        BLAKE2S_AUTH_TAG_SIZE
    );
}