#include "goose_auth.h"
#include "HMAC_SHA256_Auth.h"

#include <string.h>

// --------------------------------------------------
// GOOSE frame offsets
// --------------------------------------------------

#define GOOSE_ETHERTYPE_OFFSET 16
#define GOOSE_LENGTH_OFFSET 20
#define GOOSE_RESERVED1_OFFSET 22
#define GOOSE_PDU_OFFSET 26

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

    pos += writeBERLength(buffer + pos, length);

    if (length > 0)
        memcpy(buffer + pos, value, length);

    pos += length;

    return pos;
}

static uint16_t writeGOOSEInteger(uint8_t *buffer, uint8_t tag, uint32_t value)
{
    uint8_t temp[5];

    uint8_t length = 4;

    temp[0] = (value >> 24) & 0xFF;
    temp[1] = (value >> 16) & 0xFF;
    temp[2] = (value >> 8) & 0xFF;
    temp[3] = value & 0xFF;

    // Remove leading zeroes.
    uint8_t start = 0;

    while (start < 3 && temp[start] == 0)
        start++;

    length = 4 - start;

    // Positive ASN.1 INTEGER requires a leading 00
    // if the first value byte has bit 7 set.
    if (temp[start] & 0x80) {

        memmove(
            temp + start + 1,
            temp + start,
            length
        );

        temp[start] = 0x00;
        length++;
    }

    return writeTLV(buffer, tag, temp + start, length);
}

static uint16_t writeOctetString(uint8_t *buffer, uint8_t tag, const uint8_t *value, uint16_t length)
{
    return writeTLV(buffer, tag, value, length);
}

// --------------------------------------------------
// Build IEC 62351-6 authentication extension
//
// For HMAC-SHA256:
//
//   30
//      A4
//         8B Version
//         8C TimeCurrentKey
//         8D TimeNextKey
//         8E KeyID
//         8F AuthenticationValue
//
// AuthenticationValue is initially filled with zeros.
// It is replaced after calculating the HMAC.
// --------------------------------------------------

static uint16_t createAuthenticationExtension(uint8_t *extension, const GooseAuthConfig &config, uint16_t *authenticationValueOffset)
{
    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256)
        return 0;

    uint8_t authenticationPart[64];

    uint16_t a = 0;

    // Version
    a += writeGOOSEInteger(authenticationPart + a, 0x8B, 1);

    // TimeCurrentKey
    uint32_t timeCurrentKey = millis() / 1000;
    a += writeGOOSEInteger(authenticationPart + a, 0x8C, timeCurrentKey);

    // a += 0x8C;
    // a += 0x04;
    // a += (timeCurrentKey >> 24) & 0xFF;
    // a += (timeCurrentKey >> 16) & 0xFF;
    // a += (timeCurrentKey >> 8) & 0xFF;
    // a += timeCurrentKey & 0xFF;

    // TimeNextKey = 0
    a += writeGOOSEInteger(authenticationPart + a, 0x8D, 0);
    // a += 0x8D;
    // a += 0x01;
    // a += 0x00;

    // KeyID = AAAA
    const uint8_t keyID[] = {'A', 'A', 'A', 'A'};
    a += writeTLV(authenticationPart + a, 0x8E, keyID, 4);

    // AuthenticationValue
    authenticationPart[a++] = 0x8F;

    a += writeBERLength(authenticationPart + a, HMAC_SHA256_TAG_SIZE);

    uint16_t authenticationValueRelativeOffset = a;

    memset(authenticationPart + a, 0, HMAC_SHA256_TAG_SIZE);

    a += HMAC_SHA256_TAG_SIZE;

    // --------------------------------------------------
    // A4
    // --------------------------------------------------

    uint8_t authentication[70];

    uint16_t q = 0;

    authentication[q++] = 0xA4;

    q += writeBERLength(authentication + q, a);

    memcpy(authentication + q, authenticationPart, a);

    q += a;
    
    // TODO: is this correct here? To get the full 32 bytes of the Tag for HMAC?
    q += 1;

    // --------------------------------------------------
    // 30 Extension sequence
    // --------------------------------------------------

    uint16_t p = 0;

    extension[p++] = 0x30;

    p += writeBERLength(extension + p, q);

    uint16_t authenticationStart = p;

    memcpy(extension + p, authentication, q);

    // --------------------------------------------------
    // Calculate absolute position of AuthenticationValue
    // --------------------------------------------------

    *authenticationValueOffset =
        authenticationStart +
        2 +                         // A4 + its length
        authenticationValueRelativeOffset;

    p += q;

    return p;
}

// --------------------------------------------------
// Read BER length following a TLV
// --------------------------------------------------

static bool readBERLength(const uint8_t *buffer, uint16_t bufferSize, uint16_t offset, uint16_t *length, uint16_t *lengthBytes)
{
    if (offset >= bufferSize)
        return false;

    uint8_t first = buffer[offset];

    if ((first & 0x80) == 0) {

        *length = first;
        *lengthBytes = 1;

        return true;
    }

    uint8_t numberOfBytes = first & 0x7F;

    if (numberOfBytes == 0 || numberOfBytes > 2)
        return false;

    if (offset + 1 + numberOfBytes > bufferSize)
        return false;

    uint16_t value = 0;

    for (uint8_t i = 0; i < numberOfBytes; i++)
        value = (value << 8) | buffer[offset + 1 + i];

    *length = value;
    *lengthBytes = 1 + numberOfBytes;

    return true;
}

// --------------------------------------------------
// Add authentication
// --------------------------------------------------

GooseAuthResult addGooseAuthentication(uint8_t *frame, uint16_t frameLength, uint16_t frameBufferSize, const GooseAuthConfig &config)
{
    GooseAuthResult result;

    result.success = false;
    result.extensionOffset = 0;
    result.extensionLength = 0;
    result.authenticationValueOffset = 0;
    result.authenticationValueLength = 0;

    // --------------------------------------------------
    // NONE
    // --------------------------------------------------

    if (config.algorithm == GOOSE_AUTH_NONE) {

        frame[GOOSE_RESERVED1_OFFSET] = 0x00;
        frame[GOOSE_RESERVED1_OFFSET + 1] = 0x00;

        result.success = true;

        return result;
    }

    // --------------------------------------------------
    // Check algorithm
    // --------------------------------------------------

    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256)
        return result;

    // --------------------------------------------------
    // We expect the current frame to contain:
    //
    // Ethernet
    // VLAN
    // GOOSE header
    // 0x61 + BER length + GOOSE fields
    //
    // The extension will be appended at the end of the
    // current GOOSE PDU.
    // --------------------------------------------------

    if (frameLength < GOOSE_PDU_OFFSET + 2)
        return result;

    // --------------------------------------------------
    // Read current GOOSE PDU length
    //
    // frame[26] = 0x61
    // frame[27...] = BER length
    // --------------------------------------------------

    if (frame[GOOSE_PDU_OFFSET] != 0x61)
        return result;

    uint16_t pduLength = 0;
    uint16_t pduLengthBytes = 0;

    if (!readBERLength(frame, frameLength, GOOSE_PDU_OFFSET + 1, &pduLength, &pduLengthBytes))
        return result;

    uint16_t pduHeaderLength = 1 + pduLengthBytes;

    uint16_t oldPduTotalLength =
        pduHeaderLength + pduLength;

    uint16_t extensionOffset =
        GOOSE_PDU_OFFSET + oldPduTotalLength;

    // --------------------------------------------------
    // Build extension into temporary buffer.
    // --------------------------------------------------

    uint8_t extension[100];

    uint16_t authenticationValueRelativeOffset = 0;

    uint16_t extensionLength =
        createAuthenticationExtension(extension, config, &authenticationValueRelativeOffset);

    if (extensionLength == 0)
        return result;

    // --------------------------------------------------
    // Check buffer
    // --------------------------------------------------

    uint16_t newPduLength =
        pduLength + extensionLength;

    // We currently have a one-byte/0x81 BER length field.
    // Rebuilding the whole PDU header is safer than simply
    // modifying it.
    // --------------------------------------------------

    uint8_t newPduLengthBytes[3];

    uint16_t newPduLengthByteCount =
        writeBERLength(newPduLengthBytes, newPduLength);

    uint16_t newPduHeaderLength =
        1 + newPduLengthByteCount;

    uint16_t newFrameLength =
        GOOSE_PDU_OFFSET +
        newPduHeaderLength +
        newPduLength;

    if (newFrameLength > frameBufferSize)
        return result;

    // --------------------------------------------------
    // Move existing PDU contents if the BER length field
    // changes size.
    // --------------------------------------------------

    uint16_t oldContentOffset =
        GOOSE_PDU_OFFSET + pduHeaderLength;

    uint16_t newContentOffset =
        GOOSE_PDU_OFFSET + newPduHeaderLength;

    if (newContentOffset != oldContentOffset) {

        memmove(
            frame + newContentOffset,
            frame + oldContentOffset,
            pduLength
        );
    }

    // --------------------------------------------------
    // Rebuild 0x61 + BER length.
    // --------------------------------------------------

    frame[GOOSE_PDU_OFFSET] = 0x61;

    memcpy(
        frame + GOOSE_PDU_OFFSET + 1,
        newPduLengthBytes,
        newPduLengthByteCount
    );

    // --------------------------------------------------
    // New extension position.
    // --------------------------------------------------

    extensionOffset =
        newContentOffset + pduLength;

    memcpy(
        frame + extensionOffset,
        extension,
        extensionLength
    );

    // --------------------------------------------------
    // Update GOOSE Length.
    //
    // Length =
    // APPID + Length + Reserved1 + Reserved2 + PDU
    //
    // = 8 + PDU length
    // --------------------------------------------------

    uint16_t gooseLength =
        8 + newPduLength;

    frame[GOOSE_LENGTH_OFFSET] =
        (gooseLength >> 8) & 0xFF;

    frame[GOOSE_LENGTH_OFFSET + 1] =
        gooseLength & 0xFF;

    // --------------------------------------------------
    // Reserved 1 contains extension length + 2-byte
    // total-length offset, matching the supplied
    // libiec61850 implementation.
    // --------------------------------------------------

    uint16_t reserved1Value =
        extensionLength + 2;
        // extensionLength + 3;

    frame[GOOSE_RESERVED1_OFFSET] =
        (reserved1Value >> 8) & 0xFF;

    frame[GOOSE_RESERVED1_OFFSET + 1] =
        reserved1Value & 0xFF;

    // --------------------------------------------------
    // Authentication Value absolute offset.
    // --------------------------------------------------

    uint16_t authenticationValueOffset =
        extensionOffset +
        authenticationValueRelativeOffset;

    // --------------------------------------------------
    // The HMAC input is:
    //
    // frame[16] ... immediately before 0x8F value
    //
    // This matches:
    //
    // message = self->buffer + 16
    //
    // dataLength = ... up to KeyID.
    // --------------------------------------------------

    uint16_t authenticationInputLength =
    authenticationValueOffset - 2 - GOOSE_ETHERTYPE_OFFSET;

    // --------------------------------------------------
    // Calculate HMAC-SHA256.
    // --------------------------------------------------

    uint8_t tag[HMAC_SHA256_TAG_SIZE];

    if (!calculateHMACSHA256(
            frame + GOOSE_ETHERTYPE_OFFSET,
            authenticationInputLength,
            config.key,
            config.keyLength,
            tag)) {

        return result;
    }

    Serial.print("HMAC length = ");
    Serial.println(HMAC_SHA256_TAG_SIZE);

    for (uint16_t i = 0; i < HMAC_SHA256_TAG_SIZE; i++) {
        if (tag[i] < 0x10)
            Serial.print("0");

        Serial.print(tag[i], HEX);
        Serial.print(" ");
    }

    Serial.println();

    // --------------------------------------------------
    // Insert Authentication Value.
    // --------------------------------------------------

    memcpy(
        frame + authenticationValueOffset,
        tag,
        HMAC_SHA256_TAG_SIZE
    );

    Serial.println("HMAC in final frame:");

    for (uint16_t i = 0; i < HMAC_SHA256_TAG_SIZE; i++) {

        uint8_t value =
            frame[authenticationValueOffset + i];

        if (value < 0x10)
            Serial.print("0");

        Serial.print(value, HEX);
        Serial.print(" ");
    }

    Serial.println();

    // --------------------------------------------------
    // Final results
    // --------------------------------------------------

    result.success = true;

    result.extensionOffset = extensionOffset;
    result.extensionLength = extensionLength;

    result.authenticationValueOffset =
        authenticationValueOffset;

    result.authenticationValueLength =
        HMAC_SHA256_TAG_SIZE;

    return result;
}