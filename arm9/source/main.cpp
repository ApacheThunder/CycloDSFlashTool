#include <nds.h>
#include <fat.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

#include "nds/arm9/console.h"

#include "font.h"

#include "ievo/ievo.h"
#include "common/dldi_tools.h"
#include "common/dldi_binaries.h"

static PrintConsole topConsole;
static PrintConsole bottomConsole;

static int bg;
static int bgSub;

DTCM_DATA u8 readBuffer[1024 * sizeof(u8)];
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
	if (doExit)systemShutDown();
}


ITCM_CODE int DoDump(bool dsiSDAvailable) {
	printf("Doing Flash Init. Please wait...\n");
		
	FlashEnable();
	
	consoleClear();
	
	printf("Opening output file...\n");
    	
	if (dsiSDAvailable) {
		if (access("sd:/", F_OK) == 0)chdir("sd:/");
	} else {
		if (access("fat:/", F_OK) == 0)chdir("fat:/");
	}
	
	FILE* fp = fopen("output.bin", "wb");
	
	if(fp == NULL){
		dopause("Could not open output.bin!\n", true);
		return 0;
	}
	
	consoleClear();
	
	printf("Dumping. Please wait...\n");
	
	for (i = 0; i < 8; i++) {
		consoleClear();
		printf("Dumping. Please wait...\n\n");
		printf("Dumping MB %d of 8: ", (int) i + 1);
		
		for(j = i * 1024; j < 1024 + i * 1024; j++){
			readar(readBuffer, j * 1024, 1024);
			fwrite(readBuffer, 1024, 1, fp);
			
			if(j % 256 == 0)printf("#");
		}
		
		printf(" done...\n");
	}
	
	fclose(fp);
	
	consoleClear();
	
	dopause("Done! Press any button to exit.", false);
	return 0;
}

int main(int argc, char *argv[]) {
	
    CustomConsoleInit();
    
	defaultExceptionHandler();
	
	consoleSelect(&topConsole);
	
	printf("\n\n\n\n\n\n\n\n\n\n\n      CycloDS Flash Tool");
	
	consoleSelect(&bottomConsole);
    
	printf("Doing FAT Init. Please wait...\n");
		
	bool dsiSDAvailable = fatMountSimple("sd", get_io_dsisd());
	
	bool iEVOSDAvailable = false;
	
	if (!dsiSDAvailable) {
		cycloievo_dldi[0] = 0xED;	
		dldiLoadFromBin(cycloievo_dldi);
		
		iEVOSDAvailable = fatMountSimple("fat", dldiGet());
	}
	
	consoleClear();
	
    if (!iEVOSDAvailable && !dsiSDAvailable) {
		dopause("\n\n\n\n\n\n\n\n\n\n\n       FAT INIT FAILED!", true);
        return 0;
    } else {
		return DoDump(dsiSDAvailable);
	}
    
	systemShutDown();

    return 0;
}

