#include "editor/Autosave.hpp"

#include "editor/Canvas.hpp"

NoteVersion VersionOf(const Canvas& canvas) {
    return {canvas.GetTree().GetCurrent(), canvas.Comments().Revision()};
}

void AutosaveTimer::Reset(double now, const NoteVersion& version) {
    seen = version;
    quietSince = now;
    busy = false;
    inFlight = false;
    retryAt = 0.0;
}

void AutosaveTimer::Update(double now, const NoteVersion& version,
                           bool isBusy) {
    if (version != seen) {
        seen = version;
        quietSince = now;
        // A new change is worth trying again for, even after a failure
        retryAt = 0.0;
    }
    if (isBusy) {
        quietSince = now;
    }
    busy = isBusy;
}

bool AutosaveTimer::Due(double now, bool unsaved) const {
    if (!unsaved || busy || inFlight) {
        return false;
    }
    if (retryAt > 0.0 && now < retryAt) {
        return false;
    }
    return now - quietSince >= delay;
}

void AutosaveTimer::Started() { inFlight = true; }

void AutosaveTimer::Finished(double now, bool saved) {
    inFlight = false;
    retryAt = saved ? 0.0 : now + kRetryDelay;
}
