# RFC — MCP usage guidance for saw
Date: 2026-12-18
Status: Ready for CONDUCTOR handoff
Author: MACHINIST
Targets: `Source/tools.json`, `Source/ToolServer.h`, `Source/HELP.md`. Dependency: `jam::ModelContextServer`.

## Problem Statement

An agent that has the saw MCP tool does not know what saw can do.
The agent then uses a shell tool or writes a script for a result that saw gives.

ARCHITECT's words that govern this RFC, verbatim:

> "why do you need to read saw json help at all? why agents not aware of saw FULL CAPABILITIES?"

> "write RFC to each jam project CLI with mcp. all mcp must be lazy loaded, BUT agents must need not read --help just to understand what, how, when to use it"

The requirement has two parts:

1. Each MCP server stays lazy loaded.
2. The agent knows what the server is, when to use it, and how to call it, with no `--help` call.

## Research Summary

### saw declares no guidance

- `Source/tools.json:4-29` declares one tool, `run`. It has a `title` ("Run a saw command"). It has no `description`.
- The three parameters `arguments`, `directory` and `stdin` have no `description` (`Source/tools.json:9-21`).
- `Source/ToolServer.h:71` builds the server from that file: `jam::ModelContextServer server { BinaryData::getString (jam::String { files::serverTools }), ProjectInfo::projectName, ProjectInfo::versionString };`.
- Observed in a Claude Code session on 2026-12-18: tool search loaded `mcp__saw__run`. The definition held `arguments`, `directory` and `stdin`, and no description text.
- Observed in the same session: the system prompt block "MCP Server Instructions" listed three servers. saw was not one of them.

### The capability text exists, but only behind `--help`

- `Source/HELP.md` is 13,336 bytes and 182 lines. It holds the principles (`:9-17`) and the verb table (`:39-55`).
- `Source/help/` holds 13 verb guides. Their sizes add up to 51,197 bytes. The largest are `page.md` (9,572 bytes) and `find.md` (7,653 bytes).
- `Source/HELP.md:50` states that `json` runs "a jq 1.8.2 filter over JSON input". No text that reaches the agent before a call states this.
- `~/.carol/CAROL.md` (Destructive-Edit Discipline) gives one table row for each verb. The `json` row is `json <filter> <file>`.

### Observed cost

- Session transcript `~/.claude/projects/-Users-jreng-Documents-Poems-dev-whatdbg/f6b50135-e366-49ab-91ce-0f7f5953d739.jsonl`, read with `saw json`: the hooks denied 12 shell calls for work that saw does. The tools were `node` (3), `tail` (2), `grep` (2), `find`, `perl`, `wc`, `sed` and `head`.
- MACHINIST session of 2026-12-18: the agent wrote a node script to read the last lines of a JSONL file. `saw json` reads JSONL directly.

### MCP specification, revision 2026-07-28

Source: `https://raw.githubusercontent.com/modelcontextprotocol/modelcontextprotocol/main/schema/2026-07-28/schema.ts`, read as a local copy.

- The server-level text is `instructions` on the `server/discover` result. `schema.ts:689-697`: "Natural-language guidance describing the server and its features. This can be used by clients to improve an LLM's understanding of available tools (e.g., by including it in a system prompt). It should focus on information that helps the model use the server effectively and should not duplicate information already in tool descriptions." Declaration: `instructions?: string;`.
- `schema.ts:656-659`: "Servers **MUST** implement `server/discover`."
- The schema has no `initialize` method. A search of the file for `initialize` returned no match.
- The tool-level text is `description`. `schema.ts:1984-1989`: "A human-readable description of the tool. This can be used by clients to improve the LLM's understanding of available tools. It can be thought of like a "hint" to the model." Declaration: `description?: string;`.
- The schema states no length limit for `instructions` or `description`.

### JAM owns the server, and it cannot send instructions

- `jam_model_context_protocol/server/jam_ModelContextServer.h:20`: `ModelContextServer (String&& newTools, std::string_view newName, std::string_view newVersion);`. No parameter carries instructions.
- `jam_ModelContextServer.cpp:441-479`: `discover` writes `supportedVersions`, `capabilities`, `ttlMs` and `cacheScope`. It writes no `instructions`.
- `jam/cast/model_context_protocol.md:174` declares the member `description`. A search of that file for `instructions` returned no match.
- `tools/list` returns the tools array of the project's `tools.json` (`jam_ModelContextServer.h:291`). A `description` in `tools.json` reaches the client: the ling and caroline descriptions arrive in a Claude Code session with the text of their `tools.json`.

### How each harness loads an MCP server

| Harness | Lazy loading | Text in context before a tool loads | Server instructions | Length limit |
|---|---|---|---|---|
| Claude Code | On. `~/.claude/settings.json:8` sets `ENABLE_TOOL_SEARCH` to `true`. | "Only tool names and server instructions load at session start" | Reach the model (same quote). | "Server instructions, and the description of a tool that loads upfront: 4,096 characters". "The description of a tool that Claude loads through tool search: 16,384 characters". |
| Antigravity | "By default, all enabled MCP tools are lazy-loaded" | The system prompt "lists each server's tool names, grouped under `Eager` and `Lazy`, instead of full declarations." The agent reads `<app-data-dir>/mcp/<serverName>/<toolName>.json` for the parameters. | The docs do not say. They name a cache file `instructions.md`. | None stated. |
| OpenCode | Code Mode is the default (`codemode`). The docs do not define what it hides. | "OpenCode adds a line that says where the agent can find the server's tools." | "When a server returns instructions during initialization, OpenCode adds them to the system prompt" | None found. |
| Amp | `tool_search` and `code_exec` are stated for saved remote MCP tools. A server in a skill stays hidden until the skill loads. | Not stated. | Not stated. | None stated. |

Sources: `https://code.claude.com/docs/en/mcp` (section "Scale with MCP tool search"), `https://www.antigravity.google/docs/mcp`, `https://opencode.ai/docs/mcp-servers/`, `https://ampcode.com/docs/customize/mcp`.

- The Claude Code page also says: "When tool search matches Claude's query against a tool's description, it reads only the part within the shorter limit, so put the words Claude would search for near the start too."
- The Claude Code quotes come from a saved copy of the page. The quotes of the other three harnesses come through a summarising fetch.
- CAROL registers saw in each harness: `~/.carol/agy/mcp_config.json`, `~/.carol/amp/mcp.json:2`, `~/.carol/opencode/opencode.jsonc:17`.

## Principles and Rationale

- **Explicit.** MANIFESTO: "All parameters visible in the function signature". A tool with no description and three parameters with no description hides its contract.
- **SSOT.** saw owns its capabilities. Today the text is in `Source/HELP.md`, in the CAROL.md verb table, and in the hook denial texts (`~/.carol/claude/hooks/saw-gate.mjs`, `SAW_ROWS`). The server declares the text once. The other places cite the server.
- **Encapsulation.** MANIFESTO: "Tell, don't ask". An agent that must ask `--help` before each new verb asks the object how to use it.
- **Lean.** The Claude Code limits set the size: 4,096 characters for instructions, 16,384 characters for a description that tool search loads.

The content contract follows from the loading facts:

| Question | Field | Reason |
|---|---|---|
| What is this server? | `instructions` | It stays in context while the tool is deferred. |
| When does the agent use it, and in place of what? | `instructions`, and the first 4,096 characters of the tool `description` | Tool search reads only that part of the description. |
| How does the agent call it? | Tool `description` and each parameter `description` | They load with the tool. |

Considered and rejected:

1. **Full capability text in CAROL.md.** CAROL.md is 28,684 bytes. Antigravity truncates a rule file over 24,000 bytes. The text would also be a second copy (SSOT).
2. **`--help` stays the only source.** ARCHITECT's words reject it: "agents must need not read --help".
3. **Eager load of the tool.** ARCHITECT's words reject it: "all mcp must be lazy loaded".
4. **All 13 verb guides in the description.** They total 51,197 bytes. The limit is 16,384 characters.

## Scaffold

Current `Source/tools.json:4-6`:

```json
"name": "run",
"title": "Run a saw command",
"inputSchema": {
```

Target structure. The keys are fixed by the MCP schema. The text values are drafts (Open Question 3).

```json
{
  "tools": [
    {
      "name": "run",
      "title": "Run a saw command",
      "description": "<what, when, in place of what: first 4,096 characters>\n<verb table of HELP.md:41-55>\n<write protocol of HELP.md:11-17>",
      "inputSchema": {
        "type": "object",
        "properties": {
          "arguments": { "type": "array", "items": { "type": "string" }, "minItems": 1, "description": "<the saw command line without the word saw: verb first>" },
          "directory": { "type": "string", "description": "<the folder that relative paths start from>" },
          "stdin": { "type": "string", "description": "<the text for write, the JSON array for patch, or the input of a verb with no path>" }
        },
        "required": ["arguments", "directory"],
        "additionalProperties": false
      }
    }
  ]
}
```

Draft `instructions` text. Each sentence comes from `Source/HELP.md:5`, `:11-17`, `:41-55`, and `Source/tools.json`:

```text
saw is the file tool. It searches, reads, counts, sorts, compares and edits text files, and it runs jq filters on JSON and JSONL.
Use saw in place of sed, grep, awk, find, jq, cat, head, tail, cut, wc, sort and diff. Use saw in place of a script that reads or edits a file.
One tool, run. The arguments array is the saw command line without the word saw. The first item is the verb.
Verbs: find, replace, lines, fields, patch, undo, excerpt, json, page, write, count, sort, diff.
An edit verb with no flag prints the diff and writes nothing. Add --apply --expect N to write. undo <tx-id> reverses an applied edit.
```

The `instructions` text reaches the client only after the JAM change of Open Question 1.

## BLESSED Compliance Checklist
- [x] Bounds — the server owns its guidance text; the text ships in the binary.
- [x] Lean — the two size limits bound the text.
- [x] Explicit — each tool and each parameter states its contract.
- [ ] SSOT — open until Open Question 2 names the one source of the text.
- [x] Stateless — the text is constant data.
- [x] Encapsulation — the agent reads the declared contract; it does not ask `--help`.
- [x] Deterministic — the same binary sends the same text.

## Open Questions

1. **Closed (ruling 27 of `jam/PLAN-jam-clean-room-juce.md`).** The server instructions are the member `instructions` of the tools document, beside `tools`. `instructions` joins the family of `description`, so it lives in the document. The constructor of `jam::ModelContextServer` keeps its three arguments. JAM Step 13.1 makes the server send the member.
2. **Which file is the one source of the capability text?** Options: (a) `Source/tools.json` holds it, and `Source/HELP.md` keeps only the command-line guide; (b) `Source/HELP.md` holds it, and the build takes the MCP text from it. ARCHITECT settles it.
3. **The final wording of `instructions`, of the `run` description, and of the three parameter descriptions.** The drafts above are a start. ARCHITECT settles the text.
4. **Which flags of each verb go in the `run` description?** The verb table fits. The 13 verb guides do not. Options: (a) the verb table and the write protocol only; (b) those, and the flags that the CAROL.md table names (`-r`, `--files`, `--max-depth`, `--type`, `--include`, `-r` for a page range). CONDUCTOR proposes, ARCHITECT settles.
5. **Do Antigravity and Amp give server instructions to the model?** Their docs do not say. A run after the JAM change shows it. MACHINIST runs it.

## Handoff Notes

- The same RFC, with the same file name, is at the root of ling, whatdbg, scout and caroline. The JAM dependency of Open Question 1 is common to all five.
- JAM has no RFC for the `instructions` change. ARCHITECT decides whether it gets one.
- Put the words that an agent searches for in the first 4,096 characters of the description. Tool search reads only that part.
- `~/.carol/claude/hooks/saw-gate.mjs:53` (`DISPOSABLE_SCRIPT_GATE`) tells the agent to read `["--help"]` one time. That text is a stopgap. MACHINIST changes it when saw sends its own guidance.
- MACHINIST also cuts the verb table of CAROL.md to a citation after saw sends its own guidance. CAROL.md must go under 24,000 bytes.
- The quotes of Antigravity, OpenCode and Amp came through a summarising fetch. Read the raw pages again before a decision that rests on their exact words.
