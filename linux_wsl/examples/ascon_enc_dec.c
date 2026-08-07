#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "crypto_aead.h"


#define KEY_SIZE 16
#define NONCE_SIZE 16

#define MESSAGE "Hello ASCON AEAD!"
#define ASSOCIATED_DATA "GOOSE test frame"


int main()
{
    unsigned char key[KEY_SIZE] = {
        0x00,0x01,0x02,0x03,
        0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,
        0x0c,0x0d,0x0e,0x0f
    };

    unsigned char nonce[NONCE_SIZE] = {
        0x10,0x11,0x12,0x13,
        0x14,0x15,0x16,0x17,
        0x18,0x19,0x1a,0x1b,
        0x1c,0x1d,0x1e,0x1f
    };


    unsigned char ciphertext[128];
    unsigned char decrypted[128];

    unsigned long long ciphertext_len;
    unsigned long long decrypted_len;


    unsigned char *plaintext = (unsigned char *)MESSAGE;
    unsigned char *ad = (unsigned char *)ASSOCIATED_DATA;


    printf("Plaintext: %s\n", plaintext);
     
    crypto_aead_encrypt(
        ciphertext,
        &ciphertext_len,
        plaintext,
        strlen((char *)plaintext),
        ad,
        strlen((char *)ad),
        NULL,
        nonce,
        key
    );


    printf("\nCiphertext + Tag (%llu bytes):\n", ciphertext_len);

    for(int i=0;i<ciphertext_len;i++) {
        printf("%02x", ciphertext[i]);
    }

    printf("\n");


    /*
     * Decryption
     */
    int ret = crypto_aead_decrypt(
        decrypted,
        &decrypted_len,
        NULL,
        ciphertext,
        ciphertext_len,
        ad,
        strlen((char *)ad),
        nonce,
        key
    );


    if(ret != 0)
    {
        printf("Authentication failed!\n");
        return -1;
    }


    decrypted[decrypted_len] = '\0';

    printf("\nDecryption successful\n");
    printf("Recovered plaintext: %s\n",
           decrypted);


    /*
     * Tamper test
     */
    ciphertext[0] ^= 0x01;


    ret = crypto_aead_decrypt(
        decrypted,
        &decrypted_len,
        NULL,
        ciphertext,
        ciphertext_len,
        ad,
        strlen((char *)ad),
        nonce,
        key
    );


    if(ret != 0) {
        printf("\nTampering detected correctly\n");
    }
    else {
        printf("\nERROR: Tampering not detected\n");
    }

    return 0;
}