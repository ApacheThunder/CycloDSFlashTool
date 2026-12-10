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
DTCM_DATA bool TopSelected = false;
DTCM_DATA bool UpdateProgressText = false;
DTCM_DATA bool ProgressTextLast = false;
DTCM_DATA bool ProgressTextOnly = false;

DTCM_DATA unsigned int ProgressTracker = 0;

DTCM_DATA const char* textBuffer = "X------------------------------X\nX------------------------------X";
DTCM_DATA const char* textProgressBuffer = "X-----------------------------X\nX------------------------------X";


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


ITCM_CODE int DoRestore() {
	printf("\nDoing Flash Init.\nPlease wait...\n");
		
	FlashEnable();
	
	consoleClear();
	
	printf("\nOpening ievodump file...\n");
	
	FILE* fp = fopen("ievodump.bin", "rb");
	
	if (fp == NULL) {
		consoleClear();
		dopause("\nCould not open ievodump.bin!\n", true);
		return 0;
	}
	
	fseek(fp, 0, SEEK_END);
    auto fileLength = ftell(fp);
    fseek(fp, 0, SEEK_SET);
	
	if ((u64)fileLength != 0x800000) {
		dopause("\nievodump.bin file size mismatch!\n", true);
		return 0;
	}
	
	u32 currentOffset = 0;
	u32 bufferOffset = 0;
	
	ProgressTracker = currentOffset;
	textProgressBuffer = "\nErasing address: ";
	textBuffer = "\nPlease wait...\n\n";
	ProgressTextLast = true;
	ProgressTextOnly = false;
	UpdateProgressText = true;
	while(UpdateProgressText)swiWaitForVBlank();
	
	writeopen();
	
	for (currentOffset = 0; currentOffset < 0x800000; currentOffset += 0x10000) {
		flasherase(currentOffset); // Erases a 0x10000 sized area. Must be aligned to a valid address that is a multiple of 0x10000.
		if (!UpdateProgressText) {
			ProgressTracker = (unsigned int)currentOffset;
			UpdateProgressText = true;
		}
	}
	
	while(UpdateProgressText)swiWaitForVBlank();
	
	textProgressBuffer = "\nWriting address: ";
	ProgressTracker = 0;
	UpdateProgressText = true;
	while(UpdateProgressText)swiWaitForVBlank();
	
	for (currentOffset = 0; currentOffset < 0x800000; currentOffset += 0x400) {
		fread(readBuffer, 1, 0x400, fp);
		writear(readBuffer, currentOffset, 0x400);
		bufferOffset += 0x400;
		if (!UpdateProgressText) {
			ProgressTracker = (unsigned int)currentOffset;
			UpdateProgressText = true;
		}
	}
	
	writeclose();
	fclose(fp);
		
	dopause("\nDone!\nPress any button to exit...", false);
	return DoShutDown();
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
	
	fseek(fp, 0, SEEK_END);
    auto fileLength = ftell(fp);
    fseek(fp, 0, SEEK_SET);
	
	if ((u64)fileLength != 0x10000) {
		dopause("\nbanner.bin file size mismatch!\n", true);
		return 0;
	}
		
	// u32 currentOffset = 0x177000; // Intended Banner Offset.
	u32 currentOffset = 0x170000; // Nearest 64K aligned offset (0x10000)
	u32 startOffset = currentOffset;
	// u32 endOffset = 0x17A000; // end of intended banner region write (0x23C0 for TWL banner size + extra to account for original loop setup to write in 0x400 increments)
	u32 endOffset = 0x180000; // end of 64K page for this region
	u32 bufferOffset = 0;
	
	textProgressBuffer = "\nWriting address: ";
	textBuffer = "\nPlease wait...\n\n";
	ProgressTracker = currentOffset;
	ProgressTextLast = true;
	ProgressTextOnly = false;
	UpdateProgressText = true;
	while(UpdateProgressText)swiWaitForVBlank();
	
	writeopen();
	
	flasherase(currentOffset); // Erases a 0x10000 sized area. Must be aligned to a valid address that is a multiple of 0x10000.
	
	for (currentOffset = startOffset; currentOffset < endOffset; currentOffset += 0x400) {
		fread(readBuffer, 1, 0x400, fp);
		writear(readBuffer, currentOffset, 0x400);
		bufferOffset += 0x400;
		if (!UpdateProgressText) {
			ProgressTracker = (unsigned int)currentOffset;
			UpdateProgressText = true;
		}
	}
	writeclose();
	fclose(fp);
	
	while(UpdateProgressText)swiWaitForVBlank();
	
	ProgressTextLast = false;
	
	FILE* fp_ntr = fopen("banner_ntr.bin", "rb");
		
	if (fp_ntr == NULL) {
		dopause("\nDone!\nPress any button to exit...", false);
		return DoShutDown();
	}
	
	dopause("\nNTR Banner file Detected!\nPress any button to continue.", false);
	
	ProgressTextLast = true;
	
	
	consoleClear();
	
	fseek(fp_ntr, 0, SEEK_END);
    auto fileLength_ntr = ftell(fp_ntr);
    fseek(fp_ntr, 0, SEEK_SET);
	
	if ((u64)fileLength_ntr != 0x10000) {
		ProgressTextLast = false;
		dopause("\nbanner_ntr.bin file size mismatch!\n", true);
		return 0;
	}
		
	currentOffset = 0x60000; // Nearest 64K aligned offset (0x10000)
	startOffset = currentOffset;
	endOffset = 0x70000; // end of 64K page for this region
	bufferOffset = 0;
	
	textProgressBuffer = "\nWriting address: ";
	textBuffer = "\nPlease wait...\n\n";
	ProgressTracker = currentOffset;
	ProgressTextLast = true;
	ProgressTextOnly = false;
	UpdateProgressText = true;
	while(UpdateProgressText)swiWaitForVBlank();
	
	writeopen();
	
	flasherase(currentOffset); // Erases a 0x10000 sized area. Must be aligned to a valid address that is a multiple of 0x10000.
	
	for (currentOffset = startOffset; currentOffset < endOffset; currentOffset += 0x400) {
		fread(readBuffer, 1, 0x400, fp_ntr);
		writear(readBuffer, currentOffset, 0x400);
		bufferOffset += 0x400;
		if (!UpdateProgressText) {
			ProgressTracker = (unsigned int)currentOffset;
			UpdateProgressText = true;
		}
	}
	
	writeclose();
	fclose(fp);
	
	while(UpdateProgressText)swiWaitForVBlank();
	
	ProgressTextLast = false;
		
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
	printf("\nPress [SELECT] to do restore\n");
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
			case KEY_SELECT:	{ checkValue = 3; } break;
			case KEY_X: 		{ 
									if (!didCardInit) {
										didCardInit = true;
										consoleClear();
										printf("\nDoing Card Init Please Wait...\n");
										DoCardInit();
										consoleClear();
										printf("\nPress [A] dump iEvo flashrom\n");
										printf("\nPress [Y] write custom banner\n");
										printf("\nPress [SELECT] to do restore\n");
										printf("\n\n\n\n\nPress [B] to exit\n");
									}
								} break;
			/*case KEY_L: 		{ checkValue = 4; } break;
			case KEY_LEFT: 		{ checkValue = 5; } break;
			case KEY_RIGHT:		{ checkValue = 6; } break;
			case KEY_START:		{ checkValue = 7; } break;*/
		}
	}
	return checkValue;
}

void vblankHandler (void) {
	if (UpdateProgressText) {
		if (TopSelected) {
			consoleSelect(&bottomConsole);
			TopSelected = false;
		}
		consoleClear();
		if (!ProgressTextLast)printf(textBuffer);
		if (!ProgressTextOnly) {
			printf(textProgressBuffer);
			iprintf("%08x \n", ProgressTracker);
		}
		if (ProgressTextLast)printf(textBuffer);
		UpdateProgressText = false;
	}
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
	
	irqSet(IRQ_VBLANK, vblankHandler);
	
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
		case 3:	{ 
			return DoRestore();
		} break;
	}
	
    return DoShutDown();
}

