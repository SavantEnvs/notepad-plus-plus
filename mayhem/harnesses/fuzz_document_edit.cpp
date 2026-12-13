// Scintilla document model Notepad++ loads files into and edits: text insertion/deletion,
// undo/redo, line-end conversion, DBCS/UTF-8 character navigation, word selection, brace matching
// and plain (non-regex) search (scintilla/src Document, CellBuffer, UndoHistory, PerLine, DBCS,
// UniConversion, CaseFolder).
//
// Input: [code page byte][op stream: op byte + operands ...]. Text for inserts comes from the input.
#include "sci_document.h"
#include "Scintilla.h"

using namespace Scintilla;
using namespace Scintilla::Internal;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	FuzzedDataProvider fdp(data, size);
	Document doc(DocumentOption::Default);
	const int cp = PickCodePage(fdp.ConsumeIntegral<uint8_t>());
	doc.SetDBCSCodePage(cp);
	if (cp == SC_CP_UTF8)
		doc.SetCaseFolder(std::make_unique<CaseFolderUnicode>());
	else
		doc.SetCaseFolder(std::make_unique<CaseFolderTable>());

	// The file content is loaded first, as on open.
	const std::string initial = fdp.ConsumeRandomLengthString(4096);
	doc.InsertString(0, initial.data(), static_cast<Sci::Position>(initial.size()));

	// SCI_BEGINUNDOACTION / SCI_ENDUNDOACTION must be paired (UndoHistory::EndUndoAction asserts
	// undoSequenceDepth > 0), so an End is only issued for an open Begin, as Notepad++ does.
	int undoDepth = 0;
	for (int step = 0; step < 256 && fdp.remaining_bytes() > 0; step++) {
		const uint8_t op = fdp.ConsumeIntegral<uint8_t>();
		const Sci::Position len = doc.Length();
		const Sci::Position pos = fdp.ConsumeIntegralInRange<Sci::Position>(0, len);
		switch (op % 16) {
		case 0: {
			const std::string s = fdp.ConsumeRandomLengthString(64);
			doc.InsertString(pos, s.data(), static_cast<Sci::Position>(s.size()));
			break;
		}
		case 1:
			doc.DeleteChars(pos, fdp.ConsumeIntegralInRange<Sci::Position>(0, len - pos));
			break;
		case 2:
			if (doc.CanUndo())
				doc.Undo();
			break;
		case 3:
			if (doc.CanRedo())
				doc.Redo();
			break;
		case 4:
			doc.ConvertLineEnds(static_cast<EndOfLine>(fdp.ConsumeIntegralInRange<int>(0, 2)));
			break;
		case 5:
			doc.MovePositionOutsideChar(pos, fdp.ConsumeBool() ? 1 : -1, fdp.ConsumeBool());
			break;
		case 6:
			doc.NextPosition(pos, fdp.ConsumeBool() ? 1 : -1);
			break;
		case 7:
			doc.ExtendWordSelect(pos, fdp.ConsumeBool() ? 1 : -1, fdp.ConsumeBool());
			break;
		case 8:
			doc.BraceMatch(pos, 0, 0, false);
			break;
		case 9: {
			const std::string needle = fdp.ConsumeRandomLengthString(16);
			if (needle.empty())
				break;
			int opt = 0;
			const uint8_t f = fdp.ConsumeIntegral<uint8_t>();
			if (f & 1) opt |= SCFIND_MATCHCASE;
			if (f & 2) opt |= SCFIND_WHOLEWORD;
			if (f & 4) opt |= SCFIND_WORDSTART;
			Sci::Position mlen = 0;
			const bool back = f & 8;
			doc.FindText(back ? len : pos, back ? pos : len, needle.c_str(), static_cast<FindOption>(opt), &mlen);
			break;
		}
		case 10:
			doc.BeginUndoAction();
			undoDepth++;
			break;
		case 11:
			if (undoDepth > 0) {
				doc.EndUndoAction();
				undoDepth--;
			}
			break;
		case 12: {
			const Sci::Line line = doc.SciLineFromPosition(pos);
			doc.SetLineIndentation(line, fdp.ConsumeIntegralInRange<int>(0, 64));
			break;
		}
		case 13: {
			Sci::Position w = 0;
			doc.GetCharacterAndWidth(pos, &w);
			doc.WordPartLeft(pos);
			doc.WordPartRight(pos);
			break;
		}
		case 14:
			doc.ParaUp(pos);
			doc.ParaDown(pos);
			break;
		case 15:
			doc.VCHomePosition(pos);
			doc.LineEndPosition(pos);
			break;
		}
	}
	while (undoDepth-- > 0)
		doc.EndUndoAction();
	return 0;
}
