#include <nds.h>
#include <fat.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>

#include "nds/arm9/console.h"

#include "font.h"

#include "ievo/ievo.h"
#include "common/dldi_tools.h"
#include "common/dldi_binaries.h"
#include "common/read_card.h"

#define TWL_HEADER 0x02FFE000

static PrintConsole topConsole;
static PrintConsole bottomConsole;

static int bg;
static int bgSub;

DTCM_DATA bool didCardInit = false;
DTCM_DATA bool dsiSDAvailable = false;
DTCM_DATA bool iEVOSDAvailable = false;

DTCM_DATA int checkValue = -1;
DTCM_DATA u8 readBuffer[1024 * sizeof(u8)];
// DTCM_DATA u8 bannerBuffer[0x3000];
DTCM_DATA u32 i, j;

void CustomConsoleInit() {
	videoSetMode(MODE_0_2D);
	videoSetModeSub(MODE_0_2D);
	vramSetBankA (VRAM_A_MAIN_BG);
	vramSetBankC (VRAM_C_SUB_BG);

	bg = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 1, 0);
	bgSub = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 1, 0);

	consoleInit(&bottomConsole, 3, BgType_Text4bpp, BgSize_T_256x256, 20, 0, false, false);
	consoleInit(&topConsole, 3, BgType_Text4bpp, BgSize_T_256x256, 20, 0, true, false);

	ConsoleFont font;
	font.gfx = (u16*)fontTiles;
	font.pal = (u16*)fontPal;
	font.numChars = 95;
	font.numColors =  fontPalLen / 2;
	font.bpp = 4;
	font.asciiOffset = 32;
	font.convertSingleColor = true;
	consoleSetFont(&bottomConsole, &font);
	consoleSetFont(&topConsole, &font);
	consoleSetWindow(&topConsole, 1, 0, 31, 28);
	consoleSetWindow(&bottomConsole, 1, 0, 31, 28);
}

void DoTopScreenPrint(const char* text) {
	consoleSelect(&topConsole);
	printf(text);
	consoleSelect(&bottomConsole);
}

int DoShutDown() {
	// fifoSendValue32(FIFO_USER_03, 1);
	systemShutDown();
	return 0;
}


ITCM_CODE void dopause(const char* text, bool doExit) {
	while(1) {
		scanKeys();
		if(!keysUp())break;
		swiWaitForVBlank();
	}
	printf(text);
	while(1) {
		scanKeys();
		if(keysDown())break;
		swiWaitForVBlank();
	}
	if (doExit)DoShutDown();
}


ITCM_CODE void DoCardInit() {
	// Dumping now works even without card init but that may not be the case if it was inserted later or if launched via Unlaunch.
	disableSlot1();
	for(int i = 0; i < 25; i++)swiWaitForVBlank();
		
	enableSlot1();
	for(int i = 0; i < 15; i++)swiWaitForVBlank();
		
	cardInit((sNDSHeaderExt*)TWL_HEADER);
}

ITCM_CODE int DoBannerWrite() {
	printf("\nDoing Flash Init.\nPlease wait...\n");
		
	FlashEnable();
	
	consoleClear();
	
	printf("\nOpening banner file...\n");
	
	FILE* fp = fopen("banner.bin", "rb");
	
	if (fp == NULL){
		consoleClear();
		dopause("\nCould not open banner.bin!\n", true);
		return 0;
	}
		
	// u32 currentOffset = 0x177000;
	u32 currentOffset = 0x170000;
	u32 startOffset = currentOffset;
	// u32 endOffset = 0x17A000;
	u32 endOffset = 0x180000;
	u32 bufferOffset = 0;
	writeopen();
	flasherase(currentOffset); // Erases a 0x10000 sized area. Must be aligned to a valid address that is a multiple of 0x10000.
	for (currentOffset = startOffset; currentOffset < endOffset; currentOffset += 0x400) {
		consoleClear();
		printf("\nWriting address: %08x", (unsigned int)currentOffset);
		printf("\nPlease wait...\n\n");
		fread(readBuffer, 1, 0x400, fp);
		writear(readBuffer, currentOffset, 0x400);
		bufferOffset += 0x400;
	}
	writeclose();
	fclose(fp);
	
	consoleClear();
	
	dopause("\nDone!\nPress any button to exit...", false);
	return DoShutDown();
}


ITCM_CODE int DoDump() {
	printf("\nDoing Flash Init.\nPlease wait...\n");
		
	FlashEnable();
	
	consoleClear();
	
	printf("\nOpening output file...\n");
	
	FILE* fp = fopen("ievodump.bin", "wb");
	
	if(fp == NULL){
		dopause("\nCould not open ievodump.bin!\n", true);
		return 0;
	}
	
	consoleClear();
	
	printf("\nDumping. Please wait...\n");
	
	for (i = 0; i < 8; i++) {
		consoleClear();
		printf("\nDumping. Please wait...\n\n");
		printf("\nDumping MB %d of 8: ", (int) i + 1);
		
		for (j = i * 0x400; j < 0x400 + i * 0x400; j++) {
			readar(readBuffer, j * 0x400, 0x400);
			fwrite(readBuffer, 0x400, 1, fp);
			if (j % 0x100 == 0)printf("#");
		}
	}
	
	fclose(fp);
	
	consoleClear();
	
	dopause("\nDone!\n\nPress any button to exit...", false);
	return DoShutDown();
}


int MainMenu() {
	checkValue = -1;
	if (dsiSDAvailable) { 
		sysSetCardOwner (BUS_OWNER_ARM9);
		consoleClear();
		if (REG_SCFG_MC == 0x10 || REG_SCFG_MC == 0x11) {
			if (REG_SCFG_MC == 0x11) {
				printf("\nNo cart detected.\n\nPlease insert iEvo cart now...\n");
				while(REG_SCFG_MC == 0x11)swiWaitForVBlank();
			} else if (REG_SCFG_MC == 0x10) {
				printf("\nDoing Card Init Please Wait...\n");
			}
			for (i = 0; i < 20; i++)swiWaitForVBlank();
			DoCardInit();
			consoleClear();
			didCardInit = true;
		}
	} else {
		didCardInit = true;
	}
	
	consoleClear();	
	printf("\nPress [A] dump iEvo flashrom\n");
	printf("\nPress [Y] write custom banner\n");
	if (dsiSDAvailable && !didCardInit)printf("\nPress [X] to do card init\n");
	if (!dsiSDAvailable)printf("\n");
	printf("\n\n\n\nPress [B] to exit\n");
	while(checkValue == -1) {
		swiWaitForVBlank();
		scanKeys();
		switch (keysDown()) {
			case KEY_B:			{ checkValue = 0; } break;
			case KEY_A: 		{ checkValue = 1; } break;
			case KEY_Y: 		{ checkValue = 2; } break;
			case KEY_X: 		{ 
									if (!didCardInit) {
										didCardInit = true;
										consoleClear();
										printf("\nDoing Card Init Please Wait...\n");
										DoCardInit();
										consoleClear();
										printf("\nPress [A] dump iEvo flashrom\n");
										printf("\nPress [Y] write custom banner\n");
										printf("\n\n\n\n\nPress [B] to exit\n");
									}
								} break;
			/*case KEY_L: 		{ checkValue = 3; } break;
			case KEY_LEFT: 		{ checkValue = 4; } break;
			case KEY_RIGHT:		{ checkValue = 5; } break;
			case KEY_START:		{ checkValue = 6; } break;
			case KEY_SELECT:	{ checkValue = 7; } break;*/
		}
	}
	return checkValue;
}


int main(int argc, char *argv[]) {
	
    CustomConsoleInit();
    
	defaultExceptionHandler();
		
	DoTopScreenPrint("\n\n\n\n\n\n\n\n\n\n\n    CycloDS iEvo Flash Tool");
	
	printf("\nDoing FAT Init. Please wait...\n");
		
	if (isDSiMode())dsiSDAvailable = fatMountSimple("sd", get_io_dsisd());
	
	
	if (!dsiSDAvailable) {
		cycloievo_dldi[0] = 0xED;
		dldiLoadFromBin(cycloievo_dldi);
		
		iEVOSDAvailable = fatMountSimple("fat", dldiGet());
	}
		
	consoleClear();
	
    if (!iEVOSDAvailable && !dsiSDAvailable) {
		dopause("\n\n\n\n\n\n\n\n\n\n\n       FAT INIT FAILED!", true);
        DoShutDown();
    }
	
	if (dsiSDAvailable) { 
		if(access("sd:/cycloFiles", F_OK) != 0)mkdir("sd:/cycloFiles", 0777); 
		if (access("sd:/cycloFiles", F_OK) == 0)chdir("sd:/cycloFiles");
	} else {
		if(access("fat:/cycloFiles", F_OK) != 0)mkdir("fat:/cycloFiles", 0777);
		if (access("fat:/cycloFiles", F_OK) == 0)chdir("fat:/cycloFiles");
	}
		
	switch (MainMenu()) {
		default: { return DoShutDown(); }break;
		case 1:	{ 
			return DoDump();
		} break;
		case 2:	{ 
			return DoBannerWrite();
		} break;
	}
	
    return DoShutDown();
}

