CC = gcc

LIBIEC = ../libiec61850
LIBSODIUM = $(LIBIEC)/crypto/libsodium-x86

INCLUDES = \
-I$(LIBIEC)/config \
-I$(LIBIEC)/hal/inc \
-I$(LIBIEC)/src/common/inc \
-I$(LIBIEC)/src/goose \
-I$(LIBIEC)/src/mms/inc \
-I$(LIBIEC)/src/iec61850/inc \
-I$(LIBIEC)/src/logging \
-I$(LIBIEC)/src/r_session \
-I$(LIBIEC)src/common/ \
-I$(LIBIEC)src/goose/ \
-I$(LIBIEC)src/iec61850/inc/ \
-I$(LIBIEC)src/iec61850/inc_private/ \
-I$(LIBIEC)src/logging/ \
-I$(LIBIEC)src/mms/inc/ \
-I$(LIBIEC)src/mms/inc_private/ \
-I$(LIBIEC)src/mms/iso_mms/ \
-I$(LIBIEC)src/r_session/ \
-I$(LIBSODIUM)/usr/local/include

CFLAGS = -Wall -O2 -static $(INCLUDES)

LIBPATH = -L$(LIBIEC)/build/src

LDFLAGS = $(LIBPATH)

LIBS = \
$(LIBIEC)/build/libiec61850.a \
$(LIBSODIUM)/usr/local/lib/libsodium.a \
-lpthread

TARGET1 = goose_publish_sender_linux.o
TARGET2 = goose_subscribe_receiver_linux.o

SRCS1 = goose_publish_sender_linux.c
SRCS2 = goose_subscribe_receiver_linux.c


all:
	$(CC) $(CFLAGS) $(SRCS1) -o $(TARGET1) $(LDFLAGS) $(LIBS)
	
	$(CC) $(CFLAGS) $(SRCS2) -o $(TARGET2) $(LDFLAGS) $(LIBS)

clean:
	rm -f $(TARGET)