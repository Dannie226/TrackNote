#include "./ShareDialog.hpp"

#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include <string>

static constexpr float kDialogWidth = 440.0f;

// Can view or Can edit. The owner can't be picked
static void RoleCombo(const char* id, Role& role, float width) {
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(id, RoleName(role))) {
        for (Role option : {Role::Viewer, Role::Editor}) {
            if (ImGui::Selectable(RoleName(option), role == option)) {
                role = option;
            }
        }
        ImGui::EndCombo();
    }
}

static void PersonRow(App& app, const std::string& id, const std::string& name,
                      const char* detail) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float row = ImGui::GetFrameHeight();
    ui::Avatar(draw, app.fonts.small, ImVec2(pos.x + 14, pos.y + row / 2), 13,
               id, name);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 36, pos.y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name.c_str());
    if (detail) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "%s", detail);
    }
}

static void DrawDialog(App& app, const NoteSummary& note) {
    ShareUi& ui = app.editorUi.sharing;
    std::vector<Share>& shares = ui.shares[note.id];

    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                       "People you add can open this note from Shared "
                       "with Me.");
    ImGui::Dummy(ImVec2(0, 4));

    float roleWidth = 110.0f;
    float shareWidth = ImGui::CalcTextSize("Share").x +
                       ImGui::GetStyle().FramePadding.x * 2;
    float spacing = ImGui::GetStyle().ItemSpacing.x;
    // Enter leaves the field, so it takes the focus back for the next one
    if (ImGui::IsWindowAppearing() || ui.focusEmail) {
        ImGui::SetKeyboardFocusHere();
        ui.focusEmail = false;
    }
    ImGui::SetNextItemWidth(kDialogWidth - roleWidth - shareWidth -
                            spacing * 2);
    bool enter = ImGui::InputTextWithHint(
        "##share-email", "Email address", ui.email, sizeof(ui.email),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    RoleCombo("##share-role", ui.role, roleWidth);
    ImGui::SameLine();
    if (ImGui::Button("Share") || enter) {
        // TODO: send to the share endpoint. The owner's email is empty
        // until the account's info comes from the server, so sharing
        // with yourself isn't caught yet
        ui.error = AddShare(shares, ui.email, ui.role, app.accountUi.email);
        if (ui.error.empty()) {
            ui.email[0] = '\0';
        }
        ui.focusEmail = true;
    }
    if (!ui.error.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", ui.error.c_str());
    }

    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextUnformatted("People with access");
    ImGui::Separator();
    PersonRow(app, note.owner.id, note.owner.name, "(you)  Owner");

    int removed = -1;
    for (int i = 0; i < static_cast<int>(shares.size()); i++) {
        ImGui::PushID(i);
        float rowStart = ImGui::GetCursorPosX();
        PersonRow(app, shares[i].email, shares[i].email, nullptr);
        float closeWidth = ImGui::GetFrameHeight();
        ImGui::SameLine(rowStart + kDialogWidth - roleWidth - closeWidth -
                        spacing);
        RoleCombo("##role", shares[i].role, roleWidth);
        ImGui::SameLine();
        // TODO: send to the remove access endpoint
        if (ui::IconButton("##remove", ImGui::GetFont(), Icon::Close,
                           ImVec2(closeWidth, closeWidth), false,
                           "Remove access")) {
            removed = i;
        }
        ImGui::PopID();
    }
    if (removed >= 0) {
        shares.erase(shares.begin() + removed);
    }

    ImGui::Dummy(ImVec2(0, 8));
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextFaint),
                       "Not sent yet. Sharing needs sign-in, which isn't "
                       "connected.");
    float doneWidth =
        ImGui::CalcTextSize("Done").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kDialogWidth - doneWidth);
    if (ImGui::Button("Done") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
}

void DrawShareButton(App& app, const NoteSummary& note) {
    ShareUi& ui = app.editorUi.sharing;
    bool owner = !app.library.IsShared(note);
    ImGui::BeginDisabled(!owner);
    std::string label = std::string(Icon::UserPlus) + "  Share";
    if (ImGui::Button(label.c_str())) {
        ui.email[0] = '\0';
        ui.error.clear();
        ImGui::OpenPopup("###share");
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(owner ? "Share this note with other TrackNote users"
                                : "Only the owner can share this note");

    // The title has the note's name, and ### keeps the id the same
    std::string title = "Share \"" + note.title + "\"###share";
    ImGui::SetNextWindowSize(ImVec2(kDialogWidth + 48, 0));
    if (ImGui::BeginPopupModal(title.c_str(), nullptr,
                               ImGuiWindowFlags_NoResize)) {
        DrawDialog(app, note);
        ImGui::EndPopup();
    }
}
