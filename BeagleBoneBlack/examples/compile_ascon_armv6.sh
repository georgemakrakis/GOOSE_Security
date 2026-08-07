#!/bin/bash


# NOTE: Probably do not use since BBB has AM335x chip Cortex-A8 based on ARMv7-A.

arm-linux-gnueabi-gcc \
    -march=armv6 \
    -marm \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/tests \
    -I/mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/armv6 \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/armv6/prf.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/armv6/permutations.c \
    /mnt/c/Users/georg/source/repos/GOOSE_Security/ascon-c/crypto_auth/asconmacv13/armv6/printstate.c \
    ascon_auth.c \
    -static \
    -o ascon_auth_armv6