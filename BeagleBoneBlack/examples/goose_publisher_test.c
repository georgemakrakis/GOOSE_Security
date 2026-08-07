#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

#include "goose_publisher.h"
#include "hal_thread.h"

int main()
{
    printf("Starting GOOSE publisher\n");

    /*
     * Communication parameters
     */
    CommParameters parameters;

    parameters.appId = 0x1000;

    parameters.dstAddress[0] = 0x01;
    parameters.dstAddress[1] = 0x0C;
    parameters.dstAddress[2] = 0xCD;
    parameters.dstAddress[3] = 0x01;
    parameters.dstAddress[4] = 0x00;
    parameters.dstAddress[5] = 0x01;

    parameters.vlanId = 0;
    parameters.vlanPriority = 4;


    /*
     * Create publisher on Ethernet interface
     */
    GoosePublisher publisher =
        GoosePublisher_create(&parameters, "eth0");


    if (publisher == NULL) {
        printf("Failed to create GOOSE publisher\n");
        return -1;
    }


    LinkedList dataSetValues = LinkedList_create();

    LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(1234));
    LinkedList_add(dataSetValues, MmsValue_newBinaryTime(false));
    LinkedList_add(dataSetValues, MmsValue_newIntegerFromInt32(5678));


    int i = 0;

    for (i = 0; i < 5; i++) {
        Thread_sleep(500);

        if (GoosePublisher_publish(publisher, dataSetValues) == -1) {
            printf("Error sending message!\n");
        }
    }


    GoosePublisher_destroy(publisher);

    printf("Finished\n");

    return 0;
}