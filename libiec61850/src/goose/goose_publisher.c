/*
 *  goose_publisher.c
 *
 *  Copyright 2013-2022 Michael Zillgith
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
#include "goose_publisher.h"
#include "hal_ethernet.h"
#include "ber_encoder.h"
#include "mms_server_internal.h"
#include "mms_value_internal.h"

#include <sodium.h>
#include <time.h>
#include <blake2.h>
#include "api.h"  // Include the correct API header for Ascon-MAC
// #include "ascon_wrapper.h"
#include "crypto_auth.h" //crypto_auth MAC

#include "crypto_aead.h" // crypto_aead_encrypt

// Defining those ourselves for ASCON-AEAD
#define ASCON_KEY_SIZE    16
#define ASCON_NONCE_SIZE  16
#define ASCON_TAG_SIZE    16

#ifndef DEBUG_GOOSE_PUBLISHER
#define DEBUG_GOOSE_PUBLISHER 0
#endif

#define GOOSE_MAX_MESSAGE_SIZE 1518

static bool
prepareGooseBuffer(GoosePublisher self, CommParameters* parameters, const char* interfaceID, bool useVlanTags);

struct sGoosePublisher {
    uint8_t* buffer;

    EthernetSocket ethernetSocket;
    int lengthField;
    int payloadStart;
    int payloadLength;

    int extensionLength;
    char* cryptoAlgo;
    char filename[70];
    int useVlanTag;

    char* goID;
    char* goCBRef;
    char* dataSetRef;

    uint32_t confRev;
    uint32_t stNum;
    uint32_t sqNum;
    uint32_t timeAllowedToLive;
    bool needsCommission;
    bool simulation;

    MmsValue* timestamp; /* time when stNum is increased */
};


void
GoosePublisher_setVlanUsage(GoosePublisher self, int useVlanTag)
{
    self->useVlanTag = useVlanTag;
}

int
GoosePublisher_getVlanUsage(GoosePublisher self)
{
    return self->useVlanTag;
}

void
GoosePublisher_setCryptoAlgo(GoosePublisher self, const char* cryptoAlgo)
{
    if (self->cryptoAlgo != NULL)
        GLOBAL_FREEMEM(self->cryptoAlgo);

    self->cryptoAlgo = StringUtils_copyString(cryptoAlgo);
}

const char*
GoosePublisher_getCryptoAlgo(GoosePublisher self)
{
    if (self->cryptoAlgo)
        return self->cryptoAlgo;
    else
        return "hmac";
}

void 
GoosePublisher_setLogFile(GoosePublisher self, int dataSetEntries){
    // Get current timestamp for the filename
    time_t now;
    time(&now);
    struct tm *tm_info = localtime(&now);
    char timestamp[20];
    strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", tm_info);

    // Create the filename with prefix and timestamp
    snprintf(self->filename, sizeof(self->filename), "results/publisher_%s_%d_%s.csv", GoosePublisher_getCryptoAlgo(self), dataSetEntries, timestamp);

    FILE *file = fopen(self->filename, "a");
    if (file == NULL) {
        perror("Error opening file");
    } else {
        fprintf(file, "generation_time_msec,timestamp_publisher_usec_epoch\n");
        fclose(file);
    }
}

GoosePublisher
GoosePublisher_createEx(CommParameters* parameters, const char* interfaceID, int useVlanTag, const char * cryptoAlgo, int dataSetEntries)
{
    GoosePublisher self = (GoosePublisher) GLOBAL_CALLOC(1, sizeof(struct sGoosePublisher));

    if (self) {

        GoosePublisher_setVlanUsage(self, useVlanTag);

        GoosePublisher_setCryptoAlgo(self, cryptoAlgo);

        GoosePublisher_setLogFile(self, dataSetEntries);

        if (prepareGooseBuffer(self, parameters, interfaceID, useVlanTag)) {
            self->timestamp = MmsValue_newUtcTimeByMsTime(Hal_getTimeInMs());

            GoosePublisher_reset(self);
        }
        else {
            GoosePublisher_destroy(self);
            self = NULL;
        }

    }

    return self;
}


GoosePublisher
GoosePublisher_create(CommParameters* parameters, const char* interfaceID, const char * cryptoAlgo, int dataSetEntries)
{
    return GoosePublisher_createEx(parameters, interfaceID, true, cryptoAlgo, dataSetEntries);
}

void
GoosePublisher_destroy(GoosePublisher self)
{
    if (self) {
        if (self->ethernetSocket) {
            Ethernet_destroySocket(self->ethernetSocket);
        }

        MmsValue_delete(self->timestamp);

        if (self->goID != NULL)
            GLOBAL_FREEMEM(self->goID);

        if (self->goCBRef != NULL)
            GLOBAL_FREEMEM(self->goCBRef);

        if (self->dataSetRef != NULL)
            GLOBAL_FREEMEM(self->dataSetRef);

        if (self->buffer)
            GLOBAL_FREEMEM(self->buffer);

        GLOBAL_FREEMEM(self);
    }
}

void
GoosePublisher_setGoID(GoosePublisher self, char* goID)
{
    self->goID = StringUtils_copyString(goID);
}

void
GoosePublisher_setGoCbRef(GoosePublisher self, char* goCbRef)
{
    self->goCBRef = StringUtils_copyString(goCbRef);
}

void
GoosePublisher_setDataSetRef(GoosePublisher self, char* dataSetRef)
{
    self->dataSetRef = StringUtils_copyString(dataSetRef);
}

void
GoosePublisher_setConfRev(GoosePublisher self, uint32_t confRev)
{
    self->confRev = confRev;
}

void
GoosePublisher_setSimulation(GoosePublisher self, bool simulation)
{
    self->simulation = simulation;
}

void
GoosePublisher_setStNum(GoosePublisher self, uint32_t stNum)
{
  self->stNum = stNum;
}

void
GoosePublisher_setSqNum(GoosePublisher self, uint32_t sqNum)
{
  self->sqNum = sqNum;
}

void
GoosePublisher_setNeedsCommission(GoosePublisher self, bool ndsCom)
{
    self->needsCommission = ndsCom;
}

uint64_t
GoosePublisher_increaseStNum(GoosePublisher self)
{
    uint64_t currentTime = Hal_getTimeInMs();

    MmsValue_setUtcTimeMs(self->timestamp, currentTime);

    self->stNum++;

    /* check for overflow */
    if (self->stNum == 0)
        self->stNum = 1;

    self->sqNum = 0;

    return currentTime;
}

void
GoosePublisher_reset(GoosePublisher self) {
    self->sqNum = 0;
    self->stNum = 1;
}

void
GoosePublisher_setTimeAllowedToLive(GoosePublisher self, uint32_t timeAllowedToLive)
{
    self->timeAllowedToLive = timeAllowedToLive;
}

static bool
prepareGooseBuffer(GoosePublisher self, CommParameters* parameters, const char* interfaceID, bool useVlanTags)
{
    uint8_t srcAddr[6];

    if (interfaceID != NULL)
        Ethernet_getInterfaceMACAddress(interfaceID, srcAddr);
    else
        Ethernet_getInterfaceMACAddress(CONFIG_ETHERNET_INTERFACE_ID, srcAddr);

    uint8_t defaultDstAddr[] = CONFIG_GOOSE_DEFAULT_DST_ADDRESS;

    uint8_t* dstAddr;
    uint8_t priority;
    uint16_t vlanId;
    uint16_t appId;

    if (parameters == NULL) {
        dstAddr = defaultDstAddr;
        priority = CONFIG_GOOSE_DEFAULT_PRIORITY;
        vlanId = CONFIG_GOOSE_DEFAULT_VLAN_ID;
        appId = CONFIG_GOOSE_DEFAULT_APPID;
    }
    else {
        dstAddr = parameters->dstAddress;
        priority = parameters->vlanPriority;
        vlanId = parameters->vlanId;
        appId = parameters->appId;
    }

    if (interfaceID != NULL)
        self->ethernetSocket = Ethernet_createSocket(interfaceID, dstAddr);
    else
        self->ethernetSocket = Ethernet_createSocket(CONFIG_ETHERNET_INTERFACE_ID, dstAddr);

    if (self->ethernetSocket) {
        self->buffer = (uint8_t*) GLOBAL_MALLOC(GOOSE_MAX_MESSAGE_SIZE);

        memcpy(self->buffer, dstAddr, 6);
        memcpy(self->buffer + 6, srcAddr, 6);

        int bufPos = 12;

        if (useVlanTags) {
            /* Priority tag - IEEE 802.1Q */
            self->buffer[bufPos++] = 0x81;
            self->buffer[bufPos++] = 0x00;

            uint8_t tci1 = priority << 5;
            tci1 += vlanId / 256;

            uint8_t tci2 = vlanId % 256;

            self->buffer[bufPos++] = tci1; /* Priority + VLAN-ID */
            self->buffer[bufPos++] = tci2; /* VLAN-ID */
        }
        else {
            printf("NO VLAN TAGS \n");
        }

        /* EtherType GOOSE */
        self->buffer[bufPos++] = 0x88;
        self->buffer[bufPos++] = 0xB8;

        /* APPID */
        self->buffer[bufPos++] = appId / 256;
        self->buffer[bufPos++] = appId % 256;

        self->lengthField = bufPos;

        /* Length */
        self->buffer[bufPos++] = 0x00;
        self->buffer[bufPos++] = 0x08;

        /* Reserved1 */
        self->buffer[bufPos++] = 0x00;
        self->buffer[bufPos++] = 0x00;

        /* Reserved2 */
        self->buffer[bufPos++] = 0x00;
        self->buffer[bufPos++] = 0x00;

        self->payloadStart = bufPos;

        return true;
    }
    else {
        return false;
    }
}

static int32_t
createGoosePayload(GoosePublisher self, LinkedList dataSetValues, uint8_t* buffer, size_t maxPayloadSize) {

    /* Step 1 - calculate length fields */
    uint32_t goosePduLength = 0;

    goosePduLength += BerEncoder_determineEncodedStringSize(self->goCBRef);

    uint32_t timeAllowedToLive = self->timeAllowedToLive;

    goosePduLength += 2 + BerEncoder_UInt32determineEncodedSize(timeAllowedToLive);

    goosePduLength += BerEncoder_determineEncodedStringSize(self->dataSetRef);

    if (self->goID != NULL)
        goosePduLength += BerEncoder_determineEncodedStringSize(self->goID);
    else
        goosePduLength += BerEncoder_determineEncodedStringSize(self->goCBRef);

    goosePduLength += 2 + 8; /* for T (UTCTIME) */

    goosePduLength += 2 + BerEncoder_UInt32determineEncodedSize(self->sqNum);
    // printf("Sender sqNum %d \n", self->sqNum);

    goosePduLength += 2 + BerEncoder_UInt32determineEncodedSize(self->stNum);

    goosePduLength += 2 + BerEncoder_UInt32determineEncodedSize(self->confRev);

    goosePduLength += 6; /* for ndsCom and simulation */

    uint32_t numberOfDataSetEntries = LinkedList_size(dataSetValues);

    goosePduLength += 2 + BerEncoder_UInt32determineEncodedSize(numberOfDataSetEntries);

    uint32_t dataSetSize = 0;

    LinkedList element = LinkedList_getNext(dataSetValues);

    while (element != NULL) {
        MmsValue* dataSetEntry = (MmsValue*) element->data;

        if (dataSetEntry) {
            dataSetSize += MmsValue_encodeMmsData(dataSetEntry, NULL, 0, false);
        }
        else {
            /* TODO encode MMS NULL */
            if (DEBUG_GOOSE_PUBLISHER)
                printf("GOOSE_PUBLISHER: NULL value in data set!\n");
        }

        element = LinkedList_getNext(element);
    }

    uint32_t allDataSize = dataSetSize + BerEncoder_determineLengthSize(dataSetSize) + 1;

    goosePduLength += allDataSize;

    uint32_t payloadSize = 1 + BerEncoder_determineLengthSize(goosePduLength) + goosePduLength;

    if (payloadSize > maxPayloadSize)
        return -1;

    /* Step 2 - encode to buffer */

    int32_t bufPos = 0;

    /* Encode GOOSE PDU */
    bufPos = BerEncoder_encodeTL(0x61, goosePduLength, buffer, bufPos);

    /* Encode gocbRef */
    bufPos = BerEncoder_encodeStringWithTag(0x80, self->goCBRef, buffer, bufPos);

    /* Encode timeAllowedToLive */
    bufPos = BerEncoder_encodeUInt32WithTL(0x81, timeAllowedToLive, buffer, bufPos);

    /* Encode datSet reference */
    bufPos = BerEncoder_encodeStringWithTag(0x82, self->dataSetRef, buffer, bufPos);

    /* Encode goID */
    if (self->goID != NULL)
        bufPos = BerEncoder_encodeStringWithTag(0x83, self->goID, buffer, bufPos);
    else
        bufPos = BerEncoder_encodeStringWithTag(0x83, self->goCBRef, buffer, bufPos);

    /* Encode t */
    bufPos = BerEncoder_encodeOctetString(0x84, self->timestamp->value.utcTime, 8, buffer, bufPos);

    /* Encode stNum */
    bufPos = BerEncoder_encodeUInt32WithTL(0x85, self->stNum, buffer, bufPos);

    /* Encode sqNum */
    bufPos = BerEncoder_encodeUInt32WithTL(0x86, self->sqNum, buffer, bufPos);

    /* Encode simulation */
    bufPos = BerEncoder_encodeBoolean(0x87, self->simulation, buffer, bufPos);

    /* Encode confRef */
    bufPos = BerEncoder_encodeUInt32WithTL(0x88, self->confRev, buffer, bufPos);

    /* Encode ndsCom */
    bufPos = BerEncoder_encodeBoolean(0x89, self->needsCommission, buffer, bufPos);

    /* Encode numDatSetEntries */
    bufPos = BerEncoder_encodeUInt32WithTL(0x8a, numberOfDataSetEntries, buffer, bufPos);

    /* Encode all data */
    bufPos = BerEncoder_encodeTL(0xab, dataSetSize, buffer, bufPos);

    /* Encode data set entries */
    element = LinkedList_getNext(dataSetValues);

    while (element != NULL) {
        MmsValue* dataSetEntry = (MmsValue*) element->data;

        if (dataSetEntry) {
            bufPos = MmsValue_encodeMmsData(dataSetEntry, buffer, bufPos, true);
        }
        else {
            /* TODO encode MMS NULL */
        }

        element = LinkedList_getNext(element);
    }

    /* Extension part */

    // printf("BUFFER is: \n");
    // for(int i = 16; i < bufPos + self->payloadStart; i++){
    //     printf("%.2x", self->buffer[i]);
    // }
    // printf("\n");

    if (strncmp(GoosePublisher_getCryptoAlgo(self), "none", 4) == 0) {
        return bufPos;
    }
    

    if (strncmp(GoosePublisher_getCryptoAlgo(self), "none", 4) != 0){
        // Have the length up to this point to then calculate the "Extension" one
        int32_t pdu_bufPos = bufPos;

        unsigned char *hash = NULL;
        uint8_t *macOctetString = NULL;
        unsigned char nonce[crypto_aead_aes256gcm_NPUBBYTES];
        uint32_t mac_bytes_size = 0;
        int lengthIndex = self->lengthField;
        // unsigned char *message = self->buffer + 16;
        // int dataLength = bufPos + self->payloadStart - 16;
        unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

        // Set up common fields
        int extensionLength = 0;
        int totalLengthOffset = 0;
        const char *algo = GoosePublisher_getCryptoAlgo(self);

        /* Encode Sequence Len*/
        // NOTE: I leave them static for now, these need to be calculated as:
        // (tag, len(next fields))
        uint8_t len = 0;
        if (strncmp(GoosePublisher_getCryptoAlgo(self), "ascon-aead", 10) == 0){
            len = 22 + 16; // 22 is the header of extension (TagLen (2) + for each V) and 16 the MAC size of ascon-aead
        }
        else if (strncmp(GoosePublisher_getCryptoAlgo(self), "ascon", 5) == 0){
            len = 22 + 16; // 22 is the header of extension (TagLen (2) + for each V) and 16 the MAC size of ascon
        }
        else if (strncmp(GoosePublisher_getCryptoAlgo(self), "gmac", 4) == 0){
            len = 36 + 16; // 36 (22 + 14 for the IV) is the header of extension (TagLen (2) + for each V) and 16 the MAC size of gmac
        }
        else {
            len = 22 + 32; // 22 is the header of extension (TagLen (2) + for each V) and 32 the MAC size 
        }
        bufPos = BerEncoder_encodeTL(0x30, len, buffer, bufPos);

        /* Encode Authentication Tag Len*/
        // NOTE: This should account only the length of the authenication part.
        len = len - 2;
        bufPos = BerEncoder_encodeTL(0xa4, len, buffer, bufPos);

        /* Encode Version TLV */
        uint8_t version = 1;
        bufPos = BerEncoder_encodeUInt32WithTL(0x8b, version, buffer, bufPos);

        
        /* Encode Time of Current Key (sec)*/
        time_t seconds_since_epoch = time(NULL);
        unsigned long timeCurrentKey = (unsigned long)seconds_since_epoch;
        bufPos = BerEncoder_encodeUInt32WithTL(0x8c, timeCurrentKey, buffer, bufPos);


        /* Encode Time of Next Key (sec)*/
        int timeNextKey = 0;
        bufPos = BerEncoder_encodeUInt32WithTL(0x8d, timeNextKey, buffer, bufPos);

        /* Encode Initialization Vector (if applicable - 16 octets)*/

        /* Do the MAC first*/

        // printf("Crypto Algo %s\n", GoosePublisher_getCryptoAlgo(self));

        // Determine algorithm-specific parameters
        if (strncmp(algo, "hmac", 4) == 0) {
            if (sodium_init() == -1) {
                return -1;
            }
            extensionLength = 54;
            totalLengthOffset = 2;
            mac_bytes_size = crypto_auth_hmacsha256_BYTES;
        }else if (strncmp(algo, "gmac", 4) == 0) {
            if (sodium_init() == -1) {
                return -1;
            }

            extensionLength = 52; // 38 + 12 for the IV
            totalLengthOffset = 2;
            mac_bytes_size = crypto_aead_aes256gcm_ABYTES;

            randombytes_buf(nonce, sizeof nonce);

        }else if (strncmp(algo, "blake2b", 7) == 0) {
            if (sodium_init() == -1) {
                return -1;
            }
            extensionLength = 54;
            totalLengthOffset = 2;
            mac_bytes_size = crypto_generichash_BYTES;
        } else if (strncmp(algo, "blake2s", 7) == 0) {
            extensionLength = 54;
            totalLengthOffset = 2;
            mac_bytes_size = BLAKE2S_OUTBYTES;
        }else if (strncmp(algo, "ascon-aead", 10) == 0) {
            extensionLength = 38;
            totalLengthOffset = 2;
            mac_bytes_size = ASCON_TAG_SIZE;
        }else if (strncmp(algo, "ascon", 5) == 0) {
            extensionLength = 38;
            totalLengthOffset = 2;
            mac_bytes_size = CRYPTO_BYTES;
        }
        

        if (strncmp(algo, "gmac", 4) == 0) {            
            // printf("Nonce is: ");
            // for(unsigned int i = 0; i < crypto_aead_aes256gcm_NPUBBYTES; i++){
            //     printf("%.2x", nonce[i]);
            // }
            // printf("\n");

            bufPos = BerEncoder_encodeOctetString(0x90, nonce, crypto_aead_aes256gcm_NPUBBYTES, buffer, bufPos);
        }

        /* Encode Key ID*/
        int max_size = 4;
        unsigned char * keyID = (unsigned char *) "AAAA";
        uint8_t keyIDOctetString[max_size];
        memmove(keyIDOctetString, keyID, max_size);
        bufPos = BerEncoder_encodeOctetString(0x8e, keyIDOctetString, max_size, buffer, bufPos);
        
        // printf("Buffer pos: %d \n", bufPos);

        // printf("APDU len: %d\n", bufPos);
        // printf("Ext len: %d\n", extensionLength);
        // printf("Offset len: %d\n", totalLengthOffset);

        // Set length + extension (including MAC) for calculation of MAC
        // self->payloadLength = bufPos + extensionLength + totalLengthOffset;
        self->payloadLength = pdu_bufPos + extensionLength + totalLengthOffset;

        // Update buffer fields
        size_t gooseLength = self->payloadLength + 8;
        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;
        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = extensionLength + totalLengthOffset;

        int tagDataOffset = 0;
        
        // printf("VLAN USAGE: %d \n", GoosePublisher_getVlanUsage(self));

        if (GoosePublisher_getVlanUsage(self) == 0) {
            tagDataOffset = 12;
        }
        else {
            tagDataOffset = 16;
        }
        unsigned char *message = self->buffer + tagDataOffset;
        int dataLength = bufPos + self->payloadStart - tagDataOffset;

        // Allocate memory for hash and MAC
        hash = (unsigned char *)malloc(mac_bytes_size);
        macOctetString = (uint8_t *)malloc(mac_bytes_size);
        if (!hash || !macOctetString) {
            free(hash);
            free(macOctetString);
            return -1;
        }

        // printf("Message is: \n");
        // for(int i = 0; i < dataLength; i++){
        //     printf("%.2x", message[i]);
        // }
        // printf(" for size %d \n", dataLength);

        // Calculate hash based on algorithm

        if (strncmp(algo, "hmac", 4) == 0) {
            crypto_auth_hmacsha256(hash, message, dataLength, key);
        } else if (strncmp(algo, "gmac", 4) == 0) {
            if (crypto_aead_aes256gcm_is_available() == 0) {
                printf("AES GMAC NOT SUPPORTED \n");
                return -1;
            }

            unsigned char ciphertext[dataLength];

            crypto_aead_aes256gcm_encrypt_detached(
                ciphertext, hash, NULL,
                message, dataLength,
                NULL, 0,
                NULL, nonce, key);   
        } else if (strncmp(algo, "blake2b", 7) == 0) {
            crypto_generichash(hash, crypto_generichash_BYTES, message, dataLength, key, sizeof(key));
        } else if (strncmp(algo, "blake2s", 7) == 0) {
            blake2s(hash, BLAKE2S_OUTBYTES, message, dataLength, key, BLAKE2S_KEYBYTES);
        } else if (strncmp(algo, "ascon-aead", 10) == 0) {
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

            // printf("TAG LEN: %llu\n", tagLength);
        } else if (strncmp(algo, "ascon", 5) == 0) {
            crypto_auth(hash, message, dataLength, key);
        }

        memmove(macOctetString, hash, mac_bytes_size);

        // printf("Hash is: ");
        // for(unsigned int i = 0; i < mac_bytes_size; i++){
        //     printf("%.2x", hash[i]);
        // }
        // printf("\n");
        
        /* Encode MAC */

        bufPos = BerEncoder_encodeOctetString(0x8f, macOctetString, mac_bytes_size, buffer, bufPos); 
        
        self->extensionLength = bufPos - pdu_bufPos;
        // printf("Compare extenion lengths: %d vs %d", (bufPos - pdu_bufPos), extensionLength);
        // self->extensionLength = extensionLength + totalLengthOffset;
    }

    // printf("Extension len: %d \n", self->extensionLength);
    
    // printf("APDU:\n");
    // for(int32_t i = 0; i < bufPos; i++){
    //     printf("%.2x", buffer[i]);
    // }
    // printf("\n");

    return bufPos;
}

int
GoosePublisher_publish(GoosePublisher self, LinkedList dataSet)
{

    // Start measuring time
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start); // Start time

    uint8_t* buffer = self->buffer + self->payloadStart;

    size_t maxPayloadSize = GOOSE_MAX_MESSAGE_SIZE - self->payloadStart;

    self->payloadLength = createGoosePayload(self, dataSet, buffer, maxPayloadSize);

    // printf("Extension Len: %d\n", self->extensionLength);

    if (self->payloadLength == -1)
        return -1;

    self->sqNum++;

    if (self->sqNum == 0)
        self->sqNum = 1;

    if (strncmp(GoosePublisher_getCryptoAlgo(self), "none", 4) == 0){
        int lengthIndex = self->lengthField;

        size_t gooseLength = self->payloadLength + 8;

        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;

        // The "Reserved 1" field comes after the Length, 
        // therefore we apply the "Extension" length there.

        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = self->extensionLength;

        // TODO: The "Reserved 2" field comes after the "Reserved 1", 
        // therefore we apply the "CRC" there.
    }

    if (DEBUG_GOOSE_PUBLISHER)
        printf("GOOSE_PUBLISHER: send GOOSE message\n");

    // Measure and print time
    clock_gettime(CLOCK_MONOTONIC, &end);

    // For timestamp
    struct timespec ts_send;
    clock_gettime(CLOCK_REALTIME, &ts_send);
    
    Ethernet_sendPacket_bak(self->ethernetSocket, self->buffer, self->payloadStart + self->payloadLength);
    // Ethernet_sendPacket(self->ethernetSocket, self->buffer, self->payloadStart + self->payloadLength, &ts_send);

    double time_spent = (end.tv_sec - start.tv_sec) * 1000.0;
    time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0;
    // printf("%s Time measured: %.8f milliseconds.\n", GoosePublisher_getCryptoAlgo(self), time_spent);
    
    // printf("TX: %ld.%09ld\n",
    //    ts_send.tv_sec,
    //    ts_send.tv_nsec);

    // For timestamp
    // Absolute microseconds since epoch
    long long t_us = (long long)ts_send.tv_sec * 1000000LL + ts_send.tv_nsec / 1000;

    // long long t_us = 0LL;
    // if (ts_send.tv_sec != 0) {
    //     // Timestamp captured at kernel network driver handoff
    //     t_us = (long long)ts_send.tv_sec * 1000000LL + ts_send.tv_nsec / 1000;
    // } else {
    //     printf("Warning: Hardware/Software timestamp missing on sent packet\n");
    // }

    // Save the result to the file
    FILE *file = fopen(self->filename, "a");
    if (file == NULL) {
        perror("Error opening file");
    } else {
        fprintf(file, "%.8f,%lld\n", time_spent, t_us);
        fclose(file);
    }

    return 0;
}

int
GoosePublisher_publishAndDump(GoosePublisher self, LinkedList dataSet, char *msgBuf, int32_t *msgLen, int32_t bufSize)
{
    int rc = GoosePublisher_publish(self, dataSet);

    if (rc == 0)
            {
        int copied = self->payloadStart + self->payloadLength;

        if (bufSize < copied)
            copied = bufSize;

        memcpy(msgBuf, self->buffer, copied);
        *msgLen = copied;
    }

    return rc;
}
