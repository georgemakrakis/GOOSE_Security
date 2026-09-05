#ifndef blake2b_AUTH_H
#define blake2b_AUTH_H

#include <Arduino.h>
#include <BLAKE2b.h>

#define BLAKE2B_AUTH_TAG_SIZE 32 // Following the libsodium approach

bool constantTimeEqual_BLAKE2b(const uint8_t *a, const uint8_t *b, size_t len);

void calculateBLAKE2b(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag);

#endif