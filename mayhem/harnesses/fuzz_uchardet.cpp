// Encoding detection Notepad++ runs on a file it opens without a BOM: the same calls as
// FileManager::detectCodepage (PowerEditor/src/ScintillaComponent/Buffer.cpp) on the first block
// FileManager::loadFileData reads.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "uchardet.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// loadFileData stops at an empty read ("if (lenFile == 0) break;") before detecting, so
	// uchardet is never given an empty block (its probers read aBuf[aLen-1]).
	if (size == 0)
		return -1;
	uchardet_t ud = uchardet_new();
	if (!ud)
		return 0;
	uchardet_handle_data(ud, reinterpret_cast<const char *>(data), size);
	uchardet_data_end(ud);
	const char *cs = uchardet_get_charset(ud);
	volatile size_t n = cs ? strlen(cs) : 0;
	(void)n;
	uchardet_delete(ud);
	return 0;
}
