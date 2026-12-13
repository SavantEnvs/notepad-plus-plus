// Notepad++ User Defined Language lexer (lexilla/lexers/LexUser.cxx, "user") with the language
// definition taken from the input, as a shared UDL definition plus a file to view in it gives.
//
// Input: <definition>\0<document text>
//   definition lines:  "<n>:<words>"  -> WordListSet(n, words)   (n = SCE_USER_KWLIST_*, 0..27)
//                      "<key>=<value>" -> PropertySet("userDefine.<key>", value)
// Notepad++ sets the same properties/lists from the UDL XML in ScintillaEditView::setUserLexer.
// userDefine.currentBufferID and userDefine.udlName stay 0: LexUser keeps per-buffer/per-UDL caches
// in global maps keyed by them, and Notepad++ rebuilds them whenever lexing starts at position 0,
// which every input here does first, so no state leaks between inputs through those maps.
#include "sci_document.h"
#include "Lexilla.h"
#include "SciLexer.h"

using namespace Scintilla;
using namespace Scintilla::Internal;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	const char *begin = reinterpret_cast<const char *>(data);
	const char *nul = static_cast<const char *>(memchr(begin, 0, size));
	if (!nul)
		return -1;  // no definition/text separator
	const std::string def(begin, nul);
	const std::string text(nul + 1, begin + size);

	ILexer5 *lexer = CreateLexer("user");
	if (!lexer)
		return 0;
	lexer->PropertySet("fold", "1");

	size_t pos = 0;
	while (pos <= def.size()) {
		size_t eol = def.find('\n', pos);
		if (eol == std::string::npos)
			eol = def.size();
		const std::string line = def.substr(pos, eol - pos);
		pos = eol + 1;
		const size_t colon = line.find(':');
		const size_t eq = line.find('=');
		if (colon != std::string::npos && colon > 0 && colon <= 2 &&
		    std::all_of(line.begin(), line.begin() + colon, [](char c) { return c >= '0' && c <= '9'; })) {
			const int n = std::stoi(line.substr(0, colon));
			if (n < SCE_USER_KWLIST_TOTAL)
				lexer->WordListSet(n, line.c_str() + colon + 1);
		} else if (eq != std::string::npos && eq > 0) {
			const std::string key = line.substr(0, eq);
			if (key == "currentBufferID" || key == "udlName")
				continue;
			lexer->PropertySet(("userDefine." + key).c_str(), line.c_str() + eq + 1);
		}
	}

	{
		Document doc(DocumentOption::Default);
		doc.SetDBCSCodePage(65001);
		doc.InsertString(0, text.data(), static_cast<Sci::Position>(text.size()));
		IDocument *idoc = &doc;
		const Sci_Position len = doc.Length();
		if (len > 0) {  // as Scintilla's LexInterface::Colourise
			lexer->Lex(0, len, 0, idoc);
			lexer->Fold(0, len, 0, idoc);
		}
	}
	lexer->Release();
	return 0;
}
