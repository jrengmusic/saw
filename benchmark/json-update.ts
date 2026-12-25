#!/usr/bin/env bun
import { dirname, join } from "node:path";

const program = Bun.which("saw")!;
const folder = dirname(process.argv[2]!);
const samplesFile = join(folder, "json-update-samples.md");
const corpusFile = join(folder, "json-update-corpus.txt");
const sizes = [250, 500, 1000, 2000, 20_000];
const callTimeoutMs = 120_000;
const meta = { "io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {} };
const corpusLines = 20_000;

const filters: Record<string, (size: number) => string> = {
    control: size => `[range(${size}) | tostring] | length`,
    reduce: size => `reduce range(${size}) as $i ({}; .[$i | tostring] = 1) | length`,
    add: size => `[range(${size}) | {(tostring): 1}] | add | length`,
    entries: size => `[range(${size}) | {key: tostring, value: 1}] | from_entries | length`,
    array: size => `reduce range(${size}) as $i ([]; . + [$i]) | length`,
    append: size => `reduce range(${size}) as $i (""; . + "x") | length`,
    prepend: size => `reduce range(${size}) as $i (""; "x" + .) | length`,
};

type Row = { key: string; value: number; unit: string };
const rows: Row[] = [];

for (const [name, getFilter] of Object.entries(filters)) {
    for (const size of sizes) {
        const start = Bun.nanoseconds();
        const child = Bun.spawnSync([program, "json", "-n", getFilter(size)], { timeout: callTimeoutMs });
        const elapsed = Bun.nanoseconds() - start;
        const output = child.stdout.toString().trim();

        if (output !== String(size)) throw new Error(`${name} ${size}: exit ${child.exitCode}, signal ${child.signalCode}, output ${output}`);

        rows.push({ key: `${name}-${size}-time`, value: elapsed, unit: "ns" });
        rows.push({ key: `${name}-${size}-memory`, value: child.resourceUsage!.maxRSS, unit: "bytes" });
    }
}

await Bun.write(corpusFile, Array.from({ length: corpusLines }, (_, index) => `line "${index}"\tvalue`).join("\n") + "\n");

const server = Bun.spawn([program, "--mcp"], { stdin: "pipe", stdout: "pipe", stderr: "ignore" });
const reader = server.stdout.getReader();
const decoder = new TextDecoder();
let pending = "";

async function readMessage(): Promise<{ id?: number; bytes: number; message: any }> {
    while (!pending.includes("\n")) {
        const { value, done } = await reader.read();
        if (done) throw new Error("server closed its output");
        pending += decoder.decode(value, { stream: true });
    }

    const end = pending.indexOf("\n");
    const line = pending.slice(0, end);
    pending = pending.slice(end + 1);
    const message = JSON.parse(line);
    if (message.error !== undefined || message.result?.isError === true) throw new Error(line.slice(0, 2000));
    return { id: message.id, bytes: Buffer.byteLength(line), message };
}

function send(message: object): void {
    server.stdin.write(JSON.stringify({ jsonrpc: "2.0", ...message }) + "\n");
    server.stdin.flush();
}

const callRun = (id: number, args: string[]) =>
    send({ id, method: "tools/call", params: { _meta: meta, name: "run", arguments: { arguments: args, directory: folder } } });

send({ id: 1, method: "server/discover", params: { _meta: meta } });
await readMessage();

const idleStart = Bun.nanoseconds();
send({ id: 2, method: "server/discover", params: { _meta: meta } });
await readMessage();
rows.push({ key: "discover-idle-time", value: Bun.nanoseconds() - idleStart, unit: "ns" });

const busyStart = Bun.nanoseconds();
callRun(3, ["json", "-n", filters.reduce!(sizes.at(-1)!)]);
send({ method: "notifications/cancelled", params: { requestId: 3 } });
send({ id: 4, method: "server/discover", params: { _meta: meta } });

let callReplies = 0;
let reply = await readMessage();
while (reply.id !== 4) {
    if (reply.id === 3) ++callReplies;
    reply = await readMessage();
}
rows.push({ key: "discover-during-cancelled-call-time", value: Bun.nanoseconds() - busyStart, unit: "ns" });
rows.push({ key: "cancelled-call-replies", value: callReplies, unit: "count" });

callRun(5, ["page", "--no-limit", corpusFile]);
reply = await readMessage();
while (reply.id !== 5) reply = await readMessage();
rows.push({ key: "page-output-bytes", value: Bun.file(corpusFile).size, unit: "bytes" });
rows.push({ key: "page-reply-bytes", value: reply.bytes, unit: "bytes" });

server.stdin.end();
await server.exited;

const cells = rows.map(({ key, value, unit }) => [key, "float", String(value), "1", unit]);
const header = ["key", "type", "value", "calls", "unit"];
const widths = header.map((title, column) => Math.max(title.length, ...cells.map(row => row[column]!.length)));
const getRule = (mark: string) => "+" + widths.map(width => mark.repeat(width + 2)).join("+") + "+";
const getLine = (row: string[]) => "| " + row.map((cell, column) => cell.padEnd(widths[column]!)).join(" | ") + " |";

await Bun.write(samplesFile, [
    "## json update", "",
    getRule("-"), getLine(header), getRule("="),
    ...cells.flatMap(row => [getLine(row), getRule("-")]), "",
].join("\n"));
