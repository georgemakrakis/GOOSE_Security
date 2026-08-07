#include <stdio.h>
#include <string.h>
#include <stdint.h>

// reference BLAKE2s
#include "blake2.h"
// libsodium for BLAKE2b
#include <sodium.h> 

#define MESSAGE "Hello, ASCON evaluation!"
#define KEY "secret key"

#define MAC_SIZE crypto_generichash_BYTES
#define KEY_SIZE crypto_generichash_KEYBYTES

int verify_mac(const unsigned char *mac1, const unsigned char *mac2, size_t len) {
    return sodium_memcmp(mac1, mac2, len) == 0;
}



int main()
{
    uint8_t mac_s[32];
    uint8_t mac_b[MAC_SIZE];

    unsigned char received_mac_b[MAC_SIZE];

    /*
     * BLAKE2s MAC
     */
    blake2s_state S;

    blake2s_init_key(&S,
                     sizeof(mac_s),
                     KEY,
                     strlen(KEY));

    blake2s_update(&S,
                   (uint8_t *)MESSAGE,
                   strlen(MESSAGE));

    blake2s_final(&S,
                  mac_s,
                  sizeof(mac_s));


    printf("BLAKE2s MAC:\n");

    for(int i=0;i<32;i++)
        printf("%02x", mac_s[i]);

    printf("\n");

    // Verification example

    uint8_t received_mac_s[32];

    memcpy(received_mac_s, mac_s, 32);


    if (verify_mac(mac_s, received_mac_s, 32))
        printf("BLAKE2s MAC verification: OK\n");
    else
        printf("BLAKE2s MAC verification: FAILED\n");


    /*
     * Tampering test
     */
    received_mac_s[0] ^= 0x01;


    if (verify_mac(mac_s, received_mac_s, 32))
        printf("Tampered MAC accepted!\n");
    else
        printf("Tampered MAC rejected\n");



    
    if (sodium_init() < 0)
    {
        printf("libsodium initialization failed\n");
        return 1;
    }


    /*
     * Generate BLAKE2b MAC
     */

    crypto_generichash(
        mac_b,
        sizeof(mac_b),
        (unsigned char *)MESSAGE,
        strlen(MESSAGE),
        (unsigned char *)KEY,
        strlen(KEY)
    );


    printf("BLAKE2b MAC:\n");

    for(int i = 0; i < sizeof(mac_b); i++) {
        printf("%02x", mac_b[i]);
    }

    printf("\n");


    // Simulate received MAC

    memcpy(received_mac_b, mac_b, sizeof(mac_b));


    /*
     * Verify MAC
     */

    if (verify_mac(mac_b, received_mac_b, sizeof(mac_b))) {
        printf("MAC verification: OK\n");
    }
    else {
        printf("MAC verification: FAILED\n");
    }



    /*
     * Simulate message/MAC corruption
     */

    received_mac_b[0] ^= 0x01;


    if (verify_mac(mac_b, received_mac_b, sizeof(mac_b))) {
        printf("Tampered MAC accepted!\n");
    }
    else {
        printf("Tampered MAC rejected\n");
    }

    return 0;
}