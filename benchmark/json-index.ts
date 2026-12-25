#!/usr/bin/env bun
import { dirname, join } from "node:path";

const program = Bun.which("saw")!;
const reference = Bun.which("jq")!;
const folder = dirname(process.argv[2]!);
const samplesFile = join(folder, "json-index-samples.md");
const sizes = [1000, 10_000, 100_000];
const numUpdates = 1000;

const filters: Record<string, (size: number) => string> = {
    control: size => `[range(${size})] | length`,
    append: size => `reduce range(${numUpdates}) as $i ([range(${size})]; . + [$i]) | length`,
    insert: size => `reduce range(${numUpdates}) as $i ([range(${size})]; .[($i * 7919 % ${size}):($i * 7919 % ${size})] = [$i]) | length`,
    remove: size => `reduce range(${numUpdates} - 1) as $i ([range(${size})]; del(.[$i * 7919 % (${size} - $i)])) | length`,
    replace: size => `reduce range(${numUpdates}) as $i ([range(${size})]; .[$i * 7919 % ${size}] = $i) | length`,
};

type Row = { key: string; value: number; unit: string };
const rows: Row[] = [];

for (const size of sizes) {
    for (const [name, getFilter] of Object.entries(filters)) {
        const sawCommand = [program, "json", "--no-limit", "-n", getFilter(size)];
        const jqCommand = [reference, "-n", getFilter(size)];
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

const cells = rows.map(({ key, value, unit }) => [key, "float", String(value), "1", unit]);
const header = ["key", "type", "value", "calls", "unit"];
const widths = header.map((title, column) => Math.max(title.length, ...cells.map(row => row[column]!.length)));
const getRule = (mark: string) => "+" + widths.map(width => mark.repeat(width + 2)).join("+") + "+";
const getLine = (row: string[]) => "| " + row.map((cell, column) => cell.padEnd(widths[column]!)).join(" | ") + " |";

await Bun.write(samplesFile, [
    "## json index", "",
    getRule("-"), getLine(header), getRule("="),
    ...cells.flatMap(row => [getLine(row), getRule("-")]), "",
].join("\n"));
