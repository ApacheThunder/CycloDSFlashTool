#include <nds.h>
#include <nds/card.h>

/*ITCM_CODE u32 exeflashcmd(u32 a,u8 b,bool c, bool d, bool e,bool f) {
 
	REG_CARD_COMMAND[0] = 0x78; //Gamecard bus 8-byte Command Out
	
	u8 temp = (c | (d << 1) | (e << 2) | (f << 3));
	
	*(vu8*)0x040001AA = temp;
	*(vu8*)0x040001AB = b;
	*(vu8*)0x040001AC = (u8)(a >> 0x18);
	*(vu8*)0x040001AD = (u8)(a >> 0x10);
	*(vu8*)0x040001AE = (u8)(a >> 0x8);
	*(vu8*)0x040001AF = (u8)(a);
	
	//code for settting NDS Slot Enabled + NDS Slot Mode Parallel/ROM + Transfer Ready IRQ off
	
	//REG_ROMCTRL = 0xA7406000; //start 4 bytes cmd
	REG_ROMCTRL = (CARD_nRESET | CARD_ACTIVATE | CARD_BLK_SIZE(5) | CARD_SEC_CMD | CARD_SEC_EN | CARD_SEC_DAT);
	
	while(!(REG_ROMCTRL & CARD_DATA_READY));//wait till ready
	
	return REG_CARD_DATA_RD;
}*/

ITCM_CODE u32 exeflashcmd(u32 a,u8 b,bool c, bool d, bool e,bool f) {
    *(vu8*)0x40001A8 = 0x78; //Gamecard bus 8-byte Command Out
        
	u8 temp = c | (d << 1) | (e << 2) | (f << 3);
        
    *(vu8*)0x40001AA = temp;
        
    *(vu8*)0x40001AB = b;
        
    *(vu8*)0x40001AC = (u8)(a >> 0x18);
        
    *(vu8*)0x40001AD = (u8)(a >> 0x10);
        
    *(vu8*)0x40001AE = (u8)(a >> 0x8);
        
    *(vu8*)0x40001AF = (u8)(a);
        
    //code for settting NDS Slot Enabled + NDS Slot Mode Parallel/ROM + Transfer Ready IRQ off
        
    *(vu32*)0x40001A4/*ROMCTRL*/ = 0xA7406000; //start 4 bytes cmd
        
    while(!((*(vu32*)0x40001A4) & BIT(23)/*Ready/DRQ*/));//wait till ready
        
    return *(vu32*)0x4100010;
}


// start flash
ITCM_CODE void FlashEnable() {
	exeflashcmd(0,0,1,1,1,0);
	exeflashcmd(0,0,1,1,1,0);
	exeflashcmd(0,0,1,1,1,0);
}


ITCM_CODE void waitforflash() {
	start:
	exeflashcmd(0,0x0,0,1,1,0);
	exeflashcmd(0,0x0,0,0,1,0);
	u32 temp = exeflashcmd(0,0x0,0,0,1,0);
	exeflashcmd(0,0x0,0,1,1,0);
	exeflashcmd(0,0x0,0,0,1,0);
	u32 temp2 = exeflashcmd(0,0x0,0,0,1,0);
	if(temp != temp2)goto start;
}
 
ITCM_CODE void flasherase(u32 addr) {
	//maker stor r0 on stack with offset 0xC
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
	waitforflash();
}

ITCM_CODE void writeopen() {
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
 
ITCM_CODE void flashwrite(u8 Byte, u32 addr) {
	exeflashcmd(0x0,0xA0,0,1,0,1);
	exeflashcmd(0x0,0xA0,0,1,1,1);
	exeflashcmd(addr,Byte,0,1,0,1);
	exeflashcmd(addr,Byte,0,1,1,1);
	waitforflash();
}

ITCM_CODE void writeclose() {
	exeflashcmd(0x0,0x90,0,1,1,1);
	exeflashcmd(0x0,0x90,0,1,0,1);
	exeflashcmd(0x0,0x90,0,1,1,1);
 
	exeflashcmd(0x0,0x0,0,1,1,1);
	exeflashcmd(0x0,0x0,0,1,0,1);
	exeflashcmd(0x0,0x0,0,1,1,1);
}

 
ITCM_CODE u8 readbyte(u32 addr) {
	exeflashcmd(addr,0,0,0,1,0);
    u32 temp = exeflashcmd(addr,0,0,0,1,0);
    return (temp >> 0x8) & 0xFF;
}

ITCM_CODE void readar(u8* dest, uint src, uint size) {
	uint i = 0;
	while(i < size) {
		dest[i] = readbyte(src + i);
		i++;
	}
}


ITCM_CODE void writear(u8* src, uint destoffset, uint size) {
	uint i = 0;
	while(i < size) {
		flashwrite(src[i], destoffset + i);
		i++;
	}
}

