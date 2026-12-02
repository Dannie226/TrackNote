// Fitting the view to a box, like zooming to a lasso selection: the whole
// box shows, centered and as large as it fits, with the view's shape and
// turn kept

#include "./Check.hpp"
#include "Camera.hpp"
#include "editor/ViewZoom.hpp"

#include <cmath>
#include <string>

static bool Near(double a, double b) { return std::fabs(a - b) < 1e-9; }

static const Vector2 kCanvas(800, 600);
constexpr double kFill = 1 - 2 * kFitMargin; // the box's share of the view

// How far out the box's corners land in the view's -1 to 1 space, on
// each axis
static Vector2 CornerReach(const Camera& camera, const WorldBox& box) {
    Vector2 reach(0, 0);
    for (double x : {box.x0, box.x1}) {
        for (double y : {box.y0, box.y1}) {
            Vector2 local = camera.WorldSpaceToLocal(Vector2(x, y));
            reach.x = std::max(reach.x, std::fabs(local.x));
            reach.y = std::max(reach.y, std::fabs(local.y));
        }
    }
    return reach;
}

static Camera StartCamera() {
    return Camera(kCanvas / 2, kCanvas);
}

// Wider than the view: the width sets the zoom, and the box reaches the
// margin at the sides
static void TestWideBox() {
    WorldBox box{100, 200, 500, 260};
    Camera fitted = FitCameraToBox(StartCamera(), box, kCanvas);
    CHECK(Near(fitted.GetPosition().x, 300) && Near(fitted.GetPosition().y, 230));
    Vector2 reach = CornerReach(fitted, box);
    CHECK(Near(reach.x, kFill));
    CHECK(reach.y < kFill);
    CHECK(Near(fitted.GetSize().x, 400 / kFill));
}

// Taller than the view: the height sets it
static void TestTallBox() {
    WorldBox box{100, 50, 140, 450};
    Camera fitted = FitCameraToBox(StartCamera(), box, kCanvas);
    Vector2 reach = CornerReach(fitted, box);
    CHECK(Near(reach.y, kFill));
    CHECK(reach.x < kFill);
    CHECK(Near(fitted.GetSize().y, 400 / kFill));
}

// The view keeps the canvas's shape and its turn
static void TestKeepsShapeAndTurn() {
    Camera camera = StartCamera();
    camera.SetRotation(0.6);
    WorldBox box{-50, 10, 220, 90};
    Camera fitted = FitCameraToBox(camera, box, kCanvas);
    CHECK(Near(fitted.GetSize().y / fitted.GetSize().x, 600.0 / 800.0));
    CHECK(Near(fitted.GetRotation(), 0.6));
    // Turned, the box's corners still all show, and it's as big as fits
    Vector2 reach = CornerReach(fitted, box);
    CHECK(reach.x <= kFill + 1e-9 && reach.y <= kFill + 1e-9);
    CHECK(Near(reach.x, kFill) || Near(reach.y, kFill));
}

// Where the view was and how far in doesn't matter, only its turn
static void TestFromAnyView() {
    WorldBox box{10, 20, 90, 70};
    Camera near(Vector2(-3000, 50), Vector2(16, 12));
    Camera far(Vector2(500, 9000), Vector2(8000, 6000));
    Camera a = FitCameraToBox(near, box, kCanvas);
    Camera b = FitCameraToBox(far, box, kCanvas);
    CHECK(Near(a.GetPosition().x, b.GetPosition().x) &&
          Near(a.GetPosition().y, b.GetPosition().y));
    CHECK(Near(a.GetSize().x, b.GetSize().x) &&
          Near(a.GetSize().y, b.GetSize().y));
}

// A dot or a thin line zooms in no further than the limit
static void TestZoomLimit() {
    WorldBox dot{300, 300, 300, 300};
    Camera fitted = FitCameraToBox(StartCamera(), dot, kCanvas);
    CHECK(Near(kCanvas.x / fitted.GetSize().x, kMaxFitZoom));
    CHECK(Near(fitted.GetPosition().x, 300) && Near(fitted.GetPosition().y, 300));

    WorldBox line{100, 300, 110, 300}; // 10 wide, nothing tall
    fitted = FitCameraToBox(StartCamera(), line, kCanvas);
    CHECK(Near(kCanvas.x / fitted.GetSize().x, kMaxFitZoom));

    // A box bigger than the canvas zooms out instead
    WorldBox big{0, 0, 4000, 3000};
    fitted = FitCameraToBox(StartCamera(), big, kCanvas);
    CHECK(kCanvas.x / fitted.GetSize().x < 1);
    CHECK(Near(CornerReach(fitted, big).x, kFill));
}

// Nothing to fit, or nowhere to fit it: the view stays as it was
static void TestNothingToFit() {
    Camera camera(Vector2(12, 34), Vector2(400, 300));
    WorldBox insideOut{100, 100, 50, 200};
    Camera same = FitCameraToBox(camera, insideOut, kCanvas);
    CHECK(Near(same.GetPosition().x, 12) && Near(same.GetSize().x, 400));
    same = FitCameraToBox(camera, WorldBox{0, 0, 10, 10}, Vector2(0, 600));
    CHECK(Near(same.GetPosition().x, 12) && Near(same.GetSize().x, 400));
}

static bool SameCamera(const Camera& a, const Camera& b) {
    return Near(a.GetPosition().x, b.GetPosition().x) &&
           Near(a.GetPosition().y, b.GetPosition().y) &&
           Near(a.GetSize().x, b.GetSize().x) &&
           Near(a.GetSize().y, b.GetSize().y) &&
           Near(a.GetRotation(), b.GetRotation());
}

// Zoom to a box, then Previous view puts the view back exactly, turn and
// all
static void TestBackAfterFit() {
    ViewHistory history;
    CHECK(!history.CanGoBack());
    Camera camera(Vector2(123, 456), Vector2(640, 480));
    camera.SetRotation(0.4);
    Camera before = camera;

    history.Remember(camera, kCanvas);
    camera = FitCameraToBox(camera, WorldBox{10, 20, 90, 70}, kCanvas);
    CHECK(!SameCamera(camera, before));
    CHECK(history.CanGoBack());

    CHECK(history.Back(kCanvas, camera));
    CHECK(SameCamera(camera, before));
    CHECK(!history.CanGoBack());
}

// Several jumps go back newest first, one per press
static void TestBackInOrder() {
    ViewHistory history;
    Camera a(Vector2(1, 1), Vector2(800, 600));
    Camera b(Vector2(2, 2), Vector2(400, 300));
    Camera c(Vector2(3, 3), Vector2(200, 150));
    history.Remember(a, kCanvas);
    history.Remember(b, kCanvas);
    history.Remember(c, kCanvas);
    CHECK(history.Size() == 3);

    Camera out = a;
    CHECK(history.Back(kCanvas, out) && SameCamera(out, c));
    CHECK(history.Back(kCanvas, out) && SameCamera(out, b));
    CHECK(history.Back(kCanvas, out) && SameCamera(out, a));
    // Nothing left: the view stays where it is
    Camera here(Vector2(9, 9), Vector2(100, 75));
    out = here;
    CHECK(!history.Back(kCanvas, out));
    CHECK(SameCamera(out, here));
}

// Jumping twice from the same view keeps it once, so one press goes back
static void TestSameViewKeptOnce() {
    ViewHistory history;
    Camera a(Vector2(5, 5), Vector2(800, 600));
    history.Remember(a, kCanvas);
    history.Remember(a, kCanvas);
    CHECK(history.Size() == 1);
}

// Only the newest views are kept, so the oldest drop off
static void TestKeepsNewest() {
    ViewHistory history;
    for (size_t i = 0; i < ViewHistory::kMaxViews + 5; i++) {
        history.Remember(Camera(Vector2(double(i), 0), kCanvas), kCanvas);
    }
    CHECK(history.Size() == ViewHistory::kMaxViews);
    Camera out(Vector2(), kCanvas);
    CHECK(history.Back(kCanvas, out));
    CHECK(Near(out.GetPosition().x, double(ViewHistory::kMaxViews + 4)));
    while (history.Back(kCanvas, out)) {
    }
    // The oldest kept is the sixth one remembered
    CHECK(Near(out.GetPosition().x, 5));
}

// Opening another note forgets the views
static void TestClear() {
    ViewHistory history;
    history.Remember(Camera(Vector2(), kCanvas), kCanvas);
    history.Clear();
    CHECK(!history.CanGoBack());
}

/*
 * The window was resized since the jump: the view comes back centered on
 * the same point and zoomed the same, sized to the new canvas
 */
static void TestBackAfterResize() {
    ViewHistory history;
    // Zoomed in 2x on an 800x600 canvas
    Camera camera(Vector2(300, 200), Vector2(400, 300));
    history.Remember(camera, kCanvas);
    Vector2 bigger(1200, 600);
    Camera out(Vector2(), bigger);
    CHECK(history.Back(bigger, out));
    CHECK(Near(out.GetPosition().x, 300) && Near(out.GetPosition().y, 200));
    CHECK(Near(bigger.x / out.GetSize().x, 2));
    CHECK(Near(out.GetSize().y / out.GetSize().x, 600.0 / 1200.0));
}

// Zoom to a selection fits it and remembers the view it left, so Previous
// view comes straight back
static void TestJumpToBox() {
    ViewHistory history;
    Camera camera = StartCamera();
    Camera before = camera;
    WorldBox box{100, 200, 500, 260};

    camera = JumpToBox(history, camera, box, kCanvas);
    CHECK(SameCamera(camera, FitCameraToBox(before, box, kCanvas)));
    CHECK(history.Size() == 1);

    // Zooming to a second selection from there, then back twice
    WorldBox small{300, 220, 320, 240};
    Camera fitted = camera;
    camera = JumpToBox(history, camera, small, kCanvas);
    CHECK(history.Size() == 2);
    CHECK(history.Back(kCanvas, camera) && SameCamera(camera, fitted));
    CHECK(history.Back(kCanvas, camera) && SameCamera(camera, before));
}

// Nothing selected or nowhere to show it: no jump, and nothing to go
// back to
static void TestJumpToNothing() {
    ViewHistory history;
    Camera camera = StartCamera();
    WorldBox insideOut{10, 10, 0, 0};
    Camera same = JumpToBox(history, camera, insideOut, kCanvas);
    CHECK(SameCamera(same, camera));
    same = JumpToBox(history, camera, WorldBox{0, 0, 10, 10}, Vector2(0, 0));
    CHECK(SameCamera(same, camera));
    CHECK(!history.CanGoBack());
}

static const std::string kTimes = "\xC3\x97"; // ×
static const std::string kOver = "\xC3\xB7";  // ÷

// Near 100% the level reads as a percent
static void TestZoomLabelPercent() {
    CHECK(ZoomLabel(1.0) == "100%");
    CHECK(ZoomLabel(1.25) == "125%");
    CHECK(ZoomLabel(0.5) == "50%");
    CHECK(ZoomLabel(kPercentMin) == "10%");
    CHECK(ZoomLabel(kPercentMax) == "1000%");
}

// Further in or out it's a factor, the same either way, and never 0%
static void TestZoomLabelFactor() {
    CHECK(ZoomLabel(40) == kTimes + "40");
    CHECK(ZoomLabel(1.0 / 40) == kOver + "40");
    CHECK(ZoomLabel(0.004) == kOver + "250"); // what used to read 0%
    CHECK(ZoomLabel(2500) == kTimes + "2.5k");
    CHECK(ZoomLabel(1.0 / 25000) == kOver + "25k");
    CHECK(ZoomLabel(3.2e6) == kTimes + "3.2M");
    CHECK(ZoomLabel(1.0 / 7e9) == kOver + "7.0B");
    CHECK(ZoomLabel(1e15) == kTimes + "1e15");
    CHECK(ZoomLabel(1e-20) == kOver + "1e20");
    // However far out, it's never a zero
    for (double zoom = 1; zoom > 1e-300; zoom /= 7) {
        std::string label = ZoomLabel(zoom);
        CHECK(label != "0%" && label != kOver + "0");
    }
}

// Just under a unit rounds up to it, not to 1000 of the smaller one
static void TestShortNumberEdges() {
    CHECK(ShortNumber(999) == "999");
    CHECK(ShortNumber(999.6) == "1.0k");
    CHECK(ShortNumber(9999) == "10k");
    CHECK(ShortNumber(999999) == "1.0M");
    CHECK(ShortNumber(9.997e11) == "1e12");
}

// Not a zoom at all: a mark instead of a number
static void TestZoomLabelBroken() {
    CHECK(ZoomLabel(0) == "?");
    CHECK(ZoomLabel(-2) == "?");
    CHECK(ZoomLabel(std::nan("")) == "?");
    CHECK(ZoomLabel(INFINITY) == "?");
}

int main() {
    TestZoomLabelPercent();
    TestZoomLabelFactor();
    TestShortNumberEdges();
    TestZoomLabelBroken();
    TestJumpToBox();
    TestJumpToNothing();
    TestWideBox();
    TestTallBox();
    TestKeepsShapeAndTurn();
    TestFromAnyView();
    TestZoomLimit();
    TestNothingToFit();
    TestBackAfterFit();
    TestBackInOrder();
    TestSameViewKeptOnce();
    TestKeepsNewest();
    TestClear();
    TestBackAfterResize();
    return CheckResult("ViewZoomTests");
}
