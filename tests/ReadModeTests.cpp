#include "input/InputManager.h"

#include "Check.hpp"

#include <GLFW/glfw3.h>

#include <cmath>
#include <memory>
#include <vector>

/*
 * Read mode in InputManager: nothing draws, and a one finger click and
 * drag on the pad pans the view as if it were a two finger drag
 */

// Reports whatever the test put in brushes, every poll
class FakeBackend : public InputBackend {
  public:
    std::vector<BrushDetails> brushes;

    void poll(const InputContext&, std::vector<BrushDetails>& out) override {
        out.insert(out.end(), brushes.begin(), brushes.end());
    }
};

static constexpr float kWidth = 800.0f;
static constexpr float kHeight = 600.0f;
static constexpr double kFrame = 1.0 / 60.0;

// The pad maps onto the whole canvas, touchpad contacts can draw
static InputContext Context(bool readMode) {
    InputContext ctx;
    ctx.canvasWidth = kWidth;
    ctx.canvasHeight = kHeight;
    ctx.touchpadDraws = true;
    ctx.trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    ctx.readMode = readMode;
    return ctx;
}

struct Rig {
    InputManager input;
    FakeBackend* backend;
    double time = 100.0;

    Rig() {
        auto fake = std::make_unique<FakeBackend>();
        backend = fake.get();
        input.addBackend(std::move(fake));
    }

    // One frame later
    void Update(const InputContext& ctx, bool uiWantsMouse = false) {
        time += kFrame;
        glfwSetTime(time);
        input.update(ctx, uiWantsMouse);
    }

    // A single finger is held back a moment in case a second one lands,
    // so this is the frame its stroke starts on
    void Land(const InputContext& ctx) {
        Update(ctx);
        time += 0.1;
        Update(ctx);
    }
};

static BrushDetails Finger(float x, float y) {
    return {BrushSource::Touchpad, 0, x, y};
}

static BrushDetails MouseDown(float x, float y) {
    return {BrushSource::Mouse, 0, x, y};
}

static bool HasPhase(const std::vector<BrushEvent>& events, BrushPhase phase) {
    for (const BrushEvent& event : events) {
        if (event.phase == phase) {
            return true;
        }
    }
    return false;
}

// Out of read mode a finger on the pad draws, so the other tests mean
// something when they see no events
static void TestFingerDrawsOutsideReadMode() {
    Rig rig;
    rig.backend->brushes = {Finger(0.5f, 0.5f)};
    rig.Land(Context(false));
    CHECK(rig.input.events().size() == 1);
    CHECK(HasPhase(rig.input.events(), BrushPhase::Down));
    // The middle of the pad is the middle of the canvas
    CHECK(std::abs(rig.input.events()[0].x - kWidth / 2) < 1.0f);
    CHECK(std::abs(rig.input.events()[0].y - kHeight / 2) < 1.0f);
}

static void TestFingerDoesNotDrawInReadMode() {
    Rig rig;
    InputContext ctx = Context(true);
    for (int i = 0; i < 10; i++) {
        rig.backend->brushes = {Finger(0.3f + i * 0.02f, 0.5f)};
        rig.Update(ctx);
        CHECK(rig.input.events().empty());
    }
}

static void TestMouseDoesNotDrawInReadMode() {
    Rig rig;
    InputContext ctx = Context(true);
    ctx.mouseDraws = false;
    for (int i = 0; i < 10; i++) {
        rig.backend->brushes = {MouseDown(100.0f + i * 10, 200.0f)};
        rig.Update(ctx);
        CHECK(rig.input.events().empty());
    }
}

// The finger still shows on the trackpad area window in read mode
static void TestPadFingerStillReported() {
    Rig rig;
    rig.backend->brushes = {Finger(0.25f, 0.75f)};
    rig.Update(Context(true));
    float x = 0;
    float y = 0;
    CHECK(rig.input.padFinger(x, y));
    CHECK(std::abs(x - 0.25f) < 1e-5f && std::abs(y - 0.75f) < 1e-5f);
}

/*
 * Drags one finger sideways for a while, with the pad clicked when
 * clicked is set, and adds up the pan it caused
 */
struct Pan {
    double dx = 0;
    double dy = 0;
};

static Pan DragFinger(Rig& rig, const InputContext& ctx, bool clicked,
                      float fromX, float toX, bool uiWantsMouse = false) {
    Pan pan;
    constexpr int kSteps = 40;
    // Down and still first, so the gesture sees the fingers together
    for (int i = 0; i < 10; i++) {
        rig.backend->brushes = {Finger(fromX, 0.5f)};
        if (clicked) {
            rig.backend->brushes.push_back(MouseDown(400, 300));
        }
        rig.Update(ctx, uiWantsMouse);
    }
    for (int i = 1; i <= kSteps; i++) {
        float x = fromX + (toX - fromX) * i / kSteps;
        rig.backend->brushes = {Finger(x, 0.5f)};
        if (clicked) {
            rig.backend->brushes.push_back(MouseDown(400, 300));
        }
        rig.Update(ctx, uiWantsMouse);
        CHECK(rig.input.events().empty()); // panning never draws
        pan.dx += rig.input.viewDelta().dx;
        pan.dy += rig.input.viewDelta().dy;
    }
    return pan;
}

static void TestClickDragPansRight() {
    Rig rig;
    Pan pan = DragFinger(rig, Context(true), true, 0.3f, 0.6f);
    // The view follows the finger. The gesture locks after a little travel,
    // so it pans a bit less than the whole 0.3 of the pad
    CHECK(pan.dx > 0.1 * kWidth);
    CHECK(pan.dx <= 0.3 * kWidth + 1);
    CHECK(std::abs(pan.dy) < 0.1 * std::abs(pan.dx));
}

static void TestClickDragPansLeft() {
    Rig rig;
    Pan pan = DragFinger(rig, Context(true), true, 0.7f, 0.4f);
    CHECK(pan.dx < -0.1 * kWidth);
}

// Without the click a lone finger is just resting on the pad
static void TestDragWithoutClickDoesNotPan() {
    Rig rig;
    Pan pan = DragFinger(rig, Context(true), false, 0.3f, 0.6f);
    CHECK(pan.dx == 0 && pan.dy == 0);
}

// A press that began on a button or window isn't a click on the canvas
static void TestClickOnUiDoesNotPan() {
    Rig rig;
    Pan pan = DragFinger(rig, Context(true), true, 0.3f, 0.6f, true);
    CHECK(pan.dx == 0 && pan.dy == 0);
}

// The same click and drag out of read mode draws instead of panning
static void TestClickDragDrawsOutsideReadMode() {
    Rig rig;
    InputContext ctx = Context(false);
    rig.backend->brushes = {Finger(0.3f, 0.5f), MouseDown(400, 300)};
    rig.Land(ctx);
    CHECK(HasPhase(rig.input.events(), BrushPhase::Down));
    CHECK(rig.input.events()[0].source == BrushSource::Touchpad);
    rig.backend->brushes = {Finger(0.4f, 0.5f), MouseDown(400, 300)};
    rig.Update(ctx);
    CHECK(HasPhase(rig.input.events(), BrushPhase::Drawing));
    CHECK(rig.input.viewDelta().dx == 0);
}

// Turning read mode on mid stroke ends the stroke, it doesn't leave it
// hanging
static void TestReadModeEndsStroke() {
    Rig rig;
    rig.backend->brushes = {Finger(0.5f, 0.5f)};
    rig.Land(Context(false));
    CHECK(HasPhase(rig.input.events(), BrushPhase::Down));
    rig.Update(Context(true));
    CHECK(rig.input.events().size() == 1);
    CHECK(HasPhase(rig.input.events(), BrushPhase::Up));
    rig.Update(Context(true));
    CHECK(rig.input.events().empty());
}

int main() {
    // No window is needed, only glfwGetTime, so the null platform keeps
    // this running without a display
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
    if (!glfwInit()) {
        std::fprintf(stderr, "ReadModeTests: glfwInit failed\n");
        return 1;
    }

    TestFingerDrawsOutsideReadMode();
    TestFingerDoesNotDrawInReadMode();
    TestMouseDoesNotDrawInReadMode();
    TestPadFingerStillReported();
    TestClickDragPansRight();
    TestClickDragPansLeft();
    TestDragWithoutClickDoesNotPan();
    TestClickOnUiDoesNotPan();
    TestClickDragDrawsOutsideReadMode();
    TestReadModeEndsStroke();

    glfwTerminate();
    return CheckResult("ReadModeTests");
}
