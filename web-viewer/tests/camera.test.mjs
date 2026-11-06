// Regression tests for Camera zoom/pan math in script.ts.
// Run with:  node tests/camera.test.mjs   (Node 22.18+, no dependencies)
//
// script.ts is a classic browser script with DOM/WebGL side effects at the bottom, so it
// can't be imported. Instead we cut out the Vector2 and Camera classes, strip the types
// and evaluate them in a vm, so the tests exercise the real code without touching script.ts.

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { stripTypeScriptTypes } from "node:module";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const source = fs.readFileSync(path.join(here, "..", "script.ts"), "utf8");

const start = source.indexOf("class Vector2");
const end = source.indexOf("// ---- Note file parsing");
assert.ok(start >= 0 && end > start, "could not locate Vector2/Camera in script.ts");

const js = stripTypeScriptTypes(source.slice(start, end));
const { Vector2, Camera } = vm.runInNewContext(`${js}\n({ Vector2, Camera })`);

const EPS = 1e-9;
// The view matrix is a Float32Array, so anything read back through it has ~1e-7 precision
const F32_EPS = 1e-5;

function approx(actual, expected, msg, eps = EPS) {
    assert.ok(
        Math.abs(actual - expected) < eps,
        `${msg}: expected ${expected}, got ${actual}`
    );
}

function makeCamera(px = 0, py = 0, sx = 800, sy = 600) {
    const cam = new Camera();
    cam.position.set(px, py);
    cam.size.set(sx, sy);
    return cam;
}

// Runs the real setViewProjMatrix with a fake GL and returns where a world point lands in
// clip space (what the vertex shader computes: u_cameraMat * vec3(pos, 1)). Column-major.
function worldToClip(cam, world) {
    let m;
    cam.setViewProjMatrix({ uniformMatrix3fv: (_loc, _transpose, mat) => { m = mat; } }, {});
    return {
        x: m[0] * world.x + m[3] * world.y + m[6],
        y: m[1] * world.x + m[4] * world.y + m[7],
    };
}

const tests = [];
const test = (name, fn) => tests.push({ name, fn });

// ---- zoomAbout --------------------------------------------------------------------------

test("zoomAbout: the world point under the cursor stays fixed", () => {
    const locals = [[0, 0], [-1, -1], [1, 1], [0.5, -0.25], [-0.8, 0.9]];

    for (const [lx, ly] of locals) {
        for (const [factor, exponent] of [[2, 1], [0.5, 1], [1.1, 5], [0.9, 5]]) {
            const cam = makeCamera(120, -40, 800, 600);
            const local = new Vector2(lx, ly);
            const before = cam.localToWorld(local);

            cam.zoomAbout(local, factor, exponent);

            const after = cam.localToWorld(local);
            approx(after.x, before.x, `x (${lx},${ly}) f=${factor} e=${exponent}`);
            approx(after.y, before.y, `y (${lx},${ly}) f=${factor} e=${exponent}`);
        }
    }
});

test("zoomAbout: factor above 1 magnifies (visible area shrinks)", () => {
    const cam = makeCamera(0, 0, 800, 600);
    cam.zoomAbout(new Vector2(0), 2, 1);
    approx(cam.size.x, 400, "size.x");
    approx(cam.size.y, 300, "size.y");
});

test("zoomAbout: exponent is applied to the factor", () => {
    const cam = makeCamera(0, 0, 800, 600);
    cam.zoomAbout(new Vector2(0), 2, 3); // 2^3 = 8
    approx(cam.size.x, 100, "size.x");
    approx(cam.size.y, 75, "size.y");
});

test("zoomAbout: zero, negative and NaN factors are ignored", () => {
    for (const factor of [0, -1, NaN]) {
        const cam = makeCamera(10, 20, 800, 600);
        cam.zoomAbout(new Vector2(0.3, -0.3), factor, 1);
        approx(cam.size.x, 800, `size.x for ${factor}`);
        approx(cam.size.y, 600, `size.y for ${factor}`);
        approx(cam.position.x, 10, `pos.x for ${factor}`);
        approx(cam.position.y, 20, `pos.y for ${factor}`);
    }
});

test("zoomAbout: zooming in then out by the same factor restores the camera", () => {
    const cam = makeCamera(33, -77, 800, 600);
    const local = new Vector2(0.4, -0.6);

    cam.zoomAbout(local, 1.7, 1);
    cam.zoomAbout(local, 1 / 1.7, 1);

    approx(cam.size.x, 800, "size.x");
    approx(cam.size.y, 600, "size.y");
    approx(cam.position.x, 33, "pos.x");
    approx(cam.position.y, -77, "pos.y");
});

// ---- projection consistency (what the user actually sees) -------------------------------

test("projection: camera position lands at the center of the screen", () => {
    const cam = makeCamera(120, -40, 800, 600);
    const clip = worldToClip(cam, cam.position);
    approx(clip.x, 0, "clip.x", F32_EPS);
    approx(clip.y, 0, "clip.y", F32_EPS);
});

test("projection: zoom pivot stays put on screen, in clip space", () => {
    // The point under the cursor must not move on screen when zooming. Screen coords map to
    // clip as x -> x, y -> -y (top of the window is clip +1).
    for (const [lx, ly] of [[-1, -1], [1, 1], [0.5, -0.25], [-0.8, 0.9]]) {
        const cam = makeCamera(120, -40, 800, 600);
        const local = new Vector2(lx, ly);

        // World point that is currently drawn under the cursor: clip = (lx, -ly)
        const sx = cam.size.x, sy = cam.size.y;
        const world = new Vector2(
            cam.position.x + lx * sx / 2,
            cam.position.y - ly * sy / 2
        );
        const clipBefore = worldToClip(cam, world);
        approx(clipBefore.x, lx, "setup clip.x", F32_EPS);
        approx(clipBefore.y, -ly, "setup clip.y", F32_EPS);

        cam.zoomAbout(local, 2, 1);

        const clipAfter = worldToClip(cam, world);
        approx(clipAfter.x, lx, `clip.x after zoom (${lx},${ly})`, F32_EPS);
        approx(clipAfter.y, -ly, `clip.y after zoom (${lx},${ly})`, F32_EPS);
    }
});

// ---- panLocal ---------------------------------------------------------------------------

test("pan: panByPixels(last - next) makes content follow the finger", () => {
    // Mirrors the pointermove handler: finger moves by (fx, fy) local units (screen: +x right,
    // +y down), the viewer calls camera.panLocal with the *opposite* delta (last - next).
    // The content under the finger must move the same way on screen.
    for (const [fx, fy] of [[0.2, 0], [-0.2, 0], [0, 0.3], [0, -0.3], [0.1, -0.4]]) {
        const cam = makeCamera(50, 25, 800, 600);
        const world = new Vector2(70, 10);
        const before = worldToClip(cam, world);

        cam.panLocal(new Vector2(-fx, -fy));

        const after = worldToClip(cam, world);
        approx(after.x - before.x, fx, `content dx for finger (${fx},${fy})`, F32_EPS);
        // screen +y (down) is clip -y
        approx(after.y - before.y, -fy, `content dy for finger (${fx},${fy})`, F32_EPS);
    }
});

test("pan: panning does not change zoom", () => {
    const cam = makeCamera(0, 0, 800, 600);
    cam.panLocal(new Vector2(0.5, -0.5));
    approx(cam.size.x, 800, "size.x");
    approx(cam.size.y, 600, "size.y");
});

// ---- runner -----------------------------------------------------------------------------

let failed = 0;
for (const { name, fn } of tests) {
    try {
        fn();
        console.log(`  ok    ${name}`);
    } catch (err) {
        failed++;
        console.log(`  FAIL  ${name}\n        ${err.message}`);
    }
}

console.log(`\n${tests.length - failed}/${tests.length} passed`);
process.exit(failed ? 1 : 0);
