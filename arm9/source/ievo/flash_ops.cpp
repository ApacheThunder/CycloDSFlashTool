#include "flash_ops.h"
#include "ievo.h"

#include <string.h>

namespace ievo {

bool VerifySector(uint32_t base, const uint8_t* expected, Phase phase, Mismatch& error) {
	for (uint32_t i = 0; i < SectorSize(base); ++i) {
		const uint8_t want = expected ? expected[i] : 0xff;
		const uint8_t got = readbyte(base + i);
		if (flashFault()->kind)
			return false;
		if (got != want) {
			error = {base + i, want, got, phase};
			return false;
		}
	}
	return true;
}

bool UpdateSector(uint32_t base, const uint8_t* expected, Progress progress, Mismatch& error) {
	Mismatch before;
	if (VerifySector(base, expected, Phase::Verify, before))
		return true;

	if (flashFault()->kind)
		return false;

	progress(Phase::Erase, base);
	// Standard erase belongs outside AMD-style unlock-bypass program mode.
	flasherase(base);
	if (!VerifySector(base, nullptr, Phase::Erase, error))
		return false;

	progress(Phase::Program, base);
	writeopen();
	for (uint32_t i = 0; i < SectorSize(base) && !flashFault()->kind; ++i) {
		if (expected[i] != 0xff)
			flashwrite(expected[i], base + i);
	}
	if (flashFault()->kind)
		return false;
	writeclose();
	if (flashFault()->kind)
		return false;

	progress(Phase::Verify, base);
	return VerifySector(base, expected, Phase::Verify, error);
}

bool UpdateBanner(uint32_t address, const uint8_t* banner, uint32_t size,
                  uint8_t* workspace, Progress progress, Mismatch& error) {
	const uint32_t sectorSize = SectorSize(address);
	const uint32_t base = address - address % sectorSize;
	readar(workspace, base, sectorSize);
	if (flashFault()->kind)
		return false;
	memcpy(workspace + (address - base), banner, size);
	return UpdateSector(base, workspace, progress, error);
}

} // namespace ievo
