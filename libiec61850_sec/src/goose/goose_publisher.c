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
#include "ascon_wrapper.h"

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

GoosePublisher
GoosePublisher_createEx(CommParameters* parameters, const char* interfaceID, bool useVlanTag, const char * cryptoAlgo)
{
    GoosePublisher self = (GoosePublisher) GLOBAL_CALLOC(1, sizeof(struct sGoosePublisher));

    if (self) {

        GoosePublisher_setCryptoAlgo(self, cryptoAlgo);

        GoosePublisher_setLogFile(self);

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
GoosePublisher_setLogFile(GoosePublisher self){
    // Get current timestamp for the filename
    time_t now;
    time(&now);
    struct tm *tm_info = localtime(&now);
    char timestamp[20];
    strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", tm_info);

    // Create the filename with prefix and timestamp
    snprintf(self->filename, sizeof(self->filename), "results/publisher_%s_%s.txt", GoosePublisher_getCryptoAlgo(self), timestamp);
}


GoosePublisher
GoosePublisher_create(CommParameters* parameters, const char* interfaceID, const char * cryptoAlgo)
{
    return GoosePublisher_createEx(parameters, interfaceID, true, cryptoAlgo);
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

    // Start measuring time
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start); // Start time

    /* Do the MAC first*/

    printf("BUFFER is: \n");
    for(int i = 16; i < bufPos + self->payloadStart; i++){
        printf("%.2x", self->buffer[i]);
    }
    printf("\n");

    printf("Crypto Algo %s\n", GoosePublisher_getCryptoAlgo(self));
    unsigned char *hash;
    uint8_t *macOctetString;
    uint32_t mac_bytes_size;
    if (strncmp(GoosePublisher_getCryptoAlgo(self), "hmac", 4) == 0){

        // Set length + extension (including MAC) for calculation of MAC
        self->payloadLength = bufPos + 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        int lengthIndex = self->lengthField;

        size_t gooseLength = self->payloadLength + 8;

        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;

        // Set reservred 1 in extension (including MAC) in calculation of MAC
        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        // int max_size = bufPos;
        unsigned char *message = self->buffer + 16;
        int dataLength = bufPos + self->payloadStart - 16;

        if (sodium_init() == -1) {
            return 1;
        }

        printf("Message is: \n");
        for(int i = 0; i < dataLength; i++){
            printf("%.2x", message[i]);
        }
        printf(" for size %d \n", dataLength);

        // unsigned char hash[crypto_auth_hmacsha256_BYTES];
        hash = (unsigned char *)malloc(crypto_auth_hmacsha256_BYTES);

        // TODO: key should be passed as parameter from the C file that is using this lib
        unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

        crypto_auth_hmacsha256(hash, message, dataLength, key);

        macOctetString = (uint8_t *)malloc(crypto_auth_hmacsha256_BYTES);
        memmove(macOctetString, hash, crypto_auth_hmacsha256_BYTES);

        printf("Hash is: ");
        for(unsigned int i = 0; i < crypto_auth_hmacsha256_BYTES; i++){
            printf("%.2x", hash[i]);
        }
        printf("\n");

        mac_bytes_size = crypto_auth_hmacsha256_BYTES;

        clock_gettime(CLOCK_MONOTONIC, &end); // End time
        // Calculate time difference in milliseconds
        double time_spent = (end.tv_sec - start.tv_sec) * 1000.0; // Seconds to milliseconds
        time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0; // Nanoseconds to milliseconds
        
        printf("HMAC Time measured: %.8f milliseconds.\n", time_spent);

        // Save the result to the file
        FILE *file = fopen(self->filename, "a"); // Open in append mode
        if (file == NULL) {
            perror("Error opening file");
            return 1;
        }
        fprintf(file, "%.8f\n", time_spent);
        fclose(file);

    }
    else if (strncmp(GoosePublisher_getCryptoAlgo(self), "blake2b", 7) == 0){
        // int max_size = bufPos;

        // Set length + extension (including MAC) for calculation of MAC
        self->payloadLength = bufPos + 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        int lengthIndex = self->lengthField;

        size_t gooseLength = self->payloadLength + 8;

        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;

        // Set reservred 1 in extension (including MAC) in calculation of MAC
        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        // int max_size = bufPos;
        unsigned char *message = self->buffer + 16;
        int dataLength = bufPos + self->payloadStart - 16;

        if (sodium_init() == -1) {
            return 1;
        }

        // printf("Message is: \n");
        // for(int i = 0; i < max_size; i++){
        //     printf("%.2x", message[i]);
        // }
        // printf(" for size %d \n", max_size);

        // unsigned char hash[crypto_generichash_BYTES];
        hash = (unsigned char *)malloc(crypto_generichash_BYTES);

        // TODO: key should be passed as parameter from the C file that is using this lib
        unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

        crypto_generichash(
            hash, crypto_generichash_BYTES,
            (const unsigned char *)message, dataLength,
            key, sizeof(key)
        );

        // uint8_t macOctetString[crypto_generichash_BYTES];
        macOctetString = (uint8_t *)malloc(crypto_generichash_BYTES);
        memmove(macOctetString, hash, crypto_generichash_BYTES);

        // printf("Hash is: ");
        // for(unsigned int i = 0; i < crypto_generichash_BYTES; i++){
        //     printf("%.2x", hash[i]);
        // }
        // printf("\n");

        mac_bytes_size = crypto_generichash_BYTES;

        clock_gettime(CLOCK_MONOTONIC, &end); // End time
        // Calculate time difference in milliseconds
        double time_spent = (end.tv_sec - start.tv_sec) * 1000.0; // Seconds to milliseconds
        time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0; // Nanoseconds to milliseconds
        
        printf("BLAKE2b Time measured: %.8f milliseconds.\n", time_spent);

        // Save the result to the file
        FILE *file = fopen(self->filename, "a"); // Open in append mode
        if (file == NULL) {
            perror("Error opening file");
            return 1;
        }
        fprintf(file, "%.8f\n", time_spent);
        fclose(file);
    }
    else if (strncmp(GoosePublisher_getCryptoAlgo(self), "blake2s", 7) == 0){
        // int max_size = bufPos;
        
        // Set length + extension (including MAC) for calculation of MAC
        self->payloadLength = bufPos + 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        int lengthIndex = self->lengthField;

        size_t gooseLength = self->payloadLength + 8;

        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;

        // Set reservred 1 in extension (including MAC) in calculation of MAC
        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = 54 + 2; // 54 is the extension length + 2 of the SEQ Len

        // int max_size = bufPos;
        unsigned char *message = self->buffer + 16;
        int dataLength = bufPos + self->payloadStart - 16;

        if (sodium_init() == -1) {
            return 1;
        }

        // printf("Message is: \n");
        // for(int i = 0; i < max_size; i++){
        //     printf("%.2x", message[i]);
        // }
        // printf(" for size %d \n", max_size);

        // unsigned char hash[BLAKE2S_OUTBYTES];
        hash = (unsigned char *)malloc(BLAKE2S_OUTBYTES);

        // TODO: key should be passed as parameter from the C file that is using this lib
        unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

        blake2s(hash, BLAKE2S_OUTBYTES, message, dataLength, key, BLAKE2S_KEYBYTES);

        // uint8_t macOctetString[BLAKE2S_OUTBYTES];
        macOctetString = (uint8_t *)malloc(BLAKE2S_OUTBYTES);
        memmove(macOctetString, hash, BLAKE2S_OUTBYTES);

        // printf("Hash is: ");
        // for(unsigned int i = 0; i < BLAKE2S_OUTBYTES; i++){
        //     printf("%.2x", hash[i]);
        // }
        // printf("\n");

        mac_bytes_size = BLAKE2S_OUTBYTES;

        clock_gettime(CLOCK_MONOTONIC, &end); // End time
        // Calculate time difference in milliseconds
        double time_spent = (end.tv_sec - start.tv_sec) * 1000.0; // Seconds to milliseconds
        time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0; // Nanoseconds to milliseconds
        
        printf("BLAKE2s Time measured: %.8f milliseconds.\n", time_spent);

        // Save the result to the file
        FILE *file = fopen(self->filename, "a"); // Open in append mode
        if (file == NULL) {
            perror("Error opening file");
            return 1;
        }
        fprintf(file, "%.8f\n", time_spent);
        fclose(file);
    }
    else if (strncmp(GoosePublisher_getCryptoAlgo(self), "ascon", 5) == 0){
        // int max_size = bufPos;

        // Set length + extension (including MAC) for calculation of MAC
        self->payloadLength = bufPos + 38 + 2; // 38 is the extension length + 2 of the SEQ Len

        int lengthIndex = self->lengthField;

        size_t gooseLength = self->payloadLength + 8;

        self->buffer[lengthIndex] = gooseLength / 256;
        self->buffer[lengthIndex + 1] = gooseLength & 0xff;

        // Set reservred 1 in extension (including MAC) in calculation of MAC
        self->buffer[lengthIndex + 2] = 0x00;
        self->buffer[lengthIndex + 3] = 38 + 2; // 54 is the extension length + 2 of the SEQ Len

        // int max_size = bufPos;
        unsigned char *message = self->buffer + 16;
        int dataLength = bufPos + self->payloadStart - 16;

        printf("Message is: \n");
        for(int i = 0; i < dataLength; i++){
            printf("%.2x", message[i]);
        }
        printf(" for size %d \n", dataLength);

        // unsigned char hash[CRYPTO_BYTES];
        hash = (unsigned char *)malloc(CRYPTO_BYTES);

        // TODO: key should be passed as parameter from the C file that is using this lib
        unsigned char key[] = {0xb2, 0x60, 0x74, 0x47, 0x91, 0xfc, 0x34, 0x90, 0xf8, 0xce, 0x45, 0x53, 0x45, 0xe1, 0xeb, 0x9d, 0x16, 0x72, 0x3e, 0x79, 0x9a, 0x6e, 0xbc, 0xcc, 0x6f, 0x7b, 0x63, 0x0f, 0x14, 0xcc, 0xdf, 0x5b};

        ascon_auth(message, dataLength, key, hash);
        
        // uint8_t macOctetString[CRYPTO_BYTES];
        macOctetString = (uint8_t *)malloc(CRYPTO_BYTES);
        memmove(macOctetString, hash, CRYPTO_BYTES);

        printf("Hash is: ");
        for(unsigned int i = 0; i < CRYPTO_BYTES; i++){
            printf("%.2x", hash[i]);
        }
        printf("\n");

        mac_bytes_size = CRYPTO_BYTES;

        clock_gettime(CLOCK_MONOTONIC, &end); // End time
        // Calculate time difference in milliseconds
        double time_spent = (end.tv_sec - start.tv_sec) * 1000.0; // Seconds to milliseconds
        time_spent += (end.tv_nsec - start.tv_nsec) / 1000000.0; // Nanoseconds to milliseconds
        
        printf("ASCON Time measured: %.8f milliseconds.\n", time_spent);

        // Save the result to the file
        FILE *file = fopen(self->filename, "a"); // Open in append mode
        if (file == NULL) {
            perror("Error opening file");
            return 1;
        }
        fprintf(file, "%.8f\n", time_spent);
        fclose(file);
    }
    

    if (strncmp(GoosePublisher_getCryptoAlgo(self), "none", 4) != 0){

        printf("NOT NONE!!!!!!!!!!!!\n");
        // Have the length up to this point to then calculate the "Extension" one
        int32_t pdu_bufPos = bufPos;

        /* Encode Sequence Len*/
        // NOTE: I leave them static for now, these need to be calculated as:
        // (tag, len(next fields))
        uint8_t len = 0;
        if (strncmp(GoosePublisher_getCryptoAlgo(self), "ascon", 5) == 0){
            len = 22 + 16; // 22 is the header of extension (TagLen (2) + for each V) and 16 the MAC size of ascon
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

        // TODO: unsigned integer value
        /* Encode Time of Current Key (sec)*/
        // int max_size = 4;
        // unsigned char * timeCurrentKey = (unsigned char *) "1111";
        // uint8_t timeCurrentKeyOctetString[max_size];
        // memmove(timeCurrentKeyOctetString, timeCurrentKey, max_size);
        // bufPos = BerEncoder_encodeOctetString(0x8c, timeCurrentKeyOctetString, max_size, buffer, bufPos);

        time_t seconds_since_epoch = time(NULL);
        unsigned long timeCurrentKey = (unsigned long)seconds_since_epoch;
        bufPos = BerEncoder_encodeUInt32WithTL(0x8c, timeCurrentKey, buffer, bufPos);


        /* Encode Time of Next Key (sec)*/
        // TODO: signed integer value. 1 or 2 bytes? The 2 papers mention both. need the standard
        // max_size = 1;
        // unsigned char * timeNextKey = (unsigned char *) "0";
        // uint8_t timeNextKeyOctetString[max_size];
        // memmove(timeNextKeyOctetString, timeNextKey, max_size);
        // bufPos = BerEncoder_encodeOctetString(0x8d, timeNextKeyOctetString, max_size, buffer, bufPos);

        int timeNextKey = 0;
        bufPos = BerEncoder_encodeUInt32WithTL(0x8d, timeNextKey, buffer, bufPos);

        /* Encode Initialization Vector (if applicable - 16 octets)*/

        /* Encode Key ID*/
        int max_size = 4;
        unsigned char * keyID = (unsigned char *) "AAAA";
        uint8_t keyIDOctetString[max_size];
        memmove(keyIDOctetString, keyID, max_size);
        bufPos = BerEncoder_encodeOctetString(0x8e, keyIDOctetString, max_size, buffer, bufPos);
        
        // printf("Buffer pos: %d \n", bufPos);
        
        /* Encode MAC */

        bufPos = BerEncoder_encodeOctetString(0x8f, macOctetString, mac_bytes_size, buffer, bufPos); 
        
        self->extensionLength = bufPos - pdu_bufPos;
    }

    // printf("Extension len: %d \n", self->extensionLength);
    
    printf("APDU:\n");
    for(int32_t i = 0; i < bufPos; i++){
        printf("%.2x", buffer[i]);
    }
    printf("\n");

    return bufPos;
}

int
GoosePublisher_publish(GoosePublisher self, LinkedList dataSet)
{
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

    

    Ethernet_sendPacket(self->ethernetSocket, self->buffer, self->payloadStart + self->payloadLength);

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
