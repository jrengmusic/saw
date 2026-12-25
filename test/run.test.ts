import { afterAll, beforeAll, describe, expect, test } from "bun:test";
import { existsSync, mkdirSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import {
    bytesEqual,
    clearUndoStore,
    copyFixture,
    copyTree,
    expandCommandTokens,
    getBlobDir,
    getExpectedBaselineBytes,
    getExpectedFilesDir,
    getNewestTransactionId,
    getUndoDir,
    isolateUndoStore,
    isPlatformApplicable,
    loadCases,
    makeTempDirectory,
    makeTreeReadable,
    normalizeOutput,
    projectDir,
    readBinaryFile,
    runChecks,
    runSetup,
    splitCommand,
    stdinRoot,
    compareTrees,
    type CaseEntry,
    type UndoStoreGuard,
} from "./cases";
import {
    commandHasNonUtf8Byte,
    compareExitCodes,
    discoverMcpServer,
    getMcpMeta,
    getToolCall,
    isValidUtf8Bytes,
    jqReferenceFolder,
    listMcpTools,
    mcpReplyTimeoutMs,
    openMcpSession,
    referenceBinary,
    runCliStep,
    runMcpToolCall,
    runReferenceStep,
    sawBinary,
    type ProcessResult,
} from "./lanes";

const cases = loadCases();
let undoGuard: UndoStoreGuard | null = null;

beforeAll(() => {
    undoGuard = isolateUndoStore();
});

afterAll(() => {
    undoGuard?.restore();
});

function isCaseMcpRepresentable(caseEntry: CaseEntry): boolean {
    for (const step of caseEntry.steps) {
        if (commandHasNonUtf8Byte(step.command) || step.stdin === "{closed}") {
            return false;
        }

        if (step.stdin !== "" && step.stdin !== "{null}") {
            const loaded = readBinaryFile(join(stdinRoot, step.stdin));

            if (loaded !== null && !isValidUtf8Bytes(loaded)) {
                return false;
            }
        }
    }

    return true;
}

function createBuiltPageHomeEnv(): { tempHome: string | null; env: Record<string, string> | undefined } {
    const builtLibPage = join(import.meta.dir, "..", "..", "ling", "Builds", "language", "page", "libpage.dylib");

    if (!existsSync(builtLibPage)) {
        return { tempHome: null, env: undefined };
    }

    const tempHome = makeTempDirectory("saw-libpage-home-");
    const targetDir = join(tempHome, ".config", "ling", "language", "page", "build");
    mkdirSync(targetDir, { recursive: true });
    symlinkSync(builtLibPage, join(targetDir, "libpage.dylib"));

    const pageSourceDir = join(import.meta.dir, "..", "..", "ling", "language", "page");

    for (const sheet of ["ansi.css", "gfx.css"]) {
        const sheetPath = join(pageSourceDir, sheet);

        if (existsSync(sheetPath)) {
            symlinkSync(sheetPath, join(targetDir, sheet));
        }
    }

    const realBatConfig = join(process.env.HOME ?? "", ".config", "bat");

    if (existsSync(realBatConfig)) {
        symlinkSync(realBatConfig, join(tempHome, ".config", "bat"));
    }

    return { tempHome, env: { ...process.env, HOME: tempHome } as Record<string, string> };
}

async function executeCaseOnLane(caseEntry: CaseEntry, isMcpLane: boolean): Promise<void> {
    const tempRoot = makeTempDirectory();

    try {
        const initialFixture = caseEntry.steps[0]!.fixture;
        copyFixture(initialFixture, tempRoot);

        for (let stepIdx = 0; stepIdx < caseEntry.steps.length; stepIdx++) {
            const step = caseEntry.steps[stepIdx]!;
            const stepNumber = stepIdx + 1;

            if (stepIdx > 0 && step.fixture !== "" && step.fixture !== initialFixture) {
                copyFixture(step.fixture, tempRoot);
            }

            runSetup(tempRoot, step.setup);

            let stdinBytes: Uint8Array | null = new Uint8Array(0);

            if (step.stdin === "{null}") {
                stdinBytes = null;
            } else if (step.stdin !== "" && step.stdin !== "{closed}") {
                const loaded = readBinaryFile(join(stdinRoot, step.stdin));

                if (loaded === null) {
                    throw new Error(`missing stdin file: ${step.stdin}`);
                }

                stdinBytes = loaded;
            }

            const newestTx = getNewestTransactionId();
            const promises: Array<Promise<ProcessResult>> = [];

            for (let procIdx = 1; procIdx <= step.parallel; procIdx++) {
                const commandText = expandCommandTokens(step.command, procIdx, newestTx);
                const sawArgs = splitCommand(commandText);

                if (isMcpLane) {
                    promises.push(runMcpToolCall(sawArgs, stdinBytes, tempRoot));
                } else if (caseEntry.name.startsWith("page-rendered-")) {
                    const pageEnv = createBuiltPageHomeEnv();

                    promises.push(
                        runCliStep(sawArgs, stdinBytes, tempRoot, sawBinary, step.stdin === "{closed}", pageEnv.env).finally(() => {
                            if (pageEnv.tempHome !== null) {
                                rmSync(pageEnv.tempHome, { recursive: true, force: true });
                            }
                        }),
                    );
                } else {
                    promises.push(runCliStep(sawArgs, stdinBytes, tempRoot, sawBinary, step.stdin === "{closed}"));
                }
            }

            const results = await Promise.all(promises);
            const exitCheck = compareExitCodes(step, stepNumber, results);

            if (!exitCheck.ok) {
                throw new Error(exitCheck.reason ?? "exit mismatch");
            }

            const checkResult = runChecks(stepNumber, step.check, tempRoot);

            if (!checkResult.ok) {
                throw new Error(checkResult.reason ?? "check failed");
            }

            if (step.parallel > 1) {
                continue;
            }

            const firstResult = results[0]!;

            if (step.reference === "") {
                const expected = getExpectedBaselineBytes(caseEntry.name, stepNumber);
                const actualStdout = normalizeOutput(firstResult.stdout, tempRoot);
                const actualStderr = normalizeOutput(firstResult.stderr, tempRoot);

                if (!bytesEqual(actualStdout, expected.stdout)) {
                    throw new Error(
                        `step ${stepNumber} stdout mismatch\nexpected: ${Buffer.from(expected.stdout).toString("utf8")}\nactual: ${Buffer.from(actualStdout).toString("utf8")}`,
                    );
                }

                if (!bytesEqual(actualStderr, expected.stderr)) {
                    throw new Error(
                        `step ${stepNumber} stderr mismatch\nexpected: ${Buffer.from(expected.stderr).toString("utf8")}\nactual: ${Buffer.from(actualStderr).toString("utf8")}`,
                    );
                }
            } else {
                const refCheck = await runReferenceStep(step, stepNumber, initialFixture, stdinBytes, tempRoot, firstResult);

                if (!refCheck.ok) {
                    throw new Error(refCheck.reason ?? "reference mismatch");
                }
            }
        }

        makeTreeReadable(tempRoot);
        const lastStep = caseEntry.steps[caseEntry.steps.length - 1]!;

        if (lastStep.reference === "") {
            const treeCheck = compareTrees(tempRoot, getExpectedFilesDir(caseEntry.name, initialFixture));

            if (!treeCheck.ok) {
                throw new Error(treeCheck.reason ?? "tree mismatch");
            }
        }
    } finally {
        makeTreeReadable(tempRoot);
        rmSync(tempRoot, { recursive: true, force: true });
    }
}

describe("CLI conformance cases", () => {
    for (const caseEntry of cases) {
        if (isPlatformApplicable(caseEntry.steps[0]!.platform, false)) {
            test(caseEntry.name, async () => {
                await executeCaseOnLane(caseEntry, false);
            });
        } else {
            test.skip(caseEntry.name, () => {});
        }
    }
});

describe("MCP conformance cases", () => {
    beforeAll(() => {
        clearUndoStore();
    });

    for (const caseEntry of cases) {
        const shouldSkip = !isPlatformApplicable(caseEntry.steps[0]!.platform, true) || !isCaseMcpRepresentable(caseEntry);
        test.skipIf(shouldSkip)(caseEntry.name, async () => {
            await executeCaseOnLane(caseEntry, true);
        });
    }
});

function extractTxId(output: Uint8Array): string {
    const text = Buffer.from(output).toString("utf8");
    const match = /\(tx: (\d{8}T\d{6}-[0-9a-f]{6})\)/.exec(text);

    if (!match) {
        throw new Error(`missing tx-id in output: ${text}`);
    }

    return match[1]!;
}

describe("Engine defect and migration verifications", () => {
    beforeAll(() => {
        clearUndoStore();
    });

    test("D1 undo round-trip for write, replace, lines, patch, and write --append", async () => {
        const tempRoot = makeTempDirectory("saw-d1-");

        try {
            const targetPath = join(tempRoot, "sample.txt");
            const v0 = Buffer.from("alpha\nbeta\ngamma\n", "utf8");
            writeFileSync(targetPath, v0);

            const rReplace = await runCliStep(["replace", "beta", "BETA", targetPath, "--apply", "--expect", "1"], null, tempRoot);
            expect(rReplace.code).toBe(0);
            const txReplace = extractTxId(rReplace.stdout);
            const v1 = readBinaryFile(targetPath)!;

            const rLines = await runCliStep(["lines", "3", "--replace", "GAMMA", targetPath, "--apply", "--expect", "1"], null, tempRoot);
            expect(rLines.code).toBe(0);
            const txLines = extractTxId(rLines.stdout);
            const v2 = readBinaryFile(targetPath)!;

            const patchJson = JSON.stringify([{ file: targetPath, line: 1, startCol: 0, endCol: 5, text: "ALPHA" }]);
            const rPatch = await runCliStep(["patch", "--apply", "--expect", "1"], Buffer.from(patchJson, "utf8"), tempRoot);
            expect(rPatch.code).toBe(0);
            const txPatch = extractTxId(rPatch.stdout);
            const v3 = readBinaryFile(targetPath)!;

            const rAppend = await runCliStep(["write", targetPath, "--append", "--apply", "--expect", "1"], Buffer.from("delta\n", "utf8"), tempRoot);
            expect(rAppend.code).toBe(0);
            const txAppend = extractTxId(rAppend.stdout);
            const v4 = readBinaryFile(targetPath)!;

            const rWrite = await runCliStep(["write", targetPath, "--apply", "--expect", "1"], Buffer.from("replaced\n", "utf8"), tempRoot);
            expect(rWrite.code).toBe(0);
            const txWrite = extractTxId(rWrite.stdout);

            const listRes = await runCliStep(["undo", "--list"], null, tempRoot);
            expect(listRes.code).toBe(0);
            expect(Buffer.from(listRes.stderr).toString("utf8")).not.toContain("corrupt transaction");

            for (const [txId, expectedBytes] of [
                [txWrite, v4],
                [txAppend, v3],
                [txPatch, v2],
                [txLines, v1],
                [txReplace, v0],
            ] as Array<[string, Uint8Array]>) {
                const preview = await runCliStep(["undo", txId], null, tempRoot);
                expect(preview.code).toBe(0);
                const applied = await runCliStep(["undo", txId, "--apply"], null, tempRoot);
                expect(applied.code).toBe(0);
                expect(bytesEqual(readBinaryFile(targetPath)!, expectedBytes)).toBe(true);
            }
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    const backupDir = process.env.SAW_UNDO_BACKUP_DIR;
    test.skipIf(!backupDir || !existsSync(backupDir))("D1 undo --list accepts backed-up live store", async () => {
        const tempRoot = makeTempDirectory("saw-d1-backup-");

        try {
            const srcUndo = join(backupDir!, "undo");
            const srcBlobs = join(backupDir!, "blobs");

            if (existsSync(srcUndo)) {
                mkdirSync(getUndoDir(), { recursive: true });
                copyTree(srcUndo, getUndoDir());
            }

            if (existsSync(srcBlobs)) {
                mkdirSync(getBlobDir(), { recursive: true });
                copyTree(srcBlobs, getBlobDir());
            }

            const listRes = await runCliStep(["undo", "--list"], null, tempRoot);
            expect(listRes.code).toBe(0);
            expect(Buffer.from(listRes.stderr).toString("utf8")).not.toContain("corrupt transaction");
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test.skipIf(!existsSync(referenceBinary) || referenceBinary === sawBinary)("D1 cross-binary undo: reference -> candidate", async () => {
        const tempRoot = makeTempDirectory("saw-d1-xref-");

        try {
            const targetPath = join(tempRoot, "cross.txt");
            const original = Buffer.from("one\ntwo\n", "utf8");
            writeFileSync(targetPath, original);

            const refWrite = await runCliStep(
                ["replace", "one", "ONE", targetPath, "--apply", "--expect", "1"],
                null,
                tempRoot,
                referenceBinary,
            );
            expect(refWrite.code).toBe(0);
            const refTxId = extractTxId(refWrite.stdout);

            const refPreview = await runCliStep(["undo", refTxId], null, tempRoot, sawBinary);
            expect(refPreview.code).toBe(0);
            const refApplied = await runCliStep(["undo", refTxId, "--apply"], null, tempRoot, sawBinary);
            expect(refApplied.code).toBe(0);
            expect(bytesEqual(readBinaryFile(targetPath)!, original)).toBe(true);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test("D2 diff distinguishes LF vs CRLF and preserves CR bytes", async () => {
        const tempRoot = makeTempDirectory("saw-d2-");

        try {
            const lfPath = join(tempRoot, "lf.txt");
            const crlfPath = join(tempRoot, "crlf.txt");
            const crlfCopyPath = join(tempRoot, "crlf2.txt");
            const mixedPath = join(tempRoot, "mixed.txt");
            writeFileSync(lfPath, "one\ntwo\nthree\n");
            writeFileSync(crlfPath, "one\r\ntwo\r\nthree\r\n");
            writeFileSync(crlfCopyPath, "one\r\ntwo\r\nthree\r\n");
            writeFileSync(mixedPath, "one\r\ntwo\nthree\r\n");

            const sameCrlf = await runCliStep(["diff", crlfPath, crlfCopyPath], null, tempRoot);
            expect(sameCrlf.code).toBe(0);

            const cmpProc = Bun.spawnSync(["cmp", "-s", lfPath, crlfPath]);
            expect(cmpProc.exitCode).toBe(1);

            const sawDiff = await runCliStep(["diff", lfPath, crlfPath], null, tempRoot);
            const sawDiffQ = await runCliStep(["diff", "-q", lfPath, crlfPath], null, tempRoot);
            expect(sawDiff.code).toBe(1);
            expect(sawDiffQ.code).toBe(1);
            expect(Buffer.from(sawDiff.stdout).includes(0x0d)).toBe(true);

            const sysDiff = Bun.spawnSync(["diff", "-u", lfPath, crlfPath]);
            expect(sysDiff.exitCode).toBe(1);
            const normalizedSysDiffText = Buffer.from(sysDiff.stdout)
                .toString("latin1")
                .replace(/^(--- [^\t\n]+)\t[^\n]*\n(\+\+\+ [^\t\n]+)\t[^\n]*/m, "$1\n$2");
            expect(bytesEqual(sawDiff.stdout, Buffer.from(normalizedSysDiffText, "latin1"))).toBe(true);

            const mixedDiff = await runCliStep(["diff", lfPath, mixedPath], null, tempRoot);
            expect(mixedDiff.code).toBe(1);
            expect(Buffer.from(mixedDiff.stdout).includes(0x0d)).toBe(true);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test("D3 lines multi-file read prefixes paths and terminates previous file", async () => {
        const tempRoot = makeTempDirectory("saw-d3-");

        try {
            writeFileSync(join(tempRoot, "notrail.txt"), "first\nlast");
            writeFileSync(join(tempRoot, "utf8.txt"), "alpha\nbeta\n");

            const plain = await runCliStep(["lines", "1:", "notrail.txt", "utf8.txt"], null, tempRoot);
            expect(plain.code).toBe(0);
            expect(Buffer.from(plain.stdout).toString("utf8")).toBe(
                "notrail.txt:first\nnotrail.txt:last\nutf8.txt:alpha\nutf8.txt:beta\n",
            );

            const numbered = await runCliStep(["lines", "1:", "-n", "notrail.txt", "utf8.txt"], null, tempRoot);
            expect(numbered.code).toBe(0);
            expect(Buffer.from(numbered.stdout).toString("utf8")).toBe(
                "notrail.txt:1\tfirst\nnotrail.txt:2\tlast\nutf8.txt:1\talpha\nutf8.txt:2\tbeta\n",
            );

            const hashed = await runCliStep(["lines", "1:", "--hash", "notrail.txt", "utf8.txt"], null, tempRoot);
            expect(hashed.code).toBe(0);
            const hashedLines = Buffer.from(hashed.stdout).toString("utf8").trimEnd().split("\n");
            expect(hashedLines.length).toBe(4);
            expect(hashedLines[0]).toMatch(/^notrail\.txt:1:[0-9a-f]{4}\|first$/);
            expect(hashedLines[1]).toMatch(/^notrail\.txt:2:[0-9a-f]{4}\|last$/);
            expect(hashedLines[2]).toMatch(/^utf8\.txt:1:[0-9a-f]{4}\|alpha$/);
            expect(hashedLines[3]).toMatch(/^utf8\.txt:2:[0-9a-f]{4}\|beta$/);

            const single = await runCliStep(["lines", "1:", "notrail.txt"], null, tempRoot);
            expect(single.code).toBe(0);
            expect(Buffer.from(single.stdout).toString("utf8")).toBe("first\nlast");
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test("D4 global --help parity on CLI and MCP", async () => {
        const tempRoot = makeTempDirectory("saw-d4-");

        try {
            const cliHelp = await runCliStep(["--help"], null, tempRoot);
            expect(cliHelp.code).toBe(0);
            const cliText = Buffer.from(cliHelp.stdout).toString("utf8");
            expect(cliText).toContain("saw write <path> [--append] [--apply --expect 1]");
            expect(cliText.toLowerCase()).toContain("binary bytes");

            const mcpHelp = await runMcpToolCall(["--help"], null, tempRoot);
            expect(mcpHelp.code).toBe(0);
            const mcpText = Buffer.from(mcpHelp.stdout).toString("utf8");
            expect(mcpText).toContain("saw write <path> [--append] [--apply --expect 1]");
            expect(mcpText.toLowerCase()).toContain("binary bytes");
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test("Time::toISO8601 local time mtime format in find --files --json", async () => {
        const tempRoot = makeTempDirectory("saw-mtime-");

        try {
            writeFileSync(join(tempRoot, "item.txt"), "hello\n");
            const res = await runCliStep(["find", "--files", "--json", tempRoot], null, tempRoot);
            expect(res.code).toBe(0);
            const text = Buffer.from(res.stdout).toString("utf8").trim();
            const parsed = JSON.parse(text.split("\n")[0]!) as { mtime?: string };
            expect(parsed.mtime).toMatch(/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}(Z|[+-]\d{2}:\d{2})$/);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });

    test("jam_git loose, packed ofs-delta, and alternates support in page --diff", async () => {
        const repoRoot = makeTempDirectory("saw-git-");
        const altRepoRoot = makeTempDirectory("saw-git-alt-");

        try {
            const gitEnv = {
                ...process.env,
                GIT_AUTHOR_NAME: "Test",
                GIT_AUTHOR_EMAIL: "test@example.com",
                GIT_COMMITTER_NAME: "Test",
                GIT_COMMITTER_EMAIL: "test@example.com",
            };
            const runGit = (cwd: string, args: string[]) => {
                const res = Bun.spawnSync(["git", ...args], { cwd, env: gitEnv });

                if (res.exitCode !== 0) {
                    throw new Error(`git ${args.join(" ")} failed: ${Buffer.from(res.stderr).toString("utf8")}`);
                }
            };

            runGit(repoRoot, ["init"]);
            const filePath = join(repoRoot, "tracked.txt");
            const baseLines = Array.from({ length: 40 }, (_, i) => `line ${i + 1}`).join("\n") + "\n";
            writeFileSync(filePath, baseLines);
            runGit(repoRoot, ["add", "tracked.txt"]);
            runGit(repoRoot, ["commit", "-m", "base"]);
            writeFileSync(filePath, baseLines.replace("line 20\n", "line TWENTY\n"));
            runGit(repoRoot, ["add", "tracked.txt"]);
            runGit(repoRoot, ["commit", "-m", "second"]);
            writeFileSync(filePath, baseLines.replace("line 20\n", "line WORKING\n"));

            const looseRes = await runCliStep(["page", "--diff", "tracked.txt"], null, repoRoot);
            expect(looseRes.code).toBe(0);
            const looseOut = Buffer.from(looseRes.stdout).toString("utf8");

            runGit(repoRoot, ["gc", "--aggressive", "--prune=now"]);
            const packedRes = await runCliStep(["page", "--diff", "tracked.txt"], null, repoRoot);
            expect(packedRes.code).toBe(0);
            const packedOut = Buffer.from(packedRes.stdout).toString("utf8");
            expect(packedOut).toBe(looseOut);

            runGit(altRepoRoot, ["init"]);
            writeFileSync(join(altRepoRoot, ".git", "objects", "info", "alternates"), `${join(repoRoot, ".git", "objects")}\n`);
            const headCommit = Buffer.from(
                Bun.spawnSync(["git", "rev-parse", "HEAD"], { cwd: repoRoot }).stdout,
            ).toString("utf8").trim();
            runGit(altRepoRoot, ["update-ref", "HEAD", headCommit]);
            runGit(altRepoRoot, ["reset", "--hard", "HEAD"]);
            writeFileSync(join(altRepoRoot, "tracked.txt"), baseLines.replace("line 20\n", "line WORKING\n"));

            const altRes = await runCliStep(["page", "--diff", "tracked.txt"], null, altRepoRoot);
            expect(altRes.code).toBe(0);
            expect(Buffer.from(altRes.stdout).toString("utf8")).toBe(looseOut);
        } finally {
            rmSync(repoRoot, { recursive: true, force: true });
            rmSync(altRepoRoot, { recursive: true, force: true });
        }
    });

    test("libpage rendered mode emits ANSI escape sequences", async () => {
        const pageEnv = createBuiltPageHomeEnv();

        try {
            const res = await runCliStep(
                ["page", "SPEC.md", "-r", "1:5", "--color=always", "--style=header-filename,header-filesize"],
                null,
                projectDir,
                sawBinary,
                false,
                pageEnv.env,
            );
            expect(res.code).toBe(0);
            const stdout = Buffer.from(res.stdout).toString("utf8");
            expect(stdout).toContain("\x1b[");
            expect(stdout).toContain("SPEC.md");
            expect(stdout).toMatch(/\b(KB|bytes|B)\b/);
        } finally {
            if (pageEnv.tempHome !== null) {
                rmSync(pageEnv.tempHome, { recursive: true, force: true });
            }
        }
    });

    test("slim macOS binary linkage excludes AppKit/Foundation/CFNetwork/CoreGraphics", async () => {
        if (process.platform !== "darwin") {
            return;
        }

        const proc = Bun.spawnSync(["otool", "-L", sawBinary]);
        expect(proc.exitCode).toBe(0);
        const linked = Buffer.from(proc.stdout).toString("utf8");

        for (const forbidden of ["/Foundation.framework/", "/CFNetwork.framework/", "/AppKit.framework/", "/CoreGraphics.framework/"]) {
            expect(linked).not.toContain(forbidden);
        }
    });

    test("MCP declared instructions and run tool description", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-meta-");

        try {
            const discover = await discoverMcpServer(tempRoot);
            const discoverResult = discover.result as Record<string, unknown>;
            const instructions = discoverResult.instructions;
            expect(typeof instructions).toBe("string");
            expect((instructions as string).length).toBeGreaterThan(0);
            expect((instructions as string).length).toBeLessThanOrEqual(4096);

            const listed = await listMcpTools(tempRoot);
            const listResult = listed.result as Record<string, unknown>;
            const tools = listResult.tools as Array<Record<string, unknown>>;
            const runTool = tools.find((t) => t.name === "run");
            expect(runTool).toBeDefined();

            const description = runTool!.description as string;
            expect(typeof description).toBe("string");
            expect(description.length).toBeGreaterThan(0);
            expect(description.length).toBeLessThanOrEqual(16384);

            const head = description.slice(0, 4096);

            for (const term of ["jq", "JSONL", "regex", "replace", "line range", "block patch", "append", "files", "metadata", "diff", "undo", "count", "sort", "excerpt"]) {
                expect(head).toContain(term);
            }

            const schema = runTool!.inputSchema as { properties: Record<string, { description?: string }> };
            expect(schema.properties.arguments?.description?.length ?? 0).toBeGreaterThan(0);
            expect(schema.properties.directory?.description?.length ?? 0).toBeGreaterThan(0);
            expect(schema.properties.stdin?.description?.length ?? 0).toBeGreaterThan(0);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    });
});

describe("MCP call queue and reply limit", () => {
    const slowFilters = [
        "reduce range (100000000) as $i (0; .)",
        "[range (1000000000)] | length",
        "[path (.[range (1000000000)])] | length",
        "null | .[500000000] = 1 | length",
        "\"x\" * 2000000000 | length",
        "[range (100000)] - [range (100000)] | length",
        "[range(100000)] | contains([range(100000)] | reverse)",
        "[range(100000) | 0] | indices([range(50000) | 0] + [1])",
        "null | setpath([536870911]; 1) | length",
        "fromstream([[536870911], 1], [[536870911]]) | length",
    ];
    const replyLimitBytes = 1024 * 1024;
    const replyLineLimitBytes = 16 * 1024 * 1024;
    const largeBytes = 2 * 1024 * 1024;
    const limitTrailer =
        /saw: output limit — (\d+) line\(s\) printed, (\d+) line\(s\) omitted\. One reply holds at most 1048576 bytes\.\n$/;

    async function readMessage(session: ReturnType<typeof openMcpSession>) {
        const line = await session.readReply();

        if (line === null) {
            throw new Error("server closed its output");
        }

        const message = JSON.parse(line) as {
            id: number;
            result: { structuredContent: { status: string; output: string } };
        };

        return { bytes: Buffer.byteLength(line), id: message.id, structured: message.result.structuredContent };
    }

    function getCancel(requestId: number): Record<string, unknown> {
        return { jsonrpc: "2.0", method: "notifications/cancelled", params: { requestId } };
    }

    for (const filter of slowFilters) {
        test(`cancel of a running call: ${filter}`, async () => {
            const tempRoot = makeTempDirectory("saw-mcp-cancel-");

            try {
                writeFileSync(join(tempRoot, "a.txt"), "one\n");
                const session = openMcpSession(tempRoot);
                await session.send(getToolCall(1, ["json", "-n", filter], tempRoot));
                await session.send({ jsonrpc: "2.0", id: 2, method: "server/discover", params: { _meta: getMcpMeta() } });
                expect((await readMessage(session)).id).toBe(2);

                await Bun.sleep(200);
                await session.send(getCancel(1));
                await session.send(getToolCall(3, ["count", "a.txt"], tempRoot));
                const counted = await readMessage(session);
                expect(counted.id).toBe(3);
                expect(counted.structured.status).toBe("ok");

                const closed = await session.close();
                expect(closed.replies).toEqual([]);
                expect(closed.code).toBe(0);
            } finally {
                rmSync(tempRoot, { recursive: true, force: true });
            }
        }, mcpReplyTimeoutMs);
    }

    test("cancel of a waiting call", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-waiting-");

        try {
            writeFileSync(join(tempRoot, "a.txt"), "one\n");
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["json", "-n", slowFilters[0]!], tempRoot));
            await session.send(getToolCall(2, ["count", "a.txt"], tempRoot));
            await session.send(getCancel(2));
            await session.send(getCancel(1));
            await session.send(getToolCall(3, ["count", "a.txt"], tempRoot));
            expect((await readMessage(session)).id).toBe(3);

            const closed = await session.close();
            expect(closed.replies).toEqual([]);
            expect(closed.code).toBe(0);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("request id again after a cancel", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-id-again-");

        try {
            writeFileSync(join(tempRoot, "a.txt"), "one\n");
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["json", "-n", slowFilters[0]!], tempRoot));
            await session.send({ jsonrpc: "2.0", id: 2, method: "server/discover", params: { _meta: getMcpMeta() } });
            expect((await readMessage(session)).id).toBe(2);

            await Bun.sleep(200);
            await session.send(getCancel(1));
            await session.send(getToolCall(1, ["count", "a.txt"], tempRoot));
            const counted = await readMessage(session);
            expect(counted.id).toBe(1);
            expect(counted.structured.status).toBe("ok");
            expect(counted.structured.output).toContain("a.txt");

            const closed = await session.close();
            expect(closed.replies).toEqual([]);
            expect(closed.code).toBe(0);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("write behind a read of the same file", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-write-behind-");

        try {
            const largePath = join(tempRoot, "large.txt");
            const line = `${"x".repeat(63)}\n`;
            const numLines = largeBytes / line.length;
            writeFileSync(largePath, `${line.repeat(numLines)}target\n`);
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["page", "--no-limit", "large.txt"], tempRoot));
            await session.send(getToolCall(2, ["replace", "target", "changed", "large.txt", "--apply", "--expect", "1"], tempRoot));

            let reply = await readMessage(session);
            expect(reply.id).toBe(1);

            reply = await readMessage(session);
            expect(reply.id).toBe(2);
            expect(reply.structured.status).toBe("ok");

            await session.close();
            expect(bytesEqual(readBinaryFile(largePath)!, Buffer.from(`${line.repeat(numLines)}changed\n`, "utf8"))).toBe(true);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("reply trailer starts on its own line", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-trailer-");

        try {
            writeFileSync(join(tempRoot, "short.txt"), "abc");
            writeFileSync(join(tempRoot, "long.txt"), `${"x".repeat(largeBytes - 1)}\n`);
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["page", "--no-limit", "short.txt", "long.txt"], tempRoot));
            const reply = await readMessage(session);
            await session.close();

            expect(reply.structured.output).toBe(
                "abc\nsaw: output limit — 1 line(s) printed, 1 line(s) omitted. One reply holds at most 1048576 bytes.\n",
            );
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("close of stdin behind a running call", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-close-");

        try {
            writeFileSync(join(tempRoot, "a.txt"), "one\n");
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["json", "-n", slowFilters[0]!], tempRoot));
            await session.send(getToolCall(2, ["count", "a.txt"], tempRoot));

            const closed = await session.close();
            expect(closed.code).toBe(0);
            expect(closed.signal).toBe(0);
            expect(closed.replies).toEqual([]);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("two calls with the same request id", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-same-id-");

        try {
            writeFileSync(join(tempRoot, "a.txt"), "one\n");
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["count", "a.txt"], tempRoot));
            await session.send(getToolCall(1, ["count", "a.txt"], tempRoot));
            await session.send(getToolCall(2, ["count", "a.txt"], tempRoot));

            let reply = await readMessage(session);

            while (reply.id !== 2) {
                reply = await readMessage(session);
            }

            const closed = await session.close();
            expect(closed.code).toBe(0);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("calls keep their order", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-order-");

        try {
            writeFileSync(join(tempRoot, "a.txt"), "one\n");
            const session = openMcpSession(tempRoot);
            const ids = [1, 2, 3, 4, 5];

            for (const id of ids) {
                await session.send(getToolCall(id, ["count", "a.txt"], tempRoot));
            }

            const replied: number[] = [];

            while (replied.length < ids.length) {
                replied.push((await readMessage(session)).id);
            }

            expect(replied).toEqual(ids);
            await session.close();
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("reply limit cuts at a line end and states the omitted lines", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-limit-");

        try {
            const line = `${"x".repeat(63)}\n`;
            const numLines = largeBytes / line.length;
            writeFileSync(join(tempRoot, "large.txt"), line.repeat(numLines));
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["page", "--no-limit", "large.txt"], tempRoot));
            const reply = await readMessage(session);
            await session.close();

            expect(reply.bytes).toBeLessThan(replyLineLimitBytes);

            const trailer = limitTrailer.exec(reply.structured.output);
            expect(trailer).not.toBeNull();
            expect(Buffer.byteLength(reply.structured.output.slice(0, trailer!.index))).toBeLessThanOrEqual(replyLimitBytes);
            expect(Number(trailer![1]) + Number(trailer![2])).toBe(numLines);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("reply limit omits a line that is longer than the limit", async () => {
        const tempRoot = makeTempDirectory("saw-mcp-long-line-");

        try {
            writeFileSync(join(tempRoot, "long.txt"), `${"x".repeat(largeBytes - 1)}\n`);
            const session = openMcpSession(tempRoot);
            await session.send(getToolCall(1, ["page", "--no-limit", "long.txt"], tempRoot));
            const reply = await readMessage(session);
            await session.close();

            expect(reply.structured.output).toBe(
                "saw: output limit — 0 line(s) printed, 1 line(s) omitted. One reply holds at most 1048576 bytes.\n",
            );
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);

    test("reply limit does not apply on the command line", async () => {
        const tempRoot = makeTempDirectory("saw-cli-no-limit-");

        try {
            const largePath = join(tempRoot, "large.txt");
            writeFileSync(largePath, `${"x".repeat(63)}\n`.repeat(largeBytes / 64));

            const result = await runCliStep(["page", "--no-limit", "large.txt"], null, tempRoot);
            expect(result.code).toBe(0);
            expect(bytesEqual(result.stdout, readBinaryFile(largePath)!)).toBe(true);
        } finally {
            rmSync(tempRoot, { recursive: true, force: true });
        }
    }, mcpReplyTimeoutMs);
});

for (const file of ["jq.test", "man.test", "manonig.test", "onig.test", "base64.test", "uri.test", "optional.test"]) {
    const filePath = join(jqReferenceFolder, file);

    test.skipIf(!existsSync(filePath))(`jq reference ${file}`, async () => {
        const result = await runCliStep(
            ["json", "-L", join(jqReferenceFolder, "modules"), "--run-tests", filePath],
            null,
            jqReferenceFolder,
            sawBinary,
            false,
            { ...process.env, PAGER: "less" } as Record<string, string>,
        );
        expect(result.code, Buffer.from(result.stdout).toString("utf8")).toBe(0);
    }, 60000);
}
