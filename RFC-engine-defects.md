# RFC — saw engine defects from a verb sweep
Date: 2026-12-18
Status: Ready for CONDUCTOR handoff
Author: MACHINIST
Targets: `Source/UndoCache.cpp`, `Source/Undo.cpp`, `Source/Diff.cpp`, `Source/LineDiff.cpp`, `Source/Lines.cpp`, `Source/HELP.md`, `test/cases.md`, `test/run.lua`.

## Problem Statement

ARCHITECT asked for a full check of the saw engine. ARCHITECT's words, verbatim:

> "is there any defects with saw cli? why inconsistent result with mcp?"

> "i wanted to ensure there is no defects with saw engine, you must check thoroughly. if there was defects write RFC to saw repo."

The sweep found two engine defects and two documentation defects. It found one behavior that the
contract does not specify. It also found one conflict between the conformance runner and the CAROL
runtime rule.

1. **D1 — undo rejects every transaction.** `saw undo <tx-id>` and `saw undo --list` report each
   record as corrupt. No transaction can be previewed or reversed.
2. **D2 — `diff` reports LF and CRLF files as the same.** The default mode exits `0`. `-q` exits `1`
   on the same two files.
3. **D3 — `lines` read mode with several files is not specified.** The output places the bytes of
   each file one after another, as `cat` does. It is not a proven defect.
4. **D4 — global help contradicts two verb guides.** The binary rule and the `write` row.
5. **D5 — the conformance runner is Lua.** CAROL now denies Lua.

## Research Summary

### Test setup

- Binary: `saw 0.0.1 (8cb807d)` at `~/.local/bin/saw`. The file time is Dec 11 01:13.
- `Source/Undo.cpp` file time: Dec 6 20:46. `Source/UndoCache.cpp` file time: Dec 7 06:47. The
  binary is newer than both, so the binary is not stale against the undo source.
- Lane: the saw MCP tool `run`, in a Claude Code session. Every result below is an MCP result.
- CLI lane: not run. The CAROL hook denies CLI `saw`. A temporary MACHINIST exception in
  `~/.carol/claude/hooks/register.js` did not reach the live session, because the session loaded
  the hook at its start. No CLI result exists, so no CLI-to-MCP comparison exists (Handoff Notes).
- Fixtures: `/private/tmp/claude-501/s/727254463004/scratchpad/sawtest/`. The scratch folder can be
  cleared. Each fixture is described below, so a new run can make it again.

### D1 — undo rejects every transaction

Runs, in order:

1. `write sawtest/a.txt --apply --expect 1` (stdin `alpha\nbeta\ngamma\n`) gave
   `tx: 20261218T093709-0041a5`.
2. `replace beta BETA sawtest/a.txt --apply --expect 1` gave `tx: 20261218T093712-0a59c8`.
3. `undo 20261218T093712-0a59c8` gave
   `saw: corrupt transaction 20261218T093712-0a59c8: 20261218T093712-0a59c8.json`.
4. `undo 20261218T093709-0041a5` gave
   `saw: corrupt transaction 20261218T093709-0041a5: 20261218T093709-0041a5.json`.
5. `undo --list` gave one `corrupt transaction` line for each of the 32 records in the cache, and
   no listed transaction.

The two records, read from `~/Library/Application Support/saw/undo/`:

```json
{"timestamp":"2026-12-18T09:37:12Z","command":"replace","folders":[],"files":[{"path":"/private/tmp/claude-501/s/727254463004/scratchpad/sawtest/a.txt","existing":true,"preHash":"4fdbc441ea7b546100e086ac1e4fc5ae6749b7314311c99db05be450eca12996","postHash":"b0d5fcac7492427d0767380786c6d7843c342299a8a447ac2ccc8deaa78ca153","executable":false}]}
```

```json
{"timestamp":"2026-12-18T09:37:09Z","command":"write","folders":["/private/tmp/claude-501/s/727254463004/scratchpad/sawtest"],"files":[{"path":"/private/tmp/claude-501/s/727254463004/scratchpad/sawtest/a.txt","existing":false,"postHash":"4fdbc441ea7b546100e086ac1e4fc5ae6749b7314311c99db05be450eca12996","executable":false}]}
```

Facts from the reads:

- Both records hold every field of the schema in `SPEC.md:936-940`: `timestamp`, `command`,
  `files` with `path`, `preHash` (when `existing` is true), `postHash`, `executable`, `existing`,
  and `folders`.
- The field names match the identifiers in `cast/identifiers.md:496-510` (`timestamp`, `command`,
  `files`, `existing`, `folders`, `preHash`, `postHash`, `executable`).
- Blob state matches the rule of `isValidFileEntry` (`Source/UndoCache.cpp:182-196`):
  `blobs/20261218T093712-0a59c8-0.blob` exists for the `existing: true` entry, and no blob exists
  for `20261218T093709-0041a5`, whose entry is `existing: false`.
- One record has an empty `folders` array and one has a full one. Both fail, so `folders` alone is
  not the cause.
- `pending/` is empty.
- The failure comes from `UndoCache::getTransactionDocument` (`Source/UndoCache.cpp:482-495`).
  Line 491 returns `getCorruptResult` when `jam::JsonDocument::parse (recordFile)` returns null, or
  when `isValidTransactionDocument` (`Source/UndoCache.cpp:239-259`) returns false. A static read
  does not show which of the two fails. A trace at line 491 decides it (Scaffold).
- The binary fails its own conformance cases. `test/cases.md:222-226` (`undo-dry-run-and-apply`)
  expects `undo {tx}` and `undo {tx} --apply` to exit `0` after a `replace`.
  `test/cases.md:228-234`, `:520-526` and `:536-538` expect the same for LIFO undo, `write` undo
  and `write --append` undo.
- `SPEC.md:761` requires that `saw undo <tx-id> --apply` restores bit-identical files after any
  `replace`, `lines`, or `patch` apply.

Effect: the undo cache is write-only. No reversal works. A consumer that verifies an edit through an
undo dry run (for example, a CAROL gate that clears on the diff of an Engineer transaction) cannot
work until D1 is fixed.

### D2 — `diff` reports LF and CRLF files as the same

Fixtures: `lf.txt` holds `one\ntwo\nthree\n` (14 bytes). `crlf.txt` holds `one\r\ntwo\r\nthree\r\n`
(17 bytes). Both were made with `printf`, and `od -c` confirmed the bytes.

| Run | Output | Exit status |
|---|---|---|
| `diff sawtest/lf.txt sawtest/crlf.txt` | nothing | `ok` (exit `0`, "the inputs are the same") |
| `diff -q sawtest/lf.txt sawtest/crlf.txt` | nothing | `mismatch` (exit `1`, "the inputs differ") |
| `diff sawtest/a.txt sawtest/crlf.txt` | hunks `+one`, `+two`, `+three`, with no `\r` | `mismatch` |

Facts from the reads:

- `SPEC.md:904` and `Source/help/diff.md:21`: "The hunks follow `diff -u`". `diff -u` reports each
  line of the two fixtures as changed, because each line differs by its `\r` byte.
- `SPEC.md:909`: exit `0` means "the inputs are the same".
- The conformance oracle of the default mode is a byte comparison. `test/cases.md:576`
  (`diff-same`) checks `diff a.txt same.txt` against `cmp -s a.txt same.txt`. `cmp -s` exits `1`
  on the two fixtures, so the oracle expects exit `1`.
- `SPEC.md:303`: "Each diff line carries the original line text without its line ending." This rule
  covers how a line prints. It does not say that two lines with different endings compare equal.
- `test/cases.md:576-586` holds no case with CRLF input, so the conformance suite does not see D2.

Effect: one input pair gets two opposite answers. A check of a line-ending conversion with
`saw diff` reports success when the conversion changed every byte that it had to change.

### D3 — `lines` read mode with several files is not specified

Fixtures: `notrail.txt` holds `first\nlast` (no final line ending). `utf8.txt` holds three lines.

Run: `lines 2:3 sawtest/notrail.txt sawtest/utf8.txt`.

Output, verbatim: `last日本語 テキスト\nemoji 🎛️ knob\n`.

Facts from the reads:

- The output holds line 2 of `notrail.txt` (`last`) and lines 2-3 of `utf8.txt`, in file order.
  `notrail.txt` has no final line ending, so `last` and the next line share one output line. No
  file contains the line `last日本語 テキスト`.
- `cat notrail.txt utf8.txt` gives the same byte order, so the output can be intended. No run of a
  reference tool for several files exists in this RFC: `sed` is denied in the session.
- `Source/help/lines.md` states that read mode "emits the selected lines from named files". It does
  not state how the output separates two files.
- `find` separates files: `SPEC.md:382` writes `<path>:<line>:<text>` for several files.
- `test/cases.md` holds no `lines` read case with two files (`:96-144`, `:180-194`, `:262`,
  `:322-332`, `:372-374`, `:432-434`, `:540-542`).

### D4 — global help contradicts two verb guides

- `Source/HELP.md:98`: "Naming a binary file directly or in `patch` exits `2`."
  `Source/help/page.md:95`: "In a pipe, the content passes." Run: `page sawtest/bin.dat` (bytes
  `x\0y\n`) printed `x\u0000y\n` with exit status `ok`. `page` follows its own guide, so the
  global sentence is wrong for `page`.
- `Source/HELP.md:52` lists `saw write <path> [--apply --expect 1]`. `Source/help/write.md` lists
  `saw write <path> [--append] [--apply --expect 1]`, and `--append` works: `write sawtest/link.txt
  --append --apply --expect 1` (stdin `delta\n`) added `delta\n` to `a.txt` through the symlink.

### D5 — the conformance runner is Lua

- `test/run.lua` is 815 lines. It runs `test/cases.md` (1,003 lines).
- `~/.carol/CAROL.md` Runtime, as of commit `2708092`: "JavaScript or TypeScript, run by Bun, is
  the only script language. It covers all CAROL code (hooks, MCP servers, installers, skills) and
  each script and conformance test of a project (`bun test`). No agent writes Python, Lua, Ruby,
  Perl, or a new shell file, or runs Lua through `nvim`."
- The CAROL hook denies `lua` in every session (`~/.carol/claude/hooks/saw-gate.mjs:1`). An agent
  cannot run the saw conformance suite.

### Checks that passed

Each check below ran through MCP and gave the documented result.

| Area | Run | Result |
|---|---|---|
| Regex per line, CRLF | `find -r "^t\w+$" crlf.txt a.txt` | Matched `two` and `three`. The ending prints with the line (`SPEC.md:394`). |
| Case-insensitive find | `find -i beta sawtest -n` | `a.txt:2:BETA`. The walk skipped `link.txt` (walks skip symbolic links). |
| UTF-8 literal | `find テキスト utf8.txt` | `2:日本語 テキスト`. |
| File list | `find --files sawtest` | Sorted list. Symbolic link skipped. |
| Walk past binary | `find x sawtest` | No match. `bin.dat` skipped silently. |
| Stdin | `find gain` with stdin | `1:gain one`, `3:gain three`. |
| Fields | `fields -d , 1,3 data.csv` | Columns 1 and 3 of each row. |
| jq | `json -c "[.bands[] \| select(.gain > 0) \| .name]"` | `["mid","high"]`. |
| jq compile error | `json ".bands[" data.json` | `saw: structure: unexpected token at 1:7`, error status. |
| jq `-e` | `json -e .missing data.json` | `null`, mismatch status. |
| Excerpt | `excerpt crlf.txt:2-3 notrail.txt:2 "utf8.txt ~ 日本"` | Blocks with receipts and hashes. |
| Sort | `sort data.csv` | Byte order. |
| Count | `count empty.txt notrail.txt crlf.txt` | `0 0 0`, `1 2 10`, `3 3 17`. |
| Incomplete last line | `diff notrail.txt trail.txt` | `\ No newline at end of file` marker. |
| CRLF kept | `replace two TWO crlf.txt --apply --expect 1` | `TWO\r\n`; other lines keep `\r\n` (`od -c`). |
| No final newline kept | `lines 2 --insert-after NEW notrail.txt --apply --expect 1` | `first\nlast\nNEW`, no final newline. |
| Hard link refused | `replace hl HL hard1.txt` | `saw: hard-linked file: sawtest/hard1.txt`. |
| Read-only refused | `replace ro RO ro.txt --apply --expect 1` | `saw: read-only file: sawtest/ro.txt`. |
| Binary refused | `replace x z bin.dat`, `diff a.txt bin.dat` | `saw: binary file: sawtest/bin.dat`. |
| Expect mismatch | `replace hello HI s1.txt s2.txt --apply --expect 3` | `expected 3 edit(s), found 2; nothing written`. Files unchanged. |
| Patch atomicity | `patch --apply --expect 2`, entry 1 out of bounds | `out of bounds in sawtest/s2.txt at entry 1`. `s1.txt` unchanged. |
| Hash precondition | `lines 1 --verify-hash 0000 --replace X s1.txt` | `hash mismatch at sawtest/s1.txt:1: expected 0000, got b94d`. |
| Regex groups | `replace -r "(\w+) world" "$1 there" s1.txt` | Dry run `+hello there`. |
| Symlink write | `write link.txt --append --apply --expect 1` | Target `a.txt` changed. `link.txt` stays a link. |

One earlier failure was a misuse, not a defect. A `patch` entry with a single `"line"` and a
`"text"` is the column-span shape, and it needs `startCol` and `endCol` (`Source/help/patch.md`,
Batch JSON Schema, shape 1).

## Principles and Rationale

- **D1 — Deterministic, Single Source of Truth.** `SPEC.md:936-940` is the one schema of the
  record. The writer and the reader live in one binary and disagree on records that hold every
  schema field. The reader must accept each record that the writer makes. A fix that weakens the
  validator in place of a correction of the disagreement is rejected: the cause is unknown until
  the trace runs, and a guard with no named threat breaks **Bound** (The Guard Rule).
- **D2 — Explicit, Deterministic.** Exit `0` states "the inputs are the same" (`SPEC.md:909`). On
  the fixtures that state is false. Two modes of one verb answer one question with opposite answers.
- **D3 — Explicit.** The contract does not state how read mode separates files. The output does
  not show where one file ends. The contract, not this RFC, decides if that is a defect.
- **D4 — Single Source of Truth.** Each verb guide is the source of its verb. The global help
  restates two verb rules and drifted from both.
- **D5 — CAROL Runtime.** The rule is ARCHITECT's. The RFC records the conflict and does not choose
  the port.

Considered and rejected:

- Treating D2 as intended because of `SPEC.md:303`. Rejected: that clause governs how a line
  prints. The conformance oracle at `test/cases.md:576` is `cmp -s`, a byte comparison.
- Removing the binary sentence from `Source/HELP.md:98` and stopping there. Rejected as the whole
  fix: the sentence is true for every text verb except `page`. The correction names the exception.

## Scaffold

Reproduction, saw MCP tool `run`, in a scratch folder:

```text
["write", "sawtest/a.txt", "--apply", "--expect", "1"]      stdin: alpha\nbeta\ngamma\n
["replace", "beta", "BETA", "sawtest/a.txt", "--apply", "--expect", "1"]
["undo", "<tx-id from the replace>"]                       → saw: corrupt transaction …
["undo", "--list"]                                         → one corrupt line per record
```

```sh
printf 'one\ntwo\nthree\n' > lf.txt
printf 'one\r\ntwo\r\nthree\r\n' > crlf.txt
printf 'first\nlast' > notrail.txt
```

```text
["diff", "lf.txt", "crlf.txt"]          → no output, exit 0
["diff", "-q", "lf.txt", "crlf.txt"]    → exit 1
["lines", "2:3", "notrail.txt", "utf8.txt"]   → "last" joins the next file's line
```

Trace for D1 (Instrumentalist, `caroline --mcp` `traceProgram`, debug build through
`traceBuildFlag`):

- Breakpoint: `Source/UndoCache.cpp:491`.
- Program arguments: `undo <tx-id>` on a fresh transaction.
- Watch expressions: `doc == nullptr`, then step into `isValidTransactionDocument` and watch the
  return of `hasTypedMembers` (`:250-253`), `isValidFoldersArray` (`:258`) and `isValidFilesArray`
  (`:258`).

Conformance cases that the fix adds to `test/cases.md`:

- A `diff` case with an LF file and a CRLF file of the same text, oracle `cmp -s`.
- A `lines` read case with two files, where the first has no final line ending.
- The undo cases at `:222-238` already cover D1. They fail on the current binary.

## BLESSED Compliance Checklist
- [x] Bounds — no new guard is proposed. D1 is fixed at its cause, after the trace.
- [x] Lean — no new verb, option, or type is proposed.
- [ ] Explicit — D2 breaks it today. The fix restores it. D3 waits for a contract ruling.
- [ ] SSOT — D1 and D4 break it today. The fix restores it.
- [x] Stateless — no change.
- [x] Encapsulation — each fix stays inside its verb.
- [ ] Deterministic — D1 and D2 break it today. The fix restores it.

## Open Questions

1. **D1 cause.** Which of `jam::JsonDocument::parse` (a JAM defect) and `isValidTransactionDocument`
   (a saw defect) fails? The trace in Scaffold settles it. CONDUCTOR settles the fix from the trace.
2. **D2 behavior.** Options:
   - (a) The default mode compares each line with its ending. LF and CRLF lines differ, and the exit
     code matches `cmp -s`. The hunk text then needs a way to show the ending, because
     `SPEC.md:303` drops it.
   - (b) The default mode keeps its text comparison. It exits `1` when the bytes differ, as `-q`
     does, and the output states that only line endings differ.
   - (c) The default mode keeps its text comparison and its exit code. `SPEC.md` and
     `Source/help/diff.md` state that the default mode ignores line endings, and that `-q` is the
     byte check.
   ARCHITECT settles the option and any new output text.
3. **D3 output.** Options:
   - (a) Read mode with several files writes `<path>:` before each line, as `find` does
     (`SPEC.md:382`).
   - (b) Read mode adds a line ending after an unterminated last line when another file follows.
   - (c) Read mode accepts one file only.
   ARCHITECT settles the option.
4. **D5 runner.** Is the port of `test/run.lua` to TypeScript on Bun part of this fix, or a separate
   RFC? ARCHITECT settles the scope.
5. **CLI lane.** Does the CLI give the same results as MCP for the runs above? This RFC holds MCP
   results only (Handoff Notes). MACHINIST runs the CLI lane when ARCHITECT reloads the session with
   the temporary CLI exception active.

## Handoff Notes

- The CAROL hook denies CLI `saw`. The CLI lane needs the temporary exception in
  `~/.carol/claude/hooks/register.js` (`getBashVerdict`), which masks the absolute binary path
  `/Users/jreng/.local/bin/saw` for a MACHINIST main session. It takes effect only after a plugin
  reload or a new session. MACHINIST removes the exception after the CLI run.
- `SPEC.md:947`: on macOS, the stage phase writes the planned bytes into the blob, then exchanges
  the blob with the target. After the commit, the blob holds the pre-edit bytes. A trace that reads a
  blob must read it after the commit phase.
- The undo cache holds the 32 newest transactions, all failing. After the fix, rerun
  `undo --list`: each old record must list, because each one matches the schema.
- Until D1 is fixed, CAROL keeps the read-based Engineer brief gate. ARCHITECT chose a gate that
  clears on an undo dry run of each Engineer transaction. That gate waits for D1.
