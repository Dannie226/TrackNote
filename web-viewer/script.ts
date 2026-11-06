class Vector2 {
    public x: number;
    public y: number;

    public constructor(x: number = 0, y: number = x) {
        this.x = x;
        this.y = y;
    }

    public set(x: number = 0, y: number = x) {
        this.x = x;
        this.y = y;
        return this
    }

    public copy(v: Vector2) {
        this.x = v.x;
        this.y = v.y;
        return this
    }

    public clone() {
        return new Vector2().copy(this)
    }

    public addVectors(a: Vector2, b: Vector2) {
        this.x = a.x + b.x;
        this.y = a.y + b.y;
        return this
    }

    public add(v: Vector2) {
        return this.addVectors(this, v);
    }

    public subVectors(a: Vector2, b: Vector2) {
        this.x = a.x - b.x;
        this.y = a.y - b.y;
        return this
    }

    public sub(v: Vector2) {
        return this.subVectors(this, v);
    }

    public scaleVector(v: Vector2, s: number) {
        this.x = v.x * s;
        this.y = v.y * s;
        return this
    }

    public scale(s: number) {
        return this.scaleVector(this, s);
    }

    public dot(v: Vector2) {
        return this.x * v.x + this.y * v.y;
    }

    public cross(v: Vector2) {
        return this.x * v.y - this.y * v.x;
    }

    public lenSq() {
        return this.dot(this);
    }

    public len() {
        return Math.sqrt(this.lenSq());
    }

    public normalize() {
        let len = this.len();

        if (len == 0) {
            this.x = 0;
            this.y = 0;
        } else {
            len = 1.0 / len;
            this.scale(len);
        }

        return this
    }

    public perp() {
        const tmp = this.x;

        this.x = this.y;
        this.y = -tmp;

        return this
    }
}

class Camera {
    public position: Vector2;
    public size: Vector2;

    public constructor() {
        this.position = new Vector2();
        this.size = new Vector2(1);
    }

    /*
     * Local space is the camera's view in window coordinates: -1 on x is left, 1 on x is 
     * right, -1 on y is the top and 1 on y is the bottom.
     */
    public localToWorld(local: Vector2, out: Vector2 = new Vector2()): Vector2 {
        const lx = local.x * this.size.x / 2;
        const ly = local.y * this.size.y / 2;

        out.x = lx + this.position.x;
        out.y = this.position.y - ly;

        return out;
    }

    public worldToLocal(world: Vector2, out: Vector2 = new Vector2()): Vector2 {
        const wx = world.x - this.position.x;
        const wy = world.y - this.position.y;

        out.x = wx / (this.size.x / 2);
        out.y = -wy / (this.size.y / 2);

        return out;
    }

    public panLocal(local: Vector2) {
        const lx = local.x * this.size.x / 2;
        const ly = local.y * this.size.y / 2;

        this.position.x += lx;
        this.position.y -= ly;
    }

    // factor above 1 magnifies, the visible part of the world gets smaller
    public zoomAbout(local: Vector2, factor: number, exponent: number = 5) {
        // (factor)^n affects how much a scroll zooms
        factor = Math.pow(factor, exponent);
        if (!(factor > 0)) {
            return;
        }

        const before = this.localToWorld(local);

        this.size.scale(1 / factor);

        const after = this.localToWorld(local);

        this.position.add(before);
        this.position.sub(after);
    }

    public setViewProjMatrix(gl: WebGL2RenderingContext, loc: WebGLUniformLocation) {
        const mat = new Float32Array(9);

        mat[0] = 2 / this.size.x;
        mat[3] = 0;
        mat[6] = -2 * this.position.x / this.size.x;
        mat[1] = 0;
        mat[4] = 2 / this.size.y;
        mat[7] = -2 * this.position.y / this.size.y;
        mat[2] = 0;
        mat[5] = 0;
        mat[8] = 1;

        gl.uniformMatrix3fv(loc, false, mat);
    }
}

// ---- Note file parsing ------------------------------------------------------------------
// Reads a .trkn file the way src/file/FileParser.cpp does (see NoteFileFormat.md), turns
// strokes into ink like src/tools/Tool.cpp, and parses text box Markdown like
// src/markdown/Markdown.cpp. No DOM in here, so tests/note.test.mjs can run it in Node

type Rgba = [number, number, number, number]; // 0 to 255 each

// A stroke or shape, in note coordinates with +y up
type NoteStroke = {
    points: Vector2[],
    width: number,      // as chosen in the app, before the tool scales it
    color: Rgba,
    tool: number,       // TOOL_PEN, TOOL_PENCIL, TOOL_BRUSH or TOOL_HIGHLIGHTER
    shape: null | {     // a closed outline, with an optional fill
        fill: Rgba | null,
    },
};

// A text box. x, y is its top left, with +y up like the strokes. The text goes down from it
type NoteText = {
    x: number,
    y: number,
    width: number, // where the text wraps
    size: number,  // font size
    text: string,  // Markdown
};

type ParsedNote = {
    strokes: NoteStroke[], // in the order they were made
    texts: NoteText[],
};

const FILE_MAGIC = 0x54524B4E;
const FILE_VERSION = 1;
const DIRECTORY_MAGIC = 0x54524B44;
const TREE_MAGIC = 0x54524B54;
const ASSET_MAGIC = 0x54524B41;
const STROKE_ASSET = "TrackNote_StrokeData";

// A segment's data starts after its magic and its 64-bit length
const SEGMENT_HEADER = 12;

const TOOL_PEN = 0, TOOL_PENCIL = 1, TOOL_BRUSH = 2, TOOL_HIGHLIGHTER = 3;

// Reads little endian values in order, and fails on anything past the end of the file
class NoteCursor {
    public pos: number;
    private view: DataView;

    public constructor(view: DataView, pos: number) {
        this.view = view;
        this.pos = pos;
    }

    private take(size: number) {
        if (this.pos < 0 || this.pos + size > this.view.byteLength) {
            throw new Error("The note file is cut short or damaged");
        }

        const at = this.pos;
        this.pos += size;
        return at;
    }

    public u8() { return this.view.getUint8(this.take(1)); }
    public u16() { return this.view.getUint16(this.take(2), true); }
    public u32() { return this.view.getUint32(this.take(4), true); }
    public f64() { return this.view.getFloat64(this.take(8), true); }

    public bigU64() { return this.view.getBigUint64(this.take(8), true); }

    // Offsets and lengths. Anything past 2^53 can't be in a file a browser loaded anyway
    public u64() {
        const v = this.bigU64();

        if (v > BigInt(Number.MAX_SAFE_INTEGER)) {
            throw new Error("The note file is cut short or damaged");
        }

        return Number(v);
    }

    public vec2() {
        const x = this.f64();
        const y = this.f64();
        return new Vector2(x, y);
    }

    // Stored as red, green, blue, alpha bytes
    public color(): Rgba {
        return [this.u8(), this.u8(), this.u8(), this.u8()];
    }

    public skip(size: number) {
        this.take(size);
    }

    public bytes(size: number) {
        const at = this.take(size);
        return new Uint8Array(this.view.buffer, this.view.byteOffset + at, size);
    }
}

type ShapeInfo = {
    kind: number,
    center: Vector2,
    size: Vector2,
    rotation: number, // degrees, clockwise on screen
    points: number,
    innerRatio: number,
    direction: number,
    borderColor: Rgba,
    borderWidth: number,
    filled: boolean,
    fillColor: Rgba,
};

type TextBoxState = {
    position: Vector2,
    width: number,
    size: number,
    text: string,
};

type NoteAction =
    | { type: 0 }
    | { type: 1, itemId: bigint, dataOffset: number, count: number, width: number, color: Rgba, tool: number }
    | { type: 2 | 3, itemId: bigint, center: Vector2, size: Vector2 }
    | { type: 4 | 5, itemId: bigint, delta: Vector2 }
    | { type: 6, itemId: bigint, color: Rgba }
    | { type: 7, itemId: bigint }
    | { type: 8, actions: NoteAction[] }
    | { type: 9, itemId: bigint, shape: ShapeInfo }
    | { type: 10, itemId: bigint, after: TextBoxState };

const utf8 = new TextDecoder("utf-8");

// Top left, wrap width, font size, resized flag, then its Markdown
function readTextBox(c: NoteCursor): TextBoxState {
    const position = c.vec2();
    const width = c.f64();
    const size = c.f64();
    c.u8(); // resized, which only changes the outline the app draws around it
    const text = utf8.decode(c.bytes(c.u64()));
    return { position, width, size, text };
}

function readNoteAction(c: NoteCursor): NoteAction {
    const type = c.u16();
    const itemId = c.bigU64();
    c.u32(); // page. The app saves every stroke on the first one
    c.u32(); // layer, the same

    switch (type) {
        case 0:
            return { type };

        case 1: {
            const dataOffset = c.u64();
            const count = c.u64();
            const width = c.f64();
            const color = c.color();
            const tool = c.u8();
            return { type, itemId, dataOffset, count, width, color, tool };
        }

        case 2:
        case 3: {
            const center = c.vec2();
            const size = c.vec2();
            return { type, itemId, center, size };
        }

        case 4:
        case 5:
            return { type, itemId, delta: c.vec2() };

        case 6: {
            c.color(); // previous
            return { type, itemId, color: c.color() };
        }

        case 7:
            return { type, itemId };

        case 8: {
            const count = c.u64();
            const actions: NoteAction[] = [];

            for (let i = 0; i < count; i++) {
                actions.push(readNoteAction(c));
            }

            return { type, actions };
        }

        case 9: {
            const kind = c.u8();
            const center = c.vec2();
            const size = c.vec2();
            const rotation = c.f64();
            const points = c.u32();
            const innerRatio = c.f64();
            const direction = c.u8();
            const borderColor = c.color();
            const borderWidth = c.f64();
            const filled = c.u8() != 0;
            const fillColor = c.color();
            return {
                type, itemId, shape: {
                    kind, center, size, rotation, points, innerRatio, direction,
                    borderColor, borderWidth, filled, fillColor,
                }
            };
        }

        case 10:
            readTextBox(c); // before
            return { type, itemId, after: readTextBox(c) };

        default:
            // Its size isn't known, so nothing after it can be read
            throw new Error("The note has an action this viewer can't read (" + type + ")");
    }
}

// The same outlines as src/tools/Shape.cpp, in note coordinates (+y down)
const SHAPE_SQUARE = 1, SHAPE_ELLIPSE = 2, SHAPE_CIRCLE = 3, SHAPE_TRIANGLE = 4;
const SHAPE_POLYGON = 5, SHAPE_STAR = 6, SHAPE_ARROW = 7;
const ELLIPSE_SEGMENTS = 64;

// Points around the center, starting at the top. Every other point at inner makes a star
function shapeRing(count: number, inner: number) {
    const points: Vector2[] = [];

    for (let i = 0; i < count; i++) {
        const angle = -Math.PI / 2 + 2 * Math.PI * i / count;
        const radius = (inner != 1 && i % 2 == 1) ? inner : 1;
        points.push(new Vector2(radius * Math.cos(angle), radius * Math.sin(angle)));
    }

    return points;
}

// Block arrow pointing right, turned for up (0), down (1) and left (2)
function shapeArrow(direction: number) {
    const right = [[-1, -0.4], [0.2, -0.4], [0.2, -1], [1, 0], [0.2, 1], [0.2, 0.4], [-1, 0.4]];

    return right.map(([x, y]) => {
        switch (direction) {
            case 0: return new Vector2(y, -x);
            case 1: return new Vector2(-y, x);
            case 2: return new Vector2(-x, y);
            default: return new Vector2(x, y);
        }
    });
}

// The corners in order. The last joins back to the first
function shapeOutline(s: ShapeInfo) {
    const sides = Math.max(s.points, 3);
    let outline: Vector2[];

    switch (s.kind) {
        case SHAPE_ELLIPSE:
        case SHAPE_CIRCLE:
            outline = shapeRing(ELLIPSE_SEGMENTS, 1);
            break;
        case SHAPE_TRIANGLE:
            outline = shapeRing(3, 1);
            break;
        case SHAPE_POLYGON:
            outline = shapeRing(sides, 1);
            break;
        case SHAPE_STAR:
            outline = shapeRing(sides * 2, Math.min(Math.max(s.innerRatio, 0.05), 1));
            break;
        case SHAPE_ARROW:
            outline = shapeArrow(s.direction);
            break;
        default: // rectangle and square
            outline = [new Vector2(-1, -1), new Vector2(1, -1), new Vector2(1, 1), new Vector2(-1, 1)];
    }

    const width = Math.abs(s.size.x);
    const locks = s.kind == SHAPE_SQUARE || s.kind == SHAPE_CIRCLE;
    const height = locks ? width : Math.abs(s.size.y);

    // Stretched to fill the box exactly, then turned about the center
    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;

    for (const p of outline) {
        minX = Math.min(minX, p.x); maxX = Math.max(maxX, p.x);
        minY = Math.min(minY, p.y); maxY = Math.max(maxY, p.y);
    }

    const radians = s.rotation * Math.PI / 180;
    const c = Math.cos(radians), sn = Math.sin(radians);

    return outline.map(p => {
        const x = ((p.x - minX) / (maxX - minX) - 0.5) * width;
        const y = ((p.y - minY) / (maxY - minY) - 0.5) * height;
        return new Vector2(s.center.x + x * c - y * sn, s.center.y + x * sn + y * c);
    });
}

/*
 * What the note shows at the version it was saved at. Follows the undo tree from the root
 * down the active children, like the app does when it opens a note. Throws an Error with a
 * message for the page if the file can't be read
 */
function parseNote(buffer: ArrayBuffer): ParsedNote {
    const view = new DataView(buffer);
    const c = new NoteCursor(view, 0);

    // File magic, format version, then the directory segment
    if (c.u32() != FILE_MAGIC) {
        throw new Error("This isn't a TrackNote note");
    }

    const version = c.u32();

    if (version != FILE_VERSION) {
        throw new Error("This note was saved by a newer TrackNote (format " + version + ")");
    }

    if (c.u32() != DIRECTORY_MAGIC) {
        throw new Error("The note file is cut short or damaged");
    }

    const dirLen = c.u64();
    const dirEnd = c.pos + dirLen;
    let treeSeg = -1;
    let assetSeg = -1;

    // Entries are a magic and the offset of that segment in the file
    while (c.pos + 12 <= dirEnd) {
        const magic = c.u32();
        const offset = c.u64();

        if (magic == TREE_MAGIC) {
            treeSeg = offset;
        } else if (magic == ASSET_MAGIC) {
            assetSeg = offset;
        }
    }

    // A note nothing was drawn in has no tree
    if (treeSeg < 0) {
        return { strokes: [], texts: [] };
    }

    // The stroke points, as x, y doubles
    let strokeStart = 0;
    let strokeEnd = 0;

    if (assetSeg >= 0) {
        const a = new NoteCursor(view, assetSeg);

        if (a.u32() != ASSET_MAGIC) {
            throw new Error("The note file is cut short or damaged");
        }

        a.u64(); // length
        const dataStart = a.pos;
        const count = a.u64();

        for (let i = 0; i < count; i++) {
            const name = utf8.decode(a.bytes(a.u64()));
            a.u16(); // type
            const offset = a.u64(); // from the start of the segment's data
            const length = a.u64();

            if (name == STROKE_ASSET) {
                strokeStart = dataStart + offset;
                strokeEnd = strokeStart + length;
            }
        }

        if (strokeEnd > view.byteLength) {
            throw new Error("The note file is cut short or damaged");
        }
    }

    // Each item by id, kept in the order they were made, which is the order they're drawn
    const strokes = new Map<bigint, NoteStroke>();
    const texts = new Map<bigint, NoteText>();

    const apply = (action: NoteAction) => {
        switch (action.type) {
            case 1: {
                const start = strokeStart + action.dataOffset;

                // Skipped, not fatal, so one bad stroke doesn't hide the whole note
                if (action.count == 0 || start + action.count * 16 > strokeEnd) {
                    break;
                }

                const points: Vector2[] = [];

                for (let i = 0; i < action.count; i++) {
                    const at = start + i * 16;
                    points.push(new Vector2(view.getFloat64(at, true), view.getFloat64(at + 8, true)));
                }

                strokes.set(action.itemId, {
                    points, width: action.width, color: action.color, tool: action.tool, shape: null,
                });
                break;
            }

            // Old box and ellipse actions, which the app no longer makes
            case 2:
            case 3:
                strokes.set(action.itemId, {
                    points: shapeOutline({
                        kind: action.type == 3 ? SHAPE_ELLIPSE : 0, center: action.center,
                        size: action.size, rotation: 0, points: 0, innerRatio: 1, direction: 0,
                        borderColor: [0, 0, 0, 255], borderWidth: 2, filled: false,
                        fillColor: [0, 0, 0, 0],
                    }),
                    width: 2, color: [0, 0, 0, 255], tool: TOOL_PEN, shape: { fill: null },
                });
                break;

            case 4: {
                const item = strokes.get(action.itemId);

                for (const p of item ? item.points : []) {
                    p.add(action.delta);
                }

                break;
            }

            case 5: {
                const item = strokes.get(action.itemId);

                if (!item) {
                    break;
                }

                // Grows the item's box by delta, about its center
                let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;

                for (const p of item.points) {
                    minX = Math.min(minX, p.x); maxX = Math.max(maxX, p.x);
                    minY = Math.min(minY, p.y); maxY = Math.max(maxY, p.y);
                }

                const midX = (minX + maxX) / 2, midY = (minY + maxY) / 2;
                const sx = maxX > minX ? 1 + action.delta.x / (maxX - minX) : 1;
                const sy = maxY > minY ? 1 + action.delta.y / (maxY - minY) : 1;

                for (const p of item.points) {
                    p.set(midX + (p.x - midX) * sx, midY + (p.y - midY) * sy);
                }

                break;
            }

            case 6: {
                const item = strokes.get(action.itemId);

                if (item) {
                    item.color = action.color;
                }

                break;
            }

            case 7:
                strokes.delete(action.itemId);
                texts.delete(action.itemId);
                break;

            case 8:
                for (const child of action.actions) {
                    apply(child);
                }

                break;

            case 9: {
                const s = action.shape;

                // Like the app, a shape needs a border or a fill to show
                if (s.borderWidth > 0 || s.filled) {
                    strokes.set(action.itemId, {
                        points: shapeOutline(s),
                        width: s.borderWidth,
                        color: s.borderColor,
                        tool: TOOL_PEN,
                        shape: { fill: s.filled ? s.fillColor : null },
                    });
                }

                break;
            }

            case 10: {
                // A change to a text box. Empty text after it means the box was removed
                const box = action.after;

                if (box.text == "") {
                    texts.delete(action.itemId);
                } else {
                    texts.set(action.itemId, {
                        x: box.position.x, y: box.position.y,
                        width: box.width, size: box.size, text: box.text,
                    });
                }

                break;
            }

            // The root (0) has nothing to draw
        }
    };

    // Child offsets are from the start of the tree segment's data
    const treeData = treeSeg + SEGMENT_HEADER;
    const t = new NoteCursor(view, treeSeg);

    if (t.u32() != TREE_MAGIC) {
        throw new Error("The note file is cut short or damaged");
    }

    // A damaged file could point back up the tree, so each node is visited once
    const visited = new Set<number>();
    let node = treeData;

    while (!visited.has(node)) {
        visited.add(node);
        t.pos = node;
        apply(readNoteAction(t));

        const active = t.u64();
        t.u64(); // the child redo goes to
        const children = t.u64();

        // Past the last child means this is the version that was saved
        if (active >= children) {
            break;
        }

        t.skip(active * 8);
        node = treeData + t.u64();
    }

    // The app's +y is down the page, the viewer's is up
    const out: ParsedNote = { strokes: [...strokes.values()], texts: [...texts.values()] };

    for (const item of out.strokes) {
        for (const p of item.points) {
            p.y = -p.y;
        }
    }

    for (const text of out.texts) {
        text.y = -text.y;
    }

    return out;
}

// ---- Ink, like src/tools/Tool.cpp -------------------------------------------------------

type ToolStyle = {
    widthScale: number,
    opacity: number,     // multiplied into the color's own opacity
    roundCaps: boolean,  // highlighter ends are flat
    speedWidth: boolean, // brush thins out when moving fast
    taper: boolean,      // brush ends come to a point
    grain: boolean,      // pencil has graphite grain inside the stroke
    underInk: boolean,   // highlighter is drawn below other strokes
};

function toolStyle(tool: number): ToolStyle {
    const style: ToolStyle = {
        widthScale: 1, opacity: 1, roundCaps: true, speedWidth: false, taper: false,
        grain: false, underInk: false,
    };

    switch (tool) {
        case TOOL_PENCIL:
            style.widthScale = 0.6;
            style.opacity = 0.85;
            style.grain = true;
            break;
        case TOOL_BRUSH:
            style.widthScale = 1.8;
            style.speedWidth = true;
            style.taper = true;
            break;
        case TOOL_HIGHLIGHTER:
            style.widthScale = 4;
            style.opacity = 0.35;
            style.roundCaps = false;
            style.underInk = true;
            break;
    }

    return style;
}

type InkPoint = {
    x: number,
    y: number,
    width: number,
    alpha: number, // 0 to 255
};

// The app keeps these in a byte
function toByte(v: number) {
    return Math.min(Math.max(Math.trunc(v), 0), 255);
}

// The points with the width and opacity the tool gives them
function strokeInk(points: Vector2[], tool: number, width: number, alpha: number): InkPoint[] {
    const style = toolStyle(tool);
    const base = width * style.widthScale;
    const a = toByte(alpha * style.opacity);
    let brushWidth = base;
    const ink: InkPoint[] = [];

    for (let i = 0; i < points.length; i++) {
        const point: InkPoint = { x: points[i].x, y: points[i].y, width: base, alpha: a };

        if (style.speedWidth && i > 0) {
            // Input arrives once a frame, so distance stands in for speed. Smoothing keeps
            // the width from jumping between samples
            const d = Math.hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y);
            const target = base * Math.min(Math.max(1.3 - d / 30, 0.45), 1.3);
            brushWidth = brushWidth * 0.7 + target * 0.3;
            point.width = brushWidth;
        }

        // Short strokes taper over fewer points, so a tap keeps the brush's width
        const taperPoints = Math.min(6, points.length / 2);

        if (style.taper && taperPoints >= 1) {
            const fromEnd = Math.min(i, points.length - 1 - i);
            point.width *= Math.min(1, (fromEnd + 1) / taperPoints);
        }

        ink.push(point);
    }

    return ink;
}

// Fixed noise from 0 to 1 per index, so grain looks the same every frame
function grainNoise(i: number) {
    let h = Math.imul(i, 2654435761) >>> 0;
    h = (h ^ (h >>> 15)) >>> 0;
    h = Math.imul(h, 2246822519) >>> 0;
    h = (h ^ (h >>> 13)) >>> 0;
    return (h & 0xFFFF) / 65535;
}

// Small marks scattered inside a pencil stroke, placed by distance along it
function pencilGrain(ink: InkPoint[]): InkPoint[] {
    const step = 0.5; // between groups of marks
    const grain: InkPoint[] = [];
    let index = 0;
    let carry = 0; // distance into the current segment of the next mark

    for (let i = 0; i + 1 < ink.length; i++) {
        const a = ink[i];
        const b = ink[i + 1];
        const length = Math.hypot(b.x - a.x, b.y - a.y);

        if (length == 0) {
            continue;
        }

        const nx = -(b.y - a.y) / length;
        const ny = (b.x - a.x) / length;

        for (let d = carry; d < length; d += step, index++) {
            const t = d / length;
            const x = a.x + (b.x - a.x) * t;
            const y = a.y + (b.y - a.y) * t;
            const width = a.width + (b.width - a.width) * t;

            // Darker marks toward the middle, lighter and sparser at the edges
            for (let j = 0; j < 2; j++) {
                const seed = (index * 4 + j) >>> 0;
                const across = grainNoise(seed) - 0.5;
                const edge = 1 - 2 * Math.abs(across);

                if (grainNoise(seed + 1) > 0.35 + 0.6 * edge) {
                    continue;
                }

                const size = 0.5 + 0.7 * grainNoise(seed + 2);
                const strength = 0.4 + 0.4 * edge * grainNoise(seed + 3);
                grain.push({
                    x: x + nx * across * width, y: y + ny * across * width,
                    width: size, alpha: toByte(a.alpha * strength),
                });
            }
        }

        carry = (carry - length) % step;

        if (carry < 0) {
            carry += step;
        }
    }

    return grain;
}

// ---- Markdown, like src/markdown/Markdown.cpp -------------------------------------------

type MdSpan = { text: string, bold: boolean, italic: boolean, code: boolean, strike: boolean };

const MD_PARAGRAPH = 0, MD_HEADING = 1, MD_BULLET = 2, MD_NUMBERED = 3, MD_QUOTE = 4;
const MD_CODE = 5, MD_RULE = 6;

// Level is 1 to 6 for headings and the item's number for numbered lists
type MdBlock = { kind: number, level: number, spans: MdSpan[] };

type MdToken = { text: string, mark: string, code: boolean, open: boolean, close: boolean, pair: number };

const isWordChar = (c: string) => /^[A-Za-z0-9]$/.test(c);
const isSpace = (c: string) => /^\s$/.test(c);
const isPunct = (c: string) => /^[!-\/:-@\[-`{-~]$/.test(c);

function mdTokenize(text: string): MdToken[] {
    const tokens: MdToken[] = [];
    const token = (): MdToken => ({ text: "", mark: "", code: false, open: false, close: false, pair: -1 });
    const addText = (s: string) => {
        const last = tokens[tokens.length - 1];

        if (!last || last.mark || last.code) {
            tokens.push(token());
        }

        tokens[tokens.length - 1].text += s;
    };

    let i = 0;

    while (i < text.length) {
        const c = text[i];

        if (c == "\\" && i + 1 < text.length && isPunct(text[i + 1])) {
            addText(text[i + 1]);
            i += 2;
            continue;
        }

        if (c == "`") {
            const end = text.indexOf("`", i + 1);

            if (end >= 0) {
                tokens.push({ ...token(), text: text.slice(i + 1, end), code: true });
                i = end + 1;
                continue;
            }
        }

        let run = i;

        while (run < text.length && text[run] == c) {
            run++;
        }

        let length = run - i;
        const marker = ((c == "*" || c == "_") && length <= 3) || (c == "~" && length == 2);

        if (!marker) {
            addText(text.slice(i, run));
            i = run;
            continue;
        }

        // A marker opens before a word and closes after one. Underscores inside a word,
        // like snake_case, are left alone
        const before = i > 0 ? text[i - 1] : " ";
        const after = run < text.length ? text[run] : " ";
        const t = token();
        t.mark = c;
        t.open = !isSpace(after) && !(c == "_" && isWordChar(before));
        t.close = !isSpace(before) && !(c == "_" && isWordChar(after));

        // *** is italic and bold, so it can close them one at a time
        if (length == 3) {
            tokens.push({ ...t, text: c });
            length = 2;
        }

        tokens.push({ ...t, text: c.repeat(length) });
        i = run;
    }

    return tokens;
}

function mdParseInline(text: string): MdSpan[] {
    const tokens = mdTokenize(text);

    // Pairs each closing marker with the nearest open one of the same kind
    const openers: number[] = [];

    for (let i = 0; i < tokens.length; i++) {
        const t = tokens[i];

        if (!t.mark) {
            continue;
        }

        if (t.close) {
            for (let k = openers.length - 1; k >= 0; k--) {
                if (tokens[openers[k]].text == t.text) {
                    tokens[openers[k]].pair = i;
                    t.pair = openers[k];
                    openers.splice(k, 1);
                    break;
                }
            }
        }

        if (t.pair < 0 && t.open) {
            openers.push(i);
        }
    }

    const spans: MdSpan[] = [];
    const style = { bold: false, italic: false, strike: false };
    const add = (s: string, code: boolean) => {
        if (s == "") {
            return;
        }

        const last = spans[spans.length - 1];

        if (last && last.bold == style.bold && last.italic == style.italic &&
            last.code == code && last.strike == style.strike) {
            last.text += s;
        } else {
            spans.push({ text: s, code, ...style });
        }
    };

    for (let i = 0; i < tokens.length; i++) {
        const t = tokens[i];

        if (!t.mark || t.pair < 0) {
            add(t.text, t.code);
            continue;
        }

        // Openers come before their pair, so they turn the style on
        const on = t.pair > i;

        if (t.mark == "~") {
            style.strike = on;
        } else if (t.text.length == 2) {
            style.bold = on;
        } else {
            style.italic = on;
        }
    }

    return spans;
}

// Three or more of -, * or _ and nothing else but spaces
function mdIsRule(line: string) {
    if (line == "" || "-*_".indexOf(line[0]) < 0) {
        return false;
    }

    let count = 0;

    for (const c of line) {
        if (c == line[0]) {
            count++;
        } else if (c != " " && c != "\t") {
            return false;
        }
    }

    return count >= 3;
}

// The heading's level, or 0 if the line isn't one
function mdHeadingLevel(line: string) {
    let level = 0;

    while (level < line.length && line[level] == "#") {
        level++;
    }

    const spaced = level == line.length || line[level] == " ";
    return level >= 1 && level <= 6 && spaced ? level : 0;
}

/*
 * Headings (#), bullets (-, *, +), numbered items (1.), quotes (>), fenced code (```),
 * rules (---) and paragraphs. Lines of a paragraph are joined with a space and a blank
 * line ends it
 */
function mdParse(text: string): MdBlock[] {
    const blocks: MdBlock[] = [];
    const trimStart = (s: string) => s.replace(/^[ \t]+/, "");
    const trimEnd = (s: string) => s.replace(/[ \t]+$/, "");

    // A paragraph or quote collects lines until it ends
    let pending = "";
    let pendingKind = MD_PARAGRAPH;
    const flush = () => {
        if (pending != "") {
            blocks.push({ kind: pendingKind, level: 0, spans: mdParseInline(pending) });
            pending = "";
        }
    };
    const addLine = (kind: number, line: string) => {
        if (pendingKind != kind) {
            flush();
        }

        pendingKind = kind;
        pending += pending == "" ? line : " " + line;
    };
    const add = (kind: number, level: number, line: string) => {
        flush();
        blocks.push({ kind, level, spans: mdParseInline(trimStart(line)) });
    };
    const codeBlock = (code: string): MdBlock => ({
        kind: MD_CODE, level: 0,
        spans: [{ text: code, bold: false, italic: false, code: true, strike: false }],
    });

    let inCode = false;
    let code = "";
    let codeLines = 0;

    for (let raw of text.split("\n")) {
        if (raw.endsWith("\r")) {
            raw = raw.slice(0, -1);
        }

        const line = trimEnd(trimStart(raw));

        if (line.startsWith("```")) {
            flush();

            if (inCode) {
                blocks.push(codeBlock(code));
                code = "";
            }

            inCode = !inCode;
            codeLines = 0;
            continue;
        }

        if (inCode) {
            code += (codeLines++ > 0 ? "\n" : "") + raw;
            continue;
        }

        const level = mdHeadingLevel(line);
        const numbered = /^(\d{1,9})[.)] /.exec(line);

        if (line == "") {
            flush();
        } else if (mdIsRule(line)) {
            flush();
            blocks.push({ kind: MD_RULE, level: 0, spans: [] });
        } else if (level > 0) {
            add(MD_HEADING, level, trimEnd(line.slice(level)));
        } else if (line.length > 1 && "-*+".indexOf(line[0]) >= 0 && line[1] == " ") {
            add(MD_BULLET, 0, line.slice(2));
        } else if (numbered) {
            add(MD_NUMBERED, parseInt(numbered[1], 10), line.slice(numbered[0].length));
        } else if (line[0] == ">") {
            addLine(MD_QUOTE, trimStart(line.slice(1)));
        } else {
            addLine(MD_PARAGRAPH, line);
        }
    }

    // An unclosed fence runs to the end
    if (inCode) {
        blocks.push(codeBlock(code));
    }

    flush();
    return blocks;
}

// ---- End of note file parsing -----------------------------------------------------------

// ---- Drawing, like DrawStroke and DrawMarkdown in the app -------------------------------
// Canvas 2D does translucent ink, concave fills, round caps and text the way the app's
// ImGui drawing does, so strokes are drawn with it in world units and text in pixels

const viewer = document.getElementById("viewer") as HTMLCanvasElement;
const ctx = viewer.getContext("2d")!;

// Canvas pixels per CSS pixel, so lines and text are sharp on high density screens
function fitCanvas() {
    const dpr = window.devicePixelRatio || 1;
    viewer.width = Math.max(Math.round(window.innerWidth * dpr), 1);
    viewer.height = Math.max(Math.round(window.innerHeight * dpr), 1);
}

fitCanvas();

const camera = new Camera();

camera.size.set(viewer.width, viewer.height);

// A stroke with its ink worked out once, when the note loads
type DrawItem = {
    stroke: NoteStroke,
    style: ToolStyle,
    ink: InkPoint[],
    grain: InkPoint[],
};

let drawItems: DrawItem[] = [];
let drawTexts: NoteText[] = [];

function rgba(c: Rgba, alpha: number) {
    return `rgba(${c[0]}, ${c[1]}, ${c[2]}, ${alpha / 255})`;
}

function inkPath(ink: InkPoint[]) {
    ctx.beginPath();
    ctx.moveTo(ink[0].x, ink[0].y);

    for (let i = 1; i < ink.length; i++) {
        ctx.lineTo(ink[i].x, ink[i].y);
    }
}

// Corners of a quad, turned counterclockwise so it winds like the circles around it.
// Mixed windings would leave holes where they overlap in one fill
function addQuad(a: number[], b: number[], c: number[], d: number[]) {
    const pts = [a, b, c, d];
    let area = 0;

    for (let i = 0; i < 4; i++) {
        const p = pts[i], q = pts[(i + 1) % 4];
        area += p[0] * q[1] - q[0] * p[1];
    }

    if (area < 0) {
        pts.reverse();
    }

    ctx.moveTo(pts[0][0], pts[0][1]);

    for (let i = 1; i < 4; i++) {
        ctx.lineTo(pts[i][0], pts[i][1]);
    }

    ctx.closePath();
}

// In world units, with the camera's transform set
function drawStroke(item: DrawItem) {
    const { stroke, style, ink, grain } = item;

    if (ink.length == 0) {
        return;
    }

    if (stroke.shape) {
        inkPath(ink);
        ctx.closePath();

        // Fill first so the border sits on top
        const fill = stroke.shape.fill;

        if (fill) {
            ctx.fillStyle = rgba(fill, fill[3]);
            ctx.fill();
        }

        if (stroke.width > 0) {
            ctx.lineJoin = "miter";
            ctx.lineWidth = ink[0].width;
            ctx.strokeStyle = rgba(stroke.color, ink[0].alpha);
            ctx.stroke();
        }

        return;
    }

    const color = rgba(stroke.color, ink[0].alpha);

    if (ink.length == 1) {
        // A dot takes the shape of the tool's tip
        const half = ink[0].width / 2;
        ctx.fillStyle = color;

        if (style.roundCaps) {
            ctx.beginPath();
            ctx.arc(ink[0].x, ink[0].y, half, 0, 2 * Math.PI);
            ctx.fill();
        } else {
            ctx.fillRect(ink[0].x - half, ink[0].y - half, half * 2, half * 2);
        }
    } else if (style.speedWidth || style.taper) {
        // Each point gets its own edge points, and neighboring quads share them, so width
        // changes leave a smooth edge. Circles round the joints. One fill, so it's even
        const left: number[][] = [], right: number[][] = [];
        ctx.beginPath();

        for (let i = 0; i < ink.length; i++) {
            const prev = ink[i > 0 ? i - 1 : i];
            const next = ink[i + 1 < ink.length ? i + 1 : i];
            const dx = next.x - prev.x, dy = next.y - prev.y;
            const length = Math.max(Math.hypot(dx, dy), 0.001);
            const half = ink[i].width / 2;
            const p = ink[i];
            left.push([p.x - dy / length * half, p.y + dx / length * half]);
            right.push([p.x + dy / length * half, p.y - dx / length * half]);
            ctx.moveTo(p.x + half, p.y);
            ctx.arc(p.x, p.y, half, 0, 2 * Math.PI);
        }

        for (let i = 0; i + 1 < ink.length; i++) {
            addQuad(left[i], left[i + 1], right[i + 1], right[i]);
        }

        ctx.fillStyle = color;
        ctx.fill();
    } else if (style.grain) {
        // A light continuous base keeps the tone even, then the grain gives it the texture
        // of graphite
        inkPath(ink);
        ctx.lineCap = "butt";
        ctx.lineJoin = "round";
        ctx.lineWidth = ink[0].width * 0.8;
        ctx.strokeStyle = rgba(stroke.color, ink[0].alpha / 2);
        ctx.stroke();

        for (const g of grain) {
            const half = g.width / 2;
            ctx.fillStyle = rgba(stroke.color, g.alpha);
            ctx.fillRect(g.x - half, g.y - half, g.width, g.width);
        }
    } else {
        // One path, so see-through ink doesn't darken where segments meet
        inkPath(ink);
        ctx.lineCap = style.roundCaps ? "round" : "butt";
        ctx.lineJoin = "round";
        ctx.lineWidth = ink[0].width;
        ctx.strokeStyle = color;
        ctx.stroke();
    }
}

// The app's fonts and colors. The font isn't served with the page, so it falls back to the
// system's sans serif unless it's installed
const FONT_FAMILY = '"Plus Jakarta Sans", system-ui, -apple-system, "Segoe UI", Roboto, sans-serif';
const TEXT_COLOR = "#1E1D22";
const TEXT_MUTED = "#6F6B76";
const CHIP_BG = "#EFECE6";
const CHIP_BORDER = "#D3CEC4";
const LINE_SPACING = 1.25; // line height over font size

function headingScale(level: number) {
    return [1.6, 1.4, 1.2, 1.1, 1.0, 1.0][Math.min(Math.max(level, 1), 6) - 1];
}

function setFont(size: number, bold: boolean, italic: boolean) {
    ctx.font = `${italic ? "italic " : ""}${bold ? 700 : 400} ${size}px ${FONT_FAMILY}`;
}

// Where the next word of a block goes. Words wrap back to left
type TextPen = { left: number, right: number, x: number, y: number, size: number, color: string, draw: boolean };

// Word by word, so styles can change mid line. A word starts a new line when it doesn't
// fit, but its trailing spaces may hang past the edge
function putSpan(pen: TextPen, span: MdSpan, bold: boolean) {
    setFont(pen.size, span.bold || bold, span.italic);
    const text = span.text;
    const lineHeight = pen.size * LINE_SPACING;
    let start = 0;

    while (start < text.length) {
        let space = text.indexOf(" ", start);

        if (space < 0) {
            space = text.length;
        }

        let end = space;

        while (end < text.length && text[end] == " ") {
            end++;
        }

        const word = text.slice(start, space);
        const wordWidth = ctx.measureText(word).width;
        const advance = ctx.measureText(text.slice(start, end)).width;

        if (pen.x > pen.left && pen.x + wordWidth > pen.right) {
            pen.x = pen.left;
            pen.y += lineHeight;
        }

        if (!pen.draw) {
            // Only laying it out
        } else if (span.code) {
            ctx.fillStyle = CHIP_BG;
            ctx.beginPath();
            ctx.roundRect(pen.x - 2, pen.y, wordWidth + 4, lineHeight, 3);
            ctx.fill();
        }

        if (pen.draw) {
            ctx.fillStyle = pen.color;
            ctx.fillText(word, pen.x, pen.y);
        }

        if (pen.draw && span.strike) {
            ctx.fillRect(pen.x, pen.y + pen.size * 0.6, wordWidth, Math.max(1, pen.size / 14));
        }

        pen.x += advance;
        start = end;
    }
}

/*
 * In canvas pixels. x, y is the top left of the text. Returns its height. With draw false it
 * only lays the text out, to measure it
 */
function drawMarkdown(x: number, y: number, width: number, size: number, text: string, draw = true) {
    ctx.textBaseline = "top";
    const top = y;

    const blocks = mdParse(text);

    for (let i = 0; i < blocks.length; i++) {
        const block = blocks[i];

        if (i > 0) {
            y += size * 0.35;
        }

        if (block.kind == MD_RULE) {
            const thick = Math.max(1, size / 14);

            if (draw) {
                ctx.fillStyle = CHIP_BORDER;
                ctx.fillRect(x, y + size / 2 - thick / 2, width, thick);
            }

            y += size;
            continue;
        }

        if (block.kind == MD_CODE) {
            // Kept as written, on a tinted background
            const code = block.spans.length ? block.spans[0].text : "";
            const lines = code.split("\n");
            const pad = size * 0.3;
            const height = lines.length * size * LINE_SPACING + pad * 2;

            if (draw) {
                ctx.fillStyle = CHIP_BG;
                ctx.beginPath();
                ctx.roundRect(x, y, width, height, 4);
                ctx.fill();

                setFont(size, false, false);
                ctx.fillStyle = TEXT_COLOR;
                lines.forEach((line, n) => ctx.fillText(line, x + pad, y + pad + n * size * LINE_SPACING));
            }

            y += height;
            continue;
        }

        const heading = block.kind == MD_HEADING;
        const s = heading ? size * headingScale(block.level) : size;
        const quote = block.kind == MD_QUOTE;
        let indent = 0;

        if (block.kind == MD_BULLET) {
            indent = s * 1.2;

            if (draw) {
                ctx.fillStyle = TEXT_COLOR;
                ctx.beginPath();
                ctx.arc(x + s * 0.45, y + s * 0.65, s * 0.15, 0, 2 * Math.PI);
                ctx.fill();
            }
        } else if (block.kind == MD_NUMBERED) {
            const number = block.level + ".";
            setFont(s, false, false);
            indent = Math.max(s * 1.2, ctx.measureText(number).width + s * 0.4);

            if (draw) {
                ctx.fillStyle = TEXT_COLOR;
                ctx.fillText(number, x, y);
            }
        } else if (quote) {
            indent = s * 0.9;
        }

        const pen: TextPen = {
            left: x + indent, right: x + width, x: x + indent, y, size: s,
            color: quote ? TEXT_MUTED : TEXT_COLOR, draw,
        };

        for (const span of block.spans) {
            putSpan(pen, span, heading);
        }

        const bottom = pen.y + s * LINE_SPACING;

        if (draw && quote) {
            ctx.fillStyle = CHIP_BORDER;
            ctx.beginPath();
            ctx.roundRect(x, y, s * 0.2, bottom - y, 2);
            ctx.fill();
        }

        y = bottom;
    }

    // An empty box still takes a line, like in the app
    return Math.max(y - top, size);
}

const pubId = window.location.pathname.split("/").pop()!;

type Empty = {}

type StrokeAction = {
    assetOffset: number,
    assetLen: number,
    width: number,
    color: number,
    type: number
}

type BoxAction = {
    position: Vector2,
    size: Vector2,
}

type EllipseAction = {
    position: Vector2,
    size: Vector2
}

type MoveAction = {
    delta: Vector2
}

type ResizeAction = {
    delta: Vector2
}

type RecolorAction = {
    prev: number,
    cur: number,
}

type Delete = {}

type Action = Empty | StrokeAction | BoxAction | EllipseAction | MoveAction | ResizeAction | RecolorAction | Delete | Group;

type Group = {
    actions: [number, Action, bigint, number][];
};

function readAction(view: DataView, offset: number): [number, Action, bigint, number] {
    const type = view.getUint16(offset, true);
    offset += 2;

    const itemId = view.getBigUint64(offset, true);
    offset += 8;

    const pageNum = view.getUint32(offset, true);
    offset += 4;

    const layerNum = view.getUint32(offset, true);
    offset += 4;

    switch (type) {
        case 0:
            return [type, {}, itemId, offset];

        case 1:
            const sOff = Number(view.getBigUint64(offset, true));
            offset += 8;

            const numPts = Number(view.getBigUint64(offset, true));
            offset += 8;

            const width = view.getFloat64(offset, true);
            offset += 8;

            const color = view.getUint32(offset, false); // 0xRRGGBBAA
            offset += 4;

            const strokeType = view.getUint8(offset);
            offset += 1;

            return [type, {
                assetOffset: sOff,
                assetLen: numPts,
                width: width,
                color: color,
                type: strokeType
            }, itemId, offset];

        case 2:
        case 3:
            const px = view.getFloat64(offset, true);
            offset += 8;

            const py = view.getFloat64(offset, true);
            offset += 8;

            const sx = view.getFloat64(offset, true);
            offset += 8;

            const sy = view.getFloat64(offset, true);
            offset += 8;

            return [type, {
                position: new Vector2(px, py),
                size: new Vector2(sx, sy),
            }, itemId, offset];

        case 4:
        case 5:
            const dx = view.getFloat64(offset, true);
            offset += 8;

            const dy = view.getFloat64(offset, true);
            offset += 8;

            return [type, {
                delta: new Vector2(dx, dy),
            }, itemId, offset];

        case 6:
            const prev = view.getUint32(offset, true);
            offset += 4;

            const cur = view.getUint32(offset, true);
            offset += 4;

            return [type, {
                prev,
                cur,
            }, itemId, offset];

        case 7:
            return [type, {}, itemId, offset];

        case 8:
            const actionCnt = Number(view.getBigUint64(offset, true))
            offset += 8;

            const actions = [];

            for (let i = 0; i < actionCnt; i++) {
                actions.push(readAction(view, offset));
            }

            return [type, {
                actions
            }, itemId, offset];

        default:
            return [0, {}, 0n, offset];
    }
}

fetch("/notes/public/" + pubId, {
    method: "GET",
}).then(r => r.arrayBuffer())
    .then(b => {
        const view = new DataView(b);

        if (view.getUint32(0, true) != 0x54524B4E) {
            throw "File magic is incorrect"
        }

        if (view.getUint32(4, true) != 0x54524B44) {
            throw "Directory magic is incorrect"
        }

        const dirOff = 16;
        const dirLen = Number(view.getBigUint64(8, true));

        let treeSeg = 0;
        let assetSeg = 0;

        let segOff = 0;

        while (segOff < dirLen) {
            const magic = view.getUint32(dirOff + segOff, true)

            if (magic == 0x54524B54) {
                treeSeg = Number(view.getBigUint64(dirOff + segOff + 4, true))
            } else if (magic == 0x54524B41) {
                assetSeg = Number(view.getBigUint64(dirOff + segOff + 4, true))
            }

            segOff += 12;
        }

        const assets: {
            [name: string]: {
                offset: number,
                length: number,
                type: number
            }
        } = {};

        const numAssets = Number(view.getBigUint64(assetSeg + 12, true))
        const decoder = new TextDecoder("utf-8")
        let assetOff = 20;

        for (let i = 0; i < numAssets; i++) {
            const nameLen = Number(view.getBigUint64(assetOff, true))
            assetOff += 8;

            const name = decoder.decode(new Uint8Array(view.buffer, assetOff, nameLen))
            assetOff += nameLen;

            const type = view.getUint16(assetOff, true);
            assetOff += 2;

            const offset = Number(view.getBigUint64(assetOff, true));
            assetOff += 8;

            const len = Number(view.getBigUint64(assetOff, true));
            assetOff += 8;
        }

        const strokeAsset = assets["TrackNote_StrokeData"];

        let strokes: ({
            width: number,
            color: [number, number, number],
            min: Vector2,
            max: Vector2,
            points: Vector2[]
        } | null)[] = [];

        let indMap: {
            [itemID: string]: number
        } = {};

        let treeOff = treeSeg + 12;

        while (true) {
            const [type, data, id, newOff] = readAction(view, treeOff);
            treeOff = newOff;

            switch (type) {
                case 1: {
                    const d = data as StrokeAction;
                    let pointsOff = assetOff + strokeAsset.offset + d.assetOffset;
                    const pts: Vector2[] = [];

                    let min = new Vector2();
                    let max = new Vector2();

                    for (let i = 0; i < d.assetLen; i++) {
                        const x = view.getFloat64(pointsOff, true)
                        pointsOff += 8;

                        const y = view.getFloat64(pointsOff, true)
                        pointsOff += 8;

                        if (i == 0 || x < min.x) {
                            min.x = x;
                        } else if (i == 0 || x > max.x) {
                            max.x = x;
                        }

                        if (i == 0 || y < min.y) {
                            min.y = y;
                        } else if (i == 0 || y > max.y) {
                            max.y = y;
                        }

                        pts.push(new Vector2(x, y))
                    }

                    indMap[id.toString()] = strokes.length;
                    strokes.push({
                        points: pts,
                        color: [((d.color & 0xFF000000) >> 0x18) / 255.0, ((d.color & 0x00FF0000) >> 0x10) / 255.0, ((d.color & 0x0000FF00) >> 0x08) / 255.0],
                        width: d.width,
                        min,
                        max
                    })
                    break;
                }

                case 2: {
                    const d = data as BoxAction;
                    const halfSize = d.size.clone().scale(0.5);
                    const halfNegX = halfSize.clone();
                    halfNegX.x *= -1;

                    indMap[id.toString()] = strokes.length;
                    strokes.push({
                        points: [
                            d.position.clone().add(halfNegX),
                            d.position.clone().add(halfSize),
                            d.position.clone().sub(halfNegX),
                            d.position.clone().sub(halfSize),
                            d.position.clone().add(halfNegX),
                            d.position.clone().add(halfSize)
                        ],
                        color: [0, 0, 0],
                        width: 0.1,
                        min: d.position.clone().sub(halfSize),
                        max: d.position.clone().add(halfSize),
                    })

                    break;
                }

                case 3: {
                    const d = data as EllipseAction;
                    const halfSize = d.size.clone().scale(0.5);

                    const pts: Vector2[] = []

                    for (let i = 0; i <= 129; i++) {
                        const a = (i / 128) * Math.PI * 2;
                        const c = Math.cos(a), s = Math.sin(a);

                        pts.push(new Vector2(c * halfSize.x, s * halfSize.y).add(d.position))
                    }

                    indMap[id.toString()] = strokes.length
                    strokes.push({
                        width: 0.1,
                        points: pts,
                        color: [0, 0, 0],
                        min: d.position.clone().sub(halfSize),
                        max: d.position.clone().add(halfSize),
                    })
                    break;
                }

                case 4: {
                    const d = data as MoveAction;
                    const ind = indMap[id.toString()];

                    for (const p of strokes[ind]!.points) {
                        p.add(d.delta);
                    }
                }

                case 5: {
                    const d = data as ResizeAction;
                    const ind = indMap[id.toString()];
                    const s = strokes[ind]!

                    const mid = s.min.clone().add(s.max).scale(0.5);
                    const size = s.max.clone().sub(s.min);

                    const sx = 1 + d.delta.x / size.x;
                    const sy = 1 + d.delta.y / size.y;

                    for (const p of s.points) {
                        p.sub(mid);
                        p.x *= sx;
                        p.y *= sy;
                        p.add(mid);
                    }

                    s.min.sub(mid);
                    s.min.x *= sx;
                    s.min.y *= sy;
                    s.min.add(mid);

                    s.max.sub(mid);
                    s.max.x *= sx;
                    s.max.y *= sy;
                    s.max.add(mid);
                }

                case 6: {
                    const d = data as RecolorAction;

                    const ind = indMap[id.toString()];
                    const s = strokes[ind]!;

                    s.color[0] = ((d.cur & 0xFF000000) >> 0x18) / 255.0;
                    s.color[1] = ((d.cur & 0x00FF0000) >> 0x10) / 255.0;
                    s.color[2] = ((d.cur & 0x0000FF00) >> 0x08) / 255.0;
                }

                case 7: {
                    strokes[indMap[id.toString()]] = null
                    delete indMap[id.toString()];
                }

                case 8: {
                    // Shrug...
                    // Don't have to show this...
                }
            }

            const activeChild = Number(view.getBigUint64(treeOff, true))
            treeOff += 8;

            const redoChild = Number(view.getBigUint64(treeOff, true))
            treeOff += 8;

            const numChildren = Number(view.getBigUint64(treeOff, true))
            treeOff += 8;

            const strokeType = view.getUint8(treeOff)
            treeOff += 1;

            if (activeChild == numChildren) {
                break;
            }

            treeOff += activeChild * 8;

            const childOff = Number(view.getBigUint64(treeOff, true))

            treeOff = treeSeg + 12 + childOff;
        }

        for (const s of strokes.filter(Boolean)) {
            if (s) {
                drawer.addStroke(0, s.width, s.color, s.points);
            }
        }
    })

function render() {
    const w = viewer.width, h = viewer.height;

    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.fillStyle = "#ffffff";
    ctx.fillRect(0, 0, w, h);

    // World to canvas pixels, the same mapping as Camera.setViewProjMatrix: +y is up
    const kx = w / camera.size.x, ky = h / camera.size.y;
    ctx.setTransform(kx, 0, 0, -ky, w / 2 - camera.position.x * kx, h / 2 + camera.position.y * ky);

    for (const item of drawItems) {
        drawStroke(item);
    }

    // Text is laid out in pixels, so it isn't drawn upside down by the flipped transform
    ctx.setTransform(1, 0, 0, 1, 0, 0);

    for (const t of drawTexts) {
        const x = w / 2 + (t.x - camera.position.x) * kx;
        const y = h / 2 - (t.y - camera.position.y) * ky;

        // Below or right of the window means none of it shows
        if (x < w && y < h) {
            drawMarkdown(x, y, t.width * kx, t.size * kx, t.text);
        }
    }
}

// ---- Loading the note -------------------------------------------------------------------

// Shown over the canvas while the note loads, or if it can't be shown
const message = document.createElement("div");
message.id = "viewer-message";
document.body.appendChild(message);

function showMessage(text: string) {
    message.textContent = text;
    message.hidden = text == "";
}

showMessage("Loading note...");

// The part of the world the note covers, so the view can start on it
let noteMin: Vector2 | null = null;
let noteMax: Vector2 | null = null;

function includeInBounds(minX: number, minY: number, maxX: number, maxY: number) {
    if (!noteMin || !noteMax) {
        noteMin = new Vector2(minX, minY);
        noteMax = new Vector2(maxX, maxY);
    } else {
        noteMin.set(Math.min(noteMin.x, minX), Math.min(noteMin.y, minY));
        noteMax.set(Math.max(noteMax.x, maxX), Math.max(noteMax.y, maxY));
    }
}

// The link is /public/<id>
const pubId = window.location.pathname.split("/").pop() || "";

fetch("/notes/public/" + encodeURIComponent(pubId))
    .then(r => {
        if (!r.ok) {
            // The server answers an id it doesn't know with a 500
            throw new Error(r.status == 500 || r.status == 404
                ? "This note isn't public anymore, or the link is wrong"
                : "The server couldn't send the note (" + r.status + ")");
        }

        return r.arrayBuffer();
    })
    .then(b => {
        const note = parseNote(b);

        const items = note.strokes.map(stroke => {
            const style = toolStyle(stroke.tool);
            const ink = strokeInk(stroke.points, stroke.tool, stroke.width, stroke.color[3]);
            const grain = style.grain ? pencilGrain(ink) : [];
            return { stroke, style, ink, grain };
        });

        // Highlighter goes first so it sits under the ink
        drawItems = [...items.filter(i => i.style.underInk), ...items.filter(i => !i.style.underInk)];
        drawTexts = note.texts;

        for (const item of drawItems) {
            for (const p of item.ink) {
                const r = p.width / 2;
                includeInBounds(p.x - r, p.y - r, p.x + r, p.y + r);
            }
        }

        // The text goes down from its top left. Laid out at 1 pixel per unit to measure it
        for (const t of drawTexts) {
            const height = drawMarkdown(0, 0, t.width, t.size, t.text, false);
            includeInBounds(t.x, t.y - height, t.x + t.width, t.y);
        }

        showMessage(drawItems.length == 0 && drawTexts.length == 0 ? "This note is empty" : "");
        resetView();

        // The app's font may load after the first draw, which changes how text wraps
        document.fonts?.ready.then(() => requestDraw());
    })
    .catch(e => {
        console.error(e);
        showMessage(e instanceof Error ? e.message : "The note couldn't be shown");
    });

let drawQueued = false;

function requestDraw() {
    if (drawQueued) {
        return;
    }

    drawQueued = true;

    requestAnimationFrame(() => {
        drawQueued = false;
        render();
    });
}

/*
 *  - One finger: drag to pan
 *  - Two fingers: drag to pan, pinch to zoom 
 *  - Wheel / trackpad scroll: pan
 *  - Ctrl + wheel / trackpad pinch: zoom about the cursor
 */

// Zoom per pixel of ctrl + wheel movement (e^(-delta * rate))
const WHEEL_ZOOM_RATE = 0.0025;

const WHEEL_LINE_PIXELS = 16;

const pivot = new Vector2();
const panDelta = new Vector2();

// Turns a position in canvas pixels into the camera's -1 to 1 space
function setPivot(px: number, py: number) {
    const hx = viewer.width / 2;
    const hy = viewer.height / 2;

    pivot.set(px / hx - 1, 1 - py / hy);
}

function panByPixels(dx: number, dy: number) {
    if (dx == 0 && dy == 0) {
        return;
    }

    panDelta.set(dx / (viewer.width / 2), dy / (viewer.height / 2));
    camera.panLocal(panDelta);

    requestDraw();
}

// Pixels-per-world-unit limits, so zooming can't run away or hit float precision issues
const MIN_SCALE = 0.02;
const MAX_SCALE = 100;

// Matches the exponent zoomAbout applies by default; used for wheel zoom only
const WHEEL_ZOOM_EXPONENT = 5;

/*
 * Zooms about a canvas pixel position. The factor is raised to `exponent` first, so
 * wheel zoom keeps its old feel (5) while pinch uses 1 to track the fingers exactly.
 */
function zoomByFactor(px: number, py: number, factor: number, exponent: number = 1) {
    if (!(factor > 0) || factor == 1 || !isFinite(factor)) {
        return;
    }

    const effective = Math.pow(factor, exponent);
    const scale = viewer.width / camera.size.x;
    const target = Math.min(Math.max(scale * effective, MIN_SCALE), MAX_SCALE);
    const clamped = target / scale;

    if (clamped == 1) {
        return;
    }

    setPivot(px, py);
    // exponent is already applied above
    camera.zoomAbout(pivot, clamped, 1);

    requestDraw();
}

// Fits the whole note in the window, or goes back to the origin if there's nothing loaded
function resetView() {
    if (!noteMin || !noteMax) {
        camera.position.set(0);
        camera.size.set(viewer.width, viewer.height);
        requestDraw();
        return;
    }

    const margin = 1.1;
    const w = Math.max(noteMax.x - noteMin.x, 1) * margin;
    const h = Math.max(noteMax.y - noteMin.y, 1) * margin;
    // Pixels per world unit, as large as fits, but not past the zoom limits
    const scale = Math.min(Math.max(Math.min(viewer.width / w, viewer.height / h), MIN_SCALE), MAX_SCALE);

    camera.position.set((noteMin.x + noteMax.x) / 2, (noteMin.y + noteMax.y) / 2);
    camera.size.set(viewer.width / scale, viewer.height / scale);

    requestDraw();
}

// Converts window coordinates into canvas pixels (handles CSS size != buffer size)
function toCanvas(clientX: number, clientY: number, out: Vector2 = new Vector2()): Vector2 {
    const rect = viewer.getBoundingClientRect();

    out.x = (clientX - rect.left) * viewer.width / (rect.width || 1);
    out.y = (clientY - rect.top) * viewer.height / (rect.height || 1);

    return out;
}

// Active pointers (fingers / mouse / pen) in canvas pixels, in the order they went down
const pointers = new Map<number, Vector2>();

// Center and spread of the first two pointers
function getGesture() {
    const it = pointers.values();
    const a = it.next().value!;
    const b = it.next().value!;

    return {
        cx: (a.x + b.x) / 2,
        cy: (a.y + b.y) / 2,
        dist: Math.hypot(a.x - b.x, a.y - b.y)
    };
}

viewer.addEventListener("pointerdown", (e) => {
    if (e.pointerType == "mouse" && e.button != 0 && e.button != 1) {
        return;
    }

    e.preventDefault();
    viewer.setPointerCapture(e.pointerId);
    pointers.set(e.pointerId, toCanvas(e.clientX, e.clientY));
});

viewer.addEventListener("pointermove", (e) => {
    const last = pointers.get(e.pointerId);

    if (!last) {
        return;
    }

    const next = toCanvas(e.clientX, e.clientY);

    if (pointers.size == 1) {
        // Content follows the finger, so the camera moves the opposite way
        panByPixels(next.x - last.x, next.y - last.y);
        last.copy(next);
        return;
    }

    // Two or more: pan with the midpoint and zoom with the spread (extra fingers are ignored)
    const before = getGesture();
    last.copy(next);
    const after = getGesture();

    // Pan first so the world point under the old midpoint ends up under the new one,
    // then zoom about the new midpoint so it stays put
    panByPixels(before.cx - after.cx, before.cy - after.cy);

    if (before.dist > 0 && after.dist > 0) {
        zoomByFactor(after.cx, after.cy, after.dist / before.dist);
    }
});

function endPointer(e: PointerEvent) {
    pointers.delete(e.pointerId);
}

viewer.addEventListener("pointerup", endPointer);
viewer.addEventListener("pointercancel", endPointer);

viewer.addEventListener("wheel", (e) => {
    // Stops the page / browser from zooming or navigating
    e.preventDefault();

    let unit = 1;

    if (e.deltaMode == WheelEvent.DOM_DELTA_LINE) {
        unit = WHEEL_LINE_PIXELS;
    } else if (e.deltaMode == WheelEvent.DOM_DELTA_PAGE) {
        unit = viewer.height;
    }

    const dx = e.deltaX * unit;
    const dy = e.deltaY * unit;

    if (e.ctrlKey) {
        // Trackpad pinch is reported as ctrl + wheel
        const p = toCanvas(e.clientX, e.clientY);

        zoomByFactor(p.x, p.y, Math.exp(-dy * WHEEL_ZOOM_RATE), WHEEL_ZOOM_EXPONENT);
    } else {
        panByPixels(-dx, -dy);
    }
}, { passive: false });

window.addEventListener("resize", () => {
    const oldW = viewer.width || 1;
    const oldH = viewer.height || 1;

    fitCanvas();

    // Keep the zoom level (world units per pixel) the same instead of stretching the view
    camera.size.x *= viewer.width / oldW;
    camera.size.y *= viewer.height / oldH;

    requestDraw();
});

window.addEventListener("keydown", (e) => {
    if (e.key == "0" || e.key == "Home") {
        resetView();
    }
});

requestDraw();
