#include <nds.h>
#include <fat.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#include <errno.h>

#include "nds/arm9/console.h"

#include "font.h"

#include "ievo/ievo.h"
#include "ievo/flash_ops.h"
#include "common/dldi_tools.h"
#include "common/dldi_binaries.h"
#include "common/read_card.h"
#include "blocktables.h"

#ifdef DEVBUILD
	#include "common/crc.h"
#endif

#define TWL_HEADER 0x02FFE000

static PrintConsole topConsole;
static PrintConsole bottomConsole;

static int bg;
static int bgSub;

bool didCardInit = false;
bool dsiSDAvailable = false;
bool iEVOSDAvailable = false;
int checkValue = -1;
u8 readBuffer[0x400];
u32 i, j, blocksRemaining, currentOffset, curBlockTableValue, a7BlockCount, a9BlockCount, t9BlockCount;


// Main RAM, not DTCM or the stack.
static u8 sectorBuffer[ievo::MaxSectorSize];
static u8 ntrBanner[ievo::NtrBannerSize];
static u8 twlBanner[ievo::TwlBannerSize];


ALIGN(16) extern u32 arm7Table[0x200];
ALIGN(16) extern u32 arm9Table[0x200];
ALIGN(16) extern u32 twl9Table[0x200];

#ifdef DEVBUILD
	u32 currentBlock, armDataCRC, flashDataCRC;
	ALIGN(16) u32 arm7blocktable[0x800];
	ALIGN(16) u32 arm9blocktable[0x800];
	ALIGN(16) u32 twlblocktable[0x800];
	ALIGN(16) u8 blockBuffer[0x1000];
	ALIGN(16) u8 dumpFileBuffer[0x1000];
#endif

ALIGN(16) u8 armDataBuffer[0x1000];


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


void dopause(const char* text, bool doExit) {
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


void DoCardInit() {
	// Dumping now works even without card init but that may not be the case if it was inserted later or if launched via Unlaunch.
	disableSlot1();
	for(int i = 0; i < 25; i++)swiWaitForVBlank();
		
	enableSlot1();
	for(int i = 0; i < 15; i++)swiWaitForVBlank();
		
	cardInit((sNDSHeaderExt*)TWL_HEADER);
}


static const char* PhaseName(ievo::Phase phase) {
	switch (phase) {
		case ievo::Phase::Erase: return "Erasing sector";
		case ievo::Phase::Program: return "Writing sector";
		case ievo::Phase::Verify: return "Verifying sector";
		case ievo::Phase::VerifyImage: return "Verifying restore";
	}
	return "Flash operation";
}

static void ShowProgress(ievo::Phase phase, uint32_t address) {
	consoleClear();
	printf("\n%s\n%08lx\n\nPlease wait...\n", PhaseName(phase), (unsigned long)address);
}

static int FinishOperation(const char* message) {
	dopause(message, false);
	return DoShutDown();
}

static const char* FlashOperationName(FlashOperation operation) {
	switch (operation) {
		case FLASH_OP_ENABLE: return "Flash init";
		case FLASH_OP_ERASE: return "Sector erase";
		case FLASH_OP_PROGRAM_OPEN: return "Entering program mode";
		case FLASH_OP_PROGRAM: return "Programming byte";
		case FLASH_OP_PROGRAM_CLOSE: return "Leaving program mode";
		case FLASH_OP_READ: return "Reading byte";
	}
	return "Flash operation";
}

static int ReportTransportError() {
	const FlashFault* fault = flashFault();
	consoleClear();
	printf("\n%s\n%s\nTarget:   %08lx\nBus addr: %08lx\nFirst:    %08lx\nLast:     %08lx\n",
	       fault->kind == FLASH_FAULT_DATA_READY ? "ROMCTRL data ready timeout"
	                                           : "Flash busy timeout",
	       FlashOperationName(fault->operation), (unsigned long)fault->address, (unsigned long)fault->busAddress,
	       (unsigned long)fault->first, (unsigned long)fault->last);
	return FinishOperation("\nStopped. Data may be partial.\nPress any button to exit...");
}

static void WaitFrames(unsigned count) {
	while (count--)
		swiWaitForVBlank();
}

static int ReportFlashError(const ievo::Mismatch& error) {
	if (flashFault()->kind)
		return ReportTransportError();
	consoleClear();
	printf("\n%s failed\nAddress: %08lx\nExpected: %02x  Read: %02x\n",
	       PhaseName(error.phase), (unsigned long)error.address,
	       (unsigned int)error.expected, (unsigned int)error.actual);
	if (error.phase == ievo::Phase::Erase) {
		printf("\nErase verify timed out\nDelayed readback\n");
		const auto probe = ievo::ProbeEraseMismatch(error.address, WaitFrames);
		for (unsigned sample = 0; sample < probe.count; ++sample)
			printf("+%2u frames  %02x\n", ievo::EraseProbeFrames[sample],
			       (unsigned int)probe.bytes[sample]);
		if (flashFault()->kind)
			printf("Probe read timed out\n");
		printf("\nNo program sent to sector.\n");
	}
	return FinishOperation("\nStopped. Data may be partial.\nPress any button to exit...");
}

static bool CheckFileSize(FILE* fp, long bytes) {
	return fseek(fp, 0, SEEK_END) == 0 && ftell(fp) == bytes && fseek(fp, 0, SEEK_SET) == 0;
}

#ifdef DEVBUILD
void DoBlockTableGeneration() {
	
	FILE* arm7File = fopen("arm7.bin", "rb");
	FILE* arm9File = fopen("arm9.bin", "rb");
	FILE* twlFile = fopen("twl.bin", "rb");
	FILE* dumpFile = fopen("ievodump_map.bin", "rb");
	
	if (arm7File == NULL || arm9File == NULL || twlFile == NULL|| dumpFile == NULL) {
		dopause("\nNeeded files are missing!\n", false);
		return;
	}
	
	fseek(dumpFile, 0, SEEK_END);
    auto fileLength = ftell(dumpFile);
    fseek(dumpFile, 0, SEEK_SET);
	
	
	if ((u64)fileLength != 0x800000) {
		dopause("\nievodump_map.bin size mismatch!\n", false);
		return;
	}
	
	for (currentOffset = 0; currentOffset < 0x800; currentOffset++)arm7blocktable[currentOffset] = 0xFFFFFFFF;
	for (currentOffset = 0; currentOffset < 0x800; currentOffset++)arm9blocktable[currentOffset] = 0xFFFFFFFF;
	for (currentOffset = 0; currentOffset < 0x800; currentOffset++)twlblocktable[currentOffset] = 0xFFFFFFFF;
	for (currentOffset = 0; currentOffset < 0x1000; currentOffset++)blockBuffer[currentOffset] = 0;
	for (currentOffset = 0; currentOffset < 0x1000; currentOffset++)armDataBuffer[currentOffset] = 0;
	
	currentBlock = 0;
	u32 a7BlockCount = 0;
	u32 a9BlockCount = 0;
	u32 t9BlockCount = 0;

	for (u32 a7 = 0; a7 < 0x02A000; a7 += 0x1000) {
		consoleClear();
		iprintf("\nBuilding ARM7 Table: 0x%08x", (unsigned int)a7);
		printf("\nPlease wait...\n\n");
		fread(armDataBuffer, 1, 0x1000, arm7File);
		armDataCRC = crc32((const char*)armDataBuffer, 0x1000);
		fseek(dumpFile, 0x16F000, SEEK_SET); // read file again starting at 0x16F000
		for (currentOffset = 0x16F000; currentOffset < 0x800000; currentOffset += 0x1000) {
			fread(dumpFileBuffer, 1, 0x1000, dumpFile);
			flashDataCRC = crc32((const char*)dumpFileBuffer, 0x1000);
			if (flashDataCRC == armDataCRC) {
				arm7blocktable[currentBlock] = currentOffset;
				currentBlock++;
				break;
			}
		}
		if (currentBlock > 0x800)break;
	}
	
	fclose(arm7File);
	a7BlockCount = currentBlock;
	currentBlock = 0;
	
	for (u32 a9 = 0; a9 < 0x170000; a9 += 0x1000) {
		consoleClear();
		iprintf("\nBuilding ARM9 Table: 0x%08x", (unsigned int)a9);
		printf("\nPlease wait...\n\n");
		fread(armDataBuffer, 1, 0x1000, arm9File);
		armDataCRC = crc32((const char*)armDataBuffer, 0x1000);
		fseek(dumpFile, 0x16F000, SEEK_SET); // read file again starting at 0x16F000
		for (currentOffset = 0x16F000; currentOffset < 0x800000; currentOffset += 0x1000) {
			fread(dumpFileBuffer, 1, 0x1000, dumpFile);
			flashDataCRC = crc32((const char*)dumpFileBuffer, 0x1000);
			if (flashDataCRC == armDataCRC) {
				arm9blocktable[currentBlock] = currentOffset;
				currentBlock++;
				break;
			}
		}
		if (currentBlock > 0x800)break;
	}
	
	fclose(arm9File);
	a9BlockCount = currentBlock;
	currentBlock = 0;
	
	
	for (u32 t9 = 0; t9 < 0x4000; t9 += 0x1000) {
		fread(armDataBuffer, 1, 0x1000, twlFile);
		armDataCRC = crc32((const char*)armDataBuffer, 0x1000);
		fseek(dumpFile, 0x16F000, SEEK_SET); // read file again starting at 0x16F000
		for (currentOffset = 0x16F000; currentOffset < 0x800000; currentOffset += 0x1000) {
			fread(dumpFileBuffer, 1, 0x1000, dumpFile);
			flashDataCRC = crc32((const char*)dumpFileBuffer, 0x1000);
			if (flashDataCRC == armDataCRC) {
				twlblocktable[currentBlock] = currentOffset;
				currentBlock++;
				break;
			}
		}
		if (currentBlock > 0x800)break;
	}
		
	t9BlockCount = currentBlock;
	currentBlock = 0;

	fclose(twlFile);
	fclose(dumpFile);
	
	FILE* arm7TableFile = fopen("arm7Table.bin", "wb");
	
	if (arm7TableFile == NULL) {
		dopause("\nFailed to create arm7Table file!\n", false);
		currentOffset = 0;
		currentBlock = 0;
		return;
	}
	
	fwrite(arm7blocktable, 0x800, 1, arm7TableFile);
	fclose(arm7TableFile);
	
	FILE* arm9TableFile = fopen("arm9Table.bin", "wb");
	
	if (arm9TableFile == NULL) {
		dopause("\nFailed to create arm9Table file!\n", false);
		currentOffset = 0;
		currentBlock = 0;
		return;
	}
	
	fwrite(arm9blocktable, 0x800, 1, arm9TableFile);
	fclose(arm9TableFile);
		
	FILE* twlTableFile = fopen("twl9Table.bin", "wb");
	
	if (twlTableFile == NULL) {
		dopause("\nFailed to create twlTable file!\n", false);
		currentOffset = 0;
		currentBlock = 0;
		return;
	}
	
	fwrite(twlblocktable, 0x800, 1, arm9TableFile);
	fclose(twlTableFile);
	
	currentOffset = 0;
	currentBlock = 0;
	
	printf("\nFinished!");
	printf("\nARM7 Blocks Found: %d", (int)a7BlockCount);
	printf("\nARM9 Blocks Found: %d", (int)a9BlockCount);
	printf("\nTWL9 Blocks Found: %d", (int)t9BlockCount);
	dopause("\n\n\n\nPress any button to exit...\n", false);
}
#endif

void DoBinaryInjection() {
	
	FILE* headerFile = fopen("header.bin", "rb");
	FILE* dumpFile = fopen("ievodump_new.bin", "rb+");
		
	if (headerFile == NULL || dumpFile == NULL) {
		dopause("\nNeeded files are missing!\n", false);
		return;
	}
	
	fseek(headerFile, 0, SEEK_END);
	auto fileLengthHeaderFile = ftell(headerFile);
    fseek(headerFile, 0, SEEK_SET);
	
	fseek(dumpFile, 0, SEEK_END);
	auto fileLengthDumpFile = ftell(dumpFile);
	fseek(dumpFile, 0, SEEK_SET);
	
	if ((u64)fileLengthHeaderFile != 0x1000 || (u64)fileLengthDumpFile != 0x800000) {
		fclose(headerFile);
		fclose(dumpFile);
		dopause("\nFile Size Mismatch!\n", false);
		return;
	}

	consoleClear();
	iprintf("\nInjecting Header: 0x%08x", (unsigned int)0x16B000);
		
	fread(armDataBuffer, 1, 0x1000, headerFile);
	
	if (fseek(dumpFile, 0x16B000, SEEK_SET) != 0) {
		fclose(headerFile);
		fclose(dumpFile);
		dopause("\nfseek failed in ievodump file!\n", true);
		return;
	}
	
	if (fwrite(armDataBuffer, 0x1000, 1, dumpFile) != 1) {
		fclose(headerFile);
		fclose(dumpFile);
		dopause("\nWrite failed in ievodump file!\n", true);
		return;
	}
	
	fclose(headerFile);

	
	FILE* arm7File = fopen("arm7.bin", "rb");
	FILE* arm9File = fopen("arm9.bin", "rb");
	
	if (arm7File == NULL || arm9File == NULL) {
		dopause("\nNeeded files are missing!\n", false);
		return;
	}

	fseek(arm7File, 0, SEEK_END);
    auto fileLengthArm7File = ftell(arm7File);
    fseek(arm7File, 0, SEEK_SET);
	
	fseek(arm9File, 0, SEEK_END);
    auto fileLengthArm9File = ftell(arm9File);
    fseek(arm9File, 0, SEEK_SET);
    
	
	
	if ((u64)fileLengthArm7File != 0x02A000 || (u64)fileLengthArm9File != 0x16B000) {
		fclose(arm7File);
		fclose(arm9File);
		dopause("\nARM File Size Mismatch!\n", false);
		return;
	}
	
	a7BlockCount = 0;
	a9BlockCount = 0;
	
	for (u32 b7 = 0; b7 < 0x2A; b7++) {
		curBlockTableValue = arm7BlockTable[b7];
		if (curBlockTableValue == 0xFFFFFFFF) {
			consoleClear();
			iprintf("\nInjecting ARM7: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\nRan out of available blocks!\n", false);
			break;
		}
		if (curBlockTableValue > 0x7FF000 || curBlockTableValue < 0x16F000) {
			consoleClear();
			iprintf("\nInjecting ARM7: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\n\nRequested Address out of range!\n", false);
			break;
		}
		
		
		consoleClear();
		iprintf("\nInjecting ARM7: 0x%08x", (unsigned int)curBlockTableValue);
		printf("\nPlease wait...\n\n");
		
		fread(armDataBuffer, 1, 0x1000, arm7File);
		
		if (fseek(dumpFile, curBlockTableValue, SEEK_SET) != 0) {
			fclose(arm7File);
			fclose(arm9File);
			fclose(dumpFile);
			dopause("\nfseek failed in ievodump file!\n", true);
			return;
		}
		if (fwrite(armDataBuffer, 0x1000, 1, dumpFile) != 1) {
			fclose(arm7File);
			fclose(arm9File);
			fclose(dumpFile);
			dopause("\nWrite failed in ievodump file!\n", true);
			return;
		}
		a7BlockCount++;
	}
	
	fclose(arm7File);
	fseek(dumpFile, 0, SEEK_SET);
	
	for (u32 b9 = 0; b9 < 0x16B; b9++) {
		curBlockTableValue = arm9BlockTable[b9];
		if (curBlockTableValue == 0xFFFFFFFF) {
			consoleClear();
			iprintf("\nInjecting ARM9: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\nRan out of available blocks!\n", false);
			break;
		}
		if (curBlockTableValue > 0x7FF000 || curBlockTableValue < 0x16F000) {
			consoleClear();
			iprintf("\nInjecting ARM9: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\n\nRequested Address out of range!\n", false);
			break;
		}

		consoleClear();
		iprintf("\nInjecting ARM9: 0x%08x", (unsigned int)curBlockTableValue);
		printf("\nPlease wait...\n\n");
		
		fread(armDataBuffer, 1, 0x1000, arm9File);
		
		if (fseek(dumpFile, curBlockTableValue, SEEK_SET) != 0) {
			fclose(arm9File);
			fclose(dumpFile);
			dopause("\nfseek failed in ievodump file!\n", true);
			return;
		}
		if (fwrite(armDataBuffer, 0x1000, 1, dumpFile) != 1) {
			fclose(arm9File);
			fclose(dumpFile);
			dopause("\nWrite failed in ievodump file!\n", true);
			return;
		}
		a9BlockCount++;
	}
	
	fclose(arm9File);
	fseek(dumpFile, 0, SEEK_SET);
	
	
	FILE* twl9File = fopen("twl9.bin", "rb");
	
	if (twl9File == NULL) {
		fclose(dumpFile);
		dopause("\ntwl9.bin is missing!\n", false);
		return;
	}

	fseek(twl9File, 0, SEEK_END);
    auto fileLengthTwl9File = ftell(twl9File);
    fseek(twl9File, 0, SEEK_SET);
	
	if ((u64)fileLengthTwl9File != 0x4000) {
		fclose(twl9File);
		fclose(dumpFile);
		dopause("\ntwl9.bin File Size Mismatch!\n", false);
		return;
	}
		
	for (u32 t9 = 0; t9 < 0x4; t9++) {
		curBlockTableValue = twl9BlockTable[t9];
		if (curBlockTableValue == 0xFFFFFFFF) {
			consoleClear();
			iprintf("\nInjecting TWL9: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\nRan out of available blocks!\n", false);
			break;
		}
		if (curBlockTableValue > 0x7FF000 || curBlockTableValue < 0x16F000) {
			consoleClear();
			iprintf("\nInjecting TWL9: 0x%08x", (unsigned int)curBlockTableValue);
			dopause("\n\nRequested Address out of range!\n", false);
			break;
		}

		consoleClear();
		iprintf("\nInjecting TWL9: 0x%08x", (unsigned int)curBlockTableValue);
		printf("\nPlease wait...\n\n");
		
		fread(armDataBuffer, 1, 0x1000, twl9File);
		
		if (fseek(dumpFile, curBlockTableValue, SEEK_SET) != 0) {
			fclose(twl9File);
			fclose(dumpFile);
			dopause("\nfseek failed in ievodump file!\n", true);
			return;
		}
		if (fwrite(armDataBuffer, 0x1000, 1, dumpFile) != 1) {
			fclose(twl9File);
			fclose(dumpFile);
			dopause("\nWrite failed in ievodump file!\n", true);
			return;
		}
		t9BlockCount++;
	}
	
	fclose(twl9File);
	fclose(dumpFile);
	
	currentOffset = 0;
	
	printf("\nFinished!\n\n");	
	printf("\nHeader Blocks Written: %d", 1);
	printf("\nARM7 Blocks Written: %d", (int)a7BlockCount);
	printf("\nARM9 Blocks Written: %d", (int)a9BlockCount);
	printf("\nTWL9 Blocks Written: %d", (int)t9BlockCount);
	dopause("\n\n\n\nPress any button to exit...\n", false);
}


int DoRestore() {
	consoleClear();
	FILE* fp = fopen("ievodump.bin", "rb");
	if (!fp)
		return FinishOperation("\nCould not open ievodump.bin!\n");

	if (!CheckFileSize(fp, ievo::FlashSize)) {
		fclose(fp);
		return FinishOperation("\nExpected an 8 MiB restore file.\n");
	}

	FlashEnable();
	if (flashFault()->kind) {
		fclose(fp);
		return ReportTransportError();
	}
	ievo::Mismatch error{};
	for (uint32_t base = 0; base < ievo::FlashSize; base += ievo::SectorSize(base)) {
		ShowProgress(ievo::Phase::Verify, base);
		const size_t length = ievo::SectorSize(base);
		if (fread(sectorBuffer, 1, length, fp) != length) {
			fclose(fp);
			printf("\nRestore input read failed.\n");
			return FinishOperation("Stopped. Data may be partial.\n");
		}
		if (!ievo::UpdateSector(base, sectorBuffer, ShowProgress, WaitFrames, error)) {
			fclose(fp);
			return ReportFlashError(error);
		}
	}

	// Recheck all addresses after the last write, including sectors skipped above.
	if (fseek(fp, 0, SEEK_SET) != 0) {
		fclose(fp);
		return FinishOperation("\nCannot rewind for verification.\n");
	}
	for (uint32_t base = 0; base < ievo::FlashSize; base += ievo::SectorSize(base)) {
		ShowProgress(ievo::Phase::VerifyImage, base);
		const size_t length = ievo::SectorSize(base);
		if (fread(sectorBuffer, 1, length, fp) != length) {
			fclose(fp);
			return FinishOperation("\nVerification input read failed.\n");
		}
		if (!ievo::VerifySector(base, sectorBuffer, ievo::Phase::VerifyImage, error)) {
			fclose(fp);
			return ReportFlashError(error);
		}
	}
	fclose(fp);
	return FinishOperation("\nAll 8 MiB verified.\nPress any button to exit...");
}

int DoSectorTest(uint32_t base) {
	const size_t length = ievo::SectorSize(base);
	consoleClear();
	FILE* fp = fopen("ievodump.bin", "rb");
	if (!fp)
		return FinishOperation("\nCould not open ievodump.bin!\n");

	// Stage the complete known-good sector before issuing any cart commands.
	const bool loaded = CheckFileSize(fp, ievo::FlashSize) &&
	                    fseek(fp, base, SEEK_SET) == 0 &&
	                    fread(sectorBuffer, 1, length, fp) == length;
	fclose(fp);
	if (!loaded)
		return FinishOperation("\nNeed a readable 8 MiB dump.\nNo flash changes were made.\n");

	FlashEnable();
	if (flashFault()->kind)
		return ReportTransportError();
	ievo::Mismatch error{};
	unsigned settlePolls;
	if (!ievo::UpdateSector(base, sectorBuffer, ShowProgress, WaitFrames, error, true, &settlePolls))
		return ReportFlashError(error);

	consoleClear();
	printf("\nSector test passed\n%08lx - %08lx\n\nErase verified (all FF)\nWrite verified (matches dump)\nErase readback retries: %u\n",
	       (unsigned long)base, (unsigned long)(base + length - 1), settlePolls);
	return FinishOperation("\nPress any button to exit...");
}

static bool LoadBanner(const char* filename, u8* target, size_t size, bool& present) {
	errno = 0;
	FILE* fp = fopen(filename, "rb");
	present = fp != nullptr;
	if (!present) {
		if (errno == ENOENT)
			return true;
		printf("\nCould not open %s\n", filename);
		return false;
	}

	const bool ok = CheckFileSize(fp, size) && fread(target, 1, size, fp) == size;
	fclose(fp);
	if (!ok)
		printf("\n%s needs %lX hex bytes.\n", filename, (unsigned long)size);
	return ok;
}

int DoBannerWrite() {
	consoleClear();
	bool haveTwl, haveNtr;
	if (!LoadBanner("banner.bin", twlBanner, sizeof twlBanner, haveTwl) ||
	    !LoadBanner("banner_ntr.bin", ntrBanner, sizeof ntrBanner, haveNtr))
		return FinishOperation("\nNo flash changes were made.\n");

	if (!haveTwl && !haveNtr)
		return FinishOperation("\nNo banner files found.\n");

	FlashEnable();
	if (flashFault()->kind)
		return ReportTransportError();
	ievo::Mismatch error{};
	if (haveTwl && !ievo::UpdateBanner(ievo::TwlBannerAddress, twlBanner, sizeof twlBanner,
	                                  sectorBuffer, ShowProgress, WaitFrames, error))
		return ReportFlashError(error);
	if (haveNtr && !ievo::UpdateBanner(ievo::NtrBannerAddress, ntrBanner, sizeof ntrBanner,
	                                  sectorBuffer, ShowProgress, WaitFrames, error))
		return ReportFlashError(error);

	return FinishOperation("\nBanner changes verified.\nPress any button to exit...");
}

int DoDump() {
	printf("\nDoing Flash Init.\nPlease wait...\n");
		
	FlashEnable();
	if (flashFault()->kind)
		return ReportTransportError();
	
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
			if (flashFault()->kind) {
				fclose(fp);
				return ReportTransportError();
			}
			if (fwrite(readBuffer, 0x400, 1, fp) != 1) {
				fclose(fp);
				return FinishOperation("\nDump output write failed.\n");
			}
			if (j % 0x100 == 0)printf("#");
		}
	}
	
	fclose(fp);
	
	consoleClear();
	
	dopause("\nDone!\n\nPress any button to exit...", false);
	return DoShutDown();
}


int UtilityMenu() {
	int utilityValue2 = -1;
	consoleClear();
	#ifdef DEVBUILD
		printf("\nPress [A] to generate block table.\n");
	#else
		printf("\nPress [A] to inject binaries.\n");
	#endif
	printf("\n\n\n\nPress [B] to exit Main Menu.\n");
	while(utilityValue2 == -1) {
		swiWaitForVBlank();
		scanKeys();
		switch (keysDown()) {
			case KEY_A: 		{
									#ifdef DEVBUILD
									DoBlockTableGeneration();
									#else
									DoBinaryInjection();
									#endif
									return -1;
								} break;
			case KEY_B:			{ utilityValue2 = 0; } break;
		}
	}
	while(1) {
		scanKeys();
		if(!keysUp())break;
		swiWaitForVBlank();
	}
	consoleClear();
	return utilityValue2;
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
	REPRINT:
	printf("\nPress [A] dump iEvo flashrom\n");
	printf("\nPress [Y] write custom banner\n");
	printf("\nPress [SELECT] to do restore\n");
	printf("\n[START] restore 0x200000 only\n");
	printf("\n[L] restore 0x2E0000 only\n");
	printf("\nPress [R] for Utility Menu\n");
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
										goto REPRINT;
									}
								} break;
			case KEY_START:	{ checkValue = 4; } break;
			case KEY_L:		{ checkValue = 5; } break;
			case KEY_R:		{ 
								if (UtilityMenu() == -1)return -1;
								while(1) {
									scanKeys();
									if(!keysUp())break;
									swiWaitForVBlank();
								}
								consoleClear();
								goto REPRINT;
							} break;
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
		case 3:	{ 
			return DoRestore();
		} break;
		case 4:	{
			return DoSectorTest(ievo::DiagnosticSector);
		} break;
		case 5:	{
			return DoSectorTest(ievo::EraseProbeSector);
		} break;
	}
	
    return DoShutDown();
}

