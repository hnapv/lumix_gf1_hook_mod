# Makefile for Lumix DMC-GF1 Film Hook Mod (developer source rebuild)
# End users do NOT need GCC or Make — simply run:
#   python build_firmware.py GF1__122.bin        (International GF1)
#   python build_firmware.py GF1__122.bin --jp   (Japanese JDM GF1)

AM33_ROOT ?= $(HOME)/.local/am33
CROSS     ?= $(AM33_ROOT)/gcc-7.3.0-nolibc/am33_2.0-linux/bin/am33_2.0-linux-
export LD_LIBRARY_PATH := $(AM33_ROOT)/lib:$(LD_LIBRARY_PATH)

CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size

CFLAGS  := -Os -mno-am33 -Wall -Wextra -ffreestanding -fno-builtin -fno-pie \
           -fno-stack-protector -fomit-frame-pointer -ffunction-sections -fdata-sections -Isrc
ASFLAGS := -mno-am33 -Isrc
LDFLAGS_LOADER := -nostdlib -Wl,--gc-sections -T src/gf1.ld -Lsrc
LDFLAGS_HOOK   := -nostdlib -Wl,--gc-sections -T src/gf1_hook.ld -Lsrc

BUILD       := build
LOADER_OBJS := $(BUILD)/sdloader_entry.o $(BUILD)/sdloader.o $(BUILD)/gf1_abi.o
HOOK_OBJS   := $(BUILD)/hook_trampolines.o $(BUILD)/gf1_abi.o $(BUILD)/colour.o $(BUILD)/osd.o $(BUILD)/hook_ui.o

.PHONY: all clean

all: $(BUILD)/gf1_sdloader.bin $(BUILD)/GF1HOOK.BIN

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/gf1_abi.o: src/platform/gf1_abi.S | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/sdloader_entry.o: src/loader/sdloader_entry.S | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/sdloader.o: src/loader/sdloader.c src/loader/sdloader.h src/platform/gf1_v122.h src/platform/gf1_abi.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/gf1_sdloader.elf: $(LOADER_OBJS) src/gf1.ld src/platform_syms.ld
	$(CC) $(LDFLAGS_LOADER) $(LOADER_OBJS) -o $@
	$(SIZE) $@

$(BUILD)/gf1_sdloader.bin: $(BUILD)/gf1_sdloader.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/hook_trampolines.o: src/hook/hook_trampolines.S | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/colour.o: src/colour/colour.c src/colour/colour.h src/loader/sdloader.h src/platform/gf1_v122.h src/platform/gf1_abi.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/osd.o: src/hook/osd.c src/hook/osd.h src/colour/colour.h src/platform/gf1_v122.h src/platform/gf1_abi.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/hook_ui.o: src/hook/hook_ui.c src/hook/hook_ui.h src/hook/osd.h src/colour/colour.h src/loader/sdloader.h src/platform/gf1_v122.h src/platform/gf1_abi.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/gf1_hook.elf: $(HOOK_OBJS) src/gf1_hook.ld src/platform_syms.ld
	$(CC) $(LDFLAGS_HOOK) $(HOOK_OBJS) -o $@
	$(SIZE) $@

$(BUILD)/GF1HOOK.BIN: $(BUILD)/gf1_hook.elf
	$(OBJCOPY) -O binary $< $(BUILD)/gf1_hook_raw.bin
	python3 tools/pack_hook.py $(BUILD)/gf1_hook_raw.bin $@

clean:
	rm -rf $(BUILD) out
