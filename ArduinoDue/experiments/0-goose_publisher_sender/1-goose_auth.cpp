#include "1-goose_auth.h"
#include "1-HMAC_SHA256_Auth.h"
#include "1-Blake2b_Auth.h"
#include "1-Blake2s_Auth.h"
#include "1-Ascon_Auth.h"

#include <string.h>

// --------------------------------------------------
// BER helpers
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

    pos += writeBERLength(
        buffer + pos,
        length
    );

    if (length > 0)
        memcpy(
            buffer + pos,
            value,
            length
        );

    pos += length;

    return pos;
}

// --------------------------------------------------
// ASN.1 INTEGER
// --------------------------------------------------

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

    // Positive ASN.1 INTEGER requires leading 00
    // when MSB of first value byte is set.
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
// Build HMAC-SHA256 authentication extension
//
// Returns the complete extension length.
//
// HMAC extension:
//
// 30
//    A4
//       8B Version
//       8C TimeCurrentKey
//       8D TimeNextKey
//       8E KeyID
//       8F AuthenticationValue
//
// The AuthenticationValue is initially zero.
// --------------------------------------------------

static uint16_t createAuthenticationExtension(uint8_t *extension, const GooseAuthConfig &config, uint16_t *authenticationValueOffset)
{
    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256 && 
            config.algorithm != GOOSE_AUTH_BLAKE2b && 
            config.algorithm != GOOSE_AUTH_BLAKE2s && 
            config.algorithm != GOOSE_AUTH_ASCON) {
        
        Serial.println("ISSUE WITH NON-COMPATIBLE ALGO");
        return 0;
    }

    uint8_t tagSize = 0;

    uint8_t authenticationPart[64];

    uint16_t a = 0;

    // --------------------------------------------------
    // Version = 1
    // --------------------------------------------------

    a += writeGOOSEInteger(
        authenticationPart + a,
        0x8B,
        1
    );

    // --------------------------------------------------
    // TimeCurrentKey
    //
    // For now use milliseconds since boot / 1000.
    // --------------------------------------------------

    uint32_t timeCurrentKey =
        millis() / 1000;

    a += writeGOOSEInteger(
        authenticationPart + a,
        0x8C,
        timeCurrentKey
    );

    // --------------------------------------------------
    // TimeNextKey = 0
    // --------------------------------------------------

    a += writeGOOSEInteger(
        authenticationPart + a,
        0x8D,
        0
    );

    // --------------------------------------------------
    // KeyID = "AAAA"
    // --------------------------------------------------

    const uint8_t keyID[] = {
        'A', 'A', 'A', 'A'
    };

    a += writeTLV(
        authenticationPart + a,
        0x8E,
        keyID,
        4
    );

    // --------------------------------------------------
    // AuthenticationValue
    //
    // 8F 20 <32 bytes>
    // --------------------------------------------------
    switch (config.algorithm)
    {
        case  GOOSE_AUTH_HMAC_SHA256:
            tagSize = HMAC_SHA256_TAG_SIZE;
            break;
        case  GOOSE_AUTH_BLAKE2b:
            tagSize = BLAKE2B_AUTH_TAG_SIZE;
            break;
        case  GOOSE_AUTH_BLAKE2s:
        tagSize = BLAKE2S_AUTH_TAG_SIZE;
            break;
        case  GOOSE_AUTH_ASCON:
            tagSize = ASCON_AUTH_TAG_SIZE;
            break;
        default:
            break;
    }

    authenticationPart[a++] = 0x8F;

    a += writeBERLength(
        authenticationPart + a,
        tagSize
    );

    uint16_t valueOffset = a;

    memset(
        authenticationPart + a,
        0,
        tagSize
    );

    a += tagSize;

    // --------------------------------------------------
    // A4 Authentication
    // --------------------------------------------------

    uint8_t authentication[64];

    uint16_t q = 0;

    authentication[q++] = 0xA4;

    q += writeBERLength(
        authentication + q,
        a
    );

    memcpy(
        authentication + q,
        authenticationPart,
        a
    );

    q += a;

    // --------------------------------------------------
    // 30 Extension sequence
    // --------------------------------------------------

    uint16_t p = 0;

    extension[p++] = 0x30;

    p += writeBERLength(
        extension + p,
        q
    );

    uint16_t authenticationStart = p;

    memcpy(
        extension + p,
        authentication,
        q
    );

    p += q;

    // --------------------------------------------------
    // Absolute position of AuthenticationValue
    // relative to beginning of extension.
    //
    // extension
    //   30
    //   length
    //   A4
    //   length
    //   authenticationPart
    //                ^
    //                valueOffset
    // --------------------------------------------------

    uint16_t authenticationLengthBytes;

    if (q < 128)
        authenticationLengthBytes = 1;
    else if (q <= 0xFF)
        authenticationLengthBytes = 2;
    else
        authenticationLengthBytes = 3;

    (void)authenticationLengthBytes;

    *authenticationValueOffset =
        authenticationStart +
        2 +
        valueOffset;

    return p;
}

// --------------------------------------------------
// Add authentication
//
// IMPORTANT:
//
// The 0x61 BER length is deliberately NOT modified.
//
// The extension is outside the 0x61 PDU length,
// just as in the libiec61850 publisher implementation.
// --------------------------------------------------

GooseAuthResult addGooseAuthentication(uint8_t *frame, uint16_t frameLength, uint16_t frameBufferSize, const GooseAuthConfig &config, int useVlanTag)
{
    GooseAuthResult result;

    result.success = false;
    result.extensionOffset = 0;
    result.extensionLength = 0;
    result.authenticationValueOffset = 0;
    result.authenticationValueLength = 0;

    // --------------------------------------------------
    // Select offsets
    // --------------------------------------------------

    uint16_t gooseEthertypeOffset;
    uint16_t gooseLengthOffset;
    uint16_t gooseReserved1Offset;
    uint16_t goosePduOffset;

    if (useVlanTag) {

        gooseEthertypeOffset = GOOSE_ETHERTYPE_OFFSET_VLAN;

        gooseLengthOffset = GOOSE_LENGTH_OFFSET_VLAN ;

        gooseReserved1Offset = GOOSE_RESERVED1_OFFSET_VLAN;

        goosePduOffset = GOOSE_PDU_OFFSET_VLAN;
    }
    else {

        gooseEthertypeOffset = GOOSE_ETHERTYPE_OFFSET_NOVLAN;

        gooseLengthOffset = GOOSE_LENGTH_OFFSET_NOVLAN;

        gooseReserved1Offset = GOOSE_RESERVED1_OFFSET_NOVLAN;

        goosePduOffset =GOOSE_PDU_OFFSET_NOVLAN;
    }

    // --------------------------------------------------
    // NONE
    // --------------------------------------------------

    if (config.algorithm == GOOSE_AUTH_NONE) {

        frame[gooseReserved1Offset] = 0x00;
        frame[gooseReserved1Offset + 1] = 0x00;

        result.success = true;

        return result;
    }

    // --------------------------------------------------
    // None of the defined
    // --------------------------------------------------

    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256 && 
            config.algorithm != GOOSE_AUTH_BLAKE2b && 
            config.algorithm != GOOSE_AUTH_BLAKE2s && 
            config.algorithm != GOOSE_AUTH_ASCON) {
        return result;
    }

    // --------------------------------------------------
    // Check frame
    // --------------------------------------------------

    if (frameLength < goosePduOffset + 2)
        return result;

    if (frame[goosePduOffset] != 0x61)
        return result;

    // --------------------------------------------------
    // Read the existing 0x61 BER length.
    //
    // IMPORTANT:
    // We use this only to find where the extension
    // begins. We DO NOT modify this length.
    // --------------------------------------------------

    uint16_t pduLength = 0;
    uint16_t pduLengthBytes = 0;

    // Local BER reader
    uint8_t first = frame[goosePduOffset + 1];

    if ((first & 0x80) == 0) {

        pduLength = first;
        pduLengthBytes = 1;
    }
    else {

        uint8_t count = first & 0x7F;

        if (count == 0 || count > 2)
            return result;

        uint16_t value = 0;

        for (uint8_t i = 0; i < count; i++) {

            value =
                (value << 8) |
                frame[goosePduOffset + 2 + i];
        }

        pduLength = value;
        pduLengthBytes = 1 + count;
    }

    // --------------------------------------------------
    // Position immediately after the existing PDU
    //
    // 61
    // length
    // PDU content
    //              ^
    //              extension starts here
    // --------------------------------------------------

    uint16_t extensionOffset =
        goosePduOffset +
        1 +
        pduLengthBytes +
        pduLength;

    // --------------------------------------------------
    // Build extension
    // --------------------------------------------------

    uint8_t extension[64];

    uint16_t authenticationValueRelativeOffset = 0;

    uint16_t extensionLength =
        createAuthenticationExtension(
            extension,
            config,
            &authenticationValueRelativeOffset
        );

    if (extensionLength == 0)
        return result;

    // --------------------------------------------------
    // Check buffer
    // --------------------------------------------------

    uint16_t newFrameLength =
        extensionOffset +
        extensionLength;

    if (newFrameLength > frameBufferSize)
        return result;

    // --------------------------------------------------
    // Copy extension
    // --------------------------------------------------

    memcpy(
        frame + extensionOffset,
        extension,
        extensionLength
    );

    // --------------------------------------------------
    // Authentication value absolute offset
    // --------------------------------------------------

    uint16_t authenticationValueOffset =
        extensionOffset +
        authenticationValueRelativeOffset;

    // --------------------------------------------------
    // GOOSE length
    //
    // GOOSE length includes:
    //
    // APPID
    // Length
    // Reserved1
    // Reserved2
    // PDU
    // Extension
    //
    // = 8 + PDU + Extension
    // --------------------------------------------------

    uint16_t gooseLength =
        8 +
        (1 + pduLengthBytes + pduLength) +
        extensionLength;

    frame[gooseLengthOffset] =
        (gooseLength >> 8) & 0xFF;

    frame[gooseLengthOffset + 1] =
        gooseLength & 0xFF;

    // --------------------------------------------------
    // Reserved1
    //
    // libiec61850 uses:
    //
    // extensionLength + totalLengthOffset
    //
    // where totalLengthOffset = 2.
    // --------------------------------------------------

    uint16_t totalLengthOffset = 2;

    uint16_t reserved1Value =
        extensionLength +
        totalLengthOffset;

    frame[gooseReserved1Offset] =
        (reserved1Value >> 8) & 0xFF;

    frame[gooseReserved1Offset + 1] =
        reserved1Value & 0xFF;

    // --------------------------------------------------
    // HMAC input
    //
    // Starts at EtherType.
    //
    // Ends immediately BEFORE:
    //
    //     8F 20
    //
    // Therefore 8F + length are not authenticated.
    // --------------------------------------------------

    uint16_t authenticationInputOffset =
        gooseEthertypeOffset;

    uint16_t authenticationInputLength =
        authenticationValueOffset -
        authenticationInputOffset -
        2;

    if (authenticationInputLength == 0)
        return result;

    // --------------------------------------------------
    // Calculate HMAC
    // --------------------------------------------------
    uint8_t tagSize = 0;

    switch (config.algorithm)
    {
        case  GOOSE_AUTH_HMAC_SHA256:
            tagSize = HMAC_SHA256_TAG_SIZE;
            break;
        case  GOOSE_AUTH_BLAKE2b:
            tagSize = BLAKE2B_AUTH_TAG_SIZE;
            break;
        case  GOOSE_AUTH_BLAKE2s:
        tagSize = BLAKE2S_AUTH_TAG_SIZE;
            break;
        case  GOOSE_AUTH_ASCON:
            tagSize = ASCON_AUTH_TAG_SIZE;
            break;
        default:
            break;
    }

    uint8_t tag[tagSize];

    if (config.algorithm == GOOSE_AUTH_HMAC_SHA256){
        if (!calculateHMACSHA256(
                frame + authenticationInputOffset,
                authenticationInputLength,
                config.key,
                config.keyLength,
                tag)) {

            return result;
        }
    }
    else if (config.algorithm == GOOSE_AUTH_BLAKE2b){
        calculateBLAKE2b(
                frame + authenticationInputOffset,
                authenticationInputLength,
                config.key,
                config.keyLength,
                tag);
        // TODO: what to do here to account for failure in tag calculation? Change to bool?
    }
    else if (config.algorithm == GOOSE_AUTH_BLAKE2s){
        calculateBLAKE2s(
                frame + authenticationInputOffset,
                authenticationInputLength,
                config.key,
                config.keyLength,
                tag);
        // TODO: what to do here to account for failure in tag calculation? Change to bool?
    }
    else if (config.algorithm == GOOSE_AUTH_ASCON){
        if (calculateASCON (frame + authenticationInputOffset, authenticationInputLength, config.key, tag) == 1){
            return result;
       }
    }

    // --------------------------------------------------
    // Insert HMAC
    // --------------------------------------------------

    memcpy(
        frame + authenticationValueOffset,
        tag,
        tagSize
    );

    // --------------------------------------------------
    // Result
    // --------------------------------------------------

    result.success = true;

    result.extensionOffset =
        extensionOffset;

    result.extensionLength =
        extensionLength;

    result.authenticationValueOffset =
        authenticationValueOffset;

    result.authenticationValueLength =
        tagSize;

    return result;
}