#ifndef GOOSE_FRAME_H
#define GOOSE_FRAME_H

#include <Arduino.h>

#define GOOSE_MAX_FRAME_SIZE 600

#define GOOSE_ETH_HEADER_LENGTH 14
#define GOOSE_VLAN_HEADER_LENGTH 4

#define GOOSE_ETHERTYPE_OFFSET 16
// #define GOOSE_ETHERTYPE_OFFSET 12 //-4 of the above to remove the VLAN HEADER

#define GOOSE_APPID_OFFSET 18
#define GOOSE_LENGTH_OFFSET 20
#define GOOSE_RESERVED1_OFFSET 22
#define GOOSE_RESERVED2_OFFSET 24

#define GOOSE_PDU_OFFSET 26
// #define GOOSE_PDU_OFFSET 22 //-4 of the above to remove the VLAN HEADER

#define GOOSE_ETHERTYPE 0x88B8

#define GOOSE_PDU_TAG 0x61
#define GOOSE_ALLDATA_TAG 0xAB
#define GOOSE_AUTH_SEQUENCE_TAG 0x30
#define GOOSE_AUTH_VALUE_TAG 0xA4
#define GOOSE_AUTH_TAG 0x8F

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

bool parseGOOSEFrame(const uint8_t *frame, uint16_t frameLength, GOOSEFrame *goose, int useVlanTag);

bool printGOOSEFrame(const GOOSEFrame &goose);

#endif