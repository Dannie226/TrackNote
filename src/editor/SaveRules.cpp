#include "editor/SaveRules.hpp"

bool CanSave(const NoteSaveState& note) {
    return note.unsaved && !(note.shared && note.viewOnly);
}

bool LocalAutosaveApplies(const NoteSaveState& note, const SaveSetup& setup) {
    return setup.settings.autosaveLocal && !note.shared && setup.hasNotesFolder;
}

bool CloudAutosaveApplies(const NoteSaveState& note, const SaveSetup& setup) {
    if (!setup.settings.autosaveCloud || !setup.signedIn) {
        return false;
    }
    if (note.shared) {
        return !note.viewOnly;
    }
    return setup.hasNotesFolder;
}

LeaveAction ActionOnLeave(const NoteSaveState& note, const SaveSetup& setup) {
    if (!CanSave(note)) {
        return LeaveAction::Leave;
    }
    if (LocalAutosaveApplies(note, setup)) {
        return LeaveAction::SaveThenLeave;
    }
    // The upload carries on from the library, like it would have
    if (CloudAutosaveApplies(note, setup)) {
        return LeaveAction::Leave;
    }
    return ActionAfterFailedSave(setup);
}

LeaveAction ActionAfterFailedSave(const SaveSetup& setup) {
    // Without the prompt, the changes stay, unsaved, for when it opens
    // again
    return setup.settings.promptOnExitToLibrary ? LeaveAction::Ask
                                                : LeaveAction::Leave;
}

bool NeedsRecoveryCopy(const NoteVersion& current, bool saved, bool held,
                       const NoteVersion* written) {
    if (saved || held) {
        return false;
    }
    return !written || *written != current;
}

std::vector<std::string> NotesToAsk(const std::vector<NoteSaveState>& notes) {
    std::vector<std::string> ids;
    for (const NoteSaveState& note : notes) {
        if (CanSave(note)) {
            ids.push_back(note.id);
        }
    }
    return ids;
}
