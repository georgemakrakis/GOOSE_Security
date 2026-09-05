#include "1-goose_frame.h"

static bool readBERLength(const uint8_t *buffer, uint16_t bufferLength, uint16_t offset, uint16_t *length, uint16_t *lengthBytes)
{
    if (offset >= bufferLength)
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

    if (offset + 1 + numberOfBytes > bufferLength)
        return false;

    uint16_t value = 0;

    for (uint8_t i = 0; i < numberOfBytes; i++)
        value = (value << 8) | buffer[offset + 1 + i];

    *length = value;
    *lengthBytes = 1 + numberOfBytes;

    return true;
}

static bool readTLV(const uint8_t *buffer, uint16_t bufferLength, uint16_t offset, uint8_t *tag, uint16_t *valueOffset, uint16_t *valueLength, uint16_t *totalLength)
{
    if (offset >= bufferLength)
        return false;

    *tag = buffer[offset];

    uint16_t length = 0;
    uint16_t lengthBytes = 0;

    if (!readBERLength(buffer, bufferLength, offset + 1, &length, &lengthBytes))
        return false;

    uint16_t valueStart = offset + 1 + lengthBytes;

    if (valueStart + length > bufferLength)
        return false;

    *valueOffset = valueStart;
    *valueLength = length;
    *totalLength = 1 + lengthBytes + length;

    return true;
}

static uint32_t readGOOSEInteger(const uint8_t *buffer, uint16_t offset, uint16_t length)
{
    uint32_t value = 0;

    if (length > 4)
        length = 4;

    for (uint16_t i = 0; i < length; i++)
        value = (value << 8) | buffer[offset + i];

    return value;
}

bool parseGOOSEFrame(const uint8_t *frame, uint16_t frameLength, GOOSEFrame *goose, int useVlanTag)
{
    // To remove the leading 00 42 from the frame, 
    // possibly not consumed by w5500 in w5500.recv_data_processing(RAW_SOCKET, lengthBuffer, 2);
    
    frame = frame + 2;

    // Serial.println("Parsing GOOSE Frame");

    memset(goose, 0, sizeof(GOOSEFrame));

    if (frame == NULL || frameLength < GOOSE_PDU_OFFSET + 2)
        return false;

    // --------------------------------------------------
    // Ethernet / VLAN / GOOSE header
    // --------------------------------------------------

    // Serial.println("Frame len check done");

    if (useVlanTag == 0) {
        uint16_t etherType =
                ((uint16_t)frame[GOOSE_ETHERTYPE_OFFSET - 4] << 8) |
                frame[GOOSE_ETHERTYPE_OFFSET - 4 + 1];

        if (etherType != GOOSE_ETHERTYPE)
            return false;

        goose->appId =
            ((uint16_t)frame[GOOSE_APPID_OFFSET - 4] << 8) |
            frame[GOOSE_APPID_OFFSET - 4 + 1];

        goose->gooseLength =
            ((uint16_t)frame[GOOSE_LENGTH_OFFSET - 4] << 8) |
            frame[GOOSE_LENGTH_OFFSET - 4 + 1];
    }
    else {
        uint16_t etherType =
            ((uint16_t)frame[GOOSE_ETHERTYPE_OFFSET] << 8) |
            frame[GOOSE_ETHERTYPE_OFFSET + 1];

        if (etherType != GOOSE_ETHERTYPE)
            return false;

        goose->appId =
            ((uint16_t)frame[GOOSE_APPID_OFFSET] << 8) |
            frame[GOOSE_APPID_OFFSET + 1];

        goose->gooseLength =
            ((uint16_t)frame[GOOSE_LENGTH_OFFSET] << 8) |
            frame[GOOSE_LENGTH_OFFSET + 1];
    }

    // --------------------------------------------------
    // GOOSE PDU
    // --------------------------------------------------

    // Serial.println("GOOSE PDU");

    if (useVlanTag == 0) {
        goose->pduOffset = GOOSE_PDU_OFFSET - 4;
    }
    else {
        goose->pduOffset = GOOSE_PDU_OFFSET;
    }

    if (frame[goose->pduOffset] != GOOSE_PDU_TAG)
        return false;

    uint16_t pduLength = 0;
    uint16_t pduLengthBytes = 0;

    if (!readBERLength(frame, frameLength, goose->pduOffset + 1, &pduLength, &pduLengthBytes))
        return false;

    uint16_t pduContentOffset =
        goose->pduOffset + 1 + pduLengthBytes;

    if (pduContentOffset + pduLength > frameLength)
        return false;

    goose->pduLength =
        1 + pduLengthBytes + pduLength;

    // --------------------------------------------------
    // Parse GOOSE PDU fields
    // --------------------------------------------------

    // Serial.println("GOOSE PDU FIELDS");

    uint16_t pos = pduContentOffset;
    uint16_t pduEnd = pduContentOffset + pduLength;

    // Manually adding the Extension bytes?
    pduEnd += 56; 

    while (pos < pduEnd) {

        uint8_t tag;
        uint16_t valueOffset;
        uint16_t valueLength;
        uint16_t totalLength;

        if (!readTLV(frame, pduEnd, pos, &tag, &valueOffset, &valueLength, &totalLength)){
            Serial.println("NO TLV");
            return false;
        }

        // Serial.println("TLV !!!!!!!!!!!!!!!!");

        // --------------------------------------------------
        // stNum
        // --------------------------------------------------

        if (tag == 0x85) {
            goose->stNum =
                readGOOSEInteger(frame, valueOffset, valueLength);

            // Serial.println(goose->stNum);
        }

        // --------------------------------------------------
        // sqNum
        // --------------------------------------------------

        else if (tag == 0x86) {
            goose->sqNum =
                readGOOSEInteger(frame, valueOffset, valueLength);
            // Serial.println(goose->sqNum);
        }

        // --------------------------------------------------
        // numDatSetEntries
        // --------------------------------------------------

        else if (tag == 0x8A) {
            goose->numDatSetEntries =
                readGOOSEInteger(frame, valueOffset, valueLength);
            // Serial.println(goose->numDatSetEntries);
        }

        // --------------------------------------------------
        // allData
        // --------------------------------------------------

        

        else if (tag == GOOSE_ALLDATA_TAG) {

            goose->allDataOffset = valueOffset;
            goose->allDataLength = valueLength;

            // The AuthenticationValue extension should
            // immediately follow allData.
            uint16_t nextOffset = valueOffset + valueLength;
            
            // Serial.print("NEXT OFFSET, PDU_END: ");
            // Serial.print(nextOffset);
            // Serial.print(',');
            // Serial.println(pduEnd);
        }
        else if (tag == GOOSE_AUTH_SEQUENCE_TAG) {

            // Serial.print("NEXT TAG:");
            // Serial.println(tag);

            goose->hasAuthentication = true;
            goose->extensionOffset = pos;
            goose->extensionLength = totalLength;

            // Search inside the extension for A4.
            uint16_t authPos = valueOffset;
            uint16_t authEnd = valueOffset + valueLength;

            while (authPos < authEnd) {

                uint8_t authTag;
                uint16_t authValueOffset;
                uint16_t authValueLength;
                uint16_t authTotalLength;

                if (!readTLV(frame, authEnd, authPos, &authTag, &authValueOffset, &authValueLength, &authTotalLength))
                    return false;

                if (authTag == GOOSE_AUTH_VALUE_TAG) {

                    // Search inside AuthenticationValue.
                    uint16_t avPos = authValueOffset;
                    uint16_t avEnd = authValueOffset + authValueLength;

                    while (avPos < avEnd) {

                        uint8_t avTag;
                        uint16_t avValueOffset;
                        uint16_t avValueLength;
                        uint16_t avTotalLength;

                        if (!readTLV(frame, avEnd, avPos, &avTag, &avValueOffset, &avValueLength, &avTotalLength))
                            return false;

                        if (avTag == GOOSE_AUTH_TAG) {

                            goose->authenticationValueOffset =
                                avValueOffset;

                            goose->authenticationValueLength =
                                avValueLength;

                            break;
                        }

                        avPos += avTotalLength;
                    }
                }

                authPos += authTotalLength;
            }

            // Serial.println("Done Auth Part");
        }

        pos += totalLength;
    }

    goose->frame = frame;
    goose->frameLength = frameLength;

    // Serial.print("allDataLen:");
    // Serial.println(goose->allDataLength);

    return goose->allDataLength > 0;
}

bool printGOOSEFrame(const GOOSEFrame &goose)
{
    Serial.println();
    Serial.println("========== GOOSE ==========");

    Serial.print("APPID: 0x");
    Serial.println(goose.appId, HEX);

    Serial.print("GOOSE length: ");
    Serial.println(goose.gooseLength);

    Serial.print("stNum: ");
    Serial.println(goose.stNum);

    Serial.print("sqNum: ");
    Serial.println(goose.sqNum);

    Serial.print("numDatSetEntries: ");
    Serial.println(goose.numDatSetEntries);

    Serial.print("allData length: ");
    Serial.println(goose.allDataLength);

    Serial.println("allData:");

    uint16_t pos = goose.allDataOffset;
    uint16_t end = goose.allDataOffset + goose.allDataLength;

    while (pos < end) {

        uint8_t tag;
        uint16_t valueOffset;
        uint16_t valueLength;
        uint16_t totalLength;

        if (!readTLV(goose.frame, end, pos, &tag, &valueOffset, &valueLength, &totalLength))
            return false;

        Serial.print("  Tag 0x");

        if (tag < 0x10)
            Serial.print("0");

        Serial.print(tag, HEX);

        Serial.print(" length=");
        Serial.println(valueLength);

        // INTEGER
        if (tag == 0x85) {

            uint32_t value =
                readGOOSEInteger(
                    goose.frame,
                    valueOffset,
                    valueLength
                );

            Serial.print("    INTEGER = ");
            Serial.println(value);
        }

        // BinaryTime
        else if (tag == 0x91) {

            Serial.print("    BinaryTime = ");

            for (uint16_t i = 0; i < valueLength; i++) {

                if (goose.frame[valueOffset + i] < 0x10)
                    Serial.print("0");

                Serial.print(
                    goose.frame[valueOffset + i],
                    HEX
                );

                Serial.print(" ");
            }

            Serial.println();
        }

        else {

            Serial.print("    Value = ");

            for (uint16_t i = 0; i < valueLength; i++) {

                if (goose.frame[valueOffset + i] < 0x10)
                    Serial.print("0");

                Serial.print(
                    goose.frame[valueOffset + i],
                    HEX
                );

                Serial.print(" ");
            }

            Serial.println();
        }

        pos += totalLength;
    }

    Serial.print("Authentication: ");

    if (goose.hasAuthentication)
        Serial.println("present");
    else
        Serial.println("none");

    if (goose.hasAuthentication) {

        Serial.print("AuthenticationValue length: ");
        Serial.println(goose.authenticationValueLength);

        Serial.print("AuthenticationValue: ");

        for (uint16_t i = 0; i < goose.authenticationValueLength; i++) {

            if (goose.frame[goose.authenticationValueOffset + i] < 0x10)
                Serial.print("0");

            Serial.print(
                goose.frame[goose.authenticationValueOffset + i],
                HEX
            );

            Serial.print(" ");
        }

        Serial.println();
    }

    Serial.println("===========================");
    Serial.println();

    return true;
}