// Notepad++ Find/Replace with "Regular expression": Document::FindText with FindOption::RegExp,
// which (built with SCI_OWNREGEX as Notepad++ does) runs boostregex/BoostRegExSearch.cxx over the
// UTF-8 / ANSI document iterators, then Document::SubstituteByPosition for the replacement.
//
// Input: [flags][regex]\0[replacement]\0[document text]
#include "sci_document.h"
#include "Scintilla.h"
#include "BoostRegexSearch.h"

using namespace Scintilla;
using namespace Scintilla::Internal;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 1)
		return -1;
	const uint8_t flags = data[0];
	const std::string rest(reinterpret_cast<const char *>(data + 1), size - 1);
	const size_t a = rest.find('\0');
	if (a == std::string::npos)
		return -1;
	const size_t b = rest.find('\0', a + 1);
	if (b == std::string::npos)
		return -1;
	const std::string regex = rest.substr(0, a);
	const std::string repl = rest.substr(a + 1, b - a - 1);
	const std::string text = rest.substr(b + 1);

	Document doc(DocumentOption::Default);
	const int cp = (flags & 1) ? SC_CP_UTF8 : ((flags & 2) ? 932 : 0);
	doc.SetDBCSCodePage(cp);
	if (cp == SC_CP_UTF8)
		doc.SetCaseFolder(std::make_unique<CaseFolderUnicode>());
	else
		doc.SetCaseFolder(std::make_unique<CaseFolderTable>());
	doc.InsertString(0, text.data(), static_cast<Sci::Position>(text.size()));

	int opt = SCFIND_REGEXP;
	if (flags & 0x04) opt |= SCFIND_MATCHCASE;
	if (flags & 0x08) opt |= SCFIND_REGEXP_DOTMATCHESNL;
	if (flags & 0x10) opt |= SCFIND_REGEXP_SKIPCRLFASONE;
	if (flags & 0x20) opt |= SCFIND_REGEXP_EMPTYMATCH_ALL | SCFIND_REGEXP_EMPTYMATCH_ALLOWATSTART;
	else opt |= SCFIND_REGEXP_EMPTYMATCH_NOTAFTERMATCH;
	const FindOption fo = static_cast<FindOption>(opt);
	const bool backward = flags & 0x40;

	const Sci::Position len = doc.Length();
	Sci::Position start = backward ? len : 0;
	const Sci::Position end = backward ? 0 : len;
	// Replace-all style loop, bounded by the document length (each match advances).
	for (int i = 0; i < 64; i++) {
		Sci::Position matchLen = 0;
		const Sci::Position found = doc.FindText(start, end, regex.c_str(), fo, &matchLen);
		if (found < 0)
			break;
		Sci::Position substLen = static_cast<Sci::Position>(repl.size());
		const char *subst = doc.SubstituteByPosition(repl.c_str(), &substLen);
		(void)subst;
		Sci::Position next = backward ? found : found + matchLen;
		if (matchLen == 0)
			next = doc.NextPosition(next, backward ? -1 : 1);
		if (next == start || (backward ? next <= end : next >= end))
			break;
		start = next;
	}
	return 0;
}
