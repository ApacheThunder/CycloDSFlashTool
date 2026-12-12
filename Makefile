#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

export TARGET	:=	CycloDS_FlashTool
export TOPDIR	:=	$(CURDIR)

# specify a directory which contains the nitro filesystem
# this is relative to the Makefile
NITRO_FILES	:=

include $(DEVKITARM)/ds_rules

.PHONY: all checkarm7 checkarm9 clean FORCE

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
all: $(TARGET).nds $(TARGET).dsi

#---------------------------------------------------------------------------------
checkarm7: arm7/$(TARGET).elf
	
#---------------------------------------------------------------------------------
checkarm9: arm9/$(TARGET).elf

#---------------------------------------------------------------------------------
$(TARGET).nds	: $(NITRO_FILES) banner.bin arm7/$(TARGET).elf arm9/$(TARGET).elf
	ndstool	-c $(TARGET).nds -7 arm7/$(TARGET).elf -9 arm9/$(TARGET).elf \
	-h 0x200 -t banner.bin \
	$(_ADDFILES)

$(TARGET).dsi	: $(NITRO_FILES) banner.bin arm7/$(TARGET).elf arm9/$(TARGET).elf
	ndstool	-c $(TARGET).dsi -7 arm7/$(TARGET).elf -9 arm9/$(TARGET).elf \
	-g CYFE 01 "CYCLOTOOL" -z 80040000 -u 00030004 -a 00000138 -p 0001 \
	-t banner.bin \
	$(_ADDFILES)
	
#---------------------------------------------------------------------------------
# Refresh each ELF through its own makefile before checking the ROM timestamps.
arm7/$(TARGET).elf: FORCE
	$(MAKE) -C arm7
	
#---------------------------------------------------------------------------------
arm9/$(TARGET).elf: FORCE
	$(MAKE) -C arm9

#---------------------------------------------------------------------------------
clean:
	$(MAKE) -C arm9 clean
	$(MAKE) -C arm7 clean
	rm -f $(TARGET).nds $(TARGET).dsi $(TARGET).arm7 $(TARGET).arm9
