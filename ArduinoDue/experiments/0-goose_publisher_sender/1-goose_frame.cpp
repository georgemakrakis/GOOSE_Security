#include "1-goose_frame.h"
#include <string.h>
#include "1-goose_auth.h"

#define AUTH_ALGORITHM_CASE GOOSE_AUTH_ASCON

// --------------------------------------------------
// BER encoding
// --------------------------------------------------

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

    if (length > 0)
        memcpy(buffer + pos, value, length);

    pos += length;

    return pos;
}

// --------------------------------------------------
// GOOSE data types
// --------------------------------------------------

static uint16_t writeGOOSEString(uint8_t *buffer, uint8_t tag, const char *str)
{
    return writeTLV(
        buffer,
        tag,
        (const uint8_t *)str,
        strlen(str)
    );
}

static uint16_t writeGOOSEInteger(uint8_t *buffer, uint8_t tag, uint32_t value)
{
    uint8_t temp[5];

    temp[0] = (value >> 24) & 0xFF;
    temp[1] = (value >> 16) & 0xFF;
    temp[2] = (value >> 8) & 0xFF;
    temp[3] = value & 0xFF;

    uint8_t start = 0;

    while (start < 3 && temp[start] == 0)
        start++;

    uint8_t length = 4 - start;

    // ASN.1 positive INTEGER:
    // add leading zero if MSB would otherwise be 1.
    if (temp[start] & 0x80) {

        memmove(
            temp + start + 1,
            temp + start,
            length
        );

        temp[start] = 0x00;
        length++;
    }

    return writeTLV(
        buffer,
        tag,
        temp + start,
        length
    );
}

// --------------------------------------------------
// Create GOOSE PDU
//
// Returns total bytes of:
//     61 + BER length + PDU contents
//
// IMPORTANT:
// The returned PDU length does NOT include the
// IEC 62351-6 authentication extension.
// --------------------------------------------------

static uint16_t createGOOSEPayload(uint8_t *payload, uint8_t sqNum, GooseAuthAlgorithm algorithm)
{
    uint8_t pdu[512];
    uint16_t p = 0;

    // --------------------------------------------------
    // gocbRef
    // --------------------------------------------------

    p += writeGOOSEString(
        pdu + p,
        0x80,
        "simpleIOGenericIO/LLN0$GO$gcbAnalogValues"
    );

    // --------------------------------------------------
    // timeAllowedToLive
    // --------------------------------------------------

    p += writeGOOSEInteger(
        pdu + p,
        0x81,
        1000
    );

    // --------------------------------------------------
    // datSet
    // --------------------------------------------------

    p += writeGOOSEString(
        pdu + p,
        0x82,
        "simpleIOGenericIO/LLN0$AnalogValues"
    );

    // --------------------------------------------------
    // goID
    // --------------------------------------------------

    p += writeGOOSEString(
        pdu + p,
        0x83,
        "simpleIOGenericIO/LLN0$GO$gcbAnalogValues"
    );

    // --------------------------------------------------
    // timestamp
    // --------------------------------------------------

    uint8_t timestamp[8];

    uint32_t milliseconds = millis();
    uint32_t seconds = milliseconds / 1000;

    timestamp[0] = (seconds >> 24) & 0xFF;
    timestamp[1] = (seconds >> 16) & 0xFF;
    timestamp[2] = (seconds >> 8) & 0xFF;
    timestamp[3] = seconds & 0xFF;

    uint32_t remainder = milliseconds % 1000;

    uint32_t fraction =
        ((uint64_t)remainder * 0x100000000ULL) / 1000;

    timestamp[4] = (fraction >> 16) & 0xFF;
    timestamp[5] = (fraction >> 8) & 0xFF;
    timestamp[6] = fraction & 0xFF;

    timestamp[7] = 0x00;

    p += writeTLV(
        pdu + p,
        0x84,
        timestamp,
        8
    );

    // --------------------------------------------------
    // stNum
    // --------------------------------------------------

    p += writeGOOSEInteger(
        pdu + p,
        0x85,
        1
    );

    // --------------------------------------------------
    // sqNum
    // --------------------------------------------------

    p += writeGOOSEInteger(
        pdu + p,
        0x86,
        sqNum
    );

    // --------------------------------------------------
    // test / simulation
    // --------------------------------------------------

    uint8_t test = 0;

    p += writeTLV(
        pdu + p,
        0x87,
        &test,
        1
    );

    // --------------------------------------------------
    // confRev
    // --------------------------------------------------

    p += writeGOOSEInteger(
        pdu + p,
        0x88,
        1
    );

    // --------------------------------------------------
    // ndsCom
    // --------------------------------------------------

    uint8_t ndsCom = 0;

    p += writeTLV(
        pdu + p,
        0x89,
        &ndsCom,
        1
    );

    // --------------------------------------------------
    // numDatSetEntries
    // --------------------------------------------------

    p += writeGOOSEInteger(
        pdu + p,
        0x8A,
        3
    );

    // --------------------------------------------------
    // allData
    // --------------------------------------------------

    uint8_t allData[128];
    uint16_t a = 0;

    // INTEGER 1234
    uint8_t integer1234[] = {
        0x04,
        0xD2
    };

    a += writeTLV(
        allData + a,
        0x85,
        integer1234,
        sizeof(integer1234)
    );

    // --------------------------------------------------
    // BinaryTime
    // --------------------------------------------------

    uint8_t binaryTime[8];

    uint64_t now = millis();

    for (int i = 7; i >= 0; i--) {
        binaryTime[i] = now & 0xFF;
        now >>= 8;
    }

    a += writeTLV(
        allData + a,
        0x91,
        binaryTime,
        8
    );

    // --------------------------------------------------
    // INTEGER 5678
    // --------------------------------------------------

    uint8_t integer5678[] = {
        0x16,
        0x2E
    };

    a += writeTLV(
        allData + a,
        0x85,
        integer5678,
        sizeof(integer5678)
    );

    // Add the above 4 more times
    if (algorithm == AUTH_ALGORITHM_CASE){
        for (int x=0; x < 4; x++){

            a += writeTLV(
                allData + a,
                0x85,
                integer5678,
                sizeof(integer5678)
            );
        }
    }

    // --------------------------------------------------
    // allData wrapper
    // --------------------------------------------------

    p += writeTLV(
        pdu + p,
        0xAB,
        allData,
        a
    );

    // --------------------------------------------------
    // GOOSE PDU
    //
    // 61
    //    length
    //       PDU contents
    // --------------------------------------------------

    uint16_t pos = 0;

    payload[pos++] = 0x61;

    pos += writeBERLength(
        payload + pos,
        p
    );

    memcpy(
        payload + pos,
        pdu,
        p
    );

    pos += p;

    return pos;
}

// --------------------------------------------------
// Create complete Ethernet GOOSE frame
// --------------------------------------------------

GOOSEFrame createGOOSEFrame(uint8_t *frame, uint16_t frameBufferSize, const GOOSEConfig &config, int useVlanTag, uint8_t sqNum, GooseAuthAlgorithm algorithm)
{
    GOOSEFrame result;

    result.frame = frame;
    result.frameLength = 0;
    result.pduOffset = 0;
    result.pduLength = 0;

    uint16_t ethernetHeaderLength;

    if (config.useVlanTag)
        ethernetHeaderLength = 18;
    else
        ethernetHeaderLength = 14;

    // --------------------------------------------------
    // Need at least Ethernet header + GOOSE header
    // --------------------------------------------------

    if (frameBufferSize < ethernetHeaderLength + 8)
        return result;

    // --------------------------------------------------
    // Destination MAC
    // --------------------------------------------------

    memcpy(
        frame,
        config.destinationMAC,
        6
    );

    // --------------------------------------------------
    // Source MAC
    // --------------------------------------------------

    memcpy(
        frame + 6,
        config.sourceMAC,
        6
    );

    uint16_t pos = 12;

    // --------------------------------------------------
    // Optional VLAN
    // --------------------------------------------------

    if (config.useVlanTag) {

        // TPID = 0x8100
        frame[pos++] = 0x81;
        frame[pos++] = 0x00;

        // TCI
        uint16_t tci =
            ((uint16_t)(config.vlanPriority & 0x07) << 13) |
            (config.vlanId & 0x0FFF);

        frame[pos++] = (tci >> 8) & 0xFF;
        frame[pos++] = tci & 0xFF;
    }

    // --------------------------------------------------
    // EtherType
    // --------------------------------------------------

    frame[pos++] = 0x88;
    frame[pos++] = 0xB8;

    // --------------------------------------------------
    // APPID
    // --------------------------------------------------

    frame[pos++] =
        (config.appId >> 8) & 0xFF;

    frame[pos++] =
        config.appId & 0xFF;

    // --------------------------------------------------
    // Remember GOOSE Length field
    // --------------------------------------------------

    uint16_t gooseLengthOffset = pos;

    // Placeholder
    frame[pos++] = 0x00;
    frame[pos++] = 0x08;

    // --------------------------------------------------
    // Reserved1
    // --------------------------------------------------

    uint16_t reserved1Offset = pos;

    frame[pos++] = 0x00;
    frame[pos++] = 0x00;

    // --------------------------------------------------
    // Reserved2
    // --------------------------------------------------

    frame[pos++] = 0x00;
    frame[pos++] = 0x00;

    // --------------------------------------------------
    // GOOSE PDU starts here
    // --------------------------------------------------

    uint16_t goosePduOffset = pos;

    uint16_t goosePduLength =
        createGOOSEPayload(
            frame + goosePduOffset,
            sqNum,
            algorithm
        );

    if (goosePduLength == 0)
        return result;

    pos += goosePduLength;

    // --------------------------------------------------
    // Fill result
    // --------------------------------------------------

    result.pduOffset = goosePduOffset;
    result.pduLength = goosePduLength;

    // At this point this is the frame without
    // authentication extension.
    result.frameLength = pos;

    // --------------------------------------------------
    // GOOSE Length
    //
    // Counts:
    //
    // APPID       2
    // Length      2
    // Reserved1   2
    // Reserved2   2
    // PDU         goosePduLength
    //
    // = 8 + PDU
    //
    // Authentication code will update this later.
    // --------------------------------------------------

    uint16_t gooseLength =
        8 + goosePduLength;

    frame[gooseLengthOffset] =
        (gooseLength >> 8) & 0xFF;

    frame[gooseLengthOffset + 1] =
        gooseLength & 0xFF;

    // --------------------------------------------------
    // No authentication extension yet.
    // Reserved1 remains zero.
    // --------------------------------------------------

    frame[reserved1Offset] = 0x00;
    frame[reserved1Offset + 1] = 0x00;

    return result;
}