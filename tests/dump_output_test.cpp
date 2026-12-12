#include "dump_output.h"

#include <assert.h>
#include <string.h>
#include <unistd.h>

static void writeFile(const char* name, const char* contents) {
	FILE* file = fopen(name, "wb");
	assert(file);
	assert(fputs(contents, file) >= 0);
	assert(fclose(file) == 0);
}

static void expectContents(const char* name, const char* contents) {
	FILE* file = fopen(name, "rb");
	assert(file);
	char data[32]{};
	assert(fread(data, 1, sizeof data, file) == strlen(contents));
	assert(strcmp(data, contents) == 0);
	assert(fclose(file) == 0);
}

int main(int argc, char** argv) {
	assert(argc == 2 && chdir(argv[1]) == 0);

	ievo::DumpOutput output{};
	assert(ievo::OpenDumpOutput(output));
	assert(strcmp(output.name, "ievodump.bin") == 0);
	assert(fputs("original backup", output.file) >= 0);
	assert(ievo::CloseDumpOutput(output, true));
	expectContents("ievodump.bin", "original backup");

	writeFile("ievodump-001.bin.part", "interrupted dump");
	assert(ievo::OpenDumpOutput(output));
	assert(strcmp(output.name, "ievodump-002.bin") == 0);
	assert(fputs("partial dump", output.file) >= 0);
	assert(!ievo::CloseDumpOutput(output, false));
	assert(access("ievodump-002.bin", F_OK) != 0);
	assert(access("ievodump-002.bin.part", F_OK) != 0);

	assert(ievo::OpenDumpOutput(output));
	assert(fputs("buffered data", output.file) >= 0);
	assert(close(fileno(output.file)) == 0);
	assert(!ievo::CloseDumpOutput(output, true));
	assert(access("ievodump-002.bin", F_OK) != 0);

	assert(ievo::OpenDumpOutput(output));
	assert(fputs("new backup", output.file) >= 0);
	writeFile(output.name, "existing backup");
	assert(!ievo::CloseDumpOutput(output, true));
	expectContents(output.name, "existing backup");

	assert(ievo::OpenDumpOutput(output));
	assert(strcmp(output.name, "ievodump-003.bin") == 0);
	assert(fputs("new backup", output.file) >= 0);
	assert(ievo::CloseDumpOutput(output, true));
	expectContents(output.name, "new backup");
	expectContents("ievodump-001.bin.part", "interrupted dump");
	expectContents("ievodump.bin", "original backup");
	puts("dump output tests passed");
}
