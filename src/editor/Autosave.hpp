#pragma once

#include "ref/SharedRef.hpp"
#include "undo/Tree.hpp"

#include <cstdint>

class Canvas;

/*
 * Which state a note is in: the change in its undo tree, and its comments'
 * revision. Two equal versions have the same content, so undoing back to
 * a saved change counts as saved, like Canvas::IsSaved. It holds on to
 * the change, so a new change can't reuse its address
 */
struct NoteVersion {
    SharedRef<UndoTree::Node> change;
    uint64_t comments = 0;

    bool operator==(const NoteVersion& other) const {
        return change == other.change && comments == other.comments;
    }
    bool operator!=(const NoteVersion& other) const {
        return !(*this == other);
    }
};

NoteVersion VersionOf(const Canvas& canvas);

/*
 * When to autosave: once the note has unsaved changes and the user has
 * stopped editing for a while. Every change restarts the wait, and so
 * does being in the middle of something (a stroke, a shape, a text box
 * being typed in, a drag), so a note is never saved halfway through one.
 *
 * Where it saves is up to the caller. The editor has one timer for this
 * device and one for the cloud, with the same rules, so each keeps its
 * own wait after a save fails.
 *
 * Times are seconds on any clock that only goes forward
 */
class AutosaveTimer {
public:
    // How long the note has to sit still before it's saved
    static constexpr double kDefaultDelay = 3.0;
    // How long to wait after a save fails before trying again, unless the
    // note changes first
    static constexpr double kRetryDelay = 30.0;

    explicit AutosaveTimer(double delay = kDefaultDelay) : delay(delay) {}

    /*
     * Starts over for a note that was just opened: its current version is
     * where the wait starts, and nothing is in flight or waiting to retry
     */
    void Reset(double now, const NoteVersion& version);

    /*
     * Called every frame with the open note's version, and whether the
     * user is in the middle of something. A new version, or being busy,
     * restarts the wait
     */
    void Update(double now, const NoteVersion& version, bool busy);

    /*
     * True when it's time to save: unsaved is set (the note differs from
     * what's in this place), nothing has changed and the user hasn't been
     * busy for the delay, no save is in flight, and any failed save's
     * retry wait is over. The caller then calls Started
     */
    bool Due(double now, bool unsaved) const;

    // A save began. Due stays false until Finished, for saves that end
    // later, like an upload
    void Started();

    // The save ended. If it failed, the next try waits kRetryDelay, or
    // for the next change
    void Finished(double now, bool saved);

    // The wait before a save, changed by the autosave interval setting.
    // A wait already under way uses the new length straight away
    void SetDelay(double seconds) { delay = seconds; }
    double Delay() const { return delay; }

    // Seconds the note has sat still, for showing or testing
    double IdleFor(double now) const { return now - quietSince; }

private:
    double delay;
    NoteVersion seen;        // the version at the last update
    double quietSince = 0.0; // when it last changed or stopped being busy
    bool busy = false;
    bool inFlight = false;
    double retryAt = 0.0; // 0 when the last save didn't fail
};
