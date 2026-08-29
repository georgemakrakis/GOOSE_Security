// Manually created by me

#ifndef CRYPTO_AUTH_H
#define CRYPTO_AUTH_H

#include <stdint.h>

int crypto_auth(
    unsigned char *out,
    const unsigned char *in,
    unsigned long long len,
    const unsigned char *k
);

int crypto_auth_verify(
    const unsigned char *h,
    const unsigned char *in,
    unsigned long long len,
    const unsigned char *k
);

#endif