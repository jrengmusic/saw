import {
    chmodSync,
    copyFileSync,
    existsSync,
    linkSync,
    lstatSync,
    mkdirSync,
    mkdtempSync,
    readdirSync,
    readFileSync,
    readlinkSync,
    realpathSync,
    renameSync,
    rmSync,
    statSync,
    symlinkSync,
    unlinkSync,
} from "node:fs";
import { homedir, tmpdir } from "node:os";
import { join, resolve } from "node:path";

export const testDir = import.meta.dir;
export const projectDir = resolve(testDir, "..");
export const casesPath = join(testDir, "cases.md");
export const fixtureRoot = join(testDir, "fixture");
export const stdinRoot = join(testDir, "stdin");
export const baselineRoot = join(testDir, "baseline");

const directoryMode = 0o755;
const permissionBits = 0o777;
const recordSuffix = ".json";
const expectedHeaders = [
    "name",
    "fixture",
    "command",
    "stdin",
    "exit",
    "reference",
    "compare",
    "setup",
    "check",
    "parallel",
    "platform",
] as const;

export interface CaseStep {
    fixture: string;
    command: string;
    stdin: string;
    exit: number;
    reference: string;
    compare: string;
    setup: string;
    check: string;
    parallel: number;
    platform: string;
}

export interface CaseEntry {
    name: string;
    steps: CaseStep[];
}

export interface UndoStoreGuard {
    restore: () => void;
}

export function getAppDataSawDir(): string {
    if (process.platform === "win32") {
        return join(process.env.APPDATA ?? "", "saw");
    }

    return join(process.env.HOME ?? homedir(), "Library", "Application Support", "saw");
}

export function getUndoDir(): string {
    return join(getAppDataSawDir(), "undo");
}

export function getPendingDir(): string {
    return join(getAppDataSawDir(), "pending");
}

export function getBlobDir(): string {
    return join(getAppDataSawDir(), "blobs");
}

export function clearUndoStore(): void {
    for (const folderPath of [getUndoDir(), getPendingDir(), getBlobDir()]) {
        if (existsSync(folderPath)) {
            rmSync(folderPath, { recursive: true, force: true });
        }
    }
}

export function isolateUndoStore(): UndoStoreGuard {
    const folders = [getUndoDir(), getPendingDir(), getBlobDir()];
    const saved: Array<string | null> = folders.map((folderPath) => {
        const savedPath = `${folderPath}-runner-${process.pid}`;

        if (existsSync(folderPath)) {
            renameSync(folderPath, savedPath);
            return savedPath;
        }

        return null;
    });

    let restored = false;

    return {
        restore: () => {
            if (restored) {
                return;
            }

            restored = true;

            for (let index = 0; index < folders.length; index++) {
                const folderPath = folders[index]!;
                const savedPath = saved[index];

                if (existsSync(folderPath)) {
                    rmSync(folderPath, { recursive: true, force: true });
                }

                if (savedPath !== null && savedPath !== undefined) {
                    renameSync(savedPath, folderPath);
                }
            }
        },
    };
}

export function readBinaryFile(path: string): Uint8Array | null {
    if (!existsSync(path)) {
        return null;
    }

    return new Uint8Array(readFileSync(path));
}

export function readFileOrEmpty(path: string): Uint8Array {
    return readBinaryFile(path) ?? new Uint8Array(0);
}

export function bytesEqual(left: Uint8Array, right: Uint8Array): boolean {
    if (left.byteLength !== right.byteLength) {
        return false;
    }

    for (let index = 0; index < left.byteLength; index++) {
        if (left[index] !== right[index]) {
            return false;
        }
    }

    return true;
}

export function makeTempDirectory(prefix = "saw-test-"): string {
    const created = mkdtempSync(join(tmpdir(), prefix));
    return realpathSync(created);
}

export function copyFilePreservingMode(srcPath: string, dstPath: string): void {
    if (existsSync(dstPath) || tryLstat(dstPath)?.isSymbolicLink()) {
        const dstStat = tryLstat(dstPath);

        if (dstStat?.isSymbolicLink()) {
            unlinkSync(dstPath);
        }
    }

    copyFileSync(srcPath, dstPath);
    const srcStat = lstatSync(srcPath);
    chmodSync(dstPath, srcStat.mode & 0o7777);
}

function tryLstat(path: string) {
    try {
        return lstatSync(path);
    } catch {
        return null;
    }
}

function copySymlink(srcPath: string, dstPath: string): void {
    if (tryLstat(dstPath) !== null) {
        unlinkSync(dstPath);
    }

    const target = readlinkSync(srcPath);
    symlinkSync(target, dstPath);
}

export function copyTree(sourceDir: string, targetDir: string): void {
    if (!existsSync(targetDir)) {
        mkdirSync(targetDir, { mode: directoryMode, recursive: true });
    }

    for (const entry of readdirSync(sourceDir, { withFileTypes: true })) {
        const srcPath = join(sourceDir, entry.name);
        const dstPath = join(targetDir, entry.name);
        const stat = lstatSync(srcPath);

        if (stat.isDirectory()) {
            copyTree(srcPath, dstPath);
        } else if (stat.isSymbolicLink()) {
            copySymlink(srcPath, dstPath);
        } else if (stat.isFile()) {
            copyFilePreservingMode(srcPath, dstPath);
        }
    }
}

export function copyFixture(fixtureName: string, targetDir: string): void {
    if (fixtureName !== "") {
        const fixtureDir = join(fixtureRoot, fixtureName);

        if (!existsSync(fixtureDir)) {
            throw new Error(`missing fixture: ${fixtureDir}`);
        }

        copyTree(fixtureDir, targetDir);
    }
}

interface TreeEntry {
    path: string;
    type: "file" | "link";
}

function listRelativeEntries(rootDir: string): TreeEntry[] {
    const entries: TreeEntry[] = [];
    const pending: Array<{ dir: string; prefix: string }> = [{ dir: rootDir, prefix: "" }];

    while (pending.length > 0) {
        const current = pending.pop()!;

        for (const name of readdirSync(current.dir)) {
            const fullPath = join(current.dir, name);
            const relativePath = current.prefix === "" ? name : `${current.prefix}/${name}`;
            const stat = lstatSync(fullPath);

            if (stat.isDirectory()) {
                pending.push({ dir: fullPath, prefix: relativePath });
            } else if (stat.isSymbolicLink()) {
                entries.push({ path: relativePath, type: "link" });
            } else if (stat.isFile()) {
                entries.push({ path: relativePath, type: "file" });
            }
        }
    }

    entries.sort((left, right) => (left.path < right.path ? -1 : left.path > right.path ? 1 : 0));
    return entries;
}

export function compareTrees(
    actualRoot: string,
    expectedRoot: string | null,
): { ok: boolean; reason: string | null } {
    const actualEntries = listRelativeEntries(actualRoot);
    const expectedEntries = expectedRoot !== null ? listRelativeEntries(expectedRoot) : [];
    const sharedCount = Math.min(actualEntries.length, expectedEntries.length);

    for (let index = 0; index < sharedCount; index++) {
        const actualEntry = actualEntries[index]!;
        const expectedEntry = expectedEntries[index]!;

        if (actualEntry.path !== expectedEntry.path) {
            return {
                ok: false,
                reason: `tree path mismatch: expected ${expectedEntry.path}, got ${actualEntry.path}`,
            };
        }

        if (actualEntry.type !== expectedEntry.type) {
            return { ok: false, reason: `tree entry type mismatch at ${actualEntry.path}` };
        }

        const actualPath = join(actualRoot, actualEntry.path);
        const expectedPath = join(expectedRoot!, expectedEntry.path);

        if (actualEntry.type === "link") {
            if (readlinkSync(actualPath) !== readlinkSync(expectedPath)) {
                return { ok: false, reason: `symlink target mismatch at ${actualEntry.path}` };
            }
        } else {
            const actualBytes = readBinaryFile(actualPath);
            const expectedBytes = readBinaryFile(expectedPath);

            if (actualBytes === null || expectedBytes === null || !bytesEqual(actualBytes, expectedBytes)) {
                return { ok: false, reason: `file content mismatch at ${actualEntry.path}` };
            }
        }
    }

    if (actualEntries.length < expectedEntries.length) {
        return { ok: false, reason: `missing entry: ${expectedEntries[actualEntries.length]!.path}` };
    }

    if (actualEntries.length > expectedEntries.length) {
        return { ok: false, reason: `unexpected entry: ${actualEntries[expectedEntries.length]!.path}` };
    }

    return { ok: true, reason: null };
}

export function splitCommand(text: string): string[] {
    const args: string[] = [];
    let current = "";
    let inToken = false;
    let inQuotes = false;

    for (let index = 0; index < text.length; index++) {
        const ch = text[index]!;

        if (ch === '"') {
            inToken = true;
            inQuotes = !inQuotes;
        } else if (!inQuotes && (ch === " " || ch === "\t")) {
            if (inToken) {
                args.push(current);
                current = "";
                inToken = false;
            }
        } else {
            inToken = true;
            current += ch;
        }
    }

    if (inQuotes) {
        throw new Error(`unterminated quote in command: ${text}`);
    }

    if (inToken) {
        args.push(current);
    }

    return args;
}

function getRowCells(line: string, offsets: number[]): string[] {
    const bytes = Buffer.from(line, "utf8");
    const lastOffset = offsets[offsets.length - 1]!;

    if (bytes.length < lastOffset) {
        throw new Error("malformed grid table row");
    }

    const cells: string[] = [];

    for (let col = 0; col < offsets.length - 1; col++) {
        cells.push(bytes.subarray(offsets[col]! + 1, offsets[col + 1]!).toString("utf8").trim());
    }

    return cells;
}

function addCaseStep(cases: CaseEntry[], cells: string[]): void {
    const name = cells[0]!;

    if (name.length === 0) {
        throw new Error("empty case name in cases.md");
    }

    const exitText = cells[4]!;

    if (!/^\d+$/.test(exitText)) {
        throw new Error(`invalid exit code for case ${name}`);
    }

    const exitCode = Number(exitText);
    const parallelText = cells[9]! === "" ? "1" : cells[9]!;

    if (!/^[1-9]\d*$/.test(parallelText)) {
        throw new Error(`invalid parallel count for case ${name}`);
    }

    const parallelCount = Number(parallelText);

    if (parallelCount !== 1 && cells[5]! !== "") {
        throw new Error(`parallel case cannot compare a reference: ${name}`);
    }

    const step: CaseStep = {
        fixture: cells[1]!,
        command: cells[2]!,
        stdin: cells[3]!,
        exit: exitCode,
        reference: cells[5]!,
        compare: cells[6]!,
        setup: cells[7]!,
        check: cells[8]!,
        parallel: parallelCount,
        platform: cells[10]!,
    };

    if (cases.length > 0 && cases[cases.length - 1]!.name === name) {
        cases[cases.length - 1]!.steps.push(step);
        return;
    }

    cases.push({ name, steps: [step] });
}

export function parseCases(markdownText: string): CaseEntry[] {
    const lines = markdownText.split("\n").map((line) => line.replace(/\r$/, ""));
    let start = 0;

    while (start < lines.length && !/^\s*##\s+cases\s*$/.test(lines[start]!)) {
        start++;
    }

    if (start >= lines.length) {
        throw new Error("missing '## cases' heading in cases.md");
    }

    while (start < lines.length && !/^\+[-+]+\+$/.test(lines[start]!)) {
        start++;
    }

    if (start >= lines.length) {
        throw new Error("missing grid table border in cases.md");
    }

    const border = lines[start]!;
    const offsets: number[] = [];

    for (let index = 0; index < border.length; index++) {
        if (border[index] === "+") {
            offsets.push(index);
        }
    }

    if (offsets.length !== expectedHeaders.length + 1) {
        throw new Error(`expected ${expectedHeaders.length} columns in cases table`);
    }

    while (start < lines.length && !lines[start]!.startsWith("|")) {
        start++;
    }

    if (start >= lines.length) {
        throw new Error("missing header row in cases.md");
    }

    const headers = getRowCells(lines[start]!, offsets);

    for (let col = 0; col < expectedHeaders.length; col++) {
        if (headers[col] !== expectedHeaders[col]) {
            throw new Error(`unexpected header: ${headers[col]}`);
        }
    }

    const cases: CaseEntry[] = [];

    for (let index = start + 1; index < lines.length; index++) {
        const line = lines[index]!;

        if (line.startsWith("|")) {
            addCaseStep(cases, getRowCells(line, offsets));
        } else if (!line.startsWith("+")) {
            return cases;
        }
    }

    return cases;
}

export function loadCases(): CaseEntry[] {
    return parseCases(readFileSync(casesPath, "utf8"));
}

export function normalizeOutput(bytes: Uint8Array, tempRoot: string): Uint8Array {
    let text = Buffer.from(bytes).toString("latin1");
    const rootLatin1 = Buffer.from(tempRoot, "utf8").toString("latin1");
    text = text.split(rootLatin1).join("<root>");
    text = text.replace(/\d{8}T\d{6}-[0-9a-f]{6}/g, "<tx-id>");
    return new Uint8Array(Buffer.from(text, "latin1"));
}

export function makeTreeReadable(rootDir: string): void {
    if (process.platform !== "win32") {
        const res = Bun.spawnSync(["chmod", "-R", "u+rwX", rootDir]);

        if (res.exitCode !== 0) {
            throw new Error(`chmod failed: ${rootDir}`);
        }
    }

    if (process.platform === "darwin") {
        const res = Bun.spawnSync(["chmod", "-R", "-N", rootDir]);

        if (res.exitCode !== 0) {
            throw new Error(`chmod -N failed: ${rootDir}`);
        }
    }
}

export function countTransactions(): number {
    const undoDir = getUndoDir();

    if (!existsSync(undoDir)) {
        return 0;
    }

    let count = 0;

    for (const name of readdirSync(undoDir)) {
        const stat = lstatSync(join(undoDir, name));

        if (stat.isFile() && name.endsWith(recordSuffix)) {
            count++;
        }
    }

    return count;
}

export function getNewestTransactionId(): string {
    const undoDir = getUndoDir();

    if (!existsSync(undoDir)) {
        return "";
    }

    let newestName = "";

    for (const name of readdirSync(undoDir)) {
        const stat = lstatSync(join(undoDir, name));

        if (stat.isFile() && name.endsWith(recordSuffix) && name > newestName) {
            newestName = name;
        }
    }

    return newestName.length > 0 ? newestName.slice(0, -recordSuffix.length) : "";
}

type SetupAction = (rootDir: string, fields: string[]) => void;
type CheckAction = (rootDir: string, fields: string[]) => boolean;

const setupActions: Record<string, SetupAction> = {
    mode: (rootDir, fields) => {
        chmodSync(join(rootDir, fields[2]!), Number.parseInt(fields[1]!, 8));
    },
    link: (rootDir, fields) => {
        linkSync(join(rootDir, fields[1]!), join(rootDir, fields[2]!));
    },
    mkdir: (rootDir, fields) => {
        mkdirSync(join(rootDir, fields[1]!), { mode: directoryMode });
    },
    xattr: (rootDir, fields) => {
        const targetPath = join(rootDir, fields[3]!);
        const res = Bun.spawnSync(["xattr", "-w", fields[1]!, fields[2]!, targetPath]);

        if (res.exitCode !== 0) {
            throw new Error(`xattr write failed: ${targetPath}`);
        }
    },
    acl: (rootDir, fields) => {
        const targetPath = join(rootDir, fields[2]!);
        const res = Bun.spawnSync(["chmod", "+a", fields[1]!, targetPath]);

        if (res.exitCode !== 0) {
            throw new Error(`acl write failed: ${targetPath}`);
        }
    },
    copy: (rootDir, fields) => {
        copyFilePreservingMode(join(rootDir, fields[1]!), join(rootDir, fields[2]!));
    },
    pipe: (rootDir, fields) => {
        const fifoPath = join(rootDir, fields[1]!);
        const res = Bun.spawnSync(["mkfifo", fifoPath]);

        if (res.exitCode !== 0) {
            throw new Error(`mkfifo failed: ${fields[1]}`);
        }

        Bun.spawn(["sh", "-c", 'printf "%s\\n" "$1" > "$2"', "sh", fields[2]!, fifoPath], {
            stdin: "ignore",
            stdout: "ignore",
            stderr: "ignore",
        });
    },
};

const checkActions: Record<string, CheckAction> = {
    mode: (rootDir, fields) => {
        const stat = statSync(join(rootDir, fields[2]!));
        return (stat.mode & permissionBits) === Number.parseInt(fields[1]!, 8);
    },
    links: (rootDir, fields) => {
        const stat = statSync(join(rootDir, fields[2]!));
        return stat.nlink === Number(fields[1]!);
    },
    xattr: (rootDir, fields) => {
        const res = Bun.spawnSync(["xattr", "-p", fields[1]!, join(rootDir, fields[3]!)]);
        const stdout = Buffer.from(res.stdout).toString("utf8").replace(/\n$/, "");
        return stdout === fields[2]!;
    },
    bytes: (rootDir, fields) => {
        const firstBytes = readBinaryFile(join(rootDir, fields[1]!));
        const secondBytes = readBinaryFile(join(rootDir, fields[2]!));
        return firstBytes !== null && secondBytes !== null && bytesEqual(firstBytes, secondBytes);
    },
    transactions: (_rootDir, fields) => {
        return countTransactions() === Number(fields[1]!);
    },
};

export function runSetup(rootDir: string, setupText: string): void {
    for (const token of splitCommand(setupText)) {
        const fields = token.split(":");
        const action = setupActions[fields[0]!];

        if (!action) {
            throw new Error(`unknown setup action: ${token}`);
        }

        action(rootDir, fields);
    }
}

export function runChecks(
    stepIndex: number,
    checkText: string,
    rootDir: string,
): { ok: boolean; reason: string | null } {
    for (const token of splitCommand(checkText)) {
        const fields = token.split(":");
        const check = checkActions[fields[0]!];

        if (!check) {
            throw new Error(`unknown check action: ${token}`);
        }

        if (!check(rootDir, fields)) {
            return { ok: false, reason: `step ${stepIndex} check failed: ${token}` };
        }
    }

    return { ok: true, reason: null };
}

export function isPlatformApplicable(platformName: string, isMcpLane: boolean): boolean {
    switch (platformName) {
        case "":
            return true;
        case "posix":
            return process.platform !== "win32";
        case "mac":
            return process.platform === "darwin";
        case "cli":
            return !isMcpLane;
        default:
            throw new Error(`unknown platform in cases.md: ${platformName}`);
    }
}

export function getExpectedFilesDir(caseName: string, initialFixture: string): string | null {
    const baselineFilesDir = join(baselineRoot, caseName, "files");

    if (existsSync(baselineFilesDir)) {
        return baselineFilesDir;
    }

    if (initialFixture !== "") {
        return join(fixtureRoot, initialFixture);
    }

    return null;
}

export function getExpectedBaselineBytes(caseName: string, stepIndex: number): {
    stdout: Uint8Array;
    stderr: Uint8Array;
} {
    const stepBaselineDir = join(baselineRoot, caseName, String(stepIndex));
    return {
        stdout: readFileOrEmpty(join(stepBaselineDir, "stdout")),
        stderr: readFileOrEmpty(join(stepBaselineDir, "stderr")),
    };
}

export function expandCommandTokens(commandTemplate: string, processIndex: number, newestTransactionId: string): string {
    return commandTemplate
        .replaceAll("{n}", String(processIndex))
        .replaceAll("{tx}", newestTransactionId)
        .replaceAll("{newline}", "\n")
        .replaceAll("{xff}", "\xFF");
}
