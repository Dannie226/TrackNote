// When autosave decides a note should be saved: after it changes, once the
// user has stopped for the delay, never mid action, and not over and over
// after a save fails

#include "./Check.hpp"
#include "editor/Autosave.hpp"
#include "editor/Canvas.hpp"

// Versions told apart by their comment revision, which is all a timer
// compares besides the change
static NoteVersion Version(uint64_t n) { return {{}, n}; }

constexpr double kDelay = AutosaveTimer::kDefaultDelay;

static void TestWaitsForTheDelay() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    timer.Update(1.0, Version(1), false); // a change at 1s
    CHECK(!timer.Due(1.0 + kDelay - 0.1, true));
    CHECK(timer.Due(1.0 + kDelay, true));
}

static void TestNothingToSave() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    // Sitting still with no unsaved changes, like a note just opened or
    // just saved by hand
    CHECK(!timer.Due(100.0, false));
}

// Each change starts the wait over, so a note being written in steadily
// isn't saved until the user stops
static void TestChangesRestartTheWait() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    for (int i = 1; i <= 10; i++) {
        timer.Update(i * 1.0, Version(i), false);
        CHECK(!timer.Due(i * 1.0, true));
    }
    CHECK(!timer.Due(10.0 + kDelay - 0.1, true));
    CHECK(timer.Due(10.0 + kDelay, true));
}

// Mid stroke, mid drag or typing in a text box never saves, and the wait
// starts once the action ends
static void TestNotWhileBusy() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    timer.Update(1.0, Version(1), false);
    timer.Update(2.0, Version(1), true); // starts a long stroke
    timer.Update(20.0, Version(1), true);
    CHECK(!timer.Due(20.0, true));
    timer.Update(21.0, Version(2), false); // the stroke ends
    CHECK(!timer.Due(21.0 + kDelay - 0.1, true));
    CHECK(timer.Due(21.0 + kDelay, true));
}

// While a save is in flight, like an upload, it isn't started again
static void TestNotWhileSaving() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    timer.Update(1.0, Version(1), false);
    CHECK(timer.Due(10.0, true));
    timer.Started();
    CHECK(!timer.Due(11.0, true));
    timer.Finished(12.0, true);
    // Saved, so the caller says there's nothing to save
    CHECK(!timer.Due(13.0, false));
}

// A failed save waits before trying again, unless the note changes
static void TestRetryAfterFailure() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    timer.Update(1.0, Version(1), false);
    timer.Started();
    timer.Finished(10.0, false);
    CHECK(!timer.Due(11.0, true));
    CHECK(!timer.Due(10.0 + AutosaveTimer::kRetryDelay - 0.1, true));
    CHECK(timer.Due(10.0 + AutosaveTimer::kRetryDelay, true));

    timer.Started();
    timer.Finished(50.0, false);
    timer.Update(51.0, Version(2), false); // a new change
    CHECK(timer.Due(51.0 + kDelay, true));
}

// The interval setting changes the wait, even one already under way
static void TestChangedDelay() {
    AutosaveTimer timer;
    CHECK(timer.Delay() == AutosaveTimer::kDefaultDelay);
    timer.SetDelay(10.0);
    timer.Reset(0.0, Version(0));
    timer.Update(1.0, Version(1), false);
    CHECK(!timer.Due(1.0 + kDelay, true));
    CHECK(!timer.Due(10.9, true));
    CHECK(timer.Due(11.0, true));

    // Shortened mid wait: due as soon as the new length has passed
    timer.Update(20.0, Version(2), false);
    CHECK(!timer.Due(21.5, true));
    timer.SetDelay(1.0);
    CHECK(timer.Due(21.5, true));
}

// Opening another note starts over, with a failed save forgotten
static void TestReset() {
    AutosaveTimer timer;
    timer.Reset(0.0, Version(0));
    timer.Started();
    timer.Finished(1.0, false);
    timer.Reset(2.0, Version(7));
    CHECK(!timer.Due(2.0 + kDelay - 0.1, true));
    CHECK(timer.Due(2.0 + kDelay, true));
}

// A note's version changes with its content, and undoing back gives the
// same version, so it counts as saved again like Canvas::IsSaved
static void TestVersionOfCanvas() {
    Canvas canvas;
    NoteVersion opened = VersionOf(canvas);

    std::vector<TextBox>& boxes = canvas.TextBoxes(0);
    boxes.push_back({10.0f, 20.0f, 280.0f, 18.0f, ""});
    boxes.back().id = canvas.NewTextBoxId();
    TextBox before = boxes.back();
    boxes.back().text = "hello";
    canvas.RecordTextBox(0, before, boxes.back());
    NoteVersion typed = VersionOf(canvas);
    CHECK(typed != opened);

    canvas.Undo();
    CHECK(VersionOf(canvas) == opened);
    canvas.Redo();
    CHECK(VersionOf(canvas) == typed);

    // Comments aren't in the undo tree, but they're part of the note
    canvas.Comments().Add(0, 1.0f, 2.0f, {"me", "Me"}, "a comment", 0);
    CHECK(VersionOf(canvas) != typed);
}

int main() {
    TestWaitsForTheDelay();
    TestNothingToSave();
    TestChangesRestartTheWait();
    TestNotWhileBusy();
    TestNotWhileSaving();
    TestRetryAfterFailure();
    TestReset();
    TestChangedDelay();
    TestVersionOfCanvas();
    return CheckResult("AutosaveTests");
}
