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

class ExpandableBuffer {
    private glBuf: WebGLBuffer;
    private memBuf: ArrayBuffer;
    private gl: WebGL2RenderingContext;
    private target: GLenum;

    private capacity: number;
    private length: number;

    public constructor(gl: WebGL2RenderingContext, target: GLenum, capacity: number) {
        this.gl = gl;
        this.target = target;
        this.capacity = capacity;
        this.length = 0;

        this.memBuf = new ArrayBuffer(capacity);
        this.glBuf = gl.createBuffer();

        gl.bindBuffer(target, this.glBuf);
        gl.bufferData(target, this.memBuf, gl.DYNAMIC_DRAW);
        gl.bindBuffer(target, null);

    }

    private grow(size: number) {
        let newCapacity = this.capacity;
        let required = this.length + size;

        while (newCapacity < required) {
            newCapacity += Math.floor(newCapacity / 2);
        }

        if (newCapacity != this.capacity) {
            this.memBuf = this.memBuf.transfer(newCapacity);

            this.gl.bindBuffer(this.target, this.glBuf);
            this.gl.bufferData(this.target, this.memBuf, this.gl.DYNAMIC_DRAW);
            this.gl.bindBuffer(this.target, null);
            this.capacity = newCapacity;
        }
    }

    public addData(buffer: ArrayBuffer, srcLength: number = buffer.byteLength) {
        const { gl, target, glBuf, length } = this;

        this.grow(srcLength);

        gl.bindBuffer(target, glBuf);
        gl.bufferSubData(target, length, new DataView(buffer), 0, srcLength);
        gl.bindBuffer(target, null);

        this.length += srcLength;
    }

    public bindBuffer() {
        this.gl.bindBuffer(this.target, this.glBuf);
    }

    public getLength() {
        return this.length;
    }
}

class StrokeInfo {
    public indexStart: number;
    public indexCount: number;
    public strokeType: number;

    public constructor(indexStart: number, indexCount: number, strokeType: number) {
        this.indexStart = indexStart;
        this.indexCount = indexCount;
        this.strokeType = strokeType;
    }
}

class StrokeProgram {
    public locations: { [name: string]: WebGLUniformLocation };

    private program: WebGLProgram;
    private gl: WebGL2RenderingContext;

    public constructor(gl: WebGL2RenderingContext, vertexShader: string, fragmentShader: string) {
        this.gl = gl;

        const vs = gl.createShader(gl.VERTEX_SHADER)!;
        gl.shaderSource(vs, vertexShader);
        gl.compileShader(vs);

        const fs = gl.createShader(gl.FRAGMENT_SHADER)!;
        gl.shaderSource(fs, fragmentShader);
        gl.compileShader(fs);

        this.program = gl.createProgram();

        gl.attachShader(this.program, vs);
        gl.attachShader(this.program, fs);
        gl.linkProgram(this.program);

        let failed = false;

        if (!gl.getShaderParameter(vs, gl.COMPILE_STATUS)) {
            failed = true;

            const log = gl.getShaderInfoLog(vs);

            console.error(`Failed to compile vertex shader:
${log}`);
        }

        if (!gl.getShaderParameter(fs, gl.COMPILE_STATUS)) {
            failed = true;

            const log = gl.getShaderInfoLog(fs);

            console.error(`Failed to compile fragment shader:
${log}`);
        }

        if (!gl.getProgramParameter(this.program, gl.LINK_STATUS)) {
            failed = true;

            const log = gl.getProgramInfoLog(this.program);

            console.error(`Failed to link program:
${log}`);
        }

        if (failed) {
            throw "Failed to create program";
        }

        this.locations = {};

        const activeUniforms = gl.getProgramParameter(this.program, gl.ACTIVE_UNIFORMS);

        for (let i = 0; i < activeUniforms; i++) {
            const info = gl.getActiveUniform(this.program, i)!;

            this.locations[info.name] = gl.getUniformLocation(this.program, info.name)!;
        }
    }

    public bind() {
        this.gl.useProgram(this.program);
    }
}

class StrokeBuffer {
    private posBuffer: ExpandableBuffer;
    private indBuffer: ExpandableBuffer;

    private gl: WebGL2RenderingContext;

    private strokes: StrokeInfo[];

    private programs: StrokeProgram[];
    private vao: WebGLVertexArrayObject;

    public constructor(gl: WebGL2RenderingContext) {
        this.gl = gl;
        this.strokes = [];

        this.posBuffer = new ExpandableBuffer(gl, gl.ARRAY_BUFFER, 256);
        this.indBuffer = new ExpandableBuffer(gl, gl.ELEMENT_ARRAY_BUFFER, 256);

        this.programs = [
            new StrokeProgram(
                gl,
                `#version 300 es
layout(location=0) in vec2 pos;
layout(location=1) in vec3 color;

uniform mat3 u_cameraMat;

flat out mediump vec3 f_color;

void main() {
    vec3 viewPos = u_cameraMat * vec3(pos, 1.0);

    gl_Position = vec4(viewPos.xy, 0.0, 1.0);
    f_color = color;
}`,

                `#version 300 es
precision mediump float;

flat in vec3 f_color;

out vec4 fragColor;

void main() {
    fragColor = vec4(f_color, 1.0);
}`
            )
        ];
        this.vao = gl.createVertexArray();

        gl.bindVertexArray(this.vao);

        this.posBuffer.bindBuffer();
        gl.enableVertexAttribArray(0);
        gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 12, 0);

        this.posBuffer.bindBuffer();
        gl.enableVertexAttribArray(1);
        gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 12, 8);

        this.indBuffer.bindBuffer();

        gl.bindVertexArray(null);
    }

    public addStroke(strokeType: number, strokeWidth: number, color: [number, number, number], points: Vector2[]) {
        const vertexSize = (2 * 4 + 4);
        const pointStart = this.posBuffer.getLength() / vertexSize;
        const indexStart = this.indBuffer.getLength() / 4;

        const writeVertex = (pos: Vector2, offset: number, view: DataView) => {
            view.setFloat32(offset, pos.x, true); offset += 4;
            view.setFloat32(offset, pos.y, true); offset += 4;
            view.setUint8(offset, color[0]); offset += 1;
            view.setUint8(offset, color[1]); offset += 1;
            view.setUint8(offset, color[2]); offset += 1;
            view.setUint8(offset, 255); offset += 1;
        }

        if (points.length == 1) {
            const circlePoints = 8;
            const posView = new DataView(new ArrayBuffer(vertexSize * (circlePoints + 1)));

            const ind = new Uint32Array(circlePoints * 3);

            let offset = 0;

            writeVertex(points[0], offset, posView);
            offset += vertexSize;

            const h = new Vector2();

            for (let i = 0; i < circlePoints; i++) {
                const a = 2 * Math.PI * (i / circlePoints);

                const c = Math.cos(a), s = Math.sin(a);

                h.x = c;
                h.y = s;
                h.add(points[0]);

                writeVertex(h, offset, posView);
                offset += vertexSize;

                ind[i * 3 + 0] = pointStart;
                ind[i * 3 + 1] = pointStart + (i + 1);
                ind[i * 3 + 2] = pointStart + ((i + 1) % circlePoints) + 1;
            }

            this.posBuffer.addData(posView.buffer);
            this.indBuffer.addData(ind.buffer);

            const indexEnd = this.indBuffer.getLength() / 4;

            this.strokes.push(new StrokeInfo(indexStart, indexEnd - indexStart, strokeType));
            return;
        } else {
            const ptData = new DataView(new ArrayBuffer(vertexSize * 5));
            const indData = new Uint32Array(9);


            const prev = new Vector2();
            prev.copy(points[0]);
            const prevDir = new Vector2();

            let isFirst = true;

            const h = new Vector2();
            const h2 = new Vector2();

            for (let i = 1; i < points.length; i++) {
                let offset = 0;
                const numPoints = this.posBuffer.getLength() / vertexSize;
                console.log("Num Points", numPoints);

                const nextPoint = points[i];
                h.subVectors(nextPoint, prev);

                const c = h.cross(prevDir);

                prevDir.copy(h);

                h.normalize();
                h.perp();

                h.scale(strokeWidth / 2);

                console.log("Prev Up", numPoints + offset / vertexSize);
                h2.addVectors(prev, h);
                writeVertex(h2, offset, ptData);
                offset += vertexSize;


                console.log("Prev Down", numPoints + offset / vertexSize);
                h2.subVectors(prev, h);
                writeVertex(h2, offset, ptData);
                offset += vertexSize;

                console.log("Prev", numPoints + offset / vertexSize);
                writeVertex(prev, offset, ptData);
                offset += vertexSize;

                console.log("Next Up", numPoints + offset / vertexSize);
                h2.addVectors(nextPoint, h);
                writeVertex(h2, offset, ptData);
                offset += vertexSize;

                console.log("Next Down", numPoints + offset / vertexSize);
                h2.subVectors(nextPoint, h);
                writeVertex(h2, offset, ptData);
                offset += vertexSize;

                let triCount = 2;

                indData[0] = numPoints + 0;
                indData[1] = numPoints + 1;
                indData[2] = numPoints + 3;
                indData[3] = numPoints + 1;
                indData[4] = numPoints + 3;
                indData[5] = numPoints + 4;

                if (!isFirst) {
                    if (c > 0) {
                        indData[6] = numPoints - 1;
                        indData[7] = numPoints;
                        indData[8] = numPoints + 1;
                    } else {
                        indData[6] = numPoints - 2;
                        indData[7] = numPoints;
                        indData[8] = numPoints + 2;
                    }

                    triCount += 1;

                }

                this.posBuffer.addData(ptData.buffer);
                this.indBuffer.addData(indData.buffer, triCount * 3 * 4);

                prev.copy(nextPoint);
                isFirst = false;
            }
        }

        const indexEnd = this.indBuffer.getLength() / 4;

        this.strokes.push(new StrokeInfo(indexStart, indexEnd - indexStart, strokeType));
    }

    public drawStrokes(camera: Camera) {
        const { gl, strokes, programs, vao } = this;

        gl.bindVertexArray(vao);

        for (const i of strokes) {
            const p = programs[i.strokeType];
            p.bind();

            camera.setViewProjMatrix(gl, p.locations["u_cameraMat"]);

            gl.drawElements(gl.TRIANGLES, i.indexCount, gl.UNSIGNED_INT, i.indexStart * 4);
        }

        gl.bindVertexArray(null);
    }
}

const viewer = document.getElementById("viewer") as HTMLCanvasElement;
viewer.width = window.innerWidth;
viewer.height = window.innerHeight;

const gl = viewer.getContext("webgl2")!;

const camera = new Camera();

camera.size.set(window.innerWidth, window.innerHeight);

const drawer = new StrokeBuffer(gl);

drawer.addStroke(0, 100, [0, 128, 0], [new Vector2(100, 100), new Vector2(150, 150), new Vector2(200, 300)]);
drawer.addStroke(0, 100, [255, 255, 0], [new Vector2(-100, -100), new Vector2(-150, -150), new Vector2(-200, -300)]);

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
    gl.viewport(0, 0, viewer.width, viewer.height);
    gl.clearColor(1.0, 1.0, 1.0, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT);

    drawer.drawStrokes(camera);
}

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

function resetView() {
    camera.position.set(0);
    camera.size.set(viewer.width, viewer.height);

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

    viewer.width = window.innerWidth;
    viewer.height = window.innerHeight;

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
