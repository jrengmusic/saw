# SPRINT-LOG.md

**Project:** saw  
**Repository:** /Users/jreng/Documents/Poems/dev/saw  
**Started:** 2026-11-22

**Purpose:** Long-term context memory across sessions. Tracks completed work, debts paid, and debts deferred to the inter-sprint ledger (`DEBT.md`). Written by PRIMARY agents only when ARCHITECT explicitly requests.

---

## 📖 Notation Reference

**[N]** = Sprint Number (e.g., `1`, `2`, `3`...)

**Sprint:** A discrete unit of work completed by one or more agents, ending with ARCHITECT approval ("done", "good", "commit")

---

## ⚠️ CRITICAL RULES

**AGENTS BUILD CODE FOR ARCHITECT TO TEST**
- Agents build/modify code ONLY when ARCHITECT explicitly requests
- ARCHITECT tests and provides feedback

**AGENTS NEVER RUN GIT COMMANDS WITHOUT ARCHITECT'S EXPLICIT INSTRUCTION**
- Write code changes without running git commands
- Agent runs git ONLY when user explicitly requests
- Never autonomous git operations
- One exception: `git log` for a history question that bears on the task (CAROL.md Git)
- **When committing:** Always stage ALL changes with `git add -A` before commit
  - ❌ DON'T selectively stage files (agents forget/miss files)
  - ✅ DO `git add -A` to capture every modified file

**SPRINT-LOG WRITTEN BY PRIMARY AGENTS ONLY**
- **COUNSELOR** writes to SPRINT-LOG
- Only when user explicitly says: `"log sprint"`
- No intermediate summary files
- No automatic logging after every task
- Latest sprint at top, keep last 5 entries

**NAMING RULE (CODE VOCABULARY)**
- All identifiers must obey project-specific naming conventions (see NAMES.md)
- Variable names: semantic + precise (not `temp`, `data`, `x`)
- Function names: verb-noun pattern (initRepository, detectCanonBranch)
- Struct fields: domain-specific terminology (not generic `value`, `item`, `entry`)
- Type names: PascalCase, clear intent (CanonBranchConfig, not BranchData)

**BEFORE CODING: ALWAYS SEARCH EXISTING PATTERNS**
- ❌ NEVER invent new states, enums, or utility functions without checking if they exist
- ✅ Always grep/search the codebase first for existing patterns
- ✅ Check types, constants, and error handling patterns before creating new ones
- **Methodology:** Read → Understand → Find SSOT → Use existing pattern

**TRUST THE LIBRARY, DON'T REINVENT**
- ❌ NEVER create custom helpers for things the library/framework already does
- ✅ Trust the library/framework - it's battle-tested

**FAIL-FAST RULE (CRITICAL)**
- ❌ NEVER silently ignore errors (no error suppression)
- ❌ NEVER use fallback values that mask failures
- ❌ NEVER return empty strings/zero values when operations fail
- ❌ NEVER use early returns
- ✅ ALWAYS check error returns explicitly
- ✅ ALWAYS return errors to caller or log + fail fast

**⚠️ NEVER REMOVE THESE RULES**
- Rules at top of SPRINT-LOG.md are immutable
- If rules need update: ADD new rules, don't erase old ones

---

## Quick Reference

### For Agents

**When user says:** `"log sprint"`

1. **Check:** Did I (PRIMARY agent) complete work this session?
2. **If YES:** Write sprint block to SPRINT-LOG.md (latest first)
3. **Include:** Files modified, changes made, alignment check, debts paid, debts deferred
4. **Hygiene:** After writing the SPRINT-LOG entry, drain paid debts from project-root `DEBT.md` via `carol debt clear <id>` for each ID under *Debts Paid*. Receipt first, then clean the books.

### For User

**Activate PRIMARY:**
```
"@CAROL.md COUNSELOR: Rock 'n Roll"
```

**Log completed work:**
```
"log sprint"
```

**Invoke subagent:**
```
"@oracle analyze this"
"@engineer scaffold that"
"@auditor verify this"
```

**Available Agents:**
- **PRIMARY:** COUNSELOR (domain specific strategic analysis)
- **Subagents:** Pathfinder, Engineer, Auditor, Librarian

---

<!-- SPRINT HISTORY STARTS BELOW -->
<!-- Latest sprint at top, oldest at bottom -->
<!-- Keep last 5 sprints, rotate older to git history -->

## SPRINT HISTORY

<!-- The entry format is in /log (commands/log.md). It is the only source. -->
<!-- Sprint entries go here, written by PRIMARY agents -->


## Sprint 7: Server disconnects — shared JSON updates, one call worker, and a reply limit ✅

**Date:** 2026-12-25
**Duration:** one multi-context session (the start time was not recorded; the last build ran at 23:39)

### Agents Participated
- Primary: CONDUCTOR (Claude Code) — verified `RFC-server-disconnects.md`, wrote and revised `PLAN-server-disconnects.md`, validated each step and each correction by read, filtered the audit, wrote the doxygen pass, and wrote the profile manifests.
- Pre-Plan Auditor: one `@Auditor` — 12 findings on the first design, all corrected. The revised design (one tree) had only the review of CONDUCTOR.
- Implementation: two `@Engineer` instances — one for `jam`, one for `saw` (steps 1 to 12, audit corrections, test runs, doxygen runs).
- QA/QC: `@Auditor` — five slices (A to E). All validated findings are corrected. C F5 is rejected.
- CONDUCTOR reviewed these parts by its own read, with no independent auditor, because the hook permits no further audit after the post-audit build: `SPEC.md`, the test suite, `benchmark/json-update.ts`, the last correction of `Stdio.cpp`, and the late corrections of the JSON parser and writer.
- Local workers: Housekeeper and Instrumentalist (`caroline --mcp`) — module discovery, git evidence, `cast` builds, `scout` profiles.

### Files Modified (13 modified and 56 new paths in saw; 14 paths in jam)
jam (`/Users/jreng/Documents/Poems/dev/jam`). Commit `47c2f19ab` of another session already holds plan steps 1 to 12 of this sprint. The audit corrections, the performance corrections, and the doxygen came after it.
- `jam_core/document/jam_Document.{h,cpp}` — `Document::Index` is the one counted tree. Its entries are `std::shared_ptr<const Entry>`, and `splice` is the one update. The in-place update functions are deleted.
- `jam_core/json/jam_JsonDocument.{h,cpp}` — versions of a container (pairs of `Document::Index`), string views, `addText`, one strict number walk, and one scan for the end and the escapes of a string.
- `jam_core/json/jam_JsonWriter.{h,cpp}` — reads flat containers and versions through `getNumItems`, `getKey`, and `getItem`. The document of an open container comes from its frame.
- `jam_json_filter/json/jam_JsonFilterResults.{h,cpp}`, `jam_json_filter/json/jam_JsonFilterDocument.cpp` — updates share the old value; the exit signal of the job stops a filter; failure texts agree with jq.
- `cast/core.md`, `cast/json_filter.md`, `generated/jam_Core.{h,cpp}`, `generated/jam_JsonFilter.h` — vocabulary and texts.

saw:
- `Source/ToolServer.{h,cpp}` — each call is a `Run` on one worker thread. The message loop always reads the next message. A cancel removes a waiting call or signals a running call.
- `Source/Stdio.{h,cpp}`, `cast/text.md`, `Source/generated/Text.h` — `getReplyOutput` (`Source/Stdio.cpp:118`) limits one reply to 1 MiB and gives a trailer.
- `Source/Json.cpp`, `Source/Lines.h` — use of the changed JAM API; one doxygen block.
- `SPEC.md` — §5.8 (worker, cancel, close of stdin, reply limit), §5.9 (shared updates), §9 (growth criterion).
- `test/cases.md`, `test/lanes.ts`, `test/run.test.ts`, 31 new filters in `test/fixture/json-basic/`, 4 new baselines, 6 new files in `test/stdin/` — update, string, cancel, close, and reply limit tests.
- `benchmark/json-update*`, `benchmark/json-read*`, `benchmark/json-index*` (15 files) — new profiles with their reports.
- `carol/SPRINT-LOG.md` — this entry. Sprint 2 and its handoff rotated to the git history.
- `PLAN-server-disconnects.md`, `RFC-server-disconnects.md` — deleted, their objective is complete.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied

### Problems Solved
- **Each JSON update copied the whole container.** An update now shares the old value and makes O(log n) new entries. `benchmark/json-update-report.md` (before) against `benchmark/json-update-after-report.md` (after), at 2,000 keys: `reduce` 928 to 28.1 ms and 1,921 to 32.6 MB; `add` 894 to 26.9 ms and 1,916 to 32.3 MB; `from_entries` 900 to 33.7 ms and 1,927 to 44.1 MB. At 20,000 keys after the change: 301 ms, 284 ms, and 345 ms.
- **A tool call ran inside the message loop.** `server/discover` behind a cancelled call: 925 to 12.5 ms, and 13.4 ms on an idle server. A cancelled call sends no reply (before: one).
- **`--no-limit` had no upper bound in server mode.** One reply holds at most 1 MiB of output and errors, plus the trailers.
- **The first design had two counted trees.** `JsonRope` repeated `Document::Index` (MANIFESTO S). It is deleted.
- **`sort` read its output after the owner of the bytes was gone** (13 test failures after the second build). Corrected in `Source/Stdio.cpp`.
- **The first form of the new code made the read path slower.** At 200,000 records the write cost was 99 ms against 56 ms of the old binary. The corrections of the parser and the writer remove that cost.
- **Read path against jq** (`benchmark/json-read-report.md`), 100 / 2,000 / 20,000 / 200,000 records: identity 3.87 / 8.34 / 48.4 / 459 ms against 2.77 / 8.56 / 64.3 / 617 ms; compact 3.81 / 8.07 / 47.4 / 444 ms against 2.62 / 6.88 / 47.5 / 451 ms. Memory at 200,000 records: 1,124 against 2,530 MB.
- **Read path against the binary of 11 December** (`jam/cli-backup/saw`), 200,000 records: parse 398.5 against 398.1 ms, identity 457.6 against 450.8 ms (+1.5 %), compact 443.6 against 439.0 ms (+1.0 %). Memory is 1,080 to 1,124 MB against 1,022 to 1,038 MB. This sprint did not change `MemoryOutputStream` or `MemoryBlock`; commits of 13 to 22 December did. That these commits cause the difference is an inference.
- **Cost of one `Document::Index` update** (`benchmark/json-index-report.md`), 1,000 / 10,000 / 100,000 items: append 2.0 / 2.4 / 1.9 µs, insert 14.5 / 15.9 / 17.2 µs, remove 6.5 / 8.5 / 8.9 µs, replace 7.2 / 8.0 / 9.8 µs. This profile replaces the `jam_TextEditor` measurement of the plan, because CAROL.md Build limits a sprint to its own project. No number from before the change exists.
- **Output that changed:** an object `+` keeps the place of an existing key; an escaped string prints its decoded text; U+007F prints as `\u007f`; the trailer is on its own line; the messages of delete, `has`, format, and slice agree with jq; `recurse(f)` keeps null; a negative fractional index truncates; `isnormal`, `isinfinite`, and `isnan` give false on a value that is not a number; after a close of stdin a waiting call does not start and no reply is sent.
- **Deviations from the plan:** the pool holds one run at a time (steps 11.4 and 11.6), and the writer takes the document in place of the owner function (steps 3.1 and 3.3). The second one removes a document search for each member.
- **The cause of the lost connections is not proven.** The system log shows `OS_REASON_JETSAM` kills before each slow loss, and no line names `saw`. The three defects above are measured facts and do not depend on that cause.
- **Verification of the final binary** (`cast` job `6979435185758155397`, 0 errors, 0 warnings, notarized, SHA-256 `3663f7d4…b5f33e`): `bun test` 1084 pass, 10 skip, 0 fail; jq reference 879 of 879 programs, 0 malformed. Nine skips are cases that MCP cannot represent. The tenth needs `SAW_UNDO_BACKUP_DIR`. The doxygen run gives 0 warnings for `jam` and `saw`.
- **Release:** the signed `cast` build replaced the package of GitHub release `v0.0.1` with this binary.

### State for Continuation
- None — sprint fully closed, nothing open.

### Debts Paid
- None

### Debts Deferred
- None

---
## Sprint 6: SAW JUCE-free clean-room JAM migration ✅

**Date:** 2026-12-19
**Duration:** multi-session

### Agents Participated
- Primary: CONDUCTOR (agy / Gemini) — built 6-layer Inventory, authored `PLAN-saw-juce-free.md`, coordinated clean-room migration across `jam`, `ling`, and `saw`, filtered all 84 adversary findings, fixed `jam_MarkdownDocument.cpp:1583`, ran post-audit Doxygen pass, and verified conformance.
- Pre-Plan Auditor: Goldfish `@Auditor` — audited `PLAN-saw-juce-free.md` before lock.
- Adversary: ORACLE (Gemini Web / Telecaster) — audited all 21 code slices in `ADVERSARY-saw-juce-free.md`, reporting F1–F84.
- Implementation: `@Engineer` (3 warm instances) — executed Parts A–G, resolved 68 validated adversary findings, and authored the Bun TypeScript conformance test suite.
- Local Workers: Housekeeper and Instrumentalist (`caroline --mcp`) — ran UMI discovery, git evidence, post-audit Doxygen pass, `cast` Release/Debug builds, and `bun test`.

### Files Modified (127 total)
- `/Users/jreng/Documents/Poems/dev/jam/` (14 files): `jam_core/native/jam_MemoryMappedFile_posix.cpp`, `jam_core/text/jam_CodecUtf16.h`, `jam_core/text/jam_CodecHex.{h,cpp}`, `jam_core/zip/jam_CodecDeflate.cpp`, `jam_core/time/jam_Time.cpp`, `jam_core/json/jam_JsonValidator.cpp`, `jam_git/jam_git.h`, `jam_git/document/jam_GitDocument.{h,cpp}`, `jam_git/document/jam_GitValidator.cpp`, `jam_markdown/document/jam_MarkdownDocument.cpp`, `cast/jam.cast`, `modules.md` — detached `jam_git` from `juce_core`, added hex/UTF-16/time/deflate/mmap fixes, initialized `help-frames` lists, fixed `addCodeBlock` child order, and completed Doxygen pass.
- `/Users/jreng/Documents/Poems/dev/ling/` (8 files): `language/page/project-info.md`, `language/page/cast/{spell.md,cmake.cast,page.cast}`, `language/page/CMakeLists.txt`, `language/page/Source/page.cpp`, `language/page/Source/generated/ProjectInfo.h`, deleted `language/page/Source/JuceHeader.h` — migrated `libpage` to pure JAM with `## macro` table, `.at()` access, and `extern "C"` exception guards.
- `/Users/jreng/Documents/Poems/dev/saw/` (105 files): all 74 `Source/*.{h,cpp}` files (added `Source/Jobs.cpp`), `help/HelpFrames.cpp`, `project-info.md`, `cast/{spell.md,cmake.cast,source.cast,identifiers.md}`, `CMakeLists.txt`, `Source/generated/{Generated.cpp,Identifiers.h,ProjectInfo.h}`, `Source/tools.json`, `Source/HELP.md`, `Source/help/lines.md`, `SPEC.md`, `CLAUDE.md`, `test/{cases.ts,lanes.ts,run.test.ts,cases.md}`, `test/baseline/cli-help-no-limit/1/stdout`, `test/baseline/stdin-name-join/1/stdout`, deleted `test/run.lua`, `RFC-exclusive-saw.md`, `RFC-engine-defects.md`, `RFC-mcp-usage-guidance.md` — migrated `saw` to pure JAM, folded defects D1–D5 and MCP guidance, and replaced Lua runner with Bun TypeScript suite.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied

### Problems Solved
- Migrated `saw`, `jam_git`, and `ling/language/page` off JUCE to pure JAM (`otool -L Builds/Release/saw` excludes `Foundation.framework`, `CFNetwork.framework`, `AppKit.framework`, `CoreGraphics.framework`).
- Folded `RFC-engine-defects.md` (D1 undo validation, D2 byte-exact LF/CRLF diff preserving CR bytes, D3 multi-file `lines` `<path>:` prefix, D4 `HELP.md` parity, D5 Bun TypeScript conformance runner) and `RFC-mcp-usage-guidance.md` (`Source/tools.json` `instructions` and parameter descriptions).
- Resolved 68 of 84 Adversary ORACLE findings (F1–F3, F5–F8, F10–F12, F14–F21, F23, F25, F27–F31, F34, F36–F38, F40–F41, F47, F49–F84) and C1 (`Source/PageFollow.h:5`); rejected 16 findings (15 Lean smell/debt-only items failing Finding Validity plus F22 refuted by generated `ProjectInfo.h:39`).
- Fixed `jam_MarkdownDocument::addCodeBlock` (`jam_markdown/document/jam_MarkdownDocument.cpp:1583`) prepending code blocks before `metadataBlock`, restoring `page-rendered-file` and `page-rendered-stdin` bit-exact baselines.
- Verified clean builds (`ling/language/page` `jobId: 6747837254137969115`, `saw` Release `jobId: 8914090127536506976`, `saw` Debug `jobId: 4787249299977780987`, 0 errors, 0 warnings) and conformance suite (`bun test`: 955 pass, 10 skip, 0 fail).

### State for Continuation
- None — sprint fully closed, nothing open. Note: reinstall updated `ling` (`page.zip` packed at `ling/Source/languages/macOS/page.zip`) and `saw` binaries on host when deploying.

### Debts Paid
- None

### Debts Deferred
- None

---
## Sprint 5: Exclusive SAW — output bound, new verbs, page follow, zero-copy owners, and slim linkage ✅

**Date:** 2026-11-28
**Duration:** multi-session (`PLAN-exclusive-saw.md` Parts 0, J, A–F)

### Agents Participated
- Primary: COUNSELOR (Claude Code + OpenCode) — drove `PLAN-exclusive-saw.md` Parts 0, J, A–E, and initial V1.
- Solo Primary: TELECASTER — resolved all V1 defects, eliminated `find-files` and `replace` benchmark regressions, removed `CFNetwork` and `libobjc` linkage under `JUCE_USE_FOUNDATION=0`, completed F1 audit and root-docs sync, and completed F2 doxygen pass.

### Files Modified (saw working tree: 30 tracked + 5 new baseline dirs; jam working tree: 4 tracked)
- `saw/Source/Write.cpp:18-29` — switched `write --append` planned document from `TextDocument::fromText` to `TextDocument::fromInput (nullptr, path)` + `jam::Document::addSource` so `lineOffsets` exist for `LineDiff`.
- `saw/Source/Stdio.cpp:61` — preserved empty owner documents (`bytes.empty() or keptLength > 0`) in `Stdio::getLimitedOutput`, fixing the `sort` use-after-free (`BINARY`/NUL output).
- `saw/Source/Paths.{h,cpp}`, `saw/Source/FindFiles.{h,cpp}` — gated directory-entry metadata reads behind `isReadingMetadata`, guarded `entry.symlink_status` behind `#if JUCE_WINDOWS`, skipped redundant `getMatchingEntries` / `std::sort` on default `find --files`, replaced `std::count` with `jam::simd::countByte`, replaced `juce::String::toLowerCase()` with stack `getLoweredAscii`, and wrote JSON mode/keys directly via `jam::JsonWriter::appendKey`.
- `saw/Source/PageConfiguration.{h,cpp}` — replaced `std::deque<std::string>` and `std::vector<std::string_view>` with `jam::Strings` and `jam::Array<std::string_view>`.
- `saw/Source/Count.cpp`, `saw/Source/Sort.cpp` — replaced `std::to_string` with stack `std::to_chars`; removed double file `stat` (`getRegularBytes`), skipped unselected line/word scans, and formatted count output into one `TextDocument`.
- `saw/Source/PageFollow.{h,cpp}` — checked `reopen()` return and guarded non-positive read counts in `readAppendedBytes`.
- `saw/test/run.lua:425-429`, `saw/test/cases.md:648-650`, `saw/test/baseline/{cli-help-no-limit,count-missing,diff-missing,page-rendered-file,page-rendered-stdin}/1/*` — added `cli` lane predicate for rendered `page` cases (per `SPEC.md:43,851`) and added the 5 missing baselines.
- `saw/Source/{Count,Sort,Diff,FindFiles,PageFollow,LineDiff,Replace,Paths,TextDocument,Stdio,FindOutcome,PageConfiguration,UndoCache}.h`, `saw/Source/Main.cpp`, `saw/docs/xml/*` — post-audit doxygen pass (0 warnings).
- `saw/CLAUDE.md`, `saw/PLAN-exclusive-saw.md` (deleted), `saw/PLAN-one-tool.md` (deleted) — synced project docs and removed completed plans.
- `jam/patch/juce-posix-file-hook.patch`, `jam/user-modules-info.md:1422` — guarded remaining Objective-C / `NSURLSession` bodies in `juce_Files_mac.mm`, `juce_Network_mac.mm`, `juce_SystemStats_mac.mm`, and `juce_Threads_mac.mm` under `#if JUCE_USE_FOUNDATION` so `saw` links only `CoreFoundation`, `CoreServices`, `libc++`, and `libSystem`.
- `jam/jam_core/document/jam_Document.h`, `jam/jam_core/json/jam_JsonLanguageDocument.h` — documented `readElement` and `setFlatTokens` (0 warnings).

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied

### Problems Solved
- Fixed `write --append` dry-run diff (`@@ -1 +0,0 @@` instead of appended lines) by indexing planned bytes through `addSource`.
- Fixed `sort` `BINARY` / NUL output caused by `Stdio::getLimitedOutput` dropping zero-byte `TextDocument` input owners.
- Fixed MCP lane mismatch on `page-rendered-{file,stdin}` by marking rendered-only cases `cli`.
- Eliminated `exclusive-find-files` (+17.6% sys) and `exclusive-replace` (+4.2% sys) regressions (`exclusive-find-files` epoch -1.28%, user -37.77%; `exclusive-replace` epoch -4.58%, user -4.56%, system -3.50%).
- Eliminated unwanted `CFNetwork` and `libobjc` dynamic library loads from `saw` on both `x86_64` and `arm64`.

### State for Continuation
None — sprint fully closed, nothing open. Verified: `cast cast/spell.md --no-sign` exit 0, 0 warnings; `otool -L ~/.local/bin/saw` lists only `CoreFoundation`, `CoreServices`, `libc++.1.dylib`, `libSystem.B.dylib`; CLI lane 476/476 PASS; MCP lane 474 PASS / 2 SKIP (`cli`) / 0 FAIL; V1 run checks PASS; doxygen XML regenerated with 0 warnings. Optional manual check: live `saw page --follow <file>` (append, rename, recreate).

### Debts Paid
None

### Debts Deferred
None
## Sprint 4: jq 1.8.2 and cat/bat feature parity (one tool) ✅

**Date:** 2026-11-27
**Duration:** multi-session (Steps 1 to 50 of `PLAN-one-tool.md`)

### Agents Participated
- Primary: COUNSELOR — planned and drove `PLAN-one-tool.md`, validated every Engineer edit and doxygen block against CONTRACT, verified 949/949 jq tests and 434/434 CLI/MCP suites.
- Discovery, builds, tests, doxygen: Pathfinder — builds of `saw` and `ling`, CLI and MCP test suites, 7 jq test files, and post-audit doxygen passes across `saw` and `jam`.
- Implementation: Engineer — `saw json`, `saw page`, `saw write`, JAM JSON filter/evaluator/writer, decimal-literal parity, cast-table error prose, and static-string removal.
- QA/QC: Auditor — post-Step-47 audit (run by ARCHITECT prior to session rewind).

### Files Modified (saw and jam working trees; ling clean)
- `saw/Source/Json.{h,cpp}`, `JsonOptions.{h,cpp}`, `Page.{h,cpp}`, `PageConfiguration.{h,cpp}`, `PageOptions.{h,cpp}`, `PageRanges.{h,cpp}`, `NonPrintable.{h,cpp}`, `Write.{h,cpp}` — added `saw json`, `saw page`, and `saw write` verbs; moved all static string constants into `saw/cast/identifiers.md` and `saw/cast/text.md`.
- `saw/test/cases.md`, `saw/test/baseline/*`, `saw/test/fixture/*`, `saw/test/stdin/*` — added parity test cases and updated 4 pre-decnum baselines after exact decimal parity landed.
- `saw/benchmark/matrix-corpus.sh` — checked `10M.json` presence alongside completion marker.
- `jam/jam_core/json/jam_JsonDocument.{h,cpp}`, `jam_JsonValidator.{h,cpp}`, `jam_JsonWriter.{h,cpp}`, `jam_JsonLanguageDocument.{h,cpp}`, `jam_JsonLanguageValidator.{h,cpp}` — implemented jq 1.8.2 filter engine, ISO 8601 `fromdateiso8601/0`, `?//`, `_strindices/1`, `modulemeta`, `get_search_list`, `get_prog_origin`, `get_jq_origin`, duplicate-key deduplication (last key wins), `--stream-errors` partial container tracking, cast-table error prose (`jam/cast/core.md`), zero-allocation exact decimal-literal comparison (`compareDecimalLiterals`), literal preservation through unary `-`/`abs`/`length`, plain-range scientific literal formatting, and `have_decnum == true`.
- `jam/jam_git/*`, `jam/jam_gui/widgets/jam_TextEditorGutter.{h,cpp}`, `jam/jam_terminal/document/jam_AnsiSequence.{h,cpp}`, `jam/jam_tui/page/jam_TerminalReader.{h,cpp}` — added git index/object reader, gutter widget, ANSI tokenizer, and terminal reader for `saw page`.
- `jam/jam_core/text/jam_RegExp.h`, `jam_RegExpParser.h`, `jam/jam_core/json/jam_JsonDocument.h`, `saw/docs/xml/*`, `jam/docs/xml/*` — completed post-audit doxygen pass with 0 warnings in `saw` and `jam` headers.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied

### Problems Solved
- Fixed `page-list-languages` on MCP by removing the `Input::StandardInput` guard in `saw/Source/Page.cpp`.
- Deduplicated repeated JSON object keys in `JsonDocument::setKeyOrder` (last key wins, keeps first slot).
- Implemented `--stream-errors` partial-container path reporting and suppressed close events for unclosed containers.
- Resolved all 28 jq 1.8.2 feature gaps, all 86 error-prose comparisons via `jam/cast/core.md` (`U+0020` `fromUTF8` infixes), and all 8 `have_decnum` decimal-literal checks to reach 949/949 PASS across all 7 upstream jq test files.
- Removed all static string constants from `saw/Source/Json.cpp`, `jam_JsonDocument.{h,cpp}`, and `jam_JsonWriter.cpp` into cast tables.
- Resolved duplicate linker symbol `Id::as` between `jam_core` and `jam_mermaid_diagram` by renaming `jam/cast/core.md:45` to `importAlias`.

### State for Continuation
None — sprint fully closed, nothing open. Verified: `saw` and `ling` build cleanly (`cast cast/spell.md --no-sign`, exit 0, 0 warnings); `saw` CLI suite 434/434 PASS; `saw` MCP suite 434/434 PASS; jq test suite 949/949 PASS (0 malformed, 0 skipped); doxygen XML regenerated for `saw` and `jam` with 0 warnings in project/framework headers.

### Debts Paid
None

### Debts Deferred
None
## Sprint 3: One binary, no copy in transit, audit, doxygen (start cost open)

ARCHITECT ordered the audit, the doxygen pass and the log while the CLI still loses rows (*"/audit doxygen pass until /log"*). The speed contract is not met by a new `saw` process. The entry has no ✅ for that reason.

**Date:** 2026-11-25
**Duration:** not measured. First logged work 24 November 22:52 (the Sprint 2 commit), log 25 November.

### Agents Participated
- Primary: COUNSELOR — read and planned `PLAN-native-mcp.md` and `PLAN-document-output.md`, corrected Engineer deviations, filtered the audit, edited `SPEC.md`, `CLAUDE.md` and the help texts, read every doxygen block against the code.
- Discovery, builds, measurement, doxygen: Pathfinder — builds 1 to 17, both runner lanes, the scout rows, the doxygen pass of saw and JAM.
- Implementation: Engineer — the steps of both plans, the audit fixes, the ignore-rule lookup.
- QA/QC: Auditor — one audit in two parts (saw; JAM and consumers), two rounds. Round one: 13 findings and 4 drifts in saw, 7 in JAM. Round two: 9 in saw, 2 in JAM.

### Files Modified (91 paths in saw, 54 in jam, 1 in scout, 5 in ling, 1 in whatdbg: `git status --short`, nothing committed)
Plan work:
- `server/` deleted, `Source/ToolServer.{h,cpp}`, `Source/tools.json`, `Source/Main.cpp` — `saw --mcp` in the form of scout, whatdbg and ling.
- `Source/TextDocument.{h,cpp}` — a `jam::Document`. It owns its text, its Input, or a view. Its own line index is deleted.
- `Source/Stdio.{h,cpp}`, `StandardStream.{h,cpp}`, `Search`, `FindOutcome`, `Find`, `Lines`, `Fields`, `Excerpt`, `Transaction`, `Undo`, `CommandLine`, `Patch`, `Replace` — a verb returns Documents and failures. CLI and MCP read the same Documents in place.
- `Source/StagedFile.{h,cpp}`, `LineDiff.{h,cpp}`, `UndoCache`, `Writer`, `Paths`, `Arguments`, `Jobs.h` — one owner for each rule, no temporary container.
- jam: `jam_core/document` (`size_t` offsets), `jam_core/json` (JSON on a stream, escape depth), `jam_core/text` (`Format::appendDecimal`, `RegExp::appendEscaped`, `getRequiredLiterals`), `jam_data_structures/model`, `jam_terminal` (`StdioServer`, `TerminalFIFO`), `jam_model_context_protocol`, `patch/juce-posix-event-hook.patch`, `patch/juce-child-process-hook.patch`, and the modules that read the offsets.

Audit fixes:
- `Source/Replace.cpp` — an empty match moves one code point (`RegExp::getNextPosition`). The old form moved one byte and wrote invalid UTF-8. `SPEC.md` corrected.
- `Source/IgnoreRules.{h,cpp}` — POSIX classes in a pattern; a literal after `**/` is a lookup; a regex runs only behind its required literal.
- `Source/Writer.{h,cpp}` — one `setBytes`; a short write is a failure.
- `Source/Transaction`, `Search`, `TextDocument`, `Arguments`, `Patch`, `Paths`, `Excerpt`, `Stdio`, `help/HelpFrames.cpp` — duplicate, dead and re-checked code deleted.
- jam: `jam_ModelContextServer` (a message larger than the ring gives a reply and closes the server), `jam_StdioServer.h:97` (a closed output ends the write), `jam_JsonWriter.h` (decode inside the view), `jam_JsonValidator.cpp` (`Utf8::isValid`), `jam_ModelContextProtocol` (template, its `.cpp` deleted), `getToken` and `Cursor::operator+=` in every Document (`size_t`), markdown row offset (`int64`).
- `scout/Source/ToolServer.cpp:152`, `:202` — the capture is read in place.
- `test/cases.md` — `find-ignore-posix-class`, `find-ignore-suffix`. `benchmark/matrix-rows.sh` — `findIgnored` and `filesIgnored`.
- `SPEC.md`, `CLAUDE.md`, `RFC-live-to-premise.md`, `PLAN-native-mcp.md`, `Source/help/patch.md`, `Source/help/undo.md`, `cast/banner.md` — text that the code contradicted. `PLAN-document-output.md` deleted, its objective is complete.
- `~/.carol/HANDOFF-saw-enforcement.md` — new numbers, build 17.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied
- [ ] SPEC §10.3 gate does not hold: one saw process loses the 1K rows and the early-stop rows to `sed`, `grep` and `awk`. No exemption is written.

### Problems Solved
- One MCP reply was copied or escaped up to six times. Now a verb creates its text one time, and the server escapes it into the output ring. `fields` 100M through `--mcp`: 375 to 291 ms (build 9 to build 14, two runs).
- `findDigits` tree through `--mcp` lost to `rg` (42.6 ms). Now 34.3 against 36.6.
- The ignore rules of JUCE cost 60 ms for 3069 files (68.5 ms against 8.0 ms with `--no-ignore`), so `find` on `JUCE/modules` took 78 ms against `rg` 35. The gate missed it, because its corpus has no `.gitignore`. Now 27.7 against 31.7 on the same corpus with JUCE's rules. `find --files` 7.7 against 11.3. JUCE lists the same 11548 files as `rg`. In jam, saw lists 8 files less than `rg`: git marks them ignored, and `rg` takes them back from `carol/.ignore`.
- Two faults in the MCP lane: a full ring at a closed output did not end, and a message larger than the ring was never answered.

### State for Continuation
- Build 17 is installed: sha256 `2d2f7c93c8da340adb990810e4030d0ecd37ca5c27137208849497d13ecf0967`, 0 warnings, 184 of 184 on both lanes. After it: comments, and one `jassert` in `jam_JsonWriter.h` (`appendQuote`). Verify with one build.
- Open: the start cost (`PLAN-native-mcp.md` Step 17). Measured on build 12, µs: `sed` 1K 1587 and 1627, empty program of ours 1772 and 1822, `saw lines` 1K 2268 and 2293. No measurement says how the 0.48 ms above the empty program divides between imports, identifiers and initializers. dyld gives a prebuilt loader set only to a program in the shared cache (`DyldRuntimeState.cpp:2707`). On-disk sets need `SUPPORT_ON_DISK_PREBUILTLOADERS` (`:2663`), an internal install, or a containerized home folder (`:2364`, `:2410`).
- The full row set was last timed on build 9. Builds 14, 16 and 17 timed only the affected rows.
- The JAM consumers (`ling`, `scout`, `whatdbg`, `cast`, `sandbox`, `end`, `eve`, `tit`, `stamp`, `whelmed`, `ggwp`, `caroline`) and Windows are not compiled against the changed JAM. `ling` MCP did not connect in this session, so no symbol lookup was made.
- The Auditors did not read all of `jam_mermaid_diagram`, `jam_markdown`, `jam_web`, `jam_opentype` and the JAM consumers (their reports name the parts). COUNSELOR searched the consumers for the calls of `JsonDocument::parse`, `writeMessage` and the JSON writer by text, which proves no absence. The compiler of each consumer is the check.
- `SPEC.md:80` says Windows x64. `RELEASE.md:15` lists Windows arm64 too. ARCHITECT rules which one holds.
- JAM doxygen: 0 warnings in the six files that changed whole. 294 warnings remain in the changed-part headers. Which of them are older than this sprint was not checked. The docs index (`jam/docs/xml`) is not regenerated.
- The MCP server closes on a message larger than 1 MB. No larger message was tested.

### Debts Paid
- None

### Debts Deferred
- None

---
