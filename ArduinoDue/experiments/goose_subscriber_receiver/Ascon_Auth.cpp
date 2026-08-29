#include "Ascon_Auth.h"

#include <Arduino.h>

extern "C" {
#include "ascon-files/api.h"
#include "ascon-files/crypto_auth.h"
}

// extern "C" {
// #include "C:/Users/georg/source/repos/GOOSE_Security/ArduinoDue/experiments/ascon-files/api.h"
// #include "C:/Users/georg/source/repos/GOOSE_Security/ArduinoDue/experiments/ascon-files/crypto_auth.h"
// }


int calculateASCON (const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint8_t *tag)
{
    int result = crypto_auth(
        tag,
        data,
        dataLength,
        key
    );

    return result;
}

int verifyASCON(const uint8_t *data, uint16_t dataLength, const uint8_t *key, uint8_t *tag)
{
    int result = crypto_auth_verify(
        tag,
        data,
        dataLength,
        key
    );

    return result;
}