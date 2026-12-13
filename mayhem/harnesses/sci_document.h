// Shared includes for harnesses that use the real Scintilla document
// (Scintilla::Internal::Document), the IDocument Notepad++ hands to lexers and searches.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <compare>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <set>
#include <optional>
#include <algorithm>
#include <iterator>
#include <memory>

#include "ScintillaTypes.h"
#include "ILoader.h"
#include "ILexer.h"
#include "Debugging.h"
#include "CharacterCategoryMap.h"
#include "Position.h"
#include "SplitVector.h"
#include "Partitioning.h"
#include "RunStyles.h"
#include "CellBuffer.h"
#include "CharClassify.h"
#include "Decoration.h"
#include "CaseFolder.h"
#include "Document.h"
#include "UniConversion.h"

#include <fuzzer/FuzzedDataProvider.h>

// Code pages Notepad++ sets on a buffer: ANSI (0), UTF-8, and the DBCS pages it supports.
static inline int PickCodePage(uint8_t b) {
	static const int pages[] = {0, 65001, 932, 936, 949, 950, 1361};
	return pages[b % (sizeof(pages) / sizeof(pages[0]))];
}
