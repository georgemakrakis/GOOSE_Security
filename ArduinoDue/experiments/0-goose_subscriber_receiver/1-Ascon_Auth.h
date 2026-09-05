#ifndef ascon_AUTH_H
#define ascon_AUTH_H

#include <Arduino.h>

#define ASCON_AUTH_TAG_SIZE 16 // Following the MAC ref approach

int calculateASCON(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint8_t *tag);

int verifyASCON(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint8_t *tag);

#endif