#ifndef GOOSE_AUTH_H
#define GOOSE_AUTH_H

#include <Arduino.h>

#include "1-goose_frame.h"

#define GOOSE_AUTH_NONE 0
#define GOOSE_AUTH_HMAC_SHA256 1
#define GOOSE_AUTH_BLAKE2b 2
#define GOOSE_AUTH_BLAKE2s 3
#define GOOSE_AUTH_ASCON 4

struct GooseAuthConfig {
    uint8_t algorithm;

    const uint8_t *key;
    uint16_t keyLength;
};

struct GooseAuthResult {
    bool authenticated;

    uint16_t authenticationInputOffset;
    uint16_t authenticationInputLength;

    uint16_t authenticationValueOffset;
    uint16_t authenticationValueLength;
};

GooseAuthResult verifyGooseAuthentication(const GOOSEFrame &goose, const GooseAuthConfig &config, int useVlanTag);

#endif