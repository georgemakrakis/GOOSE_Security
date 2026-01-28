/*
 * goose_publisher_example.c
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

#include "mms_value.h"
#include "goose_publisher.h"
#include "goose_receiver.h"
#include "hal_thread.h"


void printLinkedList(LinkedList list){

    LinkedList valueElement = LinkedList_getNext(list);
    // LinkedList valueElement = LinkedList_get(list, 2);
    char buf[1024];
    while (valueElement) {

        MmsValue* value = (MmsValue*) LinkedList_getData(valueElement);
        if (value) {
            MmsValue_printToBuffer(value, buf, 1024);
            printf("%s\n", buf);
        }

        valueElement = LinkedList_getNext(valueElement);
    }
}

/* has to be executed as root! */
int
main(int argc, char **argv)
{
    char *interface;

    if (argc > 1)
        interface = argv[1];
    else
        // interface = "eth0";
        interface = "lo";

    printf("Using interface %s\n", interface);

    LinkedList dataSetValues = LinkedList_create();
    LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1234));
    LinkedList_add(dataSetValues, MmsValue_newBinaryTime(true));
    LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(5678));

    CommParameters gooseCommParameters;

    gooseCommParameters.appId = 1000;
    gooseCommParameters.dstAddress[0] = 0x01;
    gooseCommParameters.dstAddress[1] = 0x0c;
    gooseCommParameters.dstAddress[2] = 0xcd;
    gooseCommParameters.dstAddress[3] = 0x01;
    gooseCommParameters.dstAddress[4] = 0x00;
    gooseCommParameters.dstAddress[5] = 0x01;
    gooseCommParameters.vlanId = 0;
    gooseCommParameters.vlanPriority = 4;

    /*
     * Create a new GOOSE publisher instance. As the second parameter the interface
     * name can be provided (e.g. "eth0" on a Linux system). If the second parameter
     * is NULL the interface name as defined with CONFIG_ETHERNET_INTERFACE_ID in
     * stack_config.h is used.
     */
    GoosePublisher publisher = GoosePublisher_create(&gooseCommParameters, interface);

    if (publisher) {
        GoosePublisher_setGoCbRef(publisher, "simpleIOGenericIO/LLN0$GO$gcbAnalogValues");
        GoosePublisher_setConfRev(publisher, 1);
        GoosePublisher_setDataSetRef(publisher, "simpleIOGenericIO/LLN0$AnalogValues");
        GoosePublisher_setTimeAllowedToLive(publisher, 500);

        int i = 0;
        uint32_t prev_stNum = 0; 

        for (i = 0; i < 4; i++) {
        // for (i = 0; i < 2; i++) {
            Thread_sleep(4000);
            // Thread_sleep(2000);

            // GoosePublisher_setStNum(publisher, prev_stNum);

            // LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1234));
            // LinkedList_add(dataSetValues, MmsValue_newBinaryTime(true));
            // LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(5678));

            if (i == 2) {
                
                LinkedList third = LinkedList_get(dataSetValues, 2);
                MmsValue* value = (MmsValue*) LinkedList_getData(third);

                if(LinkedList_remove(dataSetValues, value)){
                    // LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1000));
                    
                    // char buffer[1024];
                    // MmsValue_printToBuffer(dataSetValues, buffer, 1024);
                    // printf("  allData is : %s\n", buffer);
                    LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1000));
                    printLinkedList(dataSetValues);
                    printf("dataSetValues size: %i\n", LinkedList_size(dataSetValues));
                }

            }


            if (GoosePublisher_publish(publisher, dataSetValues) == -1) {
                printf("Error sending message!\n");
            }

            GoosePublisher_increaseStNum(publisher);
            // GoosePublisher_setTimeAllowedToLive(publisher, 500);
        }

        GoosePublisher_destroy(publisher);
    }
    else {
        printf("Failed to create GOOSE publisher. Reason can be that the Ethernet interface doesn't exist or root permission are required.\n");
    }

    LinkedList_destroyDeep(dataSetValues, (LinkedListValueDeleteFunction) MmsValue_delete);

    return 0;
}




