#include "api.h" // Ascon's header
#include "ascon_wrapper.h"

void ascon_auth(const uint8_t *message, size_t message_len, const uint8_t *key, uint8_t *mac) {
    ascon_crypto_auth(mac, message, message_len, key);
}