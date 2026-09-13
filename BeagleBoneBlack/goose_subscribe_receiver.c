/*
 * goose_subscriber_example.c
 *
 * This is an example for a standalone GOOSE subscriber
 *
 * Has to be started as root in Linux.
 */

#include "goose_receiver.h"
#include "goose_subscriber.h"
#include "hal_thread.h"
#include "linked_list.h"

#include <stdlib.h>
#include <stdio.h>
#include <signal.h>

#include <errno.h>   // for errno
#include <limits.h>  // for INT_MAX, INT_MIN

static int running = 1;

static void
sigint_handler(int signalId)
{
    running = 0;
}

static void
gooseListener(GooseSubscriber subscriber, void* parameter)
{
    // printf("GOOSE event:\n");
    // printf("  stNum: %u sqNum: %u\n", GooseSubscriber_getStNum(subscriber),
    //         GooseSubscriber_getSqNum(subscriber));
    // printf("  timeToLive: %u\n", GooseSubscriber_getTimeAllowedToLive(subscriber));

    // uint64_t timestamp = GooseSubscriber_getTimestamp(subscriber);

    // printf("  timestamp: %u.%u\n", (uint32_t) (timestamp / 1000), (uint32_t) (timestamp % 1000));
    // printf("  message is %s\n", GooseSubscriber_isValid(subscriber) ? "valid" : "INVALID");

    MmsValue* values = GooseSubscriber_getDataSetValues(subscriber);

    char buffer[1024];

    MmsValue_printToBuffer(values, buffer, 1024);

    // printf("  allData: %s\n", buffer);
}

int
main(int argc, char** argv)
{
    GooseReceiver receiver = GooseReceiver_create();

    int dataSetEntries = 3; // TODO: Calculate in bytes for reporting purposes

    if (argc > 1) {
        printf("Set interface id: %s\n", argv[1]);
        GooseReceiver_setInterfaceId(receiver, argv[1]);

        if (strcmp(argv[2], "hmac") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "hmac");
        } else if  (strcmp(argv[2], "gmac") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "gmac");
        }else if (strcmp(argv[2], "blake2b") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "blake2b");
        }else if (strcmp(argv[2], "blake2s") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "blake2s");
        }else if (strcmp(argv[2], "ascon") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "ascon");
        }else if (strcmp(argv[2], "ascon-aead") == 0){
            GooseReceiver_setCryptoAlgo(receiver, "ascon-aead");
        }else{
            GooseReceiver_setCryptoAlgo(receiver, "none");
        }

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

        GooseReceiver_setLogFile(receiver, dataSetEntries);
        
    }
    else {
        printf("Using interface eth1\n");
        GooseReceiver_setInterfaceId(receiver, "eth1");

        printf("Using HMAC as crypto algo\n");
        GooseReceiver_setCryptoAlgo(receiver, "hmac");
    }


    int useVlanTag=0;
    GooseReceiver_setVlanUsage(receiver, useVlanTag);

    // GooseSubscriber subscriber = GooseSubscriber_create("simpleIOGenericIO/LLN0$GO$gcbAnalogValues", NULL);
    
    
    // For the Arduino (test)
    GooseSubscriber subscriber = GooseSubscriber_create("simpleEmerg/LLN0$GO$gcbEmergValues", NULL);

    uint8_t dstMac[6] = {0x01,0x0c,0xcd,0x01,0x00,0x01};
    GooseSubscriber_setDstMac(subscriber, dstMac);
    GooseSubscriber_setAppId(subscriber, 1000);

    GooseSubscriber_setListener(subscriber, gooseListener, NULL);

    GooseReceiver_addSubscriber(receiver, subscriber);

    GooseReceiver_start(receiver);
    // printf("Start..");

    if (GooseReceiver_isRunning(receiver)) {
        signal(SIGINT, sigint_handler);

        printf("Running..\n");
        while (running) {
            Thread_sleep(1);
        }
    }
    else {
        printf("Failed to start GOOSE subscriber. Reason can be that the Ethernet interface doesn't exist or root permission are required.\n");
    }

    GooseReceiver_stop(receiver);

    GooseReceiver_destroy(receiver);

    return 0;
}