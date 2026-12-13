// Lexilla lexer harness: styles and folds the input as Notepad++ does when a file is opened.
//
// Built once per target. With -DFIXED_LEXER="<name>" the lexer is fixed (cpp, hypertext, xml, ...);
// without it the lexer is chosen by the input from every lexer Lexilla (incl. Notepad++'s own
// "searchResult" and "user") exports.
//
// Input layout (FuzzedDataProvider: option integers are taken from the END of the input, so a raw
// source file is a valid seed): [document text ...][lexer index (generic only)][option bits][flags]
// The document is the real Scintilla::Internal::Document Notepad++ uses, not lexilla's TestDocument.
#include "sci_document.h"
#include "Scintilla.h"
#include "Lexilla.h"

using namespace Scintilla;
using namespace Scintilla::Internal;

namespace {

std::vector<std::string> SplitLines(const char *s) {
	std::vector<std::string> out;
	if (!s)
		return out;
	std::string cur;
	for (const char *p = s; *p; ++p) {
		if (*p == '\n') {
			if (!cur.empty())
				out.push_back(cur);
			cur.clear();
		} else {
			cur += *p;
		}
	}
	if (!cur.empty())
		out.push_back(cur);
	return out;
}

// Generic properties many (older, LexerSimple-based) lexers read without declaring them.
const char *const kGenericProps[] = {
	"fold.compact", "fold.comment", "fold.preprocessor", "fold.html", "fold.html.preprocessor",
	"fold.at.else", "fold.quotes.python", "fold.hypertext.comment", "fold.hypertext.heredoc",
	"lexer.xml.allow.scripts", "lexer.html.mako", "lexer.html.django", "fold.xml.at.tag.open",
	"lexer.props.allow.initial.spaces", "fold.cpp.syntax.based", "fold.cpp.comment.explicit",
};

// Keyword lists: words common across the languages Notepad++ ships, so keyword paths are reached.
const char *const kKeywords[] = {
	"if else elif endif for foreach while do return function def class struct int char void var let const "
	"begin end then fi case esac switch public private protected static true false null nil and or not "
	"in is import from include define module package use sub my local echo print select where",
	"string vector map list dict self this super new delete typeof sizeof len",
	"TODO FIXME XXX NOTE",
	"html head body div span script style a p table tr td",
	"DEBUG NDEBUG VERSION",
	"std gsl boost",
};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	FuzzedDataProvider fdp(data, size);
	const uint8_t flags = fdp.ConsumeIntegral<uint8_t>();
	const uint64_t optionBits = fdp.ConsumeIntegral<uint64_t>();

	std::string lexerName;
#ifdef FIXED_LEXER
	lexerName = FIXED_LEXER;
#else
	const int count = GetLexerCount();
	if (count <= 0)
		return 0;
	const int index = fdp.ConsumeIntegralInRange<int>(0, count - 1);
	char nameBuf[128] = {};
	GetLexerName(static_cast<unsigned int>(index), nameBuf, sizeof(nameBuf));
	lexerName = nameBuf;
#endif
	const uint16_t restartSel = fdp.ConsumeIntegral<uint16_t>();
	const std::string text = fdp.ConsumeRemainingBytesAsString();

	ILexer5 *lexer = CreateLexer(lexerName.c_str());
	if (!lexer)
		return 0;

	// Declared properties: booleans and integers driven by the option bits.
	unsigned bit = 0;
	for (const std::string &name : SplitLines(lexer->PropertyNames())) {
		const int type = lexer->PropertyType(name.c_str());
		if (type == SC_TYPE_BOOLEAN) {
			lexer->PropertySet(name.c_str(), ((optionBits >> (bit % 64)) & 1) ? "1" : "0");
			bit++;
		} else if (type == SC_TYPE_INTEGER) {
			const unsigned v = (optionBits >> (bit % 64)) & 3;
			lexer->PropertySet(name.c_str(), std::to_string(v).c_str());
			bit += 2;
		}
	}
	lexer->PropertySet("fold", "1");
	for (size_t i = 0; i < sizeof(kGenericProps) / sizeof(kGenericProps[0]); i++) {
		lexer->PropertySet(kGenericProps[i], ((flags >> (i % 7)) & 1) ? "1" : "0");
	}

	const size_t nLists = SplitLines(lexer->DescribeWordListSets()).size();
	const size_t nKw = sizeof(kKeywords) / sizeof(kKeywords[0]);
	for (size_t i = 0; i < std::max<size_t>(nLists, 1) && i < 9; i++) {
		lexer->WordListSet(static_cast<int>(i), kKeywords[i % nKw]);
	}

	{
		Document doc(DocumentOption::Default);
		doc.SetDBCSCodePage(PickCodePage(flags >> 4));
		doc.InsertString(0, text.data(), static_cast<Sci::Position>(text.size()));
		IDocument *idoc = &doc;
		const Sci_Position len = doc.Length();

		// Scintilla's LexInterface::Colourise only calls the lexer for a non-empty range.
		if (len > 0) {
			lexer->Lex(0, len, 0, idoc);
			lexer->Fold(0, len, 0, idoc);

			// Incremental re-lex from the start of a line, as Scintilla does after an edit.
			const Sci::Position pos = restartSel % (len + 1);
			const Sci::Line line = doc.SciLineFromPosition(pos);
			const Sci::Position start = doc.LineStart(line);
			const int initStyle = start > 0 ? doc.StyleAt(start - 1) : 0;
			if (len - start > 0) {
				lexer->Lex(start, len - start, initStyle, idoc);
				lexer->Fold(start, len - start, initStyle, idoc);
			}
		}
	}

	lexer->Release();
	return 0;
}
