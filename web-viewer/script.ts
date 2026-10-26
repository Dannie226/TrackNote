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
    }

    public copy(v: Vector2) {
        this.x = v.x;
        this.y = v.y;
    }

    public addVectors(a: Vector2, b: Vector2) {
        this.x = a.x + b.x;
        this.y = a.y + b.y;
    }

    public add(v: Vector2) {
        this.addVectors(this, v);
    }

    public subVectors(a: Vector2, b: Vector2) {
        this.x = a.x - b.x;
        this.y = a.y - b.y;
    }

    public sub(v: Vector2) {
        this.subVectors(this, v);
    }

    public scaleVector(v: Vector2, s: number) {
        this.x = v.x * s;
        this.y = v.y * s;
    }

    public scale(s: number) {
        this.scaleVector(this, s);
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
    }

    public perp() {
        const tmp = this.x;

        this.x = this.y;
        this.y = -tmp;
    }
}

class Camera {
    public position: Vector2;
    public size: Vector2;

    public constructor() {
        this.position = new Vector2();
        this.size = new Vector2(1);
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

gl.clearColor(1.0, 1.0, 1.0, 1.0);

gl.clear(gl.COLOR_BUFFER_BIT);

drawer.drawStrokes(camera);
