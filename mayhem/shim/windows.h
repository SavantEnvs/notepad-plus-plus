// Minimal <windows.h> stand-in for lexilla/lexers/LexUser.cxx on Linux. LexUser only needs the
// C string functions windows.h pulls in on MSVC, and _itoa (base 10 is the only radix it uses).
#pragma once
#include <cstring>
#include <cstdio>
#include <cstdlib>
static inline char *_itoa(int value, char *buf, int /*radix*/) {
	sprintf(buf, "%d", value);
	return buf;
}
