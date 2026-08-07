#pragma once
#include <stdint.h>
#include <stddef.h>

void ascon_auth(const uint8_t *message, size_t message_len, const uint8_t *key, uint8_t *mac);
