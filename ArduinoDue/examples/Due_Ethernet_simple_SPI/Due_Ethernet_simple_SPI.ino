#include <SPI.h>
#include <Ethernet.h>

#define W5500_CS 10

byte mac[] = {
    0x02, 0x00, 0x00, 0x00, 0x00, 0x01
};

IPAddress ip(192, 168, 1, 177);

uint8_t readW5500Version()
{
    uint8_t version;

    digitalWrite(W5500_CS, LOW);

    SPI.transfer(0x00);    // Address MSB
    SPI.transfer(0x39);    // Address LSB

    SPI.transfer(0x04);    // Control: read, common register, 1 byte

    version = SPI.transfer(0x00);

    digitalWrite(W5500_CS, HIGH);

    return version;
}


void SPI_testing()
{
    Serial.begin(115200);

    pinMode(W5500_CS, OUTPUT);
    digitalWrite(W5500_CS, HIGH);

    // Deselect SD card
    pinMode(4, OUTPUT);
    digitalWrite(4, HIGH);

    SPI.begin();

    delay(500);

    SPI.beginTransaction(
        SPISettings(1000000, MSBFIRST, SPI_MODE0)
    );

    uint8_t version = readW5500Version();

    SPI.endTransaction();

    Serial.print("W5500 VERSIONR = 0x");
    Serial.println(version, HEX);
}

void check_eth_controller_with_W5500_init()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println("Starting W5500 hardware test...");

    // W5500 CS on Ethernet Shield 2
    Ethernet.init(10);

    // Disable/deselect the SD card.
    // Important when sharing the SPI bus.
    pinMode(4, INPUT_PULLUP);

    // IMPORTANT:
    // This actually initializes/probes the W5500.
    Ethernet.begin(mac, ip);

    Serial.print("Ethernet hardware status: ");

    switch (Ethernet.hardwareStatus())
    {
        case EthernetW5500:
            Serial.println("W5500 DETECTED!");
            break;

        case EthernetW5200:
            Serial.println("W5200 detected");
            break;

        case EthernetW5100:
            Serial.println("W5100 detected");
            break;

        case EthernetNoHardware:
            Serial.println("NO ETHERNET HARDWARE");
            break;

        default:
            Serial.println("UNKNOWN");
            break;
    }
}

void check_eth_controller()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println("Starting W5500 hardware test...");

    // W5500 CS on Ethernet Shield 2
    Ethernet.init(10);

    // Initialize SPI
    SPI.begin();

    // Check Ethernet controller
    EthernetHardwareStatus status = Ethernet.hardwareStatus();

    Serial.print("Ethernet hardware status: ");

    switch (status)
    {
        case EthernetW5500:
            Serial.println("W5500 DETECTED!");
            break;

        case EthernetW5200:
            Serial.println("W5200 detected");
            break;

        case EthernetW5100:
            Serial.println("W5100 detected");
            break;

        case EthernetNoHardware:
            Serial.println("NO ETHERNET HARDWARE");
            break;

        default:
            Serial.println("UNKNOWN");
            break;
    } 
}

void SPI_transaction_test()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println("SPI test");

    SPI.begin();

    SPI.beginTransaction(
        SPISettings(1000000, MSBFIRST, SPI_MODE0)
    );

    uint8_t result = SPI.transfer(0xAA);

    SPI.endTransaction();

    Serial.print("SPI transfer returned: 0x");
    Serial.println(result, HEX);
}

void CS_pin_check_setup()
{
    Serial.begin(115200);

    pinMode(10, OUTPUT);
    digitalWrite(10, HIGH);

    pinMode(4, OUTPUT);
    digitalWrite(4, HIGH);

    Serial.println("CS pins configured");
}

void CS_pin_check_loop()
{
     // Using multimeter in D10 relative to GND should be 3.3 --> 0 --> 3.3 --> 0 etc.
    digitalWrite(10, LOW);
    delay(1000);

    digitalWrite(10, HIGH);
    delay(1000);
}

void setup()
{
    // SPI_testing();
    // check_eth_controller();
    check_eth_controller_with_W5500_init();
    // SPI_transaction_test();

    // CS_pin_check_setup();
   
}

void loop()
{ 
   //CS_pin_check_loop();
} 
