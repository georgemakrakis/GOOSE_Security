#define MAX_RESULTS 10

struct ExperimentResult {
    double time_spent;
    long long t_us;
};

ExperimentResult results[MAX_RESULTS];
uint16_t resultCount = 0;


void printUint64(uint64_t value)
{
    if (value == 0) {
        Serial.print("0");
        return;
    }

    char buffer[21];
    int i = 20;

    buffer[i] = '\0';

    while (value > 0) {
        buffer[--i] = '0' + (value % 10);
        value /= 10;
    }

    Serial.print(&buffer[i]);
}

void setup()
{
    Serial.begin(115200);

    delay(1000);

     for (resultCount = 0; resultCount < MAX_RESULTS; resultCount++) {

        results[resultCount].time_spent = 0.07480900;
        results[resultCount].t_us = 1786209226422095LL;
    }

    Serial.println("generation_time_msec,timestamp_publisher_usec_epoch");

    for (uint16_t i = 0; i < resultCount; i++) {

        Serial.print(results[i].time_spent, 8);
        Serial.print(",");
        printUint64(results[i].t_us);
        
        Serial.println();
    }
}

void loop()
{   
    

    // if (i >= MAX_RESULTS) {
    //     return;
    // }
}