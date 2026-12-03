// Offers back the recovery copies a crash left: each note's unsaved
// changes can be restored or discarded, or all kept for next launch. The
// App does the restoring (see App::RestoreCopy)

#include "./App.hpp"

#include "imgui.h"

#include <ctime>
#include <string>

static const char* const kPromptId =
    "Restore unsaved changes?###recovery-prompt";

// Like "Nov 14 at 3:42 PM"
static std::string WhenWritten(int64_t savedAt) {
    std::time_t time = static_cast<std::time_t>(savedAt);
    std::tm* local = std::localtime(&time);
    if (savedAt <= 0 || !local) {
        return "before TrackNote closed";
    }
    char text[64];
    std::strftime(text, sizeof(text), "%b %d at %I:%M %p", local);
    return text;
}

// One note: its title, when the copy is from and what restoring does,
// with its buttons. True when a button changed the list
static bool DrawCopy(App& app, size_t index) {
    const RecoveryCopy& copy = app.recoveryOffered[index];
    RestoreKind kind = app.HowToRestoreCopy(index);
    ImGui::PushID(static_cast<int>(index));

    ImGui::TextUnformatted(copy.title.empty() ? "Untitled note"
                                              : copy.title.c_str());
    ImGui::TextDisabled("Changes from %s", WhenWritten(copy.savedAt).c_str());
    if (kind == RestoreKind::AsNewNote) {
        ImGui::TextDisabled("The note was deleted, so it comes back as a "
                            "new note");
    } else if (kind == RestoreKind::SwitchFolder) {
        if (copy.notesFolder.empty()) {
            ImGui::TextDisabled("From the sample notes");
        } else {
            ImGui::TextDisabled("From %s", copy.notesFolder.c_str());
        }
    } else if (!CanRestore(kind)) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Warning),
                           "%s", RestoreProblem(kind));
    }

    bool changed = false;
    bool switchFolder = kind == RestoreKind::SwitchFolder;
    const char* restore = !switchFolder ? "Restore###restore"
                          : copy.notesFolder.empty()
                              ? "Open sample notes and restore###restore"
                              : "Open folder and restore###restore";
    ImGui::BeginDisabled(!CanRestore(kind));
    if (ImGui::Button(restore)) {
        app.RestoreCopy(index);
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(switchFolder
                              ? "Opens the notes folder it came from in the "
                                "library, then the note with these changes, "
                                "unsaved"
                              : "Opens the note with these changes, unsaved, "
                                "so you can look before saving");
    ImGui::SameLine();
    if (ImGui::Button("Discard")) {
        app.DiscardCopy(index);
        changed = true;
    }
    ImGui::SetItemTooltip("Deletes these changes. The note stays as it was "
                          "last saved");
    ImGui::PopID();
    return changed;
}

void DrawRecoveryPrompt(App& app) {
    // After the login screen, since shared notes need the account, and
    // never over the save prompt
    bool show = !app.recoveryOffered.empty() && !app.recoveryLater &&
                app.screen != Screen::Login &&
                app.savePrompt.reason == SavePromptReason::None;
    if (show && !ImGui::IsPopupOpen(kPromptId)) {
        ImGui::OpenPopup(kPromptId);
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kPromptId, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    if (!show) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    ImGui::TextUnformatted("TrackNote didn't close properly last time.");
    ImGui::TextUnformatted(app.recoveryOffered.size() == 1
                               ? "This note had changes that weren't saved:"
                               : "These notes had changes that weren't "
                                 "saved:");
    ImGui::Separator();
    for (size_t i = 0; i < app.recoveryOffered.size(); i++) {
        if (i > 0) {
            ImGui::Separator();
        }
        // The list changed, so the rest are drawn next frame
        if (DrawCopy(app, i)) {
            break;
        }
    }
    ImGui::Separator();
    if (!app.restoreError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error), "%s",
                           app.restoreError.c_str());
    }
    if (ImGui::Button("Later")) {
        app.KeepCopiesForLater();
    }
    ImGui::SetItemTooltip("Keeps the changes and asks again the next time "
                          "you open TrackNote");
    ImGui::EndPopup();
}
