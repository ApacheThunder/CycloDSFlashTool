#include <nds.h>
#include <nds/card.h>
#include "ievo.h"

// ARM9 timers 2 and 3 are unused by the tool. Use them as a free-running
// 32-bit clock so timeouts don't depend on memory placement or IRQ delivery.
enum { ClockHz = BUS_CLOCK / 1024 };
#define FLASH_CONTROL (CARD_nRESET | CARD_ACTIVATE | CARD_BLK_SIZE(7) | \
                       CARD_SEC_CMD | CARD_SEC_EN | CARD_SEC_DAT)
_Static_assert((u32)FLASH_CONTROL == 0xa7406000u, "stock ROMCTRL");

static FlashFault fault;
static u32 target;
static FlashOperation operation;

const FlashFault* flashFault(void) {
	return &fault;
}

u32 flashTicksPerSecond(void) {
	return ClockHz;
}

u32 flashTicks(void) {
	u16 high, low;
	do {
		high = TIMER_DATA(3);
		low = TIMER_DATA(2);
	} while (high != TIMER_DATA(3));
	return ((u32)high << 16) | low;
}

static u32 exeflashcmd(u32 a, u8 b, bool c, bool d, bool e, bool f) {
	if (fault.kind)
		return 0;

	REG_CARD_COMMAND[0] = 0x78;
	REG_CARD_COMMAND[2] = c | (d << 1) | (e << 2) | (f << 3);
	REG_CARD_COMMAND[3] = b;
	REG_CARD_COMMAND[4] = (u8)(a >> 24);
	REG_CARD_COMMAND[5] = (u8)(a >> 16);
	REG_CARD_COMMAND[6] = (u8)(a >> 8);
	REG_CARD_COMMAND[7] = (u8)a;

	// Stock iEvo menu sets the high byte immediately before ROMCTRL.
	const u32 started = flashTicks();
	REG_AUXSPICNTH = CARD_SPICNTH_ENABLE;
	REG_ROMCTRL = FLASH_CONTROL;

	u32 status;
	while (!((status = REG_ROMCTRL) & CARD_DATA_READY)) {
		if (flashTicks() - started >= ClockHz / 10) {
			fault = (FlashFault){FLASH_FAULT_DATA_READY, operation, target, a, FLASH_CONTROL, status};
			return 0;
		}
	}
	return REG_CARD_DATA_RD;
}

void FlashEnable(void) {
	operation = FLASH_OP_ENABLE;
	TIMER_CR(2) = TIMER_CR(3) = 0;
	TIMER_DATA(2) = TIMER_DATA(3) = 0;
	TIMER_CR(3) = TIMER_ENABLE | TIMER_CASCADE;
	TIMER_CR(2) = TIMER_ENABLE | ClockDivider_1024;
	target = 0;
	exeflashcmd(0,0,1,1,1,0);
	exeflashcmd(0,0,1,1,1,0);
	exeflashcmd(0,0,1,1,1,0);
}

static u32 pollFlash(void) {
	// Preserve stock's three transfers at address zero.
	exeflashcmd(0,0,0,1,1,0);
	exeflashcmd(0,0,0,0,1,0);
	return exeflashcmd(0,0,0,0,1,0);
}

static void waitforflash(u32 timeout) {
	if (fault.kind)
		return;
	const u32 started = flashTicks();
	do {
		const u32 first = pollFlash();
		const u32 last = pollFlash();
		if (fault.kind || first == last)
			return;
		if (flashTicks() - started >= timeout) {
			fault = (FlashFault){FLASH_FAULT_BUSY, operation, target, 0, first, last};
			return;
		}
	} while (true);
}

void flasherase(u32 addr) {
	operation = FLASH_OP_ERASE;
	target = addr;
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	exeflashcmd(0xAAA,0xAA,0,1,0,1);
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	
	exeflashcmd(0x555,0x55,0,1,1,1);
	exeflashcmd(0x555,0x55,0,1,0,1);
	exeflashcmd(0x555,0x55,0,1,1,1);
	
	exeflashcmd(0xAAA,0x80,0,1,1,1);
	exeflashcmd(0xAAA,0x80,0,1,0,1);
	exeflashcmd(0xAAA,0x80,0,1,1,1);
	
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	exeflashcmd(0xAAA,0xAA,0,1,0,1);
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	
	exeflashcmd(0x555,0x55,0,1,1,1);
	exeflashcmd(0x555,0x55,0,1,0,1);
	exeflashcmd(0x555,0x55,0,1,1,1);
	
	exeflashcmd(addr,0x30,0,1,1,1);
	exeflashcmd(addr,0x30,0,1,0,1);
	exeflashcmd(addr,0x30,0,1,1,1);
	waitforflash(5u * ClockHz);
}

void writeopen(void) {
	operation = FLASH_OP_PROGRAM_OPEN;
	target = 0;
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	exeflashcmd(0xAAA,0xAA,0,1,0,1);
	exeflashcmd(0xAAA,0xAA,0,1,1,1);
	
	exeflashcmd(0x555,0x55,0,1,1,1);
	exeflashcmd(0x555,0x55,0,1,0,1);
	exeflashcmd(0x555,0x55,0,1,1,1);
	
	exeflashcmd(0xAAA,0x20,0,1,1,1);
	exeflashcmd(0xAAA,0x20,0,1,0,1);
	exeflashcmd(0xAAA,0x20,0,1,1,1);
}
 
void flashwrite(u8 Byte, u32 addr) {
	operation = FLASH_OP_PROGRAM;
	target = addr;
	exeflashcmd(0x0,0xA0,0,1,0,1);
	exeflashcmd(0x0,0xA0,0,1,1,1);
	exeflashcmd(addr,Byte,0,1,0,1);
	exeflashcmd(addr,Byte,0,1,1,1);
	waitforflash(ClockHz / 2);
}

void writeclose(void) {
	operation = FLASH_OP_PROGRAM_CLOSE;
	target = 0;
	exeflashcmd(0x0,0x90,0,1,1,1);
	exeflashcmd(0x0,0x90,0,1,0,1);
	exeflashcmd(0x0,0x90,0,1,1,1);
 
	exeflashcmd(0x0,0x0,0,1,1,1);
	exeflashcmd(0x0,0x0,0,1,0,1);
	exeflashcmd(0x0,0x0,0,1,1,1);
}

 
u8 readbyte(u32 addr) {
	operation = FLASH_OP_READ;
	target = addr;
	exeflashcmd(addr,0,0,0,1,0);
    u32 temp = exeflashcmd(addr,0,0,0,1,0);
    return (temp >> 0x8) & 0xFF;
}

void readar(u8* dest, u32 src, u32 size) {
	u32 i = 0;
	while(i < size && !fault.kind) {
		dest[i] = readbyte(src + i);
		i++;
	}
}
