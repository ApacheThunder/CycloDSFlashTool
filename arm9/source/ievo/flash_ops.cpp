#include "flash_ops.h"
#include "ievo.h"

#include <string.h>

namespace ievo {

EraseProbe ProbeEraseMismatch(uint32_t address, WaitFrames waitFrames) {
	EraseProbe result{};
	unsigned previous = 0;
	for (const unsigned frame : EraseProbeFrames) {
		waitFrames(frame - previous);
		previous = frame;
		const uint8_t got = readbyte(address);
		if (flashFault()->kind)
			break;
		result.bytes[result.count++] = got;
	}
	return result;
}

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

static bool WaitForErasedSector(uint32_t base, WaitFrames waitFrames, Mismatch& error,
                                unsigned* settlePolls) {
	if (flashFault()->kind)
		return false;

	const uint32_t started = flashTicks();
	const uint32_t timeout = 5u * flashTicksPerSecond();
	while (!VerifySector(base, nullptr, Phase::Erase, error)) {
		if (flashFault()->kind)
			return false;

		// Wait on the first byte that failed. Once it settles, scan the entire
		// sector again. All mismatches share one deadline, with no re-erase.
		do {
			if (flashTicks() - started >= timeout)
				return false;
			waitFrames(3);
			if (flashTicks() - started >= timeout)
				return false;
			if (settlePolls)
				++*settlePolls;
			const uint8_t got = readbyte(error.address);
			if (flashFault()->kind)
				return false;
			error.actual = got;
		} while (error.actual != 0xff);
	}
	return true;
}

bool UpdateSector(uint32_t base, const uint8_t* expected, Progress progress,
                  WaitFrames waitFrames, Mismatch& error,
                  bool forceRewrite, unsigned* settlePolls) {
	if (settlePolls)
		*settlePolls = 0;
	Mismatch before;
	if (!forceRewrite && VerifySector(base, expected, Phase::Verify, before))
		return true;

	if (flashFault()->kind)
		return false;

	progress(Phase::Erase, base);
	// Standard erase belongs outside AMD-style unlock-bypass program mode.
	flasherase(base);
	if (!WaitForErasedSector(base, waitFrames, error, settlePolls))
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
                  uint8_t* workspace, Progress progress, WaitFrames waitFrames, Mismatch& error) {
	const uint32_t sectorSize = SectorSize(address);
	const uint32_t base = address - address % sectorSize;
	readar(workspace, base, sectorSize);
	if (flashFault()->kind)
		return false;
	memcpy(workspace + (address - base), banner, size);
	return UpdateSector(base, workspace, progress, waitFrames, error);
}

} // namespace ievo
