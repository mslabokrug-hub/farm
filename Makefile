TARGET = farm
OBJS = main.o
CFLAGS = -O2 -G0 -Wall -std=gnu99
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = My Little Farm
PSP_EBOOT_ICON = ICON0.PNG
PSP_EBOOT_PIC1 = PIC1.PNG
LIBS = -lpspaudio -lpspwlan -lpspnet -lpspnet_adhoc -lpspnet_adhocctl -lpsputility
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
