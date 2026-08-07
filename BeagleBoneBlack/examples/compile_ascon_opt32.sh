#!/bin/bash
arm-linux-gnueabihf-gcc \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/tests \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/opt32 \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/opt32/prf.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/opt32/printstate.c \
    ascon_auth.c \
    -static \
    -o ascon_auth_opt32


arm-linux-gnueabihf-gcc \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/tests \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref/prf.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/ref/printstate.c \
    ascon_enc_dec.c \
    -static \
    -o ascon_enc_dec_opt32