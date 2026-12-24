#---------------------------------------------------------------------------------
# Pac the Man X for the Nintendo DS and DSi (devkitARM, libnds)
#
#   python3 -I tools/convert_assets.py --nds "<.../Pac the Man X.app/Contents/Resources>"
#   make -C ports/nds
#
# builds pacx-nds.nds with the pack, the music and the levels in its NitroFS. Settings,
# high scores and level files are kept on the card in fat:/data/pacx.
#---------------------------------------------------------------------------------
.SUFFIXES:
.DEFAULT_GOAL := all
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitPro")
endif

ROOT		:=	$(CURDIR)/../..
BUILD		:=	$(ROOT)/build-nds$(SUFFIX)
TARGET		:=	pacx-nds$(SUFFIX)
DATA		:=	$(ROOT)/ports/data/nds
LIBNDS		:=	$(DEVKITPRO)/libnds
CALICO		:=	$(DEVKITPRO)/calico
ARMBIN		:=	$(DEVKITPRO)/devkitARM/bin
export PATH := $(ARMBIN):$(DEVKITPRO)/tools/bin:$(PATH)

CC			:=	$(ARMBIN)/arm-none-eabi-gcc

SRC_GAME	:=	actors engine game levels plist pack settings editor edit_rules ui update main
SRC_PORT	:=	gfx_nds audio_nds port_nds util

ARCH		:=	-march=armv5te -mtune=arm946e-s
CFLAGS		:=	-g -O2 -Wall -ffunction-sections -fdata-sections $(ARCH) -D__NDS__ -DARM9 -DPACX_PORT $(EXTRA) \
				-I$(ROOT)/source -I$(ROOT)/ports/common -isystem $(LIBNDS)/include -isystem $(CALICO)/include
LDFLAGS		:=	-specs=$(CALICO)/share/ds9.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(TARGET).map \
				-L$(LIBNDS)/lib -L$(CALICO)/lib
LIBS		:=	-lfilesystem -lfat -lnds9 -lcalico_ds9 -lm

OBJS		:=	$(SRC_GAME:%=$(BUILD)/%.o) $(SRC_PORT:%=$(BUILD)/%.o)

VPATH		:=	$(ROOT)/source:$(CURDIR):$(ROOT)/ports/common

.PHONY: all clean
all: $(ROOT)/$(TARGET).nds

$(BUILD)/%.o: %.c
	@mkdir -p $(BUILD)
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	@echo linking ... $(notdir $@)
	@$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(ROOT)/$(TARGET).nds: $(BUILD)/$(TARGET).elf $(DATA)/files/pack.bin $(DATA)/icon.bmp
	@ndstool -c $@ -9 $< -7 $(CALICO)/bin/ds7_maine.elf -b $(DATA)/icon.bmp \
		"Pac the Man X;Maze game with a level editor;quatric" -d $(DATA)/files
	@echo built $(TARGET).nds

clean:
	@rm -rf $(BUILD) $(ROOT)/$(TARGET).nds

-include $(OBJS:.o=.d)
