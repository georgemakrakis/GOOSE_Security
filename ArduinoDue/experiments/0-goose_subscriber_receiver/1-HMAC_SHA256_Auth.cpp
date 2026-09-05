#include "1-HMAC_SHA256_Auth.h"

#include <Crypto.h>
#include <SHA256.h>

bool calculateHMACSHA256(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, uint8_t *tag)
{
    SHA256 hmac;

    hmac.resetHMAC(key, keyLength);

    hmac.update(data, dataLength);

    hmac.finalizeHMAC(key, keyLength, tag, HMAC_SHA256_TAG_SIZE);

    hmac.clear();

    return true;
}

bool verifyHMACSHA256(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint16_t keyLength, const uint8_t *expectedTag)
{
    // Serial.println("Calculated Tag Over Data: ");
    // for (uint16_t i = 0; i < dataLength ; i++) { 
    //     if (data[i] < 0x10) {
    //         Serial.print("0"); // Leading zero for single-digit hex
    //     }
    //     Serial.print(data[i], HEX);
    // }
    // Serial.println();

    uint8_t calculatedTag[HMAC_SHA256_TAG_SIZE];

    if (!calculateHMACSHA256(
            data,
            dataLength,
            key,
            keyLength,
            calculatedTag))
        return false;

    uint8_t difference = 0;
    
    // Serial.println("Calculated Tag, Expected Tag");
    // for (uint16_t i = 0; i < HMAC_SHA256_TAG_SIZE; i++) { 
    //     Serial.print(calculatedTag[i]);
    //     Serial.print(",");
    //     Serial.print(expectedTag[i]);
    //     Serial.println();
    // }

    // Serial.print("Calculated Tag: ");
    // for (uint16_t i = 0; i < HMAC_SHA256_TAG_SIZE; i++) { 
    //     if (calculatedTag[i] < 0x10) {
    //         Serial.print("0"); // Leading zero for single-digit hex
    //     }
    //     Serial.print(calculatedTag[i], HEX);
    // }
    // Serial.println();

    for (uint16_t i = 0; i < HMAC_SHA256_TAG_SIZE; i++)
        difference |= calculatedTag[i] ^ expectedTag[i];

    return difference == 0;
}