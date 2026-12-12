#include "flash_ops.h"
#include "ievo.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
std::vector<uint8_t> flash(ievo::FlashSize);
std::array<uint8_t, ievo::MaxSectorSize> desired, workspace;
std::vector<ievo::Phase> phases;
bool bypass;
bool failErase;
bool failWrite;
bool stallRead;
bool stallWrite;
FlashFault transport;
uint32_t erases, programs, lastErase;
unsigned frames;
unsigned settleFrame;
bool laterByteStuck;
void waitFrames(unsigned elapsed) {
	frames += elapsed;
	if (settleFrame && frames >= settleFrame) {
		flash[ievo::EraseProbeSector + 37] = 0xff;
		if (laterByteStuck)
			flash[ievo::EraseProbeSector + 0x5432] = 0x80;
	}
}
void settleAfter15(unsigned elapsed) {
	frames += elapsed;
	assert(frames == 3 || frames == 15 || frames == 60);
	if (frames >= 15)
		flash[ievo::EraseProbeSector + 37] = 0xff;
}

void reset() {
	for (uint32_t i = 0; i < flash.size(); ++i)
		flash[i] = static_cast<uint8_t>((i * 13) ^ (i >> 4) ^ (i >> 16));
	bypass = failErase = failWrite = stallRead = stallWrite = false;
	transport = {};
	erases = programs = lastErase = frames = settleFrame = 0;
	laterByteStuck = false;
	phases.clear();
}
void progress(ievo::Phase phase, uint32_t address) {
	assert(address < flash.size() && address % ievo::SectorSize(address) == 0);
	phases.push_back(phase);
}
} // namespace

const FlashFault* flashFault() { return &transport; }

uint32_t flashTicks() { return frames; }
uint32_t flashTicksPerSecond() { return 60; }

uint8_t readbyte(uint32_t addr) {
	if (stallRead)
		transport = {FLASH_FAULT_DATA_READY, FLASH_OP_READ, addr, addr, 0, 0};
	assert(!bypass);
	return flash.at(addr);
}
void readar(uint8_t* dest, uint32_t src, uint32_t size) {
	assert(!bypass && src + size <= flash.size());
	memcpy(dest, flash.data() + src, size);
}
void flasherase(uint32_t addr) {
	assert(!bypass && addr % ievo::SectorSize(addr) == 0 && addr + ievo::SectorSize(addr) <= flash.size());
	++erases;
	lastErase = addr;
	std::fill_n(flash.begin() + addr, ievo::SectorSize(addr), 0xff);
	if (failErase)
		flash[addr + 37] = 0xef;
}
void writeopen() {
	assert(!bypass);
	bypass = true;
}
void flashwrite(uint8_t data, uint32_t addr) {
	assert(bypass && data != 0xff);
	++programs;
	if (stallWrite)
		transport = {FLASH_FAULT_BUSY, FLASH_OP_PROGRAM, addr, 0, 0x40, 0};
	if (!failWrite)
		flash.at(addr) &= data;
}
void writeclose() {
	assert(bypass);
	bypass = false;
}

int main() {
	using namespace ievo;
	Mismatch failure{};
	reset();

	// Test both documented slots and every byte outside the requested banner ranges.
	std::vector<uint8_t> expected = flash;
	for (const auto address : {NtrBannerAddress, TwlBannerAddress}) {
		const auto size = address == NtrBannerAddress ? NtrBannerSize : TwlBannerSize;
		std::vector<uint8_t> banner(size, 0x66);
		memcpy(expected.data() + address, banner.data(), size);
		assert(UpdateBanner(address, banner.data(), size, workspace.data(), progress, waitFrames, failure));
		assert(flash == expected);
	}
	assert(erases == 2);
	const auto previousPrograms = programs;
	assert(UpdateBanner(NtrBannerAddress, flash.data() + NtrBannerAddress, NtrBannerSize,
	                    workspace.data(), progress, waitFrames, failure));
	assert(erases == 2 && programs == previousPrograms);

	reset();
	failErase = true;
	desired.fill(0x11);
	assert(!UpdateSector(0x200000, desired.data(), progress, waitFrames, failure));
	assert(failure.address == 0x200025 && failure.phase == Phase::Erase);
	assert(failure.expected == 0xff && failure.actual == 0xef);
	assert(erases == 1 && programs == 0 && phases.size() == 1 && frames == 300);

	reset();
	failWrite = true;
	assert(!UpdateSector(0x520000, desired.data(), progress, waitFrames, failure));
	assert(failure.address == 0x520000 && failure.phase == Phase::Verify);
	assert(failure.expected == 0x11 && failure.actual == 0xff);
	assert(!bypass && erases == 1 && phases.size() == 3);

	reset();
	const uint32_t last = FlashSize - MaxSectorSize;
	desired.fill(0xff);
	desired.back() = 0xa5;
	assert(UpdateSector(last, desired.data(), progress, waitFrames, failure));
	assert(erases == 1 && programs == 1 && flash.back() == 0xa5);
	flash.back() = 0x25;
	assert(!VerifySector(last, desired.data(), Phase::VerifyImage, failure));
	assert(failure.address == FlashSize - 1 && failure.phase == Phase::VerifyImage);
	// Check exact geometry and coverage of the restore iterator.
	reset();
	uint32_t count = 0, bootSectors = 0, end = 0;
	for (; end < FlashSize; end += SectorSize(end)) {
		++count;
		if (SectorSize(end) == 0x2000)
			++bootSectors;
	}
	assert(end == FlashSize && bootSectors == 8 && count == 135);
	expected = flash;
	desired.fill(0x5a);
	for (const auto address : {0x2000u, 0xe000u, 0x10000u}) {
		std::copy_n(desired.begin(), SectorSize(address), expected.begin() + address);
		assert(UpdateSector(address, desired.data(), progress, waitFrames, failure));
		assert(flash == expected);
	}

	reset();
	stallRead = true;
	assert(!UpdateSector(0x200000, desired.data(), progress, waitFrames, failure));
	assert(!erases && !programs && phases.empty());

	reset();
	stallWrite = true;
	assert(!UpdateSector(0x200000, desired.data(), progress, waitFrames, failure));
	assert(transport.kind == FLASH_FAULT_BUSY && transport.address == 0x200000);
	assert(erases == 1 && programs == 1 && phases.size() == 2);
	reset();
	const auto sectorBase = DiagnosticSector;
	expected = flash;
	std::copy_n(flash.begin() + sectorBase, SectorSize(sectorBase), desired.begin());
	assert(UpdateSector(sectorBase, desired.data(), progress, waitFrames, failure));
	assert(erases == 0 && programs == 0);
	assert(UpdateSector(sectorBase, desired.data(), progress, waitFrames, failure, true));
	assert(erases == 1 && lastErase == sectorBase && programs != 0);
	assert(phases == (std::vector<Phase>{Phase::Erase, Phase::Program, Phase::Verify}));
	assert(flash == expected);

	reset();
	failErase = true;
	assert(!UpdateSector(sectorBase, desired.data(), progress, waitFrames, failure, true));
	assert(erases == 1 && lastErase == sectorBase && programs == 0);
	assert(failure.phase == Phase::Erase && failure.address == sectorBase + 37);
	reset();
	failErase = true;
	assert(!UpdateSector(EraseProbeSector, desired.data(), progress, waitFrames, failure, true));
	assert(lastErase == EraseProbeSector && failure.address == EraseProbeSector + 37);
	frames = 0;
	const auto probe = ProbeEraseMismatch(failure.address, settleAfter15);
	assert(probe.count == 3 && frames == 60);
	assert(probe.bytes[0] == 0xef && probe.bytes[1] == 0xff && probe.bytes[2] == 0xff);
	assert(erases == 1 && programs == 0);

	reset();
	stallRead = true;
	const auto stalled = ProbeEraseMismatch(EraseProbeSector + 37, settleAfter15);
	assert(stalled.count == 0 && frames == 3 && erases == 0 && programs == 0);
	reset();
	failErase = true;
	settleFrame = 60;
	unsigned settlePolls;
	assert(UpdateSector(EraseProbeSector, desired.data(), progress, waitFrames, failure, true, &settlePolls));
	assert(frames == 60 && settlePolls == 20 && erases == 1 && programs > 0);
	assert(lastErase == EraseProbeSector);
	assert(!memcmp(flash.data() + EraseProbeSector, desired.data(), SectorSize(EraseProbeSector)));

	reset();
	failErase = true;
	settleFrame = 60;
	laterByteStuck = true;
	assert(!UpdateSector(EraseProbeSector, desired.data(), progress, waitFrames, failure, true));
	assert(frames == 300 && erases == 1 && programs == 0);
	assert(failure.address == EraseProbeSector + 0x5432 && failure.actual == 0x80);
	puts("flash_ops tests passed");
}
