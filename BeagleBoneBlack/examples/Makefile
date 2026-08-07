CC = arm-linux-gnueabihf-gcc

LIBIEC = ../libiec61850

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
-I$(LIBIEC)src/r_session/

CFLAGS = -Wall -O2 -static $(INCLUDES)

LIBPATH = -L$(LIBIEC)/build/src

LDFLAGS = $(LIBPATH)

LIBS = \
$(LIBIEC)/build/src/libiec61850.a \
$(LIBIEC)/build/hal/libhal.a \
-lpthread

TARGET = goose_publisher_test

SRCS = goose_publisher_test.c

all:
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS) $(LIBS)

clean:
	rm -f $(TARGET)