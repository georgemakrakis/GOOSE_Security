#include <stdio.h>
#include <string.h>
#include <sodium.h>

#define MESSAGE "Hello, BeagleBone Black!"
#define KEY_SIZE crypto_secretbox_KEYBYTES
#define NONCE_SIZE crypto_secretbox_NONCEBYTES
#define MAC_SIZE crypto_auth_hmacsha256_BYTES

int main() {
    // Initialize libsodium
    if (sodium_init() < 0) {
        fprintf(stderr, "Failed to initialize libsodium\n");
        return 1;
    }

    // --- Encryption/Decryption ---
    unsigned char key[KEY_SIZE];
    unsigned char nonce[NONCE_SIZE];
    unsigned char ciphertext[strlen(MESSAGE) + crypto_secretbox_MACBYTES];
    unsigned char decrypted[strlen(MESSAGE)];

    // Generate random key and nonce
    randombytes_buf(key, sizeof(key));
    randombytes_buf(nonce, sizeof(nonce));

    // Encrypt the message
    crypto_secretbox_easy(ciphertext, (unsigned char *)MESSAGE, strlen(MESSAGE), nonce, key);
    printf("Encrypted message: ");
    for (size_t i = 0; i < sizeof(ciphertext); i++) printf("%02x", ciphertext[i]);
    printf("\n");

    // Decrypt the message
    if (crypto_secretbox_open_easy(decrypted, ciphertext, strlen(MESSAGE) + crypto_secretbox_MACBYTES, nonce, key) != 0) {
        fprintf(stderr, "Decryption failed!\n");
        return 1;
    }
    printf("Decrypted message: %s\n", decrypted);

    // --- HMAC Authentication ---
    unsigned char hmac[MAC_SIZE];
    unsigned char mac_key[crypto_auth_hmacsha256_KEYBYTES];
    randombytes_buf(mac_key, sizeof(mac_key));

    // Compute HMAC-SHA256
    crypto_auth_hmacsha256(hmac, (unsigned char *)MESSAGE, strlen(MESSAGE), mac_key);
    printf("HMAC-SHA256: ");
    for (size_t i = 0; i < MAC_SIZE; i++) printf("%02x", hmac[i]);
    printf("\n");

    // Verify HMAC
    if (crypto_auth_hmacsha256_verify(hmac, (unsigned char*)MESSAGE, strlen(MESSAGE), mac_key) == 0)
    {
        printf("Authentication OK\n");
    }
    else
    {
        printf("Authentication FAILED\n");
    }


    return 0;
}