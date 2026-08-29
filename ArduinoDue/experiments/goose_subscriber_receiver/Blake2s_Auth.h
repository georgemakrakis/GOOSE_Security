#ifndef blake2s_AUTH_H
#define blake2s_AUTH_H

#include <Arduino.h>
#include <BLAKE2s.h>

#define BLAKE2S_AUTH_TAG_SIZE BLAKE2s::HASH_SIZE

bool constantTimeEqual_BLAKE2s(const uint8_t *a, const uint8_t *b, size_t len);

bool calculateBLAKE2s(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag);

#endif