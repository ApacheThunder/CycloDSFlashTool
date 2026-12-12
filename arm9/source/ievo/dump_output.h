#ifndef IEVO_DUMP_OUTPUT_H
#define IEVO_DUMP_OUTPUT_H

#include <stdio.h>

namespace ievo {

struct DumpOutput {
	FILE* file;
	char name[24];
	char partial[sizeof name + sizeof ".part" - 1];
};

bool OpenDumpOutput(DumpOutput& output);
bool CloseDumpOutput(DumpOutput& output, bool complete);

}

#endif
