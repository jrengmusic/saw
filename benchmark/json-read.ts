#!/usr/bin/env bun
import { dirname, join } from "node:path";

const program = Bun.which("saw")!;
const reference = Bun.which("jq")!;
const folder = dirname(process.argv[2]!);
const samplesFile = join(folder, "json-read-samples.md");
const corpusFile = join(folder, "json-read-corpus.json");
const sizes = [100, 2000, 20_000, 200_000];

const filters: Record<string, string[]> = { identity: ["."], compact: ["-c", "."] };

type Row = { key: string; value: number; unit: string };
const rows: Row[] = [];

for (const size of sizes) {
    await Bun.write(corpusFile, JSON.stringify(Array.from({ length: size }, (_, id) => ({ id, name: `item ${id}`, tags: ["alpha", "beta"], value: id * 3 }))) + "\n");

    for (const [name, options] of Object.entries(filters)) {
        const sawCommand = [program, "json", "--no-limit", ...options, corpusFile];
        const jqCommand = [reference, ...options, corpusFile];
        const sawCheck = Bun.spawnSync(sawCommand, { stdout: "pipe" });
        const jqCheck = Bun.spawnSync(jqCommand, { stdout: "pipe" });

        if (sawCheck.exitCode !== 0 || jqCheck.exitCode !== 0 || Buffer.compare(sawCheck.stdout, jqCheck.stdout) !== 0) throw new Error(`${name} ${size}: saw exit ${sawCheck.exitCode}, jq exit ${jqCheck.exitCode}`);

        const sawStart = Bun.nanoseconds();
        const sawChild = Bun.spawnSync(sawCommand, { stdout: "ignore" });
        const sawElapsed = Bun.nanoseconds() - sawStart;

        const jqStart = Bun.nanoseconds();
        const jqChild = Bun.spawnSync(jqCommand, { stdout: "ignore" });
        const jqElapsed = Bun.nanoseconds() - jqStart;

        rows.push({ key: `${name}-${size}-saw-time`, value: sawElapsed, unit: "ns" });
        rows.push({ key: `${name}-${size}-jq-time`, value: jqElapsed, unit: "ns" });
        rows.push({ key: `${name}-${size}-saw-memory`, value: sawChild.resourceUsage!.maxRSS, unit: "bytes" });
        rows.push({ key: `${name}-${size}-jq-memory`, value: jqChild.resourceUsage!.maxRSS, unit: "bytes" });
    }
}

await Bun.file(corpusFile).delete();

const cells = rows.map(({ key, value, unit }) => [key, "float", String(value), "1", unit]);
const header = ["key", "type", "value", "calls", "unit"];
const widths = header.map((title, column) => Math.max(title.length, ...cells.map(row => row[column]!.length)));
const getRule = (mark: string) => "+" + widths.map(width => mark.repeat(width + 2)).join("+") + "+";
const getLine = (row: string[]) => "| " + row.map((cell, column) => cell.padEnd(widths[column]!)).join(" | ") + " |";

await Bun.write(samplesFile, [
    "## json read", "",
    getRule("-"), getLine(header), getRule("="),
    ...cells.flatMap(row => [getLine(row), getRule("-")]), "",
].join("\n"));
