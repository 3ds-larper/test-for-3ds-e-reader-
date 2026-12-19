# MangaReader 3DS - build with devkitARM + libctru (devkitPro).
#   make          -> MangaReader3DS.3dsx  (for the Homebrew Launcher)
#   make cia      -> MangaReader3DS.cia   (needs makerom + bannertool in PATH)

ifeq ($(strip $(DEVKITARM)),)
$(error "Set DEVKITARM, e.g. export DEVKITARM=/opt/devkitpro/devkitARM")
endif
ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO, e.g. export DEVKITPRO=/opt/devkitpro")
endif

TARGET      := MangaReader3DS
BUILD       := build
SOURCES     := source
APP_TITLE   := MangaReader 3DS
APP_DESC    := Manga/comic reader for CBZ, ZIP and image folders
APP_AUTHOR  := MangaReader3DS
ICON        := assets/icon.png
BANNER_IMG  := assets/banner.png
BANNER_WAV  := assets/audio.wav
RSF         := assets/app.rsf

CTRULIB := $(DEVKITPRO)/libctru
CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ \
           -I$(CTRULIB)/include -MMD -MP
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/$(TARGET).map
LIBS    := -L$(CTRULIB)/lib -lctru -lm

CFILES := $(wildcard $(SOURCES)/*.c)
OBJS   := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES))

.PHONY: all cia clean
all: $(TARGET).3dsx

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(TARGET).smdh: $(ICON)
	smdhtool --create "$(APP_TITLE)" "$(APP_DESC)" "$(APP_AUTHOR)" $(ICON) $@

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	3dsxtool $< $@ --smdh=$(TARGET).smdh

cia: $(TARGET).elf | $(BUILD)
	bannertool makebanner -i $(BANNER_IMG) -a $(BANNER_WAV) -o $(BUILD)/banner.bnr
	bannertool makesmdh -i $(ICON) -s "$(APP_TITLE)" -l "$(APP_DESC)" -p "$(APP_AUTHOR)" -o $(BUILD)/icon.icn
	makerom -f cia -o $(TARGET).cia -elf $(TARGET).elf -rsf $(RSF) \
	        -icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr -exefslogo -target t

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).3dsx $(TARGET).smdh $(TARGET).cia

-include $(OBJS:.o=.d)
