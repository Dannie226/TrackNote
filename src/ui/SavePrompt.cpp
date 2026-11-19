// Asks whether to save unsaved notes before the editor goes back to the
// library or the app closes. App::LeaveEditor and App::RequestQuit open
// it, and the App does the saving

#include "./App.hpp"

#include "imgui.h"

#include <string>

static const char* const kPromptId = "Save changes?###save-prompt";

static void DrawQuestion(App& app, const SavePromptUi& prompt) {
    if (prompt.reason == SavePromptReason::Library ||
        prompt.noteIds.size() == 1) {
        const NoteSummary* note = app.library.FindNote(prompt.noteIds[0]);
        std::string title = note ? note->title : "this note";
        ImGui::Text("Save your changes to \"%s\"?", title.c_str());
        if (app.library.IsOnServer(prompt.noteIds[0])) {
            ImGui::TextDisabled("It's shared with you, so they go to the "
                                "owner's note");
        }
    } else {
        ImGui::Text("Save your changes to these %d notes?",
                    static_cast<int>(prompt.noteIds.size()));
        for (const std::string& id : prompt.noteIds) {
            const NoteSummary* note = app.library.FindNote(id);
            ImGui::BulletText("%s", note ? note->title.c_str() : id.c_str());
        }
    }
    ImGui::TextDisabled(prompt.reason == SavePromptReason::Quit
                            ? "If you don't save, the changes are lost"
                            : "If you don't save, the note goes back to "
                              "how it was last saved");
}

void DrawSavePrompt(App& app) {
    SavePromptUi& prompt = app.savePrompt;
    if (prompt.reason != SavePromptReason::None &&
        !ImGui::IsPopupOpen(kPromptId)) {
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
    // Answered, or the notes were saved
    if (prompt.reason == SavePromptReason::None || prompt.noteIds.empty()) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    DrawQuestion(app, prompt);
    if (prompt.saving) {
        ImGui::TextDisabled("Saving...");
    }
    if (!prompt.error.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "Some changes weren't saved:");
        ImGui::TextUnformatted(prompt.error.c_str());
    }
    ImGui::Spacing();

    bool many = prompt.noteIds.size() > 1;
    ImGui::BeginDisabled(prompt.saving);
    if (ImGui::Button(many ? "Save all" : "Save") ||
        (!prompt.saving && ImGui::IsKeyPressed(ImGuiKey_Enter, false))) {
        app.SaveFromPrompt();
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't save")) {
        app.DiscardFromPrompt();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        app.CancelPrompt();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
}
