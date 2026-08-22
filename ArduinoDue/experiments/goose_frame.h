#ifndef GOOSE_FRAME_H
#define GOOSE_FRAME_H

#include <Arduino.h>

#define GOOSE_MAX_FRAME_SIZE 600

#define ETHERNET_HEADER_OFFSET 0
#define VLAN_HEADER_OFFSET 12
#define GOOSE_ETHERTYPE_OFFSET 16
#define GOOSE_HEADER_OFFSET 18
#define GOOSE_PDU_OFFSET 26

struct GOOSEConfig {
    uint8_t destinationMAC[6];
    uint8_t sourceMAC[6];

    uint16_t appId;

    uint16_t vlanId;
    uint8_t vlanPriority;
};

uint16_t createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config);

#endif