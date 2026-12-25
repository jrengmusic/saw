import { rmSync } from "node:fs";
import { join } from "node:path";
import {
    bytesEqual,
    copyFixture,
    makeTempDirectory,
    makeTreeReadable,
    projectDir,
    readBinaryFile,
    runSetup,
    splitCommand,
    type CaseStep,
} from "./cases";

export const defaultSawBinary = join(import.meta.dir, "..", "Builds", "Release", "saw");
export const defaultReferenceBinary = join(import.meta.dir, "..", "..", "jam", "cli-backup", "saw");

export const sawBinary = process.env.SAW_BINARY ?? defaultSawBinary;
export const referenceBinary = process.env.SAW_REFERENCE_BINARY ?? defaultReferenceBinary;
export const defaultJqReferenceFolder = join(import.meta.dir, "..", "..", "jam", "cli-backup", "jq-tests");
export const jqReferenceFolder = process.env.SAW_JQ_REFERENCE ?? defaultJqReferenceFolder;

export const mcpProtocolVersion = "2026-07-28";
const mcpProtocolVersionMember = "io.modelcontextprotocol/protocolVersion";
const mcpClientCapabilitiesMember = "io.modelcontextprotocol/clientCapabilities";
const serverToolName = "run";
export const mcpReplyTimeoutMs = 15000;

export interface ProcessResult {
    code: number;
    status?: string;
    signal: number;
    stdout: Uint8Array;
    stderr: Uint8Array;
}

const utf8FatalDecoder = new TextDecoder("utf-8", { fatal: true });

export function isValidUtf8Bytes(bytes: Uint8Array): boolean {
    try {
        utf8FatalDecoder.decode(bytes);
        return true;
    } catch {
        return false;
    }
}

export function commandHasNonUtf8Byte(commandText: string): boolean {
    const bytes = Buffer.from(commandText, "latin1");
    return !isValidUtf8Bytes(bytes);
}

export async function runCliStep(
    sawArgs: string[],
    stdinBytes: Uint8Array | null,
    tempRoot: string,
    binary = sawBinary,
    closedStdin = false,
    env?: Record<string, string>,
): Promise<ProcessResult> {
    const hasRawByte = process.platform !== "win32" && sawArgs.some((arg) => arg.includes("\xFF"));
    let cmd: string[];

    if (hasRawByte) {
        const shellArgs = sawArgs.map((arg, index) => {
            if (!arg.includes("\xFF")) {
                return `"$${index + 2}"`;
            }

            const octal = Array.from(Buffer.from(arg, "latin1"))
                .map((byte) => `\\${byte.toString(8).padStart(3, "0")}`)
                .join("");
            return `"$(printf '${octal}')"`;
        });
        const execLine = closedStdin
            ? `exec "$1" ${shellArgs.join(" ")} <&-`
            : `exec "$1" ${shellArgs.join(" ")}`;
        cmd = ["sh", "-c", execLine, "sh", binary, ...sawArgs];
    } else {
        cmd = closedStdin
            ? ["sh", "-c", 'exec "$@" <&-', "sh", binary, ...sawArgs]
            : [binary, ...sawArgs];
    }

    const proc = Bun.spawn(cmd, {
        cwd: tempRoot,
        stdin: closedStdin || stdinBytes === null ? "ignore" : stdinBytes,
        stdout: "pipe",
        stderr: "pipe",
        ...(env ? { env } : {}),
    });

    const [stdoutBuf, stderrBuf, exitCode] = await Promise.all([
        new Response(proc.stdout).arrayBuffer(),
        new Response(proc.stderr).arrayBuffer(),
        proc.exited,
    ]);

    return {
        code: exitCode,
        signal: proc.signalCode ? 1 : 0,
        stdout: new Uint8Array(stdoutBuf),
        stderr: new Uint8Array(stderrBuf),
    };
}

function decodeToolText(
    structuredContent: Record<string, unknown>,
    plainName: string,
    encodedName: string,
): Uint8Array {
    const encoded = structuredContent[encodedName];

    if (typeof encoded === "string") {
        return new Uint8Array(Buffer.from(encoded, "base64"));
    }

    const plain = structuredContent[plainName];

    if (typeof plain === "string") {
        return new Uint8Array(Buffer.from(plain, "utf8"));
    }

    return new Uint8Array(0);
}

export function openMcpSession(tempRoot: string, binary = sawBinary) {
    const proc = Bun.spawn([binary, "--mcp"], {
        cwd: tempRoot,
        stdin: "pipe",
        stdout: "pipe",
        stderr: "pipe",
    });

    let timedOut = false;
    const timer = setTimeout(() => {
        timedOut = true;
        proc.kill();
    }, mcpReplyTimeoutMs);
    const timeoutText = `MCP reply timeout after ${mcpReplyTimeoutMs}ms from ${binary}`;
    const reader = proc.stdout.getReader();
    let carried: Uint8Array = new Uint8Array(0);

    async function send(message: Record<string, unknown>): Promise<void> {
        proc.stdin.write(`${JSON.stringify(message)}\n`);
        await proc.stdin.flush();
    }

    async function readReply(): Promise<string | null> {
        const chunks: Uint8Array[] = [];
        let chunk = carried;
        let end = chunk.indexOf(0x0a);
        let isOpen = true;

        while (end < 0 && isOpen) {
            chunks.push(chunk);
            const { done, value } = await reader.read();
            isOpen = !done;
            chunk = value ?? new Uint8Array(0);
            end = chunk.indexOf(0x0a);
        }

        if (timedOut) {
            throw new Error(timeoutText);
        }

        if (end < 0) {
            carried = new Uint8Array(0);
            return null;
        }

        chunks.push(chunk.subarray(0, end));
        carried = chunk.subarray(end + 1);
        return Buffer.concat(chunks).toString("utf8");
    }

    async function close(): Promise<{ code: number; signal: number; replies: string[] }> {
        proc.stdin.end();
        const replies: string[] = [];
        let line = await readReply();

        while (line !== null) {
            replies.push(line);
            line = await readReply();
        }

        const code = await proc.exited;
        clearTimeout(timer);

        if (timedOut) {
            throw new Error(timeoutText);
        }

        return { code, signal: proc.signalCode ? 1 : 0, replies };
    }

    return { send, readReply, close };
}

export async function runMcpRequest(
    request: Record<string, unknown>,
    tempRoot: string,
    binary = sawBinary,
): Promise<Record<string, unknown>> {
    const session = openMcpSession(tempRoot, binary);
    await session.send(request);
    const line = await session.readReply();
    await session.close();

    if (line === null || line.length === 0) {
        throw new Error(`empty MCP reply from ${binary}`);
    }

    return JSON.parse(line) as Record<string, unknown>;
}

export function getMcpMeta(): Record<string, unknown> {
    return {
        [mcpProtocolVersionMember]: mcpProtocolVersion,
        [mcpClientCapabilitiesMember]: {},
    };
}

export function getToolCall(
    id: number,
    sawArgs: string[],
    tempRoot: string,
    stdinText?: string,
): Record<string, unknown> {
    const toolArguments: Record<string, unknown> = {
        arguments: sawArgs,
        directory: tempRoot,
    };

    if (stdinText !== undefined) {
        toolArguments.stdin = stdinText;
    }

    return {
        jsonrpc: "2.0",
        id,
        method: "tools/call",
        params: {
            name: serverToolName,
            arguments: toolArguments,
            _meta: getMcpMeta(),
        },
    };
}

export async function runMcpToolCall(
    sawArgs: string[],
    stdinBytes: Uint8Array | null,
    tempRoot: string,
    binary = sawBinary,
): Promise<ProcessResult> {
    const stdinText = stdinBytes === null ? undefined : Buffer.from(stdinBytes).toString("utf8");
    const reply = await runMcpRequest(getToolCall(1, sawArgs, tempRoot, stdinText), tempRoot, binary);

    const result = reply.result as Record<string, unknown> | undefined;

    if (!result || result.isError === true) {
        throw new Error(`saw server call failed: ${JSON.stringify(reply)}`);
    }

    const structured = result.structuredContent as Record<string, unknown>;
    const status = String(structured.status);
    const code = status === "ok" ? 0 : status === "mismatch" ? 1 : 2;

    return {
        code,
        status,
        signal: 0,
        stdout: decodeToolText(structured, "output", "outputBase64"),
        stderr: decodeToolText(structured, "errors", "errorsBase64"),
    };
}

export async function discoverMcpServer(
    tempRoot: string,
    binary = sawBinary,
): Promise<Record<string, unknown>> {
    return runMcpRequest(
        {
            jsonrpc: "2.0",
            id: 1,
            method: "server/discover",
            params: {
                _meta: getMcpMeta(),
            },
        },
        tempRoot,
        binary,
    );
}

export async function listMcpTools(
    tempRoot: string,
    binary = sawBinary,
): Promise<Record<string, unknown>> {
    return runMcpRequest(
        {
            jsonrpc: "2.0",
            id: 1,
            method: "tools/list",
            params: {
                _meta: getMcpMeta(),
            },
        },
        tempRoot,
        binary,
    );
}

export function getExpectedStatus(exitCode: number): string {
    if (exitCode === 0) {
        return "ok";
    }

    if (exitCode === 1) {
        return "mismatch";
    }

    return "error";
}

export function compareExitCodes(
    step: CaseStep,
    stepIndex: number,
    results: ProcessResult[],
): { ok: boolean; reason: string | null } {
    for (let index = 0; index < results.length; index++) {
        const res = results[index]!;
        const matched =
            res.status !== undefined
                ? res.status === getExpectedStatus(step.exit)
                : res.code === step.exit;

        if (!matched || res.signal !== 0) {
            const expected = res.status !== undefined ? getExpectedStatus(step.exit) : step.exit;
            const actual = res.status !== undefined ? res.status : res.code;
            const sig = res.signal !== 0 ? `, signal ${res.signal}` : "";
            return {
                ok: false,
                reason: `step ${stepIndex} process ${index + 1} exit: expected ${expected}, got ${actual}${sig}`,
            };
        }
    }

    return { ok: true, reason: null };
}

function getSortedLinesBytes(bytes: Uint8Array): string {
    const text = Buffer.from(bytes).toString("latin1");
    return text.split("\n").sort().join("\n");
}

function compareReferenceResult(
    step: CaseStep,
    stepIndex: number,
    tempRoot: string,
    sawResult: ProcessResult,
    refResult: ProcessResult,
): { ok: boolean; reason: string | null } {
    const [mode, relPath] = step.compare.split(":");

    if (mode === "stdout") {
        if (refResult.code !== step.exit) {
            return {
                ok: false,
                reason: `step ${stepIndex} reference exit: expected ${step.exit}, got ${refResult.code}`,
            };
        }

        if (!bytesEqual(sawResult.stdout, refResult.stdout)) {
            return { ok: false, reason: `step ${stepIndex} stdout differs from reference` };
        }

        return { ok: true, reason: null };
    }

    if (mode === "lines") {
        if (refResult.code !== step.exit) {
            return {
                ok: false,
                reason: `step ${stepIndex} reference exit: expected ${step.exit}, got ${refResult.code}`,
            };
        }

        if (getSortedLinesBytes(sawResult.stdout) !== getSortedLinesBytes(refResult.stdout)) {
            return { ok: false, reason: `step ${stepIndex} sorted lines differ from reference` };
        }

        return { ok: true, reason: null };
    }

    if (mode === "file") {
        const fileBytes = readBinaryFile(join(tempRoot, relPath!));

        if (fileBytes === null || !bytesEqual(fileBytes, refResult.stdout)) {
            return { ok: false, reason: `step ${stepIndex} file differs from reference: ${relPath}` };
        }

        return { ok: true, reason: null };
    }

    throw new Error(`unsupported compare mode: ${step.compare}`);
}

export async function runReferenceStep(
    step: CaseStep,
    stepIndex: number,
    initialFixture: string,
    stdinBytes: Uint8Array | null,
    tempRoot: string,
    sawResult: ProcessResult,
): Promise<{ ok: boolean; reason: string | null }> {
    const refRoot = makeTempDirectory("saw-ref-");

    try {
        copyFixture(initialFixture, refRoot);
        runSetup(refRoot, step.setup);

        const refArgs = splitCommand(step.reference.replaceAll("{project}", projectDir));
        const closedStdin = step.stdin === "{closed}";
        const cmd = closedStdin
            ? ["sh", "-c", 'exec "$@" <&-', "sh", ...refArgs]
            : refArgs;

        const proc = Bun.spawn(cmd, {
            cwd: refRoot,
            stdin: closedStdin || stdinBytes === null ? "ignore" : stdinBytes,
            stdout: "pipe",
            stderr: "pipe",
            env: {
                LC_ALL: "C",
                PATH: process.env.PATH ?? "",
                HOME: process.env.HOME ?? "",
            },
        });

        const [stdoutBuf, stderrBuf, exitCode] = await Promise.all([
            new Response(proc.stdout).arrayBuffer(),
            new Response(proc.stderr).arrayBuffer(),
            proc.exited,
        ]);

        const refResult: ProcessResult = {
            code: exitCode,
            signal: proc.signalCode ? 1 : 0,
            stdout: new Uint8Array(stdoutBuf),
            stderr: new Uint8Array(stderrBuf),
        };

        return compareReferenceResult(step, stepIndex, tempRoot, sawResult, refResult);
    } finally {
        makeTreeReadable(refRoot);
        rmSync(refRoot, { recursive: true, force: true });
    }
}
