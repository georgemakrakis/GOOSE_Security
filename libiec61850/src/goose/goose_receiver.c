/*
 *  goose_receiver.c
 *
 *  Copyright 2014-2022 Michael Zillgith
 *
 *  This file is part of libIEC61850.
 *
 *  libIEC61850 is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  libIEC61850 is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with libIEC61850.  If not, see <http://www.gnu.org/licenses/>.
 *
 *  See COPYING file for the complete license text.
 */

#include "libiec61850_platform_includes.h"

#include "stack_config.h"
#include "goose_subscriber.h"
#include "hal_ethernet.h"
#include "hal_thread.h"

#include "ber_decode.h"

#include "mms_value.h"
#include "mms_value_internal.h"
#include "linked_list.h"

#include "goose_receiver.h"
#include "goose_receiver_internal.h"

#include <sodium.h>
#include <time.h>
#include <blake2.h>
#include "api.h"  // Include the correct API header for Ascon-MAC
// #include "ascon_wrapper.h"
#include "crypto_auth.h"

#include "crypto_aead.h" // crypto_aead_encrypt

// Defining those ourselves for ASCON-AEAD
#define ASCON_KEY_SIZE    16
#define ASCON_NONCE_SIZE  16
#define ASCON_TAG_SIZE    16

#ifndef DEBUG_GOOSE_SUBSCRIBER
#define DEBUG_GOOSE_SUBSCRIBER 0
#endif

#define ETH_BUFFER_LENGTH 1518

#define ETH_P_GOOSE 0x88b8

struct sGooseReceiver
{
    bool running;
    bool stop;
    char* interfaceId;
    uint8_t* buffer;
    EthernetSocket ethSocket;
    LinkedList subscriberList;
    
    int useVlanTag;

    char* cryptoAlgo;
    char filename[70];
#if (CONFIG_MMS_THREADLESS_STACK == 0)
    Thread thread;
#endif
};

GooseReceiver
GooseReceiver_createEx(uint8_t* buffer)
{
    GooseReceiver self = (GooseReceiver) GLOBAL_MALLOC(sizeof(struct sGooseReceiver));

    if (self != NULL) {
        self->running = false;
        self->stop = false;
        self->interfaceId = NULL;
        self->buffer = buffer;
        self->ethSocket = NULL;
        self->subscriberList = LinkedList_create();

        self->cryptoAlgo = NULL;

#if (CONFIG_MMS_THREADLESS_STACK == 0)
        self->thread = NULL;
#endif
    }

    return self;
}

GooseReceiver
GooseReceiver_create()
{
    GooseReceiver self = GooseReceiver_createEx(NULL);

    if (self) {
        self->buffer = (uint8_t*) GLOBAL_MALLOC(ETH_BUFFER_LENGTH);
    }

    return self;
}

void
GooseReceiver_addSubscriber(GooseReceiver self, GooseSubscriber subscriber)
{
    LinkedList_add(self->subscriberList, (void*) subscriber);
}

void
GooseReceiver_removeSubscriber(GooseReceiver self, GooseSubscriber subscriber)
{
    LinkedList_remove(self->subscriberList, (void*) subscriber);
}

void
GooseReceiver_setInterfaceId(GooseReceiver self, const char* interfaceId)
{
    if (self->interfaceId != NULL)
        GLOBAL_FREEMEM(self->interfaceId);

    self->interfaceId = StringUtils_copyString(interfaceId);
}

const char*
GooseReceiver_getInterfaceId(GooseReceiver self)
{
    if (self->interfaceId)
        return self->interfaceId;
    else
        return CONFIG_ETHERNET_INTERFACE_ID;
}

void
GooseReceiver_setVlanUsage(GooseReceiver self, int useVlanTag)
{
    self->useVlanTag = useVlanTag;
}

int
GooseReceiver_getVlanUsage(GooseReceiver self)
{
    return self->useVlanTag;
}

void
GooseReceiver_setCryptoAlgo(GooseReceiver self, const char* cryptoAlgo)
{
    if (self->cryptoAlgo != NULL)
        GLOBAL_FREEMEM(self->cryptoAlgo);

    self->cryptoAlgo = StringUtils_copyString(cryptoAlgo);
}

const char*
GooseReceiver_getCryptoAlgo(GooseReceiver self)
{
    if (self->cryptoAlgo)
        return self->cryptoAlgo;
    else
        return "hmac";
}

void 
GooseReceiver_setLogFile(GooseReceiver self, int dataSetEntries){
    // Get current timestamp for the filename
    time_t now;
    time(&now);
    struct tm *tm_info = localtime(&now);
    char timestamp[20];
    strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", tm_info);

    // Create the filename with prefix and timestamp
    snprintf(self->filename, sizeof(self->filename), "results/receiver_%s_%d_%s.csv", GooseReceiver_getCryptoAlgo(self), dataSetEntries, timestamp);

    FILE *file = fopen(self->filename, "a");
    if (file == NULL) {
        perror("Error opening file");
    } else {
        fprintf(file, "processing_time_msec,timestamp_receiver_usec_epoch\n");
        fclose(file);
    }
}


static void
createNewStringFromBufferElement(MmsValue* value, uint8_t* bufferSrc, int elementLength)
{
    value->value.visibleString.buf = (char*) GLOBAL_MALLOC(elementLength + 1);
    memcpy(value->value.visibleString.buf, bufferSrc, elementLength);
    value->value.visibleString.buf[elementLength] = 0;
    value->value.visibleString.size = elementLength;
}

static GooseParseError
parseAllData(uint8_t* buffer, int allDataLength, MmsValue* dataSetValues)
{
    int bufPos = 0;
    int elementLength = 0;

    int elementIndex = 0;

    int maxIndex = MmsValue_getArraySize(dataSetValues) - 1;
    GooseParseError pe = GOOSE_PARSE_ERROR_NO_ERROR;
    uint8_t tag;

    while (bufPos < allDataLength) {
        tag = buffer[bufPos++];

        if (elementIndex > maxIndex) {
            pe = GOOSE_PARSE_ERROR_OVERFLOW;
            break; /* from while */
        }

        MmsValue* value = MmsValue_getElement(dataSetValues, elementIndex);

        if (value == NULL) {
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: type mismatch (element %i not found)\n", elementIndex);
            return GOOSE_PARSE_ERROR_TYPE_MISMATCH;
        }

        bufPos = BerDecoder_decodeLength(buffer, &elementLength, bufPos, allDataLength);
        if (bufPos < 0) {
            pe = GOOSE_PARSE_ERROR_TAGDECODE;
            break; /* from while */
        }

        switch (tag)
        {
        case 0x80: /* reserved for access result */
            if (DEBUG_GOOSE_SUBSCRIBER)
              printf("GOOSE_SUBSCRIBER:    found reserved value (tag 0x80)!\n");
            break;

        case 0xa1: /* array */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found array\n");
            if (MmsValue_getType(value) == MMS_ARRAY) {
                if (parseAllData(buffer + bufPos, elementLength, value) != GOOSE_PARSE_ERROR_NO_ERROR)
                    pe = GOOSE_PARSE_ERROR_SUBLEVEL;
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0xa2: /* structure */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found structure\n");
            if (MmsValue_getType(value) == MMS_STRUCTURE) {
                if (parseAllData(buffer + bufPos, elementLength, value) != GOOSE_PARSE_ERROR_NO_ERROR)
                    pe = GOOSE_PARSE_ERROR_SUBLEVEL;
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x83: /* boolean */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found boolean\n");

            if (MmsValue_getType(value) == MMS_BOOLEAN) {
                MmsValue_setBoolean(value, BerDecoder_decodeBoolean(buffer, elementLength, bufPos));
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }

            break;

        case 0x84: /* BIT STRING */
            if (MmsValue_getType(value) == MMS_BIT_STRING) {
                int padding = buffer[bufPos];

                if (padding > 7) {
                    if (DEBUG_GOOSE_SUBSCRIBER)
                        printf("GOOSE_SUBSCRIBER:      invalid bit-string (padding not plausible)\n");

                    pe = GOOSE_PARSE_ERROR_INVALID_PADDING;
                }
                else {
                    int bitStringLength = (8 * (elementLength - 1)) - padding;
                    if (bitStringLength == value->value.bitString.size) {
                        memcpy(value->value.bitString.buf, buffer + bufPos + 1,
                                elementLength - 1);
                    }
                    else {
                        pe = GOOSE_PARSE_ERROR_LENGTH_MISMATCH;
                    }
                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x85: /* integer */
            if (MmsValue_getType(value) == MMS_INTEGER) {
                if (elementLength <= value->value.integer->maxSize) {
                    value->value.integer->size = elementLength;
                    memcpy(value->value.integer->octets, buffer + bufPos, elementLength);
                }
                else {
                    pe = GOOSE_PARSE_ERROR_LENGTH_MISMATCH;
                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x86: /* unsigned integer */
            if (MmsValue_getType(value) == MMS_UNSIGNED) {
                if (elementLength <= value->value.integer->maxSize) {
                    value->value.integer->size = elementLength;
                    memcpy(value->value.integer->octets, buffer + bufPos, elementLength);
                }
                else {
                    pe = GOOSE_PARSE_ERROR_LENGTH_MISMATCH;
                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x87: /* Float */
            if (MmsValue_getType(value) == MMS_FLOAT) {
                if (elementLength == 9) {
                    MmsValue_setDouble(value, BerDecoder_decodeDouble(buffer, bufPos));
                }
                else if (elementLength == 5) {
                    MmsValue_setFloat(value, BerDecoder_decodeFloat(buffer, bufPos));
                }
                else {
                    pe = GOOSE_PARSE_ERROR_LENGTH_MISMATCH;
                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x89: /* octet string */
            if (MmsValue_getType(value) == MMS_OCTET_STRING) {
                if (elementLength <= abs(value->value.octetString.maxSize)) {
                    value->value.octetString.size = elementLength;
                    memcpy(value->value.octetString.buf, buffer + bufPos, elementLength);
                }
                else {
                    uint8_t* newBuf = (uint8_t*)GLOBAL_MALLOC(elementLength);

                    if (newBuf) {
                        memcpy(newBuf, buffer + bufPos, elementLength);

                        uint8_t* oldBuf = value->value.octetString.buf;

                        value->value.octetString.buf = newBuf;
                        value->value.octetString.maxSize = -elementLength;
                        value->value.octetString.size = elementLength;

                        GLOBAL_FREEMEM(oldBuf);
                    }

                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x8a: /* visible string */
            if (MmsValue_getType(value) == MMS_VISIBLE_STRING) {

                if (value->value.visibleString.buf != NULL) {
                    if ((int32_t) value->value.visibleString.size >= elementLength) {
                        memcpy(value->value.visibleString.buf, buffer + bufPos, elementLength);
                        value->value.visibleString.buf[elementLength] = 0;
                    }
                    else {
                        GLOBAL_FREEMEM(value->value.visibleString.buf);

                        createNewStringFromBufferElement(value, buffer + bufPos, elementLength);
                    }
                }
                else
                    createNewStringFromBufferElement(value, buffer + bufPos, elementLength);

            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x8c: /* binary time */
            if (MmsValue_getType(value) == MMS_BINARY_TIME) {
                if ((elementLength == 4) || (elementLength == 6)) {
                    memcpy(value->value.binaryTime.buf, buffer + bufPos, elementLength);
                }
            }
            else {
                pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
            }
            break;

        case 0x91: /* Utctime */
            if (elementLength == 8) {
                if (MmsValue_getType(value) == MMS_UTC_TIME) {
                    MmsValue_setUtcTimeByBuffer(value, buffer + bufPos);
                }
                else {
                  pe = GOOSE_PARSE_ERROR_TYPE_MISMATCH;
                }
            }
            else {
              pe = GOOSE_PARSE_ERROR_LENGTH_MISMATCH;
            }
            break;

        default:
            pe = GOOSE_PARSE_ERROR_UNKNOWN_TAG;
            break;
        }

        if (pe != GOOSE_PARSE_ERROR_NO_ERROR) {
            break; /* from while */
        }

        bufPos += elementLength;

        elementIndex++;
    }

    if (elementIndex <= maxIndex) {
        if (pe == GOOSE_PARSE_ERROR_NO_ERROR) {
            pe = GOOSE_PARSE_ERROR_UNDERFLOW;
        }
    }

    if (DEBUG_GOOSE_SUBSCRIBER) {
        switch (pe) {
            case GOOSE_PARSE_ERROR_UNKNOWN_TAG:
                printf("GOOSE_SUBSCRIBER: Found unkown tag %02x!\n", tag);
                break;
            case GOOSE_PARSE_ERROR_TAGDECODE:
                printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
                break;
            case GOOSE_PARSE_ERROR_SUBLEVEL:
                /* already printed at sublevel */
                break;
            case GOOSE_PARSE_ERROR_OVERFLOW:
                printf("GOOSE_SUBSCRIBER: Malformed message: too many elements!\n");
                break;
            case GOOSE_PARSE_ERROR_UNDERFLOW:
                printf("GOOSE_SUBSCRIBER: Malformed message: too few elements!\n");
                break;
            case GOOSE_PARSE_ERROR_TYPE_MISMATCH:
                printf("GOOSE_SUBSCRIBER: Message contains value of wrong type!\n");
                break;
            case GOOSE_PARSE_ERROR_LENGTH_MISMATCH:
                printf("GOOSE_SUBSCRIBER: Message contains value of wrong length!\n");
                break;
            case GOOSE_PARSE_ERROR_INVALID_PADDING:
                printf("GOOSE_SUBSCRIBER: Malformed message: invalid padding!\n");
            default:
                break;
        }
    }

    return pe;
}

static MmsValue*
parseAllDataUnknownValue(GooseSubscriber self, uint8_t* buffer, int allDataLength, bool isStructure)
{
    int bufPos = 0;
    int elementLength = 0;

    int elementIndex = 0;

    MmsValue* dataSetValues = NULL;

    while (bufPos < allDataLength) {
        uint8_t tag = buffer[bufPos++];

        bufPos = BerDecoder_decodeLength(buffer, &elementLength, bufPos, allDataLength);
        if (bufPos < 0) {
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
            return 0;
        }

        switch (tag)
        {
        case 0x80: /* reserved for access result */
            break;
        case 0xa1: /* array */
            break;
        case 0xa2: /* structure */
            break;
        case 0x83: /* boolean */
            break;
        case 0x84: /* BIT STRING */
            break;
        case 0x85: /* integer */
            break;
        case 0x86: /* unsigned integer */
            break;
        case 0x87: /* Float */
            break;
        case 0x89: /* octet string */
            break;
        case 0x8a: /* visible string */
            break;
        case 0x8c: /* binary time */
            break;
        case 0x91: /* Utctime */
            break;
        default:
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found unknown tag %02x\n", tag);
            goto exit_with_error;
        }

        bufPos += elementLength;

        elementIndex++;
    }

    if (isStructure)
        dataSetValues = MmsValue_createEmptyStructure(elementIndex);
    else
        dataSetValues = MmsValue_createEmptyArray(elementIndex);

    elementIndex = 0;
    bufPos = 0;

    while (bufPos < allDataLength) {
        uint8_t tag = buffer[bufPos++];

        bufPos = BerDecoder_decodeLength(buffer, &elementLength, bufPos, allDataLength);
        if (bufPos < 0) {
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
            return 0;
        }

        MmsValue* value = NULL;

        switch (tag)
        {
        case 0xa1: /* array */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found array\n");

            value = parseAllDataUnknownValue(self, buffer + bufPos, elementLength, false);

            if (value == NULL)
                goto exit_with_error;

            break;

        case 0xa2: /* structure */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found structure\n");

            value = parseAllDataUnknownValue(self, buffer + bufPos, elementLength, true);

            if (value == NULL)
                goto exit_with_error;

            break;

        case 0x83: /* boolean */
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found boolean\n");

            if (elementLength > 0) {
                value = MmsValue_newBoolean(BerDecoder_decodeBoolean(buffer, elementLength, bufPos));
            }
            else {
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER: invalid length for boolean\n");

                goto exit_with_error;
            }

            break;

        case 0x84: /* BIT STRING */
            {
                if (elementLength > 1) {
                    int padding = buffer[bufPos];
                    int rawBitLength = (elementLength - 1) * 8;

                    if (padding > 7) {
                        if (DEBUG_GOOSE_SUBSCRIBER)
                            printf("GOOSE_SUBSCRIBER:      invalid bit-string (padding not plausible)\n");

                        goto exit_with_error;
                    }
                    else {
                        value = MmsValue_newBitString(rawBitLength - padding);
                        memcpy(value->value.bitString.buf, buffer + bufPos + 1, elementLength - 1);
                    }
                }
                else {
                    if (DEBUG_GOOSE_SUBSCRIBER)
                        printf("GOOSE_SUBSCRIBER:      invalid bit-string\n");

                    goto exit_with_error;
                }
            }
            break;

        case 0x85: /* integer */
            if (elementLength > 8) {
                    if (DEBUG_GOOSE_SUBSCRIBER)
                        printf("GOOSE_SUBSCRIBER:      unsupported integer size(%i)\n", elementLength);

                    goto exit_with_error;
            }
            else {
                value = MmsValue_newInteger(elementLength * 8);
                memcpy(value->value.integer->octets, buffer + bufPos, elementLength);
                value->value.integer->size = elementLength;
            }

            break;

        case 0x86: /* unsigned integer */
            if (elementLength > 8) {
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:      unsupported unsigned size(%i)\n", elementLength);

                goto exit_with_error;
            }
            else {
                value = MmsValue_newUnsigned(elementLength * 8);
                memcpy(value->value.integer->octets, buffer + bufPos, elementLength);
                value->value.integer->size = elementLength;
            }

            break;

        case 0x87: /* Float */
            if (elementLength == 9)
                value = MmsValue_newDouble(BerDecoder_decodeDouble(buffer, bufPos));
            else if (elementLength == 5)
                value = MmsValue_newFloat(BerDecoder_decodeFloat(buffer, bufPos));
            break;

        case 0x89: /* octet string */
            value = MmsValue_newOctetString(elementLength, elementLength);
            memcpy(value->value.octetString.buf, buffer + bufPos, elementLength);
            break;

        case 0x8a: /* visible string */
            value = MmsValue_newVisibleStringFromByteArray(buffer + bufPos, elementLength);
            break;

        case 0x8c: /* binary time */
            if (elementLength == 4)
                value = MmsValue_newBinaryTime(true);
            else if (elementLength == 6)
                value = MmsValue_newBinaryTime(false);

            if ((elementLength == 4) || (elementLength == 6))
                memcpy(value->value.binaryTime.buf, buffer + bufPos, elementLength);

            break;

        case 0x91: /* Utctime */
            if (elementLength == 8) {
                value = MmsValue_newUtcTime(0);
                MmsValue_setUtcTimeByBuffer(value, buffer + bufPos);
            }
            else
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:      UTCTime element is of wrong size!\n");
            break;

        default:
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER:    found unkown tag %02x\n", tag);
            goto exit_with_error;
        }

        bufPos += elementLength;

        if (value != NULL) {
            MmsValue_setElement(dataSetValues, elementIndex, value);
            elementIndex++;
        }
    }

    self->dataSetValuesSelfAllocated = true;

    return dataSetValues;

exit_with_error:

    if (dataSetValues != NULL)
        MmsValue_delete(dataSetValues);

    return NULL;
}

static int
parseGoosePayload(GooseReceiver self, uint8_t* buffer, int apduLength, int extensionPos, int extensionLength)
{
    int bufPos = 0;
    uint32_t timeAllowedToLive = 0;
    uint32_t stNum = 0;
    uint32_t sqNum = 0;
    uint32_t confRev = 0;
    bool simulation = false;
    bool ndsCom = false;
    GooseSubscriber matchingSubscriber = NULL;
    uint8_t* timestampBufPos = NULL;
    uint8_t* dataSetBufferAddress = NULL;
    int dataSetBufferLength = 0;

    uint32_t numberOfDatSetEntries = 0;
    
    
    // int bufPos_cpy = bufPos;
    // printf("BUFFER NEXT POS %d\n", buffer[bufPos_cpy++]);

    if (buffer[bufPos++] == 0x61) {
        // bufPos_cpy = bufPos;
        // printf("BUFFER NEXT POS %d\n", buffer[bufPos_cpy++]);

        int gooseLength;
        bufPos = BerDecoder_decodeLength(buffer, &gooseLength, bufPos, apduLength);
        if (bufPos < 0) {
            int bufPos_cpy = bufPos;
            printf("BUFFER NEXT POS %d\n", buffer[bufPos_cpy++]);
            printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
            return 0;
        }

        // printf("CCCCCCCCCCCCC \n");

        int gooseEnd = bufPos + gooseLength;

        // char *extension;
        // if(length >= extensionLength){
        //     extension = (char *)buffer + length - extensionLength;
        // }
        // int extensionPos = length - extensionLength;

        // Used for AES-GMAC
        unsigned char nonce[crypto_aead_aes256gcm_NPUBBYTES];

        int bufPosExt = bufPos;
        int fullEnd = gooseLength + extensionLength;
        // printf("fullEnd %d\n", fullEnd);

        while (bufPosExt < fullEnd) {
            int elementLength;

            uint8_t tag = buffer[bufPosExt++];
            bufPosExt = BerDecoder_decodeLength(buffer, &elementLength, bufPosExt, apduLength);
            if (bufPosExt < 0) {   
                printf("TAG %.2x\n", tag); 
                printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");

                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
                return 0;
            }

            if (bufPosExt == -1)
                goto exit_with_fault;
            
            // if (tag == 0x30){
            //     printf("Last data\n");
            // }
            
            // printf("TAG is: %.2x\n", tag);
            // printf("bufPosExt is: %d\n", bufPosExt);
            // printf("elementLength is: %d\n", elementLength);

            if(tag == 0x30) {            
                bufPosExt = BerDecoder_decodeLength(buffer, &elementLength, extensionPos, apduLength);
    
                // printf("bufPosExt is: %d\n", bufPosExt);
                // printf("elementLength is: %d\n", elementLength);
            }

            if(tag == 0x90) {
                
                // nonce = BerDecoder_decodeString(buffer, crypto_aead_aes256gcm_NPUBBYTES, bufPos, crypto_aead_aes256gcm_NPUBBYTES);
                
                memcpy(nonce, buffer + bufPosExt, crypto_aead_aes256gcm_NPUBBYTES);

                // printf("Nonce is: ");
                // for(unsigned int i = 0; i < crypto_aead_aes256gcm_NPUBBYTES; i++){
                //     printf("%.2x", nonce[i]);
                // }
                // printf("\n");
            }

            if(tag == 0x8f) { /* authentication TLV */
                
                // printf("Crypto Algo %s\n", GooseReceiver_getCryptoAlgo(self));
                
                int tagDataOffset = 0;

                // printf("VLAN USAGE: %d \n", GooseReceiver_getVlanUsage(self));

                if (GooseReceiver_getVlanUsage(self) == 0) {
                    tagDataOffset = 12;
                }
                else if (GooseReceiver_getVlanUsage(self) == 1){
                    tagDataOffset = 16;
                }
                
                unsigned char *message = self->buffer + tagDataOffset;
                int dataLength = 0;
                // int dataLength = bufPos + (apduLength - extensionLength) + 7;
                if (GooseReceiver_getVlanUsage(self) == 0) {
                    dataLength = bufPos + (apduLength - elementLength - 2) + 7; // -2 for the TL

                }
                else if (GooseReceiver_getVlanUsage(self) == 1){
                    dataLength = bufPos + (apduLength - elementLength - 2) + 2; // -2 for the TL
                }
                
                unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

                // Copy extension from buffer
                unsigned char extension[elementLength];
                memcpy(extension, buffer + bufPosExt, elementLength);

                // printf("Extension is: \n");
                // for(int i = 0; i < elementLength; i++){
                //     printf("%.2x", extension[i]);
                // }
                // printf("\n");

                // Initialize libsodium if needed
                const char *algo = GooseReceiver_getCryptoAlgo(self);
                if (strncmp(algo, "ascon", 5) != 0) {  // Ascon doesn't use libsodium
                    if (sodium_init() == -1) {
                        return 1;
                    }
                }else if (strncmp(algo, "ascon-aead", 10) != 0) {  // Ascon doesn't use libsodium
                    if (sodium_init() == -1) {
                        return 1;
                    }
                }

                // Verify based on algorithm
                int mac_bytes_size;
                unsigned char *hash = NULL;

                if (strncmp(algo, "hmac", 4) == 0) {
                    mac_bytes_size = crypto_auth_hmacsha256_BYTES;
                    unsigned char hmac_hash[crypto_auth_hmacsha256_BYTES];
                    crypto_auth_hmacsha256(hmac_hash, message, dataLength, key);
                    hash = hmac_hash;
                } else if (strncmp(algo, "gmac", 4) == 0) {
                    mac_bytes_size = crypto_aead_aes256gcm_ABYTES;
                    unsigned char gmac_hash[crypto_generichash_BYTES];
                    unsigned char plaintext[dataLength];
                    crypto_aead_aes256gcm_encrypt_detached(
                            plaintext,
                            gmac_hash, NULL,
                            message, dataLength,
                            NULL,0,
                            NULL,
                            nonce, key
                    );
                    hash = gmac_hash;
                } else if (strncmp(algo, "blake2b", 7) == 0) {
                    mac_bytes_size = crypto_generichash_BYTES;
                    unsigned char blake2b_hash[crypto_generichash_BYTES];
                    crypto_generichash(blake2b_hash, crypto_generichash_BYTES, message, dataLength, key, sizeof(key));
                    hash = blake2b_hash;
                } else if (strncmp(algo, "blake2s", 7) == 0) {
                    mac_bytes_size = BLAKE2S_OUTBYTES;
                    unsigned char blake2s_hash[BLAKE2S_OUTBYTES];
                    blake2s(blake2s_hash, BLAKE2S_OUTBYTES, message, dataLength, key, BLAKE2S_KEYBYTES);
                    hash = blake2s_hash;
                } else if (strncmp(algo, "ascon-aead", 10) == 0) {
                    
                    mac_bytes_size = ASCON_TAG_SIZE;
                    hash = (unsigned char *)malloc(ASCON_TAG_SIZE);



                    // unsigned long long plaintextLength;
                    unsigned long long tagLength = ASCON_TAG_SIZE;

                    unsigned char nonce_ascon[ASCON_NONCE_SIZE] = {0};

                    crypto_aead_encrypt(
                        hash,
                        &tagLength,
                        NULL,
                        0,
                        message,
                        dataLength,
                        NULL,
                        nonce_ascon,
                        key
                    );

                    // int ret = crypto_aead_decrypt(
                    //     NULL,
                    //     0,
                    //     NULL,
                    //     extension,
                    //     &tagLength,
                    //     message,
                    //     dataLength,
                    //     nonce_ascon,
                    //     key
                    // );
                    
                    // printf("ASCON-AEAD RET: %d", ret);
                    
                    // if (ret == 0) {
                    //     printf("ASCON AEAD authentication successful\n");
                    // } else {
                    //     printf("ASCON AEAD authentication FAILED\n");
                    // }
                } else if (strncmp(algo, "ascon", 5) == 0) {
                    mac_bytes_size = CRYPTO_BYTES;
                    hash = (unsigned char *)malloc(CRYPTO_BYTES);
                    // ascon_auth(message, dataLength, key, hash);

                    // unsigned char hash[CRYPTO_AUTH_BYTES];
                    crypto_auth(hash, message, dataLength, key);

                    // printf("AAAAAAAAAAAAAA \n");

                    // if(crypto_auth_verify(hash, message, dataLength, key) == 0) {
                    //     printf("ASCON MAC verification SUCCESS\n");
                    // }
                    // else {
                    //     printf("ASONC MAC verification FAILED\n");
                    // }

                    // Print message and hash for debugging (Ascon-specific)
                    // printf("ASCON Message is: \n");
                    // for(int i = 0; i < dataLength; i++){
                    //     printf("%.2x", message[i]);
                    // }
                    // printf(" for size %d \n", dataLength);

                    // printf("Hash is: \n");
                    // for(unsigned int i = 0; i < CRYPTO_BYTES; i++){
                    //     printf("%.2x", hash[i]);
                    // }
                    // printf("\n");
                }

                // Verify the hash against the extension
                if (strncmp(extension, hash, mac_bytes_size) != 0) {
                    printf("Verification not successful, please abort...\n");
                }

                // printf("Message is: \n");
                // for(int i = 0; i < dataLength; i++){
                //     printf("%.2x", message[i]);
                // }
                // printf(" for size %d \n", dataLength);

                // printf("EXTENSION: \n");
                // for(int i=0; i<mac_bytes_size; i++){
                //     printf("%.2x", extension[i]);
                // }
                // printf("\n");

                // printf("HASH: \n");
                // for(int i=0; i<mac_bytes_size; i++){
                //     printf("%.2x", hash[i]);
                // }
                // printf("\n");

                // Clean up if using Ascon
                if (strncmp(algo, "ascon", 5) == 0) {
                    free(hash);
                }

                break;
            }
            bufPosExt += elementLength;
        }
       

        while (bufPos < gooseEnd) {
            int elementLength;

            uint8_t tag = buffer[bufPos++];
            bufPos = BerDecoder_decodeLength(buffer, &elementLength, bufPos, apduLength);
            if (bufPos < 0) {
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER: Malformed message: failed to decode BER length tag!\n");
                return 0;
            }

            if (bufPos == -1)
                goto exit_with_fault;

            switch (tag)
            {
            case 0x80: /* gocbRef */
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found gocbRef\n");

                {
                    LinkedList element = LinkedList_getNext(self->subscriberList);

                    while (element != NULL) {
                        GooseSubscriber subscriber = (GooseSubscriber) LinkedList_getData(element);

                        if (subscriber->isObserver)
                        {
                            if (elementLength > 129) {
                                if (DEBUG_GOOSE_SUBSCRIBER)
                                    printf("GOOSE_SUBSCRIBER:   gocbRef too long!\n");
                            }
                            else {
                                memcpy(subscriber->goCBRef, buffer + bufPos, elementLength);
                                subscriber->goCBRef[elementLength] = 0;
                            }

                            matchingSubscriber = subscriber;
                            break;
                        }
                        else if (subscriber->goCBRefLen == elementLength) {
                            if (memcmp(subscriber->goCBRef, buffer + bufPos, elementLength) == 0) {
                                if (DEBUG_GOOSE_SUBSCRIBER)
                                    printf("GOOSE_SUBSCRIBER:   gocbRef is matching!\n");
                                matchingSubscriber = subscriber;
                                break;
                            }
                        }

                        element = LinkedList_getNext(element);
                    }

                    if (matchingSubscriber == NULL)
                        return 0;
                }

                break;

            case 0x81: /* timeAllowedToLive */

                timeAllowedToLive = BerDecoder_decodeUint32(buffer, elementLength, bufPos);

                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found timeAllowedToLive %u\n", timeAllowedToLive);

                break;

            case 0x82: /* DatSet */
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found dataSet\n");
                {
                    if (matchingSubscriber) {
                        if (elementLength > 129) {
                            if (DEBUG_GOOSE_SUBSCRIBER)
                                printf("GOOSE_SUBSCRIBER:   datSet too long!\n");
                        }
                        else {
                            memcpy(matchingSubscriber->datSet, buffer + bufPos, elementLength);
                            matchingSubscriber->datSet[elementLength] = 0;
                        }
                    }
                }
                break;

            case 0x83: /* GoID **/
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found goId\n");
                {
                    if (matchingSubscriber) {
                        if (elementLength > 129) {
                            if (DEBUG_GOOSE_SUBSCRIBER)
                                printf("GOOSE_SUBSCRIBER:   goId too long!\n");
                        }
                        else {
                            memcpy(matchingSubscriber->goId, buffer + bufPos, elementLength);
                            matchingSubscriber->goId[elementLength] = 0;
                        }
                    }
                }
                break;

            case 0x84:
                timestampBufPos = buffer + bufPos;
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found timestamp\n");
                break;

            case 0x85:
                stNum = BerDecoder_decodeUint32(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found stNum: %u\n", stNum);
                break;

            case 0x86:
                sqNum = BerDecoder_decodeUint32(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found sqNum: %u\n", sqNum);
                // printf("GOOSE_SUBSCRIBER:   Found sqNum: %u\n", sqNum);
                break;

            case 0x87:
                simulation = BerDecoder_decodeBoolean(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found simulation: %i\n", simulation);
                break;

            case 0x88:
                confRev = BerDecoder_decodeUint32(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found confRev: %u\n", confRev);
                break;

            case 0x89:
                ndsCom = BerDecoder_decodeBoolean(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found ndsCom: %i\n", ndsCom);
                break;

            case 0x8a:
                numberOfDatSetEntries = BerDecoder_decodeUint32(buffer, elementLength, bufPos);
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found number of entries: %u\n", numberOfDatSetEntries);
                break;

            case 0xab:
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Found all data with length: %i\n", elementLength);
                dataSetBufferAddress = buffer + bufPos;
                dataSetBufferLength = elementLength;
                break;

            default:
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER:   Unknown tag %02x\n", tag);
                break;
            }

            bufPos += elementLength;
        }

        if (matchingSubscriber != NULL) {

            matchingSubscriber->timeAllowedToLive = timeAllowedToLive;
            matchingSubscriber->ndsCom = ndsCom;
            matchingSubscriber->simulation = simulation;

            if (matchingSubscriber->dataSetValuesSelfAllocated) {
                /* when confRev changed replaced old data set */
                if ((matchingSubscriber->dataSetValues != NULL) && (matchingSubscriber->confRev != confRev)) {
                    MmsValue_delete(matchingSubscriber->dataSetValues);
                    matchingSubscriber->dataSetValues = NULL;
                }
            }

            matchingSubscriber->confRev = confRev;

            if (timestampBufPos)
                MmsValue_setUtcTimeByBuffer(matchingSubscriber->timestamp, timestampBufPos);
            else {
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER: GOOSE message has no time stamp\n");

                MmsValue_setUtcTime(matchingSubscriber->timestamp, 0);
            }
            
            if (matchingSubscriber->isObserver && matchingSubscriber->dataSetValues != NULL) {
                MmsValue_delete(matchingSubscriber->dataSetValues);
                matchingSubscriber->dataSetValues = NULL;
            }

            bool isValid = true;

            if (matchingSubscriber->dataSetValues == NULL)
                matchingSubscriber->dataSetValues = parseAllDataUnknownValue(matchingSubscriber, dataSetBufferAddress, dataSetBufferLength, false);
            else {
                GooseParseError parseError = parseAllData(dataSetBufferAddress, dataSetBufferLength, matchingSubscriber->dataSetValues);

                if (parseError != GOOSE_PARSE_ERROR_NO_ERROR) {
                    isValid = false;
                }

                matchingSubscriber->parseError = parseError;
            }

            if (matchingSubscriber->stNum == stNum) {
                if (matchingSubscriber->sqNum >= sqNum) {
                    isValid = false;
                }
            }

            // Adding this to relate to the paper
            if (matchingSubscriber->stNum != stNum) {
                if (matchingSubscriber->stNum > stNum) {
                    printf("GOOSE_SUBSCRIBER: Malformed message: invalid stNum, not processing message!\n");
                    // This is triggered only one time, after the large stNUm.
                    isValid = false;
                    // If we include the following it will not parse the message
                    return 0;

                    // goto exit_with_fault;
                }
            }

            // printf("New condition\n");
            matchingSubscriber->stateValid = isValid;

            matchingSubscriber->stNum = stNum;
            matchingSubscriber->sqNum = sqNum;

            matchingSubscriber->invalidityTime = Hal_getTimeInMs() + timeAllowedToLive;

            if (matchingSubscriber->listener != NULL)
                matchingSubscriber->listener(matchingSubscriber, matchingSubscriber->listenerParameter);

            return 1;
        }

        return 0;
    }

exit_with_fault:
    if (DEBUG_GOOSE_SUBSCRIBER)
        printf("GOOSE_SUBSCRIBER: Invalid goose payload\n");
    return -1;
}

static void
parseGooseMessage(GooseReceiver self, uint8_t* buffer, int numbytes)
{
    // printf("Parsing Goose Message !!!!!! \n");
    int bufPos;
    bool subscriberFound = false;

    if (numbytes < 22)
        return;

    /* skip ethernet addresses */
    bufPos = 12;
    int headerLength = 14;

    uint8_t priority = 0;
    uint16_t vlanId = 0;
    bool vlanSet = false;
    /* check for VLAN tag */
    if ((buffer[bufPos] == 0x81) && (buffer[bufPos + 1] == 0x00)) {
        priority = buffer[bufPos + 2] & 0xF8 >> 5;
        vlanId = ((buffer[bufPos + 2] & 0x07) << 8) + buffer[bufPos + 3];
        vlanSet = true;
        bufPos += 4; /* skip VLAN tag */
        headerLength += 4;
    }

    /* check for GOOSE Ethertype */
    if (buffer[bufPos++] != 0x88)
        return;
    if (buffer[bufPos++] != 0xb8)
        return;

    uint8_t srcMac[6];
    memcpy(srcMac,&buffer[6],6);

    uint8_t dstMac[6];
    memcpy(dstMac,buffer,6);

    uint16_t appId;

    appId = buffer[bufPos++] * 0x100;
    appId += buffer[bufPos++];

    uint16_t length;

    length = buffer[bufPos++] * 0x100;
    length += buffer[bufPos++];
    

    // TODO: We should get the position of the "Extension" based on the length and the
    // Reserved 1, and then verify the message.

    uint16_t reserved_1;

    reserved_1 = buffer[bufPos++];
    reserved_1 = buffer[bufPos++];
    int extensionLength = reserved_1;
    // printf("Extension len: %d\n", extensionLength);

    /* skip reserved_2 fields */
    bufPos += 2;

    int apduLength = length - 8;

    int extensionPos = length - extensionLength;

    // printf("extensionPos: %d \n", extensionPos);

    if (numbytes < length + headerLength) {
        if (DEBUG_GOOSE_SUBSCRIBER)
            printf("GOOSE_SUBSCRIBER: Invalid PDU size\n");
        return;
    }

    if (DEBUG_GOOSE_SUBSCRIBER) {
        printf("GOOSE_SUBSCRIBER: GOOSE message:\nGOOSE_SUBSCRIBER: ----------------\n");
        printf("GOOSE_SUBSCRIBER:   DST-MAC: %02x:%02x:%02x:%02x:%02X:%02X\n",
               dstMac[0], dstMac[1], dstMac[2], dstMac[3], dstMac[4], dstMac[5]);
        printf("GOOSE_SUBSCRIBER:   APPID: %u\n", appId);
        printf("GOOSE_SUBSCRIBER:   LENGTH: %u\n", length);
        printf("GOOSE_SUBSCRIBER:   APDU length: %i\n", apduLength);
    }

    // printf("Checking Elements... \n");

    /* check if there is an interested subscriber */
    LinkedList element = LinkedList_getNext(self->subscriberList);

    while (element != NULL) {
        GooseSubscriber subscriber = (GooseSubscriber) LinkedList_getData(element);
        
        if (subscriber->isObserver)
        {
            subscriber->appId = appId;
            memcpy(subscriber->srcMac, srcMac,6);
            memcpy(subscriber->dstMac, dstMac, 6);
            subscriberFound = true;
            subscriber->vlanSet = vlanSet;
            subscriber->vlanId = vlanId;
            subscriber->vlanPrio = priority;
            break;
        }

        if (((subscriber->appId == -1) || (subscriber->appId == appId)) &&
                (!subscriber->dstMacSet || (memcmp(subscriber->dstMac, dstMac,6) == 0))) {
            subscriberFound = true;
            break;
        }

        element = LinkedList_getNext(element);
    }

    if (subscriberFound){
        
        // printf("BUFFER is: \n");
        // for(int i = 12; i < bufPos + (apduLength - extensionLength); i++){
        //     printf("%.2x", buffer[i]);
        // }
        // printf("\n");
        // printf("APDU len: %d\n", apduLength);
        // printf("subscriberFound \n");
    
        parseGoosePayload(self, buffer + bufPos, apduLength, extensionPos, extensionLength);
        // printf("PAYLOAD PARSED \n");
    }
    else {
        if (DEBUG_GOOSE_SUBSCRIBER)
            printf("GOOSE_SUBSCRIBER: GOOSE message ignored due to unknown DST-MAC or APPID value\n");
        // printf("subscriber NOT Found \n");
    }
    
}

#if (CONFIG_MMS_THREADLESS_STACK == 0)
static void*
gooseReceiverLoop(void *threadParameter)
{
    GooseReceiver self = (GooseReceiver) threadParameter;
    EthernetHandleSet handleSet = EthernetHandleSet_new();
    EthernetHandleSet_addSocket(handleSet, self->ethSocket);
    // printf("INSIDE RECEIVER LOOP \n");
    if (self->running) {

        while (self->running) {
            switch (EthernetHandleSet_waitReady(handleSet, 100))
            {
            case -1:
                if (DEBUG_GOOSE_SUBSCRIBER)
                    printf("GOOSE_SUBSCRIBER: EhtnernetHandleSet_waitReady() failure\n");
                break;
            case 0:
                break;
            default:
                GooseReceiver_tick(self);
            }
            if (self->stop)
                break;
        }

        GooseReceiver_stopThreadless(self);
    }

    EthernetHandleSet_destroy(handleSet);

    return NULL;
}
#endif

/* start GOOSE receiver in a separate thread */
void
GooseReceiver_start(GooseReceiver self)
{
#if (CONFIG_MMS_THREADLESS_STACK == 0)
    if (GooseReceiver_startThreadless(self)) {
        self->thread = Thread_create((ThreadExecutionFunction) gooseReceiverLoop, (void*) self, false);

        if (self->thread != NULL) {
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: GOOSE receiver started for interface %s\n", self->interfaceId);

            Thread_start(self->thread);
        }
        else {
            if (DEBUG_GOOSE_SUBSCRIBER)
                printf("GOOSE_SUBSCRIBER: Starting GOOSE receiver failed for interface %s\n", self->interfaceId);
        }
    }
#endif
}

bool
GooseReceiver_isRunning(GooseReceiver self)
{
    return self->running;
}

void
GooseReceiver_stop(GooseReceiver self)
{
#if (CONFIG_MMS_THREADLESS_STACK == 0)
    self->stop = true;
    self->running = false;

    if (self->thread)
        Thread_destroy(self->thread);

    self->stop = false;
#endif
}

void
GooseReceiver_destroy(GooseReceiver self)
{
    if (self) {
#if (CONFIG_MMS_THREADLESS_STACK == 0)
        if ((self->thread != NULL) && (GooseReceiver_isRunning(self)))
            GooseReceiver_stop(self);
#endif

        if (self->interfaceId != NULL)
            GLOBAL_FREEMEM(self->interfaceId);

        LinkedList_destroyDeep(self->subscriberList,
                (LinkedListValueDeleteFunction) GooseSubscriber_destroy);

        GLOBAL_FREEMEM(self->buffer);
        GLOBAL_FREEMEM(self);
    }
}

/***************************************
 * Functions for non-threaded operation
 ***************************************/
EthernetSocket
GooseReceiver_startThreadless(GooseReceiver self)
{
    if (self->interfaceId == NULL)
        self->ethSocket = Ethernet_createSocket(CONFIG_ETHERNET_INTERFACE_ID, NULL);
    else
        self->ethSocket = Ethernet_createSocket(self->interfaceId, NULL);

    if (self->ethSocket != NULL) {
        Ethernet_setProtocolFilter(self->ethSocket, ETH_P_GOOSE);

        /* set multicast addresses for subscribers */
        Ethernet_setMode(self->ethSocket, ETHERNET_SOCKET_MODE_MULTICAST);

        LinkedList element = LinkedList_getNext(self->subscriberList);

        while (element != NULL) {
            GooseSubscriber subscriber = (GooseSubscriber) LinkedList_getData(element);

            if (subscriber->dstMacSet == false) {
                /* no destination MAC address defined -> we have to switch to all multicast mode */
                Ethernet_setMode(self->ethSocket, ETHERNET_SOCKET_MODE_ALL_MULTICAST);
            }
            else {
                Ethernet_addMulticastAddress(self->ethSocket, subscriber->dstMac);
            }

            element = LinkedList_getNext(element);
        }

        self->running = true;
    }
    else
        self->running = false;

    return self->ethSocket;
}

void
GooseReceiver_stopThreadless(GooseReceiver self)
{
    if (self->ethSocket)
        Ethernet_destroySocket(self->ethSocket);

    self->running = false;
}

/* call after reception of ethernet frame */
bool
GooseReceiver_tick(GooseReceiver self)
{   

    // For timestamp
    struct timespec ts_receive;
    // clock_gettime(CLOCK_REALTIME, &ts_receive);
    
    int packetSize = Ethernet_receivePacket(self->ethSocket, self->buffer, ETH_BUFFER_LENGTH, &ts_receive);
    if (packetSize > 0) {
        
        // Start measuring time
        struct timespec start, end;
        clock_gettime(CLOCK_MONOTONIC, &start); // Start time
        
        parseGooseMessage(self, self->buffer, packetSize);

        // Measure time
        clock_gettime(CLOCK_MONOTONIC, &end);

        // printf("RX: %ld.%09ld\n",
        //     ts_receive.tv_sec,
        //     ts_receive.tv_nsec);

        long long rx_us = 0LL;
        if (ts_receive.tv_sec != 0) {
                // Convert timestamp to microseconds (or nanoseconds for PTP)
                rx_us = (long long)ts_receive.tv_sec * 1000000LL + ts_receive.tv_nsec / 1000;
                // printf("GOT RX TIMESTAMP\n");
        } else {
            // Fallback: If hardware/kernel timestamping failed or wasn't configured on the interface
            printf("Warning: Hardware/Software timestamp missing on received packet\n");
        }
        

        double time_spent = (end.tv_sec - start.tv_sec) * 1000.0;
        time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0;
        // printf("%s Time measured: %.8f milliseconds.\n", GooseReceiver_getCryptoAlgo(self), time_spent);
        
        // For timestamp
        // Absolute microseconds since epoch
        long long t_us = rx_us;
        // long long t_us = (long long)ts_receive.tv_sec * 1000000LL + ts_receive.tv_nsec / 1000;

        // Save the result to the file
        FILE *file = fopen(self->filename, "a");
        if (file == NULL) {
            perror("Error opening file");
        } else {
            fprintf(file, "%.8f,%lld\n", time_spent, t_us);
            fclose(file);
        }


        return true;
    }
    else
        return false;
}

void
GooseReceiver_handleMessage(GooseReceiver self, uint8_t* buffer, int size)
{
    parseGooseMessage(self, buffer, size);
}
