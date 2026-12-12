#ifndef IEVO_FLASH_OPS_H
#define IEVO_FLASH_OPS_H

#include <stdint.h>

namespace ievo {

constexpr uint32_t FlashSize = 0x800000;
constexpr uint32_t DiagnosticSector = 0x200000;
constexpr uint32_t EraseProbeSector = 0x2e0000;
constexpr uint32_t MaxSectorSize = 0x10000;
constexpr uint32_t SectorSize(uint32_t address) {
	return address < 0x10000 ? 0x2000 : MaxSectorSize;
}
constexpr uint32_t NtrBannerAddress = 0x68e00;
constexpr uint32_t NtrBannerSize = 0x840;
constexpr uint32_t TwlBannerAddress = 0x177000;
constexpr uint32_t TwlBannerSize = 0x23c0;

static_assert(NtrBannerAddress % SectorSize(NtrBannerAddress) + NtrBannerSize <= SectorSize(NtrBannerAddress),
              "NTR banner must fit in one erase sector");
static_assert(TwlBannerAddress % SectorSize(TwlBannerAddress) + TwlBannerSize <= SectorSize(TwlBannerAddress),
              "TWL banner must fit in one erase sector");

static_assert(DiagnosticSector < FlashSize &&
              DiagnosticSector % SectorSize(DiagnosticSector) == 0,
              "diagnostic must target a whole erase sector");

static_assert(EraseProbeSector < FlashSize &&
              EraseProbeSector % SectorSize(EraseProbeSector) == 0,
              "probe must target a whole erase sector");

enum class Phase { Erase, Program, Verify, VerifyImage };
using Progress = void (*)(Phase phase, uint32_t address);
using WaitFrames = void (*)(unsigned frames);

struct Mismatch {
	uint32_t address;
	uint8_t expected;
	uint8_t actual;
	Phase phase;
};

constexpr unsigned EraseProbeFrames[] = {3, 15, 60};
constexpr unsigned EraseProbeCount = sizeof EraseProbeFrames / sizeof EraseProbeFrames[0];
struct EraseProbe {
	uint8_t bytes[EraseProbeCount];
	unsigned count;
};
// Repeat ordinary reads only, at the stated cumulative frame counts.
EraseProbe ProbeEraseMismatch(uint32_t address, WaitFrames waitFrames);

// expected == nullptr checks that the entire sector is erased.
bool VerifySector(uint32_t base, const uint8_t* expected, Phase phase, Mismatch& error);
// By default identical sectors are skipped. The diagnostic can force a rewrite.
bool UpdateSector(uint32_t base, const uint8_t* expected, Progress progress, WaitFrames waitFrames, Mismatch& error,
                  bool forceRewrite = false, unsigned* settlePolls = nullptr);
bool UpdateBanner(uint32_t address, const uint8_t* banner, uint32_t size,
                  uint8_t* workspace, Progress progress, WaitFrames waitFrames, Mismatch& error);

} // namespace ievo
#endif
