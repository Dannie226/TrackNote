// Fitting the view to a box, like zooming to a lasso selection: the whole
// box shows, centered and as large as it fits, with the view's shape and
// turn kept

#include "./Check.hpp"
#include "Camera.hpp"
#include "editor/ViewZoom.hpp"

#include <cmath>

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

int main() {
    TestWideBox();
    TestTallBox();
    TestKeepsShapeAndTurn();
    TestFromAnyView();
    TestZoomLimit();
    TestNothingToFit();
    return CheckResult("ViewZoomTests");
}
