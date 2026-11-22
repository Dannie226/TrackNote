#include "recovery/RestoreRules.hpp"

#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

RestoreKind HowToRestore(const RecoveryCopy& copy,
                         const RestoreContext& context) {
    // A shared note's only copy is the owner's, so it goes back into
    // that note or nowhere
    if (copy.shared) {
        if (!context.signedIn) {
            return RestoreKind::SignInFirst;
        }
        if (!context.noteExists) {
            return RestoreKind::NotShared;
        }
        return context.viewOnly ? RestoreKind::ViewOnly
                                : RestoreKind::IntoNote;
    }
    // Ids are only unique within a folder, so another folder's copy could
    // land in the wrong note
    if (!SameFolder(copy.notesFolder, context.notesFolder)) {
        return RestoreKind::OtherFolder;
    }
    if (context.noteExists) {
        return RestoreKind::IntoNote;
    }
    return context.notesFolder.empty() ? RestoreKind::NoFolder
                                       : RestoreKind::AsNewNote;
}

bool CanRestore(RestoreKind kind) {
    return kind == RestoreKind::IntoNote || kind == RestoreKind::AsNewNote;
}

const char* RestoreProblem(RestoreKind kind) {
    switch (kind) {
    case RestoreKind::IntoNote:
    case RestoreKind::AsNewNote:
        return "";
    case RestoreKind::SignInFirst:
        return "It's a shared note. Sign in to restore it";
    case RestoreKind::NotShared:
        return "This note isn't shared with you anymore";
    case RestoreKind::ViewOnly:
        return "The owner now shares this note for viewing only";
    case RestoreKind::OtherFolder:
        return "It's from another notes folder. Open that folder in the "
               "library to restore it";
    case RestoreKind::NoFolder:
        return "The sample note is gone. Choose a notes folder to restore "
               "it as a new note";
    }
    return "";
}

bool SameFolder(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) {
        return a.empty() && b.empty();
    }
    fs::path left = fs::u8path(a);
    fs::path right = fs::u8path(b);
    // Both there: the file system knows, ignoring case and slashes
    std::error_code error;
    bool same = fs::equivalent(left, right, error);
    if (!error) {
        return same;
    }
    return left.lexically_normal() == right.lexically_normal();
}
