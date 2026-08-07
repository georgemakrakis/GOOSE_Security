#include <stdio.h>
#include <string.h>
#include "crypto_auth.h"

#define CRYPTO_KEYBYTES 16
#define CRYPTO_AUTH_BYTES 16

int main()
{
    const unsigned char message[] = "Hello ASCON MAC!";
    unsigned char tag[CRYPTO_AUTH_BYTES];

    unsigned char key[CRYPTO_KEYBYTES] = {
        0x00,0x01,0x02,0x03,
        0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,
        0x0c,0x0d,0x0e,0x0f
    };

    printf("ASCON MAC example\n");

    /*
     * Generate MAC
     */
    crypto_auth(tag, message, strlen((char*)message), key);


    printf("MAC: ");
    for(int i = 0; i < CRYPTO_AUTH_BYTES; i++) {
        printf("%02x", tag[i]);
    }
    printf("\n");


    /*
     * Verify MAC
     */
    if(crypto_auth_verify(tag, message, strlen((char*)message), key) == 0) {
        printf("MAC verification SUCCESS\n");
    }
    else {
        printf("MAC verification FAILED\n");
    }


    /*
     * Test tampering
     */
    unsigned char modified[] = "Hello ASCON MAC?";

    if(crypto_auth_verify(tag, modified, strlen((char*)modified), key) == 0) {
        printf("Tampered MAC accepted!\n");
    }
    else {
        printf("Tampered MAC rejected!\n");
    }


    return 0;
}