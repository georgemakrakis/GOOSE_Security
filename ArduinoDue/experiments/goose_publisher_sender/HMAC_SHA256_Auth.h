#ifndef HMAC_SHA256_AUTH_H
#define HMAC_SHA256_AUTH_H

#include <Arduino.h>

#define HMAC_SHA256_TAG_SIZE 32

bool calculateHMACSHA256(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag);

#endif