#include "goose_frame.h"
#include <string.h>

static uint16_t writeBERLength(uint8_t *buffer, uint16_t length)
{
    if (length < 128) {
        buffer[0] = (uint8_t)length;
        return 1;
    }

    if (length <= 0xFF) {
        buffer[0] = 0x81;
        buffer[1] = (uint8_t)length;
        return 2;
    }

    buffer[0] = 0x82;
    buffer[1] = (uint8_t)(length >> 8);
    buffer[2] = (uint8_t)(length & 0xFF);

    return 3;
}

static uint16_t writeTLV(uint8_t *buffer, uint8_t tag, const uint8_t *value, uint16_t length)
{
    uint16_t pos = 0;

    buffer[pos++] = tag;

    pos += writeBERLength(buffer + pos, length);

    memcpy(buffer + pos, value, length);

    pos += length;

    return pos;
}

static uint16_t writeGOOSEString(uint8_t *buffer, uint8_t tag, const char *str)
{
    return writeTLV(buffer, tag, (const uint8_t *)str, strlen(str));
}

static uint16_t writeGOOSEInteger(uint8_t *buffer, uint8_t tag, uint32_t value)
{
    uint8_t temp[4];

    temp[0] = (value >> 24) & 0xFF;
    temp[1] = (value >> 16) & 0xFF;
    temp[2] = (value >> 8) & 0xFF;
    temp[3] = value & 0xFF;

    uint8_t start = 0;

    while (start < 3 && temp[start] == 0)
        start++;

    return writeTLV(buffer, tag, temp + start, 4 - start);
}

static uint16_t createGOOSEPayload(uint8_t *payload)
{
    uint8_t pdu[512];
    uint16_t p = 0;

    p += writeGOOSEString(pdu + p, 0x80, "ArduinoDue/LLN0$GO$gcb1");

    p += writeGOOSEInteger(pdu + p, 0x81, 1000);

    p += writeGOOSEString(pdu + p, 0x82, "ArduinoDue/LLN0$DS1");

    p += writeGOOSEString(pdu + p, 0x83, "ArduinoDue/LLN0$GO$gcb1");

    uint8_t timestamp[8];

    uint32_t milliseconds = millis();
    uint32_t seconds = milliseconds / 1000;

    timestamp[0] = (seconds >> 24) & 0xFF;
    timestamp[1] = (seconds >> 16) & 0xFF;
    timestamp[2] = (seconds >> 8) & 0xFF;
    timestamp[3] = seconds & 0xFF;

    uint32_t remainder = milliseconds % 1000;

    uint32_t fraction = ((uint64_t)remainder * 0x100000000ULL) / 1000;

    timestamp[4] = (fraction >> 16) & 0xFF;
    timestamp[5] = (fraction >> 8) & 0xFF;
    timestamp[6] = fraction & 0xFF;

    timestamp[7] = 0x00;

    p += writeTLV(pdu + p, 0x84, timestamp, 8);

    p += writeGOOSEInteger(pdu + p, 0x85, 1);

    p += writeGOOSEInteger(pdu + p, 0x86, 0);

    uint8_t test = 0;
    p += writeTLV(pdu + p, 0x87, &test, 1);

    p += writeGOOSEInteger(pdu + p, 0x88, 1);

    uint8_t ndsCom = 0;
    p += writeTLV(pdu + p, 0x89, &ndsCom, 1);

    p += writeGOOSEInteger(pdu + p, 0x8A, 3);

    uint8_t allData[128];
    uint16_t a = 0;

    uint8_t integer1234[] = { 0x04, 0xD2 };

    a += writeTLV(allData + a, 0x85, integer1234, sizeof(integer1234));

    uint8_t binaryTime[8];

    uint64_t now = millis();

    for (int i = 7; i >= 0; i--) {
        binaryTime[i] = now & 0xFF;
        now >>= 8;
    }

    a += writeTLV(allData + a, 0x91, binaryTime, 8);

    uint8_t integer5678[] = { 0x16, 0x2E };

    a += writeTLV(allData + a, 0x85, integer5678, sizeof(integer5678));

    p += writeTLV(pdu + p, 0xAB, allData, a);

    uint16_t pos = 0;

    payload[pos++] = 0x61;

    pos += writeBERLength(payload + pos, p);

    memcpy(payload + pos, pdu, p);

    pos += p;

    return pos;
}

uint16_t createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config, int useVlanTag)
{

    uint16_t gooseEthertypeOffset;
    uint16_t gooseLengthOffset;
    uint16_t gooseReserved1Offset;
    uint16_t goosePduOffset;

    if (useVlanTag) {
        gooseEthertypeOffset = GOOSE_ETHERTYPE_OFFSET_VLAN;
        gooseLengthOffset = GOOSE_LENGTH_OFFSET_VLAN;
        gooseReserved1Offset = GOOSE_RESERVED1_OFFSET_VLAN;
        goosePduOffset = GOOSE_PDU_OFFSET_VLAN;
    }
    else {
        gooseEthertypeOffset = GOOSE_ETHERTYPE_OFFSET_NOVLAN;
        gooseLengthOffset = GOOSE_LENGTH_OFFSET_NOVLAN;
        gooseReserved1Offset = GOOSE_RESERVED1_OFFSET_NOVLAN;
        goosePduOffset = GOOSE_PDU_OFFSET_NOVLAN;
    }

    if (frameBufferSize < 60)
        return 0;

    memcpy(frame, config.destinationMAC, 6);
    memcpy(frame + 6, config.sourceMAC, 6);

    uint16_t frameLength = 0;
    if (useVlanTag == 1) {
        frame[12] = 0x81;
        frame[13] = 0x00;
    
        uint16_t tci = ((uint16_t)config.vlanPriority << 13) | config.vlanId;

        frame[14] = tci >> 8;
        frame[15] = tci & 0xFF;

        frame[16] = 0x88;
        frame[17] = 0xB8;

        frame[18] = config.appId >> 8;
        frame[19] = config.appId & 0xFF;

        frame[22] = 0x00;
        frame[23] = 0x00;

        frame[24] = 0x00;
        frame[25] = 0x00;

        uint16_t pduLength = createGOOSEPayload(frame + goosePduOffset);

        uint16_t gooseLength = 8 + pduLength;

        frame[20] = gooseLength >> 8;
        frame[21] = gooseLength & 0xFF;
        
        frameLength = goosePduOffset + pduLength;
    }
    else if (useVlanTag == 0) {

        Serial.println("NO VLAN");

        frame[12] = 0x88;
        frame[13] = 0xB8;

        frame[14] = config.appId >> 8;
        frame[15] = config.appId & 0xFF;

        frame[18] = 0x00;
        frame[19] = 0x00;

        frame[20] = 0x00;
        frame[21] = 0x00;

        uint16_t pduLength = createGOOSEPayload(frame + goosePduOffset);

        uint16_t gooseLength = 8 + pduLength;

        frame[16] = gooseLength >> 8;
        frame[17] = gooseLength & 0xFF;

        frameLength = goosePduOffset  + pduLength;
    }

    if (frameLength < 60) {
        memset(frame + frameLength, 0, 60 - frameLength);
        frameLength = 60;
    }

    return frameLength;
}