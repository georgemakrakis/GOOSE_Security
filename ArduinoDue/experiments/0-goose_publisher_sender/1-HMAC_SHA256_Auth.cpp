#include "1-HMAC_SHA256_Auth.h"
#include <SHA256.h>
#include <Crypto.h>

bool calculateHMACSHA256(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag)
{

    // Serial.println("Calculated Tag Over Data: ");
    // for (uint16_t i = 0; i < dataLength ; i++) { 
    //     if (data[i] < 0x10) {
    //         Serial.print("0"); // Leading zero for single-digit hex
    //     }
    //     Serial.print(data[i], HEX);
    // }
    // Serial.println();


    SHA256 hmac;

    hmac.resetHMAC(key, keyLength);

    hmac.update(data, dataLength);

    hmac.finalizeHMAC(key, keyLength, tag, HMAC_SHA256_TAG_SIZE);

    hmac.clear();

    return true;
}