#---------------------------------------------------------------------------------
# Pac the Man X for the Nintendo Wii U (devkitPPC, wut, SDL2)
#
#   python3 -I tools/convert_assets.py --console "<.../Pac the Man X.app/Contents/Resources>"
#   make -C ports/wiiu
#
# builds pacx-wiiu.wuhb (and the .rpx) with wut's standard rules, with the game's title as the
# splash of the TV and the GamePad, as GodModeU is built. Copy ports/data's pack.bin and music folder to
# sd:/wiiu/apps/pacx/ on the SD card; the settings, scores and levels are kept there too.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitPro")
endif

ROOT		:=	$(CURDIR)/../..
BUILD		:=	$(ROOT)/build-wiiu
TARGET		:=	pacx-wiiu
WUT			:=	$(DEVKITPRO)/wut
WIIUPORT	:=	$(DEVKITPRO)/portlibs/wiiu
export DEVKITPPC ?= $(DEVKITPRO)/devkitPPC

# wut_rules reads these when it is included, so they come first
APP_NAME		:=	Pac the Man X
APP_SHORTNAME	:=	Pac the Man X
APP_AUTHOR		:=	quatric
APP_ICON		:=	$(ROOT)/ports/data/icon-wiiu.png
APP_TV_SPLASH	:=	$(ROOT)/ports/data-wiiu/tv-splash.png
APP_DRC_SPLASH	:=	$(ROOT)/ports/data-wiiu/drc-splash.png

include $(WUT)/share/wut_rules

SRC_GAME	:=	actors engine game levels plist pack settings editor edit_rules ui update main

# -ffp-contract=off keeps a*b+c as two roundings, like the original x86 build
CFLAGS		:=	-g -O2 -Wall -ffp-contract=off -ffunction-sections $(MACHDEP) -D__WIIU__ -D__WUT__ $(EXTRA) \
				-DPACX_PORT -DPACX_SDL -I$(ROOT)/source -I$(ROOT)/ports/common \
				-I$(ROOT)/libwiiuinput/include -I$(ROOT)/libwiiuupdate/include -I$(WIIUPORT)/include -I$(WIIUPORT)/include/SDL2 -I$(WUT)/include -I$(DEVKITPRO)/portlibs/ppc/include
LDFLAGS		:=	-g $(RPXSPECS) $(MACHDEP) -Wl,-Map,$(BUILD)/$(TARGET).map \
				-L$(ROOT)/libwiiuinput/lib -L$(ROOT)/libwiiuupdate/lib -L$(WIIUPORT)/lib -L$(WUT)/lib -L$(DEVKITPRO)/portlibs/ppc/lib
LIBS		:=	-linput-wiiu -lwiiuupdate -lSDL2main -lSDL2 -lwut -lm

OBJS		:=	$(SRC_GAME:%=$(BUILD)/%.o) $(BUILD)/port_sdl.o $(BUILD)/audio_soft.o $(BUILD)/util.o

.DEFAULT_GOAL := all
.PHONY: all clean libwiiuinput libwiiuupdate
all: $(BUILD)/$(TARGET).wuhb
	@cp $< $(ROOT)/$(TARGET).wuhb
	@cp $(BUILD)/$(TARGET).rpx $(ROOT)/$(TARGET).rpx
	@echo built $(TARGET).wuhb

libwiiuupdate:
	@$(MAKE) --no-print-directory -C $(ROOT)/libwiiuupdate
libwiiuinput:
	@$(MAKE) --no-print-directory -C $(ROOT)/libwiiuinput

$(BUILD)/%.o: $(ROOT)/source/%.c
	@mkdir -p $(BUILD)
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/port_sdl.o: $(ROOT)/ports/sdl/port_sdl.c
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/util.o: $(ROOT)/ports/common/util.c
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/audio_soft.o: $(ROOT)/ports/common/audio_soft.c
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -Wno-unused-function -MMD -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) | libwiiuinput libwiiuupdate
	@echo linking ... $(notdir $@)
	@$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

# .rpx and .wuhb are made by the rules of wut_rules
clean:
	@rm -rf $(BUILD) $(ROOT)/$(TARGET).wuhb $(ROOT)/$(TARGET).rpx

-include $(OBJS:.o=.d)
