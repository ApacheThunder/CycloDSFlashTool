#include "dump_output.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ievo {

bool OpenDumpOutput(DumpOutput& output) {
	for (unsigned copy = 0; copy <= 999; ++copy) {
		if (copy == 0)
			snprintf(output.name, sizeof output.name, "ievodump.bin");
		else
			snprintf(output.name, sizeof output.name, "ievodump-%03u.bin", copy);

		snprintf(output.partial, sizeof output.partial, "%s.part", output.name);
		struct stat existing;
		if (stat(output.name, &existing) == 0)
			continue;
		if (errno != ENOENT)
			return false;

		const int fd = open(output.partial, O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (fd < 0) {
			if (errno == EEXIST)
				continue;
			return false;
		}

		output.file = fdopen(fd, "wb");
		if (output.file)
			return true;
		close(fd);
		unlink(output.partial);
		return false;
	}
	return false;
}

bool CloseDumpOutput(DumpOutput& output, bool complete) {
	const bool closed = fclose(output.file) == 0;
	output.file = nullptr;
	if (complete && closed) {
		struct stat existing;
		if (stat(output.name, &existing) != 0 && errno == ENOENT &&
		    rename(output.partial, output.name) == 0)
			return true;
	}
	unlink(output.partial);
	return false;
}

}
