// Tests for the note file parser, ink and Markdown in script.ts.
// Run with:  node tests/note.test.mjs [some-note.trkn]   (Node 22.13+, no dependencies)
//
// Like camera.test.mjs, this cuts the Vector2 class and the parsing section out of
// script.ts, strips the types and runs them in a vm. The notes are built here byte by byte
// in the layout src/file/FileWriter.cpp writes. Pass a real .trkn to also check that it parses.

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { stripTypeScriptTypes } from "node:module";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const source = fs.readFileSync(path.join(here, "..", "script.ts"), "utf8");

function cut(from, to) {
    const start = source.indexOf(from);
    const end = source.indexOf(to, start);
    assert.ok(start >= 0 && end > start, `could not locate ${from} in script.ts`);
    return source.slice(start, end);
}

const js = stripTypeScriptTypes(
    cut("class Vector2", "class Camera") +
    cut("// ---- Note file parsing", "// ---- End of note file parsing"));
const { parseNote, strokeInk, pencilGrain, toolStyle, mdParse } = vm.runInNewContext(
    `${js}\n({ Vector2, parseNote, strokeInk, pencilGrain, toolStyle, mdParse })`, { TextDecoder });

// Arrays made inside the vm have its own Array prototype, which deepStrictEqual rejects
const plain = v => JSON.parse(JSON.stringify(v));

// ---- Writing notes the way FileWriter does ----------------------------------------------

class Bytes {
    constructor() { this.parts = []; this.length = 0; }
    push(size, write) {
        const b = new DataView(new ArrayBuffer(size));
        write(b);
        this.parts.push(new Uint8Array(b.buffer));
        this.length += size;
        return this;
    }
    u8(v) { return this.push(1, b => b.setUint8(0, v)); }
    u16(v) { return this.push(2, b => b.setUint16(0, v, true)); }
    u32(v) { return this.push(4, b => b.setUint32(0, v, true)); }
    u64(v) { return this.push(8, b => b.setBigUint64(0, BigInt(v), true)); }
    f64(v) { return this.push(8, b => b.setFloat64(0, v, true)); }
    vec2(x, y) { return this.f64(x).f64(y); }
    color(r, g, b, a = 255) { return this.u8(r).u8(g).u8(b).u8(a); }
    bytes(u8) { this.parts.push(u8); this.length += u8.length; return this; }
    build() {
        const out = new Uint8Array(this.length);
        let at = 0;
        for (const p of this.parts) { out.set(p, at); at += p.length; }
        return out;
    }
}

function actionHeader(o, type, id = 0) {
    return o.u16(type).u64(id).u32(0).u32(0);
}

const stroke = (id, pts, width = 4, color = [200, 20, 30, 255], tool = 0) =>
    ({ kind: "stroke", id, pts, width, color, tool });
const del = id => ({ kind: "delete", id });
const group = actions => ({ kind: "group", actions });
const move = (id, dx, dy) => ({ kind: "move", id, dx, dy });
const recolor = (id, color) => ({ kind: "recolor", id, color });
const textBox = (id, text = "# Hello", x = 5, y = 5) => ({ kind: "text", id, text, x, y });
const shape = (id, params) => ({ kind: "shape", id, ...params });

// Writes one action, adding its points to the shared stroke asset
function writeAction(o, a, points) {
    switch (a.kind) {
        case "stroke":
            actionHeader(o, 1, a.id).u64(points.length * 16).u64(a.pts.length)
                .f64(a.width).color(...a.color).u8(a.tool);
            points.push(...a.pts);
            break;
        case "delete":
            actionHeader(o, 7, a.id);
            break;
        case "move":
            actionHeader(o, 4, a.id).vec2(a.dx, a.dy);
            break;
        case "recolor":
            actionHeader(o, 6, a.id).color(0, 0, 0).color(...a.color);
            break;
        case "group":
            actionHeader(o, 8).u64(a.actions.length);
            for (const c of a.actions) writeAction(o, c, points);
            break;
        case "text": {
            const md = new TextEncoder().encode(a.text);
            actionHeader(o, 10, a.id);
            o.vec2(0, 0).f64(200).f64(16).u8(0).u64(0);                         // before
            o.vec2(a.x, a.y).f64(200).f64(16).u8(1).u64(md.length).bytes(md); // after
            break;
        }
        case "shape":
            actionHeader(o, 9, a.id).u8(a.shapeKind).vec2(a.x, a.y).vec2(a.w, a.h)
                .f64(a.rotation ?? 0).u32(a.points ?? 5).f64(0.5).u8(3)
                .color(...(a.color ?? [0, 0, 255, 255])).f64(a.border ?? 2).u8(a.fill ? 1 : 0)
                .color(...(a.fill ?? [1, 2, 3, 4]));
            break;
    }
}

/*
 * A note whose saved history is the actions in order, each the active child of the one
 * before. extraBranch adds an undone branch after the first action, which must be ignored
 */
function buildNote(actions, { extraBranch = null } = {}) {
    const tree = new Bytes();
    const points = [];
    const nodes = [{ kind: "root" }, ...actions];
    const bufs = nodes.map(n => {
        const b = new Bytes();
        if (n.kind == "root") actionHeader(b, 0);
        else writeAction(b, n, points);
        return b;
    });
    let branchBuf = null;
    if (extraBranch) {
        branchBuf = new Bytes();
        writeAction(branchBuf, extraBranch, points);
    }
    // Each node: action, active, redo, children count, child offsets from the tree data
    const childCount = i => (i < nodes.length - 1 ? 1 : 0) + (extraBranch && i == 1 ? 1 : 0);
    const nodeSize = i => bufs[i].length + 24 + childCount(i) * 8;
    const offsets = [];
    let at = 0;
    for (let i = 0; i < nodes.length; i++) { offsets.push(at); at += nodeSize(i); }
    const branchOffset = at;
    for (let i = 0; i < nodes.length; i++) {
        tree.bytes(bufs[i].build());
        const n = childCount(i);
        // The undone branch is child 0, so following the wrong child shows up
        const active = i < nodes.length - 1 ? (extraBranch && i == 1 ? 1 : 0) : n;
        tree.u64(active).u64(0).u64(n);
        if (extraBranch && i == 1) tree.u64(branchOffset);
        if (i < nodes.length - 1) tree.u64(offsets[i + 1]);
    }
    if (branchBuf) tree.bytes(branchBuf.build()).u64(0).u64(0).u64(0);

    // Asset segment data: count, header, then the stroke points
    const name = new TextEncoder().encode("TrackNote_StrokeData");
    const headerSize = 8 + 8 + name.length + 2 + 8 + 8;
    const asset = new Bytes().u64(1).u64(name.length).bytes(name).u16(0)
        .u64(headerSize).u64(points.length * 16);
    for (const [x, y] of points) asset.vec2(x, y);

    const treeData = tree.build(), assetData = asset.build();
    const dirLen = 2 * 12;
    const treeSeg = 20 + dirLen;
    const assetSeg = treeSeg + 12 + treeData.length;
    const file = new Bytes().u32(0x54524B4E).u32(1).u32(0x54524B44).u64(dirLen)
        .u32(0x54524B41).u64(assetSeg).u32(0x54524B54).u64(treeSeg)
        .u32(0x54524B54).u64(treeData.length).bytes(treeData)
        .u32(0x54524B41).u64(assetData.length).bytes(assetData);
    return file.build().buffer;
}

const strokesOf = actions => parseNote(buildNote(actions)).strokes;

// Points come back with y flipped, since the viewer's +y is up
const pts = item => plain(item.points.map(p => [p.x, -p.y]));

const tests = [];
const test = (name, fn) => tests.push({ name, fn });

// ---- Parsing ------------------------------------------------------------------------------

test("strokes come back in order with their points, width, color and tool", () => {
    const items = strokesOf([
        stroke(1, [[0, 0], [10, 20], [30, 40]], 3, [255, 128, 0, 200], 3),
        stroke(2, [[5, 5]], 6, [0, 0, 255, 255]),
    ]);
    assert.equal(items.length, 2);
    assert.deepEqual(pts(items[0]), [[0, 0], [10, 20], [30, 40]]);
    assert.equal(items[0].width, 3);
    assert.deepEqual(plain(items[0].color), [255, 128, 0, 200]);
    assert.equal(items[0].tool, 3);
    assert.equal(items[0].shape, null);
    assert.deepEqual(pts(items[1]), [[5, 5]]);
});

test("y is flipped so the note isn't upside down", () => {
    const [item] = strokesOf([stroke(1, [[0, 10], [0, 20]])]);
    assert.deepEqual(plain(item.points.map(p => p.y)), [-10, -20]);
});

test("deleted strokes, also inside a group (the eraser), aren't drawn", () => {
    const items = strokesOf([
        stroke(1, [[0, 0], [1, 1]]),
        stroke(2, [[2, 2], [3, 3]]),
        stroke(3, [[4, 4], [5, 5]]),
        group([del(1), del(3)]),
    ]);
    assert.equal(items.length, 1);
    assert.deepEqual(pts(items[0]), [[2, 2], [3, 3]]);
});

test("move and recolor don't fall through into delete", () => {
    const items = strokesOf([stroke(1, [[0, 0], [1, 1]]), move(1, 5, 0), recolor(1, [9, 9, 9, 255])]);
    assert.equal(items.length, 1);
    assert.deepEqual(pts(items[0]), [[5, 0], [6, 1]]);
    assert.deepEqual(plain(items[0].color), [9, 9, 9, 255]);
});

test("only the saved branch of the undo tree is drawn", () => {
    const items = parseNote(buildNote(
        [stroke(1, [[0, 0], [1, 1]]), stroke(2, [[7, 7], [8, 8]])],
        { extraBranch: stroke(99, [[50, 50], [60, 60]]) })).strokes;
    assert.deepEqual(plain(items.map(pts)), [[[0, 0], [1, 1]], [[7, 7], [8, 8]]]);
});

test("shapes are their outline, like Shape.cpp", () => {
    const [rect] = strokesOf([shape(1, { shapeKind: 0, x: 100, y: 50, w: 40, h: 20, border: 3, color: [1, 2, 3, 255] })]);
    assert.deepEqual(pts(rect), [[80, 40], [120, 40], [120, 60], [80, 60]]);
    assert.equal(rect.width, 3);
    assert.deepEqual(plain(rect.color), [1, 2, 3, 255]);
    assert.equal(rect.shape.fill, null);

    // A square keeps its width for its height
    const [square] = strokesOf([shape(1, { shapeKind: 1, x: 0, y: 0, w: 10, h: 99 })]);
    assert.deepEqual(pts(square)[2], [5, 5]);

    // Rotated 90 degrees clockwise on screen (+y down): the top-left corner goes top-right
    const [turned] = strokesOf([shape(1, { shapeKind: 0, x: 0, y: 0, w: 40, h: 20, rotation: 90 })]);
    const [x, y] = pts(turned)[0];
    assert.ok(Math.abs(x - 10) < 1e-9 && Math.abs(y + 20) < 1e-9, `got ${x}, ${y}`);

    // A star has twice its point count
    const [star] = strokesOf([shape(1, { shapeKind: 6, x: 0, y: 0, w: 10, h: 10, points: 5 })]);
    assert.equal(star.points.length, 10);
});

test("filled shapes keep their fill, and need a border or a fill to show", () => {
    const [filled] = strokesOf([shape(1, { shapeKind: 0, x: 0, y: 0, w: 1, h: 1, fill: [10, 20, 30, 128] })]);
    assert.deepEqual(plain(filled.shape.fill), [10, 20, 30, 128]);

    const [fillOnly] = strokesOf([shape(1, { shapeKind: 2, x: 0, y: 0, w: 1, h: 1, border: 0, fill: [1, 1, 1, 255] })]);
    assert.equal(fillOnly.width, 0);
    assert.ok(fillOnly.shape.fill);

    assert.equal(strokesOf([shape(1, { shapeKind: 0, x: 0, y: 0, w: 1, h: 1, border: 0 })]).length, 0);
});

test("text boxes come back with their text and top left, and don't stop the strokes after", () => {
    const note = parseNote(buildNote([textBox(5, "# Title\nSome **bold** text", 10, 20), stroke(1, [[1, 2], [3, 4]])]));
    assert.equal(note.strokes.length, 1);
    assert.deepEqual(pts(note.strokes[0]), [[1, 2], [3, 4]]);
    assert.equal(note.texts.length, 1);
    assert.deepEqual(plain(note.texts[0]), { x: 10, y: -20, width: 200, size: 16, text: "# Title\nSome **bold** text" });
});

test("a text box shows its last change, and emptying it removes it", () => {
    const edited = parseNote(buildNote([textBox(5, "first"), textBox(5, "second")])).texts;
    assert.equal(edited.length, 1);
    assert.equal(edited[0].text, "second");

    assert.equal(parseNote(buildNote([textBox(5, "first"), textBox(5, "")])).texts.length, 0);

    // Unicode survives
    assert.equal(parseNote(buildNote([textBox(5, "∫ x dx — ok")])).texts[0].text, "∫ x dx — ok");
});

test("an empty note has nothing to draw", () => {
    const note = parseNote(buildNote([]));
    assert.equal(note.strokes.length + note.texts.length, 0);
});

test("bad files fail with a message instead of drawing garbage", () => {
    const good = new Uint8Array(buildNote([stroke(1, [[0, 0], [1, 1]])]));

    const wrongMagic = good.slice(); wrongMagic[0] = 0;
    assert.throws(() => parseNote(wrongMagic.buffer), /isn't a TrackNote note/);

    const newer = good.slice(); new DataView(newer.buffer).setUint32(4, 2, true);
    assert.throws(() => parseNote(newer.buffer), /newer TrackNote/);

    assert.throws(() => parseNote(good.slice(0, 60).buffer), /cut short/);
    assert.throws(() => parseNote(new ArrayBuffer(0)), /cut short/);
});

// ---- Ink, like Tool.cpp ---------------------------------------------------------------------

const line = n => Array.from({ length: n }, (_, i) => vmPoint(i * 10, 0));
const { Vector2 } = vm.runInNewContext(`${js}\n({ Vector2 })`, { TextDecoder });
function vmPoint(x, y) { return new Vector2(x, y); }

test("each tool scales the width and opacity like the app", () => {
    const pen = strokeInk(line(3), 0, 4, 255);
    assert.deepEqual(plain(pen.map(p => [p.width, p.alpha])), [[4, 255], [4, 255], [4, 255]]);

    const pencil = strokeInk(line(2), 1, 10, 255);
    assert.ok(Math.abs(pencil[0].width - 6) < 1e-9);
    assert.equal(pencil[0].alpha, 216); // 255 * 0.85, kept in a byte

    const highlighter = strokeInk(line(2), 3, 5, 255);
    assert.equal(highlighter[0].width, 20);
    assert.equal(highlighter[0].alpha, 89); // 255 * 0.35
    assert.equal(toolStyle(3).roundCaps, false);
    assert.equal(toolStyle(3).underInk, true);

    // The color's own opacity is kept too
    assert.equal(strokeInk(line(2), 0, 4, 100)[0].alpha, 100);
});

test("the brush tapers at both ends and is widest in the middle", () => {
    const brush = strokeInk(line(20), 2, 10, 255);
    const widths = brush.map(p => p.width);
    assert.ok(widths[0] < widths[5] && widths[19] < widths[14], "ends are thinner");
    assert.ok(widths[0] > 0, "but not gone");
    // Slow, even steps of 10 grow it toward 1.8 * 10 * 0.97
    assert.ok(widths[10] > 10 && widths[10] < 18, `middle ${widths[10]}`);
});

test("pencil grain is the same every time and stays inside the stroke", () => {
    const ink = strokeInk(line(5), 1, 10, 255);
    const a = pencilGrain(ink), b = pencilGrain(ink);
    assert.ok(a.length > 50, `got ${a.length} marks`);
    assert.deepEqual(plain(a), plain(b));
    for (const g of a) {
        assert.ok(Math.abs(g.y) <= ink[0].width / 2 + 1e-9, "inside the width");
        assert.ok(g.alpha > 0 && g.alpha < 216, "lighter than the ink");
    }
});

// ---- Markdown, like Markdown.cpp ----------------------------------------------------------

const kinds = ["paragraph", "heading", "bullet", "numbered", "quote", "code", "rule"];
const blocks = text => plain(mdParse(text)).map(b => ({
    kind: kinds[b.kind], level: b.level,
    spans: b.spans.map(s => s.text + (s.bold ? "/b" : "") + (s.italic ? "/i" : "") + (s.code ? "/c" : "") + (s.strike ? "/s" : "")),
}));

test("markdown blocks", () => {
    assert.deepEqual(blocks("# Title\n## Sub\nline one\nline two\n\n- a\n* b\n3. c\n> q1\n> q2\n---\n```\nx = 1\n  y\n```"), [
        { kind: "heading", level: 1, spans: ["Title"] },
        { kind: "heading", level: 2, spans: ["Sub"] },
        { kind: "paragraph", level: 0, spans: ["line one line two"] },
        { kind: "bullet", level: 0, spans: ["a"] },
        { kind: "bullet", level: 0, spans: ["b"] },
        { kind: "numbered", level: 3, spans: ["c"] },
        { kind: "quote", level: 0, spans: ["q1 q2"] },
        { kind: "rule", level: 0, spans: [] },
        { kind: "code", level: 0, spans: ["x = 1\n  y/c"] },
    ]);
    // Not a heading without the space, and an unclosed fence runs to the end
    assert.deepEqual(blocks("#tag"), [{ kind: "paragraph", level: 0, spans: ["#tag"] }]);
    assert.deepEqual(blocks("```\nopen"), [{ kind: "code", level: 0, spans: ["open/c"] }]);
});

test("markdown inline styles", () => {
    const spans = text => blocks(text)[0].spans;
    assert.deepEqual(spans("a **b** *c* `d` ~~e~~"), ["a ", "b/b", " ", "c/i", " ", "d/c", " ", "e/s"]);
    assert.deepEqual(spans("***both***"), ["both/b/i"]);
    assert.deepEqual(spans("snake_case_name stays"), ["snake_case_name stays"]);
    assert.deepEqual(spans("**open only"), ["**open only"]);
    assert.deepEqual(spans("\\*not italic\\*"), ["*not italic*"]);
});

let failed = 0;
for (const { name, fn } of tests) {
    try { fn(); console.log(`ok   ${name}`); }
    catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.message}`); }
}

// A real note, if one was passed
const real = process.argv[2];
if (real) {
    try {
        const b = fs.readFileSync(real);
        const note = parseNote(b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength));
        const n = note.strokes.reduce((s, i) => s + i.points.length, 0);
        const tools = [...new Set(note.strokes.map(s => s.tool))].join(", ");
        console.log(`ok   ${path.basename(real)}: ${note.strokes.length} strokes (tools ${tools}), ` +
            `${n} points, ${note.texts.length} text boxes`);
    } catch (e) {
        failed++;
        console.log(`FAIL ${path.basename(real)}\n     ${e.message}`);
    }
}

console.log(failed ? `\n${failed} failed` : `\nall ${tests.length} passed`);
process.exit(failed ? 1 : 0);
