#ifndef GOOSE_FRAME_H
#define GOOSE_FRAME_H

#include <Arduino.h>

#include "1-goose_auth.h"

#define GOOSE_MAX_FRAME_SIZE 600

#define GOOSE_ETHERTYPE_OFFSET_VLAN 16
#define GOOSE_LENGTH_OFFSET_VLAN 20
#define GOOSE_RESERVED1_OFFSET_VLAN 22
#define GOOSE_PDU_OFFSET_VLAN 26

#define GOOSE_ETHERTYPE_OFFSET_NOVLAN 12
#define GOOSE_LENGTH_OFFSET_NOVLAN 16
#define GOOSE_RESERVED1_OFFSET_NOVLAN 18
#define GOOSE_PDU_OFFSET_NOVLAN 22

struct GOOSEConfig {
    uint8_t destinationMAC[6];
    uint8_t sourceMAC[6];

    uint16_t appId;

    uint16_t vlanId;
    uint8_t vlanPriority;

    int useVlanTag;
};

struct GOOSEFrame {
    const uint8_t *frame;
    uint16_t frameLength;

    uint16_t appId;
    uint16_t gooseLength;

    uint16_t pduOffset;
    uint16_t pduLength;

    uint16_t allDataOffset;
    uint16_t allDataLength;

    uint16_t extensionOffset;
    uint16_t extensionLength;

    uint16_t authenticationValueOffset;
    uint16_t authenticationValueLength;

    uint32_t stNum;
    uint32_t sqNum;
    uint32_t numDatSetEntries;

    bool hasAuthentication;
};

GOOSEFrame createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config, int useVlanTag, uint8_t sqNum, GooseAuthAlgorithm algorithm);

#endif