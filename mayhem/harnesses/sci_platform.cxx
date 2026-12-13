// The two Platform hooks the Scintilla document code calls (normally from win32/PlatWin.cxx),
// as scintilla/test/unit/unitTest.cxx provides them for the standalone document build.
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include "Debugging.h"

namespace Scintilla::Internal {
void Platform::Assert(const char *c, const char *file, int line) noexcept {
	fprintf(stderr, "Assertion [%s] failed at %s %d\n", c, file, line);
	abort();
}
void Platform::DebugPrintf(const char *, ...) noexcept {
	// PlatWin prints only in TRACE builds; Notepad++ release builds are silent.
}
}
