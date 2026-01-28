#include "iec61850_server.h"
#include "hal_thread.h"
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <time.h>

#include "static_model.h"

static int running = 0;
static IedServer iedServer = NULL;

void
sigint_handler(int signalId)
{
    running = 0;
}

static ControlHandlerResult
controlHandlerForBinaryOutput(ControlAction action, void* parameter, MmsValue* value, bool test)
{
    if (test)
        return CONTROL_RESULT_FAILED;

    if (MmsValue_getType(value) == MMS_BOOLEAN) {
        printf("received binary control command: ");

        if (MmsValue_getBoolean(value))
            printf("on\n");
        else
            printf("off\n");
    }
    else
        return CONTROL_RESULT_FAILED;

    uint64_t timeStamp = Hal_getTimeInMs();

    if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO1) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO2) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO2_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO2_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO3) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO3_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO3_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO4) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO4_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO4_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO5) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO5_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO5_stVal, value);
    }


    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO6) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO6_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO6_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO7) {
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO7_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO7_stVal, value);
    }

    else if (parameter == IEDMODEL_GenericIO_RBGGIO1_SPCSO8) {
        printf("AAAA");
        IedServer_updateUTCTimeAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO8_t, timeStamp);
        IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO8_stVal, value);
    }

    else {
        printf("BBBBB");
        return CONTROL_RESULT_FAILED;
    }

    return CONTROL_RESULT_OK;
}


static void
connectionHandler (IedServer self, ClientConnection connection, bool connected, void* parameter)
{
    if (connected)
        printf("Connection opened\n");
    else
        printf("Connection closed\n");
}

static void
rcbEventHandler(void* parameter, ReportControlBlock* rcb, ClientConnection connection, IedServer_RCBEventType event, const char* parameterName, MmsDataAccessError serviceError)
{
    printf("RCB: %s event: %i\n", ReportControlBlock_getName(rcb), event);

    if ((event == RCB_EVENT_SET_PARAMETER) || (event == RCB_EVENT_GET_PARAMETER)) {
        printf("  param:  %s\n", parameterName);
        printf("  result: %i\n", serviceError);
    }

    if (event == RCB_EVENT_ENABLE) {
        char* rptId = ReportControlBlock_getRptID(rcb);
        printf("   rptID:  %s\n", rptId);
        char* dataSet = ReportControlBlock_getDataSet(rcb);
        printf("   datSet: %s\n", dataSet);

        free(rptId);
        free(dataSet);
    }
}

int
main(int argc, char** argv)
{
    int tcpPort = 102;

    if (argc > 1) {
        tcpPort = atoi(argv[1]);
    }

    printf("Using libIEC61850 version %s\n", LibIEC61850_getVersionString());

    /* Create new server configuration object */
    IedServerConfig config = IedServerConfig_create();

    /* Set buffer size for buffered report control blocks to 200000 bytes */
    IedServerConfig_setReportBufferSize(config, 200000);

    /* Set stack compliance to a specific edition of the standard (WARNING: data model has also to be checked for compliance) */
    IedServerConfig_setEdition(config, IEC_61850_EDITION_2);

    /* Set the base path for the MMS file services */
    IedServerConfig_setFileServiceBasePath(config, "./vmd-filestore/");

    /* disable MMS file service */
    IedServerConfig_enableFileService(config, false);

    /* enable dynamic data set service */
    IedServerConfig_enableDynamicDataSetService(config, true);

    /* disable log service */
    IedServerConfig_enableLogService(config, false);

    /* set maximum number of clients */
    IedServerConfig_setMaxMmsConnections(config, 2);

    /* Create a new IEC 61850 server instance */
    iedServer = IedServer_createWithConfig(&iedModel, NULL, config);

    /* configuration object is no longer required */
    IedServerConfig_destroy(config);

    /* set the identity values for MMS identify service */
    IedServer_setServerIdentity(iedServer, "SEL", "SEL-787 basic example", "1.4.2");

    /* Install handler for operate command */
    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO1);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO2,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO2);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO3,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO3);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO4,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO4);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO5,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO5);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO6,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO6);
    
    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO7,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO7);

    IedServer_setControlHandler(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO8,
            (ControlHandler) controlHandlerForBinaryOutput,
            IEDMODEL_GenericIO_RBGGIO1_SPCSO8);

    IedServer_setConnectionIndicationHandler(iedServer, (IedConnectionIndicationHandler) connectionHandler, NULL);

    IedServer_setRCBEventHandler(iedServer, rcbEventHandler, NULL);

    /* By default access to variables with FC=DC and FC=CF is not allowed.
     * This allow to write to simpleIOGenericIO/GGIO1.NamPlt.vendor variable used
     * by iec61850_client_example1.
     */
    IedServer_setWriteAccessPolicy(iedServer, IEC61850_FC_DC, ACCESS_POLICY_ALLOW);
    IedServer_setWriteAccessPolicy(iedServer, IEC61850_FC_CO, ACCESS_POLICY_ALLOW);
    // IedServer_setWriteAccessPolicy(iedServer, IEC61850_FC_ST, ACCESS_POLICY_ALLOW);

    /* MMS server will be instructed to start listening for client connections. */
    IedServer_start(iedServer, tcpPort);

    if (!IedServer_isRunning(iedServer)) {
        printf("Starting server failed (maybe need root permissions or another server is already using the port)! Exit.\n");
        IedServer_destroy(iedServer);
        exit(-1);
    }

    running = 1;

    signal(SIGINT, sigint_handler);

    float t = 0.f;
    bool new_st = false;
    int new_ctl = 0;
    int count = 0;

    // MmsValue* new_ctl = MmsValue_newIntegerFromInt8(0);
    // MmsValue_newBoolean(new_ctl);
    // MmsValue_setBoolean(new_ctl, true);
    

    while (running) {
        uint64_t timestamp = Hal_getTimeInMs();

        t += 0.1f;

        float an1 = sinf(t);
        float an2 = sinf(t + 1.f);
        float an3 = sinf(t + 2.f);
        float an4 = sinf(t + 3.f);

        Timestamp iecTimestamp;

        Timestamp_clearFlags(&iecTimestamp);
        Timestamp_setTimeInMilliseconds(&iecTimestamp, timestamp);
        Timestamp_setLeapSecondKnown(&iecTimestamp, true);

        /* toggle clock-not-synchronized flag in timestamp */
        if (((int) t % 2) == 0)
            Timestamp_setClockNotSynchronized(&iecTimestamp, true);

        IedServer_lockDataModel(iedServer);

        // IedServer_updateTimestampAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn1_t, &iecTimestamp);
        // IedServer_updateFloatAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn1_mag_f, an1);

        // IedServer_updateTimestampAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn2_t, &iecTimestamp);
        // IedServer_updateFloatAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn2_mag_f, an2);

        // IedServer_updateTimestampAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn3_t, &iecTimestamp);
        // IedServer_updateFloatAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn3_mag_f, an3);

        // IedServer_updateTimestampAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn4_t, &iecTimestamp);
        // IedServer_updateFloatAttributeValue(iedServer, IEDMODEL_GenericIO_GGIO1_AnIn4_mag_f, an4);

         // An example of an altered value, that when changed it will be reported to the client.
        if (count == 1000){
            
            IedServer_updateBooleanAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_stVal, new_st);
            IedServer_updateBooleanAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO5_stVal, new_st);
            // IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_Oper_ctlNum, new_ctl);

            // NOTE: Having touble changing also the Oper.ctlNum to check if can be retrieved by the client
            // IedServer_updateCtlModel(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_Oper_ctlVal, ctlModelVal);
            // IedServer_updateAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO5_Oper_ctlVal, new_ctl);

            // Doing a change to the mag.f instead of the above.
            IedServer_updateFloatAttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_AnIn1_mag_f, an1);
            

            IedServer_updateInt32AttributeValue(iedServer, IEDMODEL_GenericIO_RBGGIO1_SPCSO1_ctlNum, new_ctl);

            // Adding some dumb values to the data there.
            // MmsValue* new_ctl;
            // MmsValue_setBoolean(new_ctl, !(MmsValue_getBoolean(new_ctl)));

            new_st = !new_st;

            time_t t;
            srand((unsigned) time(&t));
            new_ctl = rand() % 50;
            printf("New ctlNum, %i\n", new_ctl);
            // MmsValue_setInt32(new_ctl, rand() % 50);
            count = 0;
        }

        IedServer_unlockDataModel(iedServer);
        Thread_sleep(1);
        count++;
    }

    /* stop MMS server - close TCP server socket and all client sockets */
    IedServer_stop(iedServer);

    /* Cleanup - free all resources */
    IedServer_destroy(iedServer);

    return 0;
} /* main() */
