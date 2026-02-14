LIBIEC_HOME=/home/mininet/goose_test_sec/libiec61850_sec

PROJECT_BINARY_NAME_1 = goose_pub_sec_test
PPROJECT_SOURCES_1 = goose_pub_sec_test.c

PROJECT_BINARY_NAME_2 = goose_sub_sec_test
PPROJECT_SOURCES_2 = goose_sub_sec_test.c

BLAKE2s_FILE = blake2s-ref.c
# ASCON_MAC_PATH = /home/mininet/ascon-c/crypto_auth/asconmacv13/ref/
ASCON_MAC_PATH = /home/mininet/ascon-c/crypto_auth/asconmacv13/opt64/
# ASCON_MAC_PATH = /home/mininet/ascon-c/crypto_auth/asconmacv13/armv6/
ASCON_MAC_FILES = $(wildcard $(ASCON_MAC_PATH)/*.c)
# ASCON_WRAPPER = ascon_wrapper.c

# Include paths
INCLUDES = -I$(ASCON_MAC_PATH)

include $(LIBIEC_HOME)/make/target_system.mk
include $(LIBIEC_HOME)/make/stack_includes.mk

all:	$(PROJECT_BINARY_NAME_1) $(PROJECT_BINARY_NAME_2)

include $(LIBIEC_HOME)/make/common_targets.mk

$(PROJECT_BINARY_NAME_1):	$(PPROJECT_SOURCES_1) $(LIB_NAME) $(BLAKE2s_FILE) $(ASCON_MAC_FILES)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $(PROJECT_BINARY_NAME_1) $(PPROJECT_SOURCES_1) $(INCLUDES) $(LIB_NAME) $(LDLIBS) -lm -lsodium -I.

$(PROJECT_BINARY_NAME_2):	$(PPROJECT_SOURCES_2) $(LIB_NAME) $(BLAKE2s_FILE) $(ASCON_MAC_FILES)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $(PROJECT_BINARY_NAME_2) $(PPROJECT_SOURCES_2) $(INCLUDES) $(LIB_NAME) $(LDLIBS) -lm -lsodium -I.


clean:
	rm -f $(PROJECT_BINARY_NAME_1)
	rm -f $(PROJECT_BINARY_NAME_2)
