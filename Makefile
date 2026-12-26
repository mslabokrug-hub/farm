TARGET = farm
OBJS = main.o
CFLAGS = -O2 -G0 -Wall -std=gnu99
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Farm
LIBS = -lpspaudio
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
