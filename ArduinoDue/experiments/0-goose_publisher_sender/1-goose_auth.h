#ifndef GOOSE_AUTH_H
#define GOOSE_AUTH_H

#include <Arduino.h>

#define GOOSE_ETHERTYPE_OFFSET_VLAN 16
#define GOOSE_LENGTH_OFFSET_VLAN 20
#define GOOSE_RESERVED1_OFFSET_VLAN 22
#define GOOSE_PDU_OFFSET_VLAN 26

#define GOOSE_ETHERTYPE_OFFSET_NOVLAN 12
#define GOOSE_LENGTH_OFFSET_NOVLAN 16
#define GOOSE_RESERVED1_OFFSET_NOVLAN 18
#define GOOSE_PDU_OFFSET_NOVLAN 22

enum GooseAuthAlgorithm {
    GOOSE_AUTH_NONE,
    GOOSE_AUTH_HMAC_SHA256,
    GOOSE_AUTH_BLAKE2b,
    GOOSE_AUTH_BLAKE2s,
    GOOSE_AUTH_ASCON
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