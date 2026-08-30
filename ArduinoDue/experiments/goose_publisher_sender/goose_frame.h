#ifndef GOOSE_FRAME_H
#define GOOSE_FRAME_H

#include <Arduino.h>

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
};

uint16_t createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config, int useVlanTag);

#endif