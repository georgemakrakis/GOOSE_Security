#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

#include "mms_value.h"
#include "goose_publisher.h"
#include "hal_thread.h"
#include <errno.h>   // for errno
#include <limits.h>  // for INT_MAX, INT_MIN

/* has to be executed as root! */
int
main(int argc, char **argv)
{
    char *interface;
    int dataSetEntries = 3; // TODO: Calculate in bytes for reporting purposes

    if (argc > 1){
        interface = argv[1];
        
        errno = 0;
        char *p;
        long conv = strtol(argv[3], &p, 10);

        // Check for errors: e.g., the string does not represent an integer
        // or the integer is larger than int
        if (errno != 0 || *p != '\0' || conv > INT_MAX || conv < INT_MIN) {
            // Put here the handling of the error, like exiting the program with
            // an error message
            printf("Erroneous dataSetEntries parameter \n");
            return 1;
        } 
        else {
            // No error
            dataSetEntries = conv;

        }
    }
    else{
        interface = "eth1";
    }
        
    printf("Using interface %s\n", interface);
    printf("Using dataSetEntries %d\n", dataSetEntries);

    LinkedList dataSetValues = LinkedList_create();

    LinkedList_add(dataSetValues, MmsValue_newBoolean(true));

    // LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1234));
    // LinkedList_add(dataSetValues, MmsValue_newBinaryTime(false));
    // LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(5678));

    if(dataSetEntries > 3){
        for (int i = 3; i < dataSetEntries; i++){
            LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(5678));
        }   
    }

    CommParameters gooseCommParameters;

    gooseCommParameters.appId = 1000;
    gooseCommParameters.dstAddress[0] = 0x01;
    gooseCommParameters.dstAddress[1] = 0x0c;
    gooseCommParameters.dstAddress[2] = 0xcd;
    gooseCommParameters.dstAddress[3] = 0x01;
    gooseCommParameters.dstAddress[4] = 0x00;
    gooseCommParameters.dstAddress[5] = 0x01;
    // gooseCommParameters.vlanId = 0;
    // gooseCommParameters.vlanPriority = 4;

    /*
     * Create a new GOOSE publisher instance. As the second parameter the interface
     * name can be provided (e.g. "eth0" on a Linux system). If the second parameter
     * is NULL the interface name as defined with CONFIG_ETHERNET_INTERFACE_ID in
     * stack_config.h is used.
     */
    // GoosePublisher publisher = GoosePublisher_create(&gooseCommParameters, interface, "");
    GoosePublisher publisher = NULL;
    int useVlanTag=0;

    if (strcmp(argv[2], "hmac") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "hmac", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag,"hmac", dataSetEntries);
    }else if (strcmp(argv[2], "gmac") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "gmac", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "gmac", dataSetEntries);
    }else if (strcmp(argv[2], "blake2b") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "blake2b", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "blake2b", dataSetEntries);
    }else if (strcmp(argv[2], "blake2s") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "blake2s", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "blake2s", dataSetEntries);
    }else if (strcmp(argv[2], "ascon") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "ascon", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "ascon", dataSetEntries);
    }else if (strcmp(argv[2], "ascon-aead") == 0){
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "ascon-aead", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "ascon-aead", dataSetEntries);
    }else{
        // publisher = GoosePublisher_create(&gooseCommParameters, interface, "none", dataSetEntries);
        publisher = GoosePublisher_createEx(&gooseCommParameters, interface, useVlanTag, "none", dataSetEntries);
    }

    if (publisher) {
        GoosePublisher_setGoCbRef(publisher, "simpleEmerg/LLN0$GO$gcbEmergValues");
        GoosePublisher_setConfRev(publisher, 1);
        GoosePublisher_setDataSetRef(publisher, "simpleEmerg/LLN0$EmergVal");
        GoosePublisher_setTimeAllowedToLive(publisher, 500);

        int i = 0;

        // for (i = 0; i < 10000; i++) {
        for (i = 0; i < 1000; i++) {
        // for (i = 0; i < 100; i++) {
        // for (i = 0; i < 1; i++) {
            // Thread_sleep(500); 
            Thread_sleep(31); //≈32 frames/s per T1-1 Case Study.

             if (GoosePublisher_publish(publisher, dataSetValues) == -1) {
                printf("Error sending message!\n");
            }
        }

        GoosePublisher_destroy(publisher);
    }
    else {
        printf("Failed to create GOOSE publisher. Reason can be that the Ethernet interface doesn't exist or root permission are required.\n");
    }

    LinkedList_destroyDeep(dataSetValues, (LinkedListValueDeleteFunction) MmsValue_delete);

    return 0;
}