#include "./ShareDialog.hpp"

#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include <chrono>
#include <functional>
#include <string>
#include <utility>

static constexpr float kDialogWidth = 440.0f;

// Can view or Can edit. The owner can't be picked. True if it changed
static bool RoleCombo(const char* id, Role& role, float width) {
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(id, RoleName(role))) {
        for (Role option : {Role::Viewer, Role::Editor}) {
            if (ImGui::Selectable(RoleName(option), role == option)) {
                changed = role != option;
                role = option;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// The change is shown right away and sent. Without sign-in it stays on
// this device only
static void Send(App& app, const std::string& noteId, std::vector<Share> before,
                 std::function<std::string(const ServerClient&)> request) {
    ShareUi& ui = app.editorUi.sharing;
    if (!app.server.Ready()) {
        return;
    }
    ui.before = std::move(before);
    ui.sendingNote = noteId;
    ui.sending = std::async(std::launch::async, [server = app.server,
                                                 request = std::move(request)] {
        return request(server);
    });
}

// A change the server refused is undone
static void FinishSending(ShareUi& ui) {
    if (!ui.sending.valid() || ui.sending.wait_for(std::chrono::seconds(0)) !=
                                   std::future_status::ready) {
        return;
    }
    std::string error = ui.sending.get();
    if (!error.empty()) {
        ui.shares[ui.sendingNote] = ui.before;
        ui.error = error;
    }
}

static void Load(App& app, const std::string& noteId) {
    ShareUi& ui = app.editorUi.sharing;
    if (!app.server.Ready() || ui.loading.valid()) {
        return;
    }
    ui.loadingNote = noteId;
    ui.loading = std::async(std::launch::async, [server = app.server, noteId] {
        SharesFetch result;
        result.error = FetchSharedWith(server, noteId, result.shares);
        return result;
    });
}

// If it fails, the list from this run stays
static void FinishLoading(ShareUi& ui) {
    if (!ui.loading.valid() || ui.loading.wait_for(std::chrono::seconds(0)) !=
                                   std::future_status::ready) {
        return;
    }
    SharesFetch result = ui.loading.get();
    if (result.error.empty()) {
        ui.shares[ui.loadingNote] = std::move(result.shares);
    } else {
        ui.error = result.error;
    }
}

// Checks, publishes or unpublishes, one at a time
static void StartPublic(
    App& app, const std::string& noteId,
    std::function<std::string(const ServerClient&, PublicState&)> request) {
    ShareUi& ui = app.editorUi.sharing;
    if (!app.server.Ready() || ui.publicTask.valid()) {
        return;
    }
    ui.publicNote = noteId;
    ui.publicError.clear();
    ui.linkCopied = false;
    ui.publicTask =
        std::async(std::launch::async,
                   [server = app.server, request = std::move(request)] {
                       PublicFetch result;
                       result.error = request(server, result.state);
                       return result;
                   });
}

// A failed change leaves the state it had
static void FinishPublic(ShareUi& ui) {
    if (!ui.publicTask.valid() || ui.publicTask.wait_for(std::chrono::seconds(
                                      0)) != std::future_status::ready) {
        return;
    }
    PublicFetch result = ui.publicTask.get();
    if (result.error.empty()) {
        ui.publicState[ui.publicNote] = std::move(result.state);
    } else {
        ui.publicError = result.error;
    }
}

static void LoadPublic(App& app, const std::string& noteId) {
    StartPublic(app, noteId,
                [noteId](const ServerClient& server, PublicState& out) {
                    return FetchPublicState(server, noteId, out);
                });
}

// A switch for anyone with the link, and the link to copy once it's on
static void DrawPublicLink(App& app, const NoteSummary& note) {
    ShareUi& ui = app.editorUi.sharing;
    PublicState& state = ui.publicState[note.id];
    bool busy = ui.publicTask.valid();

    ImGui::Dummy(ImVec2(0, 8));
    ImGui::TextUnformatted("Public link");
    ImGui::Separator();
    bool wanted = state.isPublic;
    ImGui::BeginDisabled(busy || !app.server.Ready());
    if (ImGui::Checkbox("Anyone with the link can view", &wanted)) {
        std::string id = note.id;
        if (wanted) {
            StartPublic(app, id,
                        [id](const ServerClient& server, PublicState& out) {
                            return SendPublish(server, id, out);
                        });
        } else {
            StartPublic(app, id,
                        [id](const ServerClient& server, PublicState& out) {
                            return SendUnpublish(server, id, out);
                        });
        }
    }
    ImGui::EndDisabled();
    if (busy && ui.publicNote == note.id) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextFaint),
                           "Saving...");
    }

    if (state.isPublic) {
        std::string link = PublicNoteLink(state.id);
        const char* copyLabel = ui.linkCopied ? "Copied" : "Copy link";
        float copyWidth = ImGui::CalcTextSize("Copy link").x +
                          ImGui::GetStyle().FramePadding.x * 2;
        // The id is long, so the field scrolls. Read only, so ImGui never
        // writes to the string
        ImGui::SetNextItemWidth(kDialogWidth - copyWidth -
                                ImGui::GetStyle().ItemSpacing.x);
        ImGui::InputText("##public-link", link.data(), link.size() + 1,
                         ImGuiInputTextFlags_ReadOnly);
        ImGui::SameLine();
        if (ImGui::Button(copyLabel, ImVec2(copyWidth, 0))) {
            ImGui::SetClipboardText(link.c_str());
            ui.linkCopied = true;
        }
    }
    if (!ui.publicError.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kDialogWidth);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error), "%s",
                           ui.publicError.c_str());
        ImGui::PopTextWrapPos();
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
    // One change at a time, so a refused one is easy to undo, and none
    // while the list loads, since it would replace them
    bool loading = ui.loading.valid();
    bool busy = ui.sending.valid() || loading;
    std::vector<Share> before = shares;

    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                       "People you add see the version saved to cloud.");
    ImGui::Dummy(ImVec2(0, 4));

    float roleWidth = 110.0f;
    float shareWidth =
        ImGui::CalcTextSize("Share").x + ImGui::GetStyle().FramePadding.x * 2;
    float spacing = ImGui::GetStyle().ItemSpacing.x;
    // Enter leaves the field, so it takes the focus back for the next one
    if (ImGui::IsWindowAppearing() || ui.focusEmail) {
        ImGui::SetKeyboardFocusHere();
        ui.focusEmail = false;
    }
    ImGui::SetNextItemWidth(kDialogWidth - roleWidth - shareWidth -
                            spacing * 2);
    bool enter = ImGui::InputTextWithHint("##share-email", "Email address",
                                          ui.email, sizeof(ui.email),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    RoleCombo("##share-role", ui.role, roleWidth);
    ImGui::SameLine();
    ImGui::BeginDisabled(busy);
    bool share = ImGui::Button("Share");
    ImGui::EndDisabled();
    if ((share || enter) && !busy) {
        // The owner's email is empty until the server sends the account
        ui.error = AddShare(shares, ui.email, ui.role, app.accountUi.email);
        if (ui.error.empty()) {
            ui.email[0] = '\0';
            // AddShare changes the level of someone who already has one
            bool added = shares.size() > before.size();
            Share changed = shares.back();
            for (size_t i = 0; !added && i < before.size(); i++) {
                if (shares[i].role != before[i].role) {
                    changed = shares[i];
                }
            }
            Send(app, note.id, before,
                 [id = note.id, changed, added](const ServerClient& server) {
                     return added ? SendShare(server, id, changed)
                                  : SendRoleChange(server, id, changed);
                 });
        }
        ui.focusEmail = true;
    }
    if (!ui.error.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error), "%s",
                           ui.error.c_str());
    }

    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextUnformatted("People with access");
    ImGui::Separator();
    PersonRow(app, note.owner.id, note.owner.name, "(you)  Owner");

    int removed = -1;
    ImGui::BeginDisabled(busy);
    for (int i = 0; i < static_cast<int>(shares.size()); i++) {
        ImGui::PushID(i);
        float rowStart = ImGui::GetCursorPosX();
        PersonRow(app, shares[i].email, shares[i].email, nullptr);
        float closeWidth = ImGui::GetFrameHeight();
        ImGui::SameLine(rowStart + kDialogWidth - roleWidth - closeWidth -
                        spacing);
        if (RoleCombo("##role", shares[i].role, roleWidth)) {
            Send(app, note.id, before,
                 [id = note.id, share = shares[i]](const ServerClient& server) {
                     return SendRoleChange(server, id, share);
                 });
        }
        ImGui::SameLine();
        if (ui::IconButton("##remove", ImGui::GetFont(), Icon::Close,
                           ImVec2(closeWidth, closeWidth), false,
                           "Remove access")) {
            removed = i;
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (removed >= 0) {
        Send(app, note.id, before,
             [id = note.id,
              email = shares[removed].email](const ServerClient& server) {
                 return SendUnshare(server, id, email);
             });
        shares.erase(shares.begin() + removed);
    }

    DrawPublicLink(app, note);

    ImGui::Dummy(ImVec2(0, 8));
    const char* status = !app.server.Ready()
                             ? "Not sent yet. Sharing needs sign-in, which "
                               "isn't connected."
                         : loading ? "Loading..."
                         : busy    ? "Saving..."
                                   : "";
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextFaint), "%s",
                       status);
    float doneWidth =
        ImGui::CalcTextSize("Done").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kDialogWidth - doneWidth);
    if (ImGui::Button("Done") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
}

void DrawShareButton(App& app, const NoteSummary& note) {
    ShareUi& ui = app.editorUi.sharing;
    // Even with the dialog closed, so a refused change is still undone
    FinishSending(ui);
    FinishLoading(ui);
    FinishPublic(ui);
    bool owner = !app.library.IsShared(note);
    ImGui::BeginDisabled(!owner);
    std::string label = std::string(Icon::UserPlus) + "  Share";
    // Filled with the accent, so it stands out from the plain buttons
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    // Semibold like New Note, since thin white text looks tinted by the fill
    ImGui::PushFont(app.fonts.medium, 0.0f);
    bool open = ImGui::Button(label.c_str());
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    if (open) {
        ui.email[0] = '\0';
        ui.error.clear();
        Load(app, note.id);
        LoadPublic(app, note.id);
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
