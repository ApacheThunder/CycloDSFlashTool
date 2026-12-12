#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <nds.h>
#include <nds/card.h>
#include "ievo.h"

enum Scenario { Normal, NoDataReady, BusyForever };
static enum Scenario scenario;
static u32 ticks, romctrl, dataReads, registerAccesses;
static u16 low, high;
u16 timerControl[4];
u8 cardCommand[8], auxSpiHigh;

u16* mockTimerData(int index) {
    if (index == 2) {
        if (timerControl[2] & TIMER_ENABLE)
            ticks += 161;
        low = (u16)ticks;
        return &low;
    }
    assert(index == 3);
    high = (u16)(ticks >> 16);
    return &high;
}

u32* mockRomCtrl(void) {
    ++registerAccesses;
    assert(auxSpiHigh == CARD_SPICNTH_ENABLE);
    assert(cardCommand[0] == 0x78 && cardCommand[1] == 0x69);
    if (scenario != NoDataReady || dataReads < 3)
        romctrl |= CARD_DATA_READY;
    else
        romctrl &= ~CARD_DATA_READY;
    return &romctrl;
}

u32 mockCardData(void) {
    ++dataReads;
    return scenario == BusyForever ? dataReads : 0xff00;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const u32 address = 0x002e2000;
    cardCommand[1] = 0x69;
    FlashEnable();
    assert(dataReads == 3 && flashFault()->kind == FLASH_FAULT_NONE);

    if (strcmp(argv[1], "ready") == 0) {
        scenario = NoDataReady;
        (void)readbyte(address);
        const FlashFault* f = flashFault();
        assert(f->kind == FLASH_FAULT_DATA_READY && f->operation == FLASH_OP_READ);
        assert(f->address == address && f->busAddress == address);
        assert(f->first == 0xa7406000u && !(f->last & CARD_DATA_READY));
    } else if (strcmp(argv[1], "busy") == 0) {
        scenario = BusyForever;
        flashwrite(0xaa, address);
        const FlashFault* f = flashFault();
        assert(f->kind == FLASH_FAULT_BUSY && f->operation == FLASH_OP_PROGRAM);
        assert(f->address == address && f->busAddress == 0);
        assert(f->first != f->last);
    } else {
        assert(strcmp(argv[1], "normal") == 0);
        flasherase(0x2000);
        writeopen();
        flashwrite(0xaa, address);
        writeclose();
        assert(readbyte(address) == 0xff);
        assert(flashFault()->kind == FLASH_FAULT_NONE);
        puts("flash bus normal path passed");
        return 0;
    }
    const u32 previous = registerAccesses;
    writeclose();
    flasherase(0x2000);
    assert(registerAccesses == previous);
    puts("flash bus timeout path passed");
}
