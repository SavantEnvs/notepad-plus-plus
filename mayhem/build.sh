#!/usr/bin/env bash
#
# mayhem/build.sh — build the Notepad++ fuzz harnesses and the lexer test suite.
#
# Notepad++ itself is a Win32-only GUI (MSVC/MinGW). The parts an opened file or a search reaches
# are portable and are built here directly from their sources:
#   lexilla/ (incl. Notepad++'s own LexUser.cxx / LexSearchResult.cxx), scintilla/src (Document),
#   boostregex/ (Notepad++'s Boost.Regex search backend, SCI_OWNREGEX as in nppSpecifics.mak),
#   PowerEditor/src/uchardet (encoding detection).
# Two portability shims, both via flags (no upstream file is edited):
#   -include cstdint        scintilla/include/Sci_Position.h uses intptr_t without <cstdint>
#   -I mayhem/shim          LexUser.cxx includes <windows.h> for strlen/strcmp/_itoa only
#
# Outputs: /mayhem/fuzz_<t> (libFuzzer) and /mayhem/fuzz_<t>-standalone per target,
#          mayhem/build/test/{TestLexers,sciUnitTest,lexUnitTest} (normal flags; run by mayhem/test.sh).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${AR:=ar}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

SRC="${SRC:-/mayhem}"
cd "$SRC"
M="$SRC/mayhem"
B="$M/build"          # gitignored by mayhem/.gitignore
OUT="${OUT_DIR:-$SRC}"

# No -DNDEBUG here: the fuzzed libraries keep assert() and PLATFORM_ASSERT live, so an invariant
# violation aborts (sci_platform.cxx) and Mayhem sees it. Only the TestLexers build below adds
# NDEBUG, as upstream's lexilla/test/makefile does unless DEBUG is set.
COMMON="-std=c++20 -include cstdint -I$M/shim"
LEX_INC="-I$SRC/lexilla/include -I$SRC/scintilla/include -I$SRC/lexilla/lexlib"
SCI_INC="-I$SRC/scintilla/include -I$SRC/scintilla/src -I$SRC/boostregex -DSCI_OWNREGEX -DBOOST_REGEX_STANDALONE"
UCD_INC="-I$SRC/PowerEditor/src/uchardet"

LEX_SRCS=("$SRC"/lexilla/src/Lexilla.cxx "$SRC"/lexilla/lexlib/*.cxx "$SRC"/lexilla/lexers/*.cxx)
SCI_SRCS=()
for f in CaseConvert CaseFolder CellBuffer ChangeHistory CharacterCategoryMap CharacterType \
         CharClassify ContractionState DBCS Decoration Document Geometry PerLine RunStyles \
         Selection UndoHistory UniConversion UniqueString; do
  SCI_SRCS+=("$SRC/scintilla/src/$f.cxx")
done
# RESearch is the built-in engine SCI_OWNREGEX replaces; Document.cxx still references it.
SCI_SRCS+=("$SRC/scintilla/src/RESearch.cxx" "$SRC/boostregex/BoostRegExSearch.cxx" "$SRC/boostregex/UTF8DocumentIterator.cxx" "$M/harnesses/sci_platform.cxx")
UCD_SRCS=("$SRC"/PowerEditor/src/uchardet/*.cpp)

# build_lib <objdir> <lib.a> "<flags>" <sources...> — compile in parallel, archive.
build_lib() {
  local objdir="$1" lib="$2" flags="$3"; shift 3
  rm -rf "$objdir"; mkdir -p "$objdir"
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'f="$1"; o="$2/$(echo "$f" | sed "s|^$4/||; s|/|_|g").o"; '"$CXX"' $3 -c "$f" -o "$o"' _ {} "$objdir" "$flags" "$SRC"
  rm -f "$lib"
  "$AR" rcs "$lib" "$objdir"/*.o
}

mkdir -p "$B"

# 1) Sanitized + instrumented project libraries (the fuzzed code).
FUZZ_FLAGS="$COMMON $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
build_lib "$B/fuzz/lexilla" "$B/fuzz/liblexilla.a" "$FUZZ_FLAGS $LEX_INC" "${LEX_SRCS[@]}"
build_lib "$B/fuzz/sci"     "$B/fuzz/libsci.a"     "$FUZZ_FLAGS $SCI_INC" "${SCI_SRCS[@]}"
# uchardet stores packed state-table values in the nsSMState enum (nsCodingStateMachine.h
# GETFROMPCK); UBSan's `enum` check fires on nearly every input there, so only that one check is
# relaxed for uchardet. ASan and every other UBSan check stay on and halting.
build_lib "$B/fuzz/ucd"     "$B/fuzz/libucd.a"     "$FUZZ_FLAGS -fno-sanitize=enum $UCD_INC" "${UCD_SRCS[@]}"

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$B/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/fuzz/standalone_main.o"

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
# link_target <name> <harness.cpp> "<extra compile flags>" <libs...>
link_target() {
  local name="$1" src="$2" extra="$3"; shift 3
  local obj="$B/fuzz/h_$name.o"
  $CXX $FUZZ_FLAGS $LEX_INC $SCI_INC $UCD_INC $extra -c "$src" -o "$obj"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$obj" "$@" "$B/fuzz/lsan_off.o" -o "$OUT/fuzz_$name"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$obj" "$B/fuzz/standalone_main.o" "$@" "$B/fuzz/lsan_off.o" -o "$OUT/fuzz_$name-standalone"
}

LEXLIBS=("$B/fuzz/liblexilla.a" "$B/fuzz/libsci.a")
link_target lexer_all "$M/harnesses/fuzz_lexer.cpp" "" "${LEXLIBS[@]}" &
for lx in cpp hypertext xml python perl ruby bash markdown json yaml; do
  link_target "lexer_$lx" "$M/harnesses/fuzz_lexer.cpp" "-DFIXED_LEXER=\"$lx\"" "${LEXLIBS[@]}" &
done
link_target lexer_udl "$M/harnesses/fuzz_udl.cpp" "" "${LEXLIBS[@]}" &
link_target regex_search "$M/harnesses/fuzz_regex_search.cpp" "" "$B/fuzz/libsci.a" &
link_target document_edit "$M/harnesses/fuzz_document_edit.cpp" "" "$B/fuzz/libsci.a" &
link_target uchardet "$M/harnesses/fuzz_uchardet.cpp" "-fno-sanitize=enum" "$B/fuzz/libucd.a" &
fail=0; for j in $(jobs -p); do wait "$j" || fail=1; done
[ "$fail" -eq 0 ] || { echo "harness build failed" >&2; exit 1; }

# 3) Upstream's test suites, with normal flags (no sanitizers, no fuzzer instrumentation), run by
#    mayhem/test.sh:
#    a) Lexilla's lexer test suite (lexilla/test/TestLexers: styles+folds every example under
#       lexilla/test/examples and diffs against the committed .styled/.folded golden files), Lexilla
#       linked statically; -DNDEBUG as in upstream's lexilla/test/makefile (unless DEBUG).
TEST_FLAGS="$COMMON -DNDEBUG -O2 $COVERAGE_FLAGS"
build_lib "$B/test/lexilla" "$B/test/liblexilla.a" "$TEST_FLAGS $LEX_INC" "${LEX_SRCS[@]}"
$CXX $TEST_FLAGS -DLEXILLA_STATIC $LEX_INC -I"$SRC/lexilla/access" \
  "$SRC/lexilla/test/TestLexers.cxx" "$SRC/lexilla/test/TestDocument.cxx" "$SRC/lexilla/access/LexillaAccess.cxx" \
  "$B/test/liblexilla.a" $COVERAGE_FLAGS -ldl -o "$B/test/TestLexers"

#    b) The Catch2 unit suites (vendored catch.hpp), built as their makefiles do: test*.cxx +
#       unitTest.cxx + the tested sources, asserts on (those makefiles don't define NDEBUG).
#       scintilla/test/unit covers Document, CellBuffer, RESearch, ... (the code libsci.a fuzzes);
#       lexilla/test/unit covers lexlib (WordList, OptionSet, LexerSimple, ...).
#       The Scintilla suite is built with -DNO_CXX11_REGEX (Scintilla's own build switch, see
#       scintilla/gtk/makefile): Notepad++ replaces the regex engine with Boost (SCI_OWNREGEX) and
#       never ships the std::regex backend, and two of its assertions (testDocument.cxx:623, :798,
#       \w over UTF-8 via std::wregex) only hold with libc++, not this image's libstdc++.
UNIT_FLAGS="-std=c++20 -include cstdint -O1 $COVERAGE_FLAGS"
SCI_UNIT_SRCS=("$SRC"/scintilla/test/unit/test*.cxx "$SRC/scintilla/test/unit/unitTest.cxx")
for f in CaseConvert CaseFolder CellBuffer ChangeHistory CharacterCategoryMap CharacterType \
         CharClassify ContractionState Decoration Document Geometry PerLine RESearch RunStyles \
         Selection UndoHistory UniConversion UniqueString; do
  SCI_UNIT_SRCS+=("$SRC/scintilla/src/$f.cxx")
done
LEX_UNIT_SRCS=("$SRC"/lexilla/test/unit/test*.cxx "$SRC/lexilla/test/unit/unitTest.cxx")
for f in Accessor CharacterSet InList LexAccessor LexerBase LexerModule LexerSimple OptionSet \
         PropSetSimple WordList; do
  LEX_UNIT_SRCS+=("$SRC/lexilla/lexlib/$f.cxx")
done
build_lib "$B/test/sciunit" "$B/test/libsciunit.a" "$UNIT_FLAGS -DNO_CXX11_REGEX -I$SRC/scintilla/include -I$SRC/scintilla/src" "${SCI_UNIT_SRCS[@]}"
$CXX $UNIT_FLAGS "$B"/test/sciunit/*.o $COVERAGE_FLAGS -o "$B/test/sciUnitTest"
build_lib "$B/test/lexunit" "$B/test/liblexunit.a" "$UNIT_FLAGS -I$SRC/lexilla/include -I$SRC/lexilla/lexlib -I$SRC/scintilla/include" "${LEX_UNIT_SRCS[@]}"
$CXX $UNIT_FLAGS "$B"/test/lexunit/*.o $COVERAGE_FLAGS -o "$B/test/lexUnitTest"

echo "build.sh: done"
