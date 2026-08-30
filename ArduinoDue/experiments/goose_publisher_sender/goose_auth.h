#ifndef GOOSE_AUTH_H
#define GOOSE_AUTH_H

#include <Arduino.h>

enum GooseAuthAlgorithm {
    GOOSE_AUTH_NONE,
    GOOSE_AUTH_HMAC_SHA256
};

struct GooseAuthConfig {
    GooseAuthAlgorithm algorithm;

    const uint8_t *key;
    uint16_t keyLength;
};

struct GooseAuthResult {
    bool success;

    uint16_t extensionOffset;
    uint16_t extensionLength;

    uint16_t authenticationValueOffset;
    uint16_t authenticationValueLength;

    uint16_t authenticationValueRelativeOffset;
};

GooseAuthResult addGooseAuthentication(uint8_t *frame, uint16_t frameLength, uint16_t frameBufferSize, const GooseAuthConfig &config, int useVlanTag);

#endif