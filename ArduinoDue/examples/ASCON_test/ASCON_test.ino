#include <ASCON.h>
#include <string.h>
#if defined(__AVR__)
#include <avr/pgmspace.h>
#else
#undef PROGMEM
#undef memcpy_P
#define PROGMEM
#define memcpy_P(d,s,l) memcpy((d), (s), (l))
#endif

#define MAX_PLAINTEXT_LEN 43
#define MAX_AUTHDATA_LEN 17

struct TestVector
{
    const char *name;
    uint8_t key[16];
    uint8_t plaintext[MAX_PLAINTEXT_LEN];
    uint8_t ciphertext[MAX_PLAINTEXT_LEN];
    uint8_t authdata[MAX_AUTHDATA_LEN];
    uint8_t iv[16];
    uint8_t tag[16];
    size_t authsize;
    size_t datasize;
    size_t keysize;
};

TestVector testVector;
ascon128_state_t testState;

void printINHex(byte* buffer, size_t buff_size)
{
  for (int i = 0; i < buff_size; i++)
  {
      if (i > 0) Serial.print(":");
      Serial.print(buffer[i], HEX);
  }
  Serial.println();
}

bool testHMAC_N(struct TestVector *test, size_t inc)
{
    size_t posn;
    size_t clen = 0;
    size_t mlen = 0;
    int result;

    size_t  hmac_size = ASCON_HASH_SIZE;
    //size_t  hmac_size = test->datasize;
    
    byte buffer[hmac_size];
    byte buffer2[hmac_size];

    Serial.println();
    Serial.println("Key len");
    Serial.println(test->keysize);

    memset(buffer, 0xBA, sizeof(buffer));
    printINHex(buffer, hmac_size);
    
    if (inc == test->datasize) {
          ascon_hmac(buffer, test->key, test->keysize,
                   test->plaintext, test->datasize);
    }

    // To fail...
    //test->plaintext[0] =  0x87;

    memset(buffer2, 0xAB, sizeof(buffer2));
    printINHex(buffer2, hmac_size);
    
    if (inc == test->datasize) {
        ascon_hmac(buffer2, test->key, test->keysize,
                 test->plaintext, test->datasize);

       result = memcmp( buffer, buffer2, hmac_size);
//       result = memcmp( test->plaintext, test->plaintext, test->datasize);
    }
    
   printINHex(buffer, hmac_size);
   printINHex(buffer2, hmac_size);

    if (result != 0) {
        Serial.print(result);
        return false;
    }

    return true;
}

bool testCipher_N(struct TestVector *test, size_t inc)
{
    size_t posn;
    size_t clen = 0;
    size_t mlen = 0;
    int result;

    byte buffer[128];
    byte buffer2[128];

    memset(buffer, 0xBA, sizeof(buffer));
    if (inc == test->datasize) {
        // All-in-one encryption.
        ascon128_aead_encrypt
            (buffer, &clen, test->plaintext, test->datasize,
             test->authdata, test->authsize, test->iv, test->key);
    }

    if (clen != (test->datasize + 16) ||
            memcmp(buffer, test->ciphertext, test->datasize) != 0 ||
            memcmp(buffer + test->datasize, test->tag, 16) != 0) {
        return false;
    }

    // To fail...
    //test->ciphertext[0] =  0x87;
    test->tag[0] =  0x87;

    memset(buffer, 0xAB, sizeof(buffer));
    memcpy(buffer2, test->ciphertext, test->datasize);
    memcpy(buffer2 + test->datasize, test->tag, 16);
    
    if (inc == test->datasize) {
        // All-in-one decryption.
        result = ascon128_aead_decrypt
            (buffer, &mlen, buffer2, test->datasize + 16,
             test->authdata, test->authsize, test->iv, test->key);
    }

    if (result < 0 || mlen != test->datasize ||
            memcmp(buffer, test->plaintext, test->datasize) != 0) {
        return false;
    }

    return true;
}

void testCipher(struct TestVector *test)
{
    bool ok;

    Serial.print(test->name);
    Serial.print(" ... ");

//    ok = testCipher_N(test, test->datasize);
    ok = testHMAC_N(test, test->datasize);
    if (ok)
    {
        Serial.println("Passed");
    }
    else
    {
        Serial.println("Failed");
    }
}


void setup() 
{
  Serial.begin(9600);

  Serial.println();

  TestVector testVectorAscon128_1 = {
      .name        = "Ascon128 #1",
      .key         = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
      .plaintext   = {0x61, 0x73, 0x63, 0x6f, 0x6e},
      .ciphertext  = {0x86, 0x88, 0x62, 0x14, 0x0e},
      .authdata    = {0x41, 0x53, 0x43, 0x4f, 0x4e},
      .iv          = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
      .tag         = {0xad, 0x65, 0xf5, 0x94, 0x22, 0x58, 0xda, 0xd5,
                      0x3c, 0xaa, 0x7a, 0x56, 0xf3, 0xa2, 0x92, 0xd8},
      .authsize    = 5,
      .datasize    = 5,
      .keysize     = 16
    };

    testCipher(&testVectorAscon128_1);
  
}

void loop() {
  // put your main code here, to run repeatedly:

}
