#!/bin/bash
arm-linux-gnueabihf-gcc \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/tests \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref/prf.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref/printstate.c \
    ascon_auth.c \
    -static \
    -o ascon_auth_ref


arm-linux-gnueabihf-gcc \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/tests \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_aead/asconaead128/ref \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_aead/asconaead128/ref/aead.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_aead/asconaead128/ref/printstate.c \
    ascon_enc_dec.c \
    -static \
    -o ascon_enc_dec_ref