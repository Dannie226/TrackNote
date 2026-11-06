#include "./App.hpp"
#include "./Widgets.hpp"

#include "account/Account.hpp"

#include <algorithm>
#include <chrono>
#include <string>

// Profile, password and account deletion. Changes are checked here
// first, and only sent once the app has signed in to the server

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;
static constexpr float kCardWidth = 520.0f;
static constexpr float kFieldWidth = 320.0f;

static const char* kNeedsServer =
    "Looks good. Saving needs sign-in, which isn't connected yet";

static void BeginCard(App& app, const char* id, const char* title,
                      const char* subtitle, float width) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, Palette::CardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 20));
    ImGui::BeginChild(id, ImVec2(width, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushFont(app.fonts.cardTitle, app.fonts.cardTitle->LegacySize);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
    ImGui::TextWrapped("%s", subtitle);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4));
}

static void EndCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 16));
}

static void Field(const char* label, const char* id, char* buffer,
                  size_t size, ImGuiInputTextFlags flags = 0,
                  const char* hint = "") {
    ImGui::TextUnformatted(label);
    ImGui::SetNextItemWidth(kFieldWidth);
    ImGui::InputTextWithHint(id, hint, buffer, size, flags);
}

static void Status(const std::string& text, bool error) {
    if (text.empty()) {
        return;
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImU32 color = error ? Palette::Error : Palette::TextMuted;
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s",
                       text.c_str());
}

// The server has no display names and can't change an email, so the
// profile only shows it
static void DrawProfile(App& app, float width) {
    AccountUi& ui = app.accountUi;
    BeginCard(app, "##profile", "Profile",
              "Your email is your name on notes you share.", width);
    ImGui::TextUnformatted("Email");
    if (!ui.loadError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", ui.loadError.c_str());
    } else if (ui.email.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "Shown once you sign in");
    } else {
        ImGui::TextUnformatted(ui.email.c_str());
    }
    EndCard();
}

static void DrawPassword(App& app, float width) {
    AccountUi& ui = app.accountUi;
    std::string tip = "At least " + std::to_string(kMinPasswordLength) +
                      " characters";
    if (!ui.hasPassword) {
        BeginCard(app, "##password", "Password",
                  "You sign in with Google, so there's no password to change.",
                  width);
        EndCard();
        return;
    }
    BeginCard(app, "##password", "Password", tip.c_str(), width);
    Field("Current password", "##current", ui.currentPassword,
          sizeof(ui.currentPassword), ImGuiInputTextFlags_Password);
    Field("New password", "##new", ui.newPassword, sizeof(ui.newPassword),
          ImGuiInputTextFlags_Password);
    Field("Confirm new password", "##confirm", ui.confirmPassword,
          sizeof(ui.confirmPassword), ImGuiInputTextFlags_Password);
    ImGui::Dummy(ImVec2(0, 4));
    if (ui.passwordSending.valid() &&
        ui.passwordSending.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        ui.passwordStatus = ui.passwordSending.get();
        ui.passwordError = !ui.passwordStatus.empty();
        if (!ui.passwordError) {
            ui.passwordStatus = "Password changed";
            ui.currentPassword[0] = ui.newPassword[0] =
                ui.confirmPassword[0] = '\0';
        }
    }
    bool busy = ui.passwordSending.valid();
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Change password")) {
        ui.passwordStatus = PasswordError(ui.currentPassword, ui.newPassword,
                                          ui.confirmPassword);
        ui.passwordError = !ui.passwordStatus.empty();
        if (!ui.passwordError && !app.server.Ready()) {
            ui.passwordStatus = kNeedsServer;
        } else if (!ui.passwordError) {
            ui.passwordStatus = "Saving...";
            ui.passwordSending =
                std::async(std::launch::async,
                           [server = app.server,
                            current = std::string(ui.currentPassword),
                            next = std::string(ui.newPassword)] {
                               return SendPasswordChange(server, current, next);
                           });
        }
    }
    ImGui::EndDisabled();
    Status(ui.passwordStatus, ui.passwordError);
    EndCard();
}

static void DrawLogOut(App& app, float width) {
    BeginCard(app, "##logout", "Log out",
              "Signs you out on this computer. Notes on this computer "
              "stay.",
              width);
    if (ImGui::Button("Log out")) {
        app.LogOut();
    }
    EndCard();
}

// Deleting asks again in a popup, where the email has to be typed
// Deleting asks again in a popup, where the email has to be typed. Then
// the server emails a link, so a stolen session can't delete it alone
static void DrawDeleteAccount(App& app, float width) {
    AccountUi& ui = app.accountUi;
    BeginCard(app, "##delete", "Delete account",
              "Removes your account, cloud notes and plugins once you "
              "click the link we email you. Notes on this computer stay.",
              width);
    if (ui.deleteSending.valid() &&
        ui.deleteSending.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        ui.deleteStatus = ui.deleteSending.get();
        ui.deleteError = !ui.deleteStatus.empty();
        if (!ui.deleteError) {
            ui.deleteStatus = "Check your email. The link works for 5 "
                              "minutes";
        }
    }
    ImGui::BeginDisabled(ui.deleteSending.valid());
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Error);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::Rgb(0xB91C1C));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::Rgb(0x991B1B));
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    if (ImGui::Button("Delete account...")) {
        ui.deleteConfirm[0] = '\0';
        ui.deleteStatus.clear();
        ImGui::OpenPopup("Delete account?");
    }
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();

    if (ImGui::BeginPopupModal("Delete account?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("This can't be undone once you click the "
                               "link. Type your email to confirm.");
        ImGui::SetNextItemWidth(kFieldWidth);
        ImGui::InputTextWithHint("##delete-email", ui.email.c_str(),
                                 ui.deleteConfirm, sizeof(ui.deleteConfirm));
        bool matches = !ui.email.empty() && ui.deleteConfirm == ui.email;
        ImGui::BeginDisabled(!matches);
        if (ImGui::Button("Delete")) {
            ui.deleteError = false;
            if (!app.server.Ready()) {
                ui.deleteStatus = kNeedsServer;
            } else {
                ui.deleteStatus = "Sending...";
                ui.deleteSending =
                    std::async(std::launch::async, [server = app.server] {
                        return RequestAccountDeletion(server);
                    });
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        if (ui.email.empty()) {
            ImGui::SetItemTooltip("Sign in first");
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    Status(ui.deleteStatus, ui.deleteError);
    EndCard();
}

// Every screen greets by the account, so this runs from App::Frame
void UpdateAccount(App& app) {
    AccountUi& ui = app.accountUi;
    if (ui.fetch.valid() && ui.fetch.wait_for(std::chrono::seconds(0)) ==
                                std::future_status::ready) {
        AccountFetch result = ui.fetch.get();
        ui.loadError = result.error;
        if (result.error.empty() && app.server.Ready()) {
            ui.email = result.email;
            ui.hasPassword = result.hasPassword;
        }
    }
    if (!ui.refresh || !app.server.Ready() || ui.fetch.valid()) {
        return;
    }
    ui.refresh = false;
    ui.fetch = std::async(std::launch::async, [server = app.server] {
        AccountInfo info;
        AccountFetch result;
        result.error = FetchAccountInfo(server, info);
        result.email = info.email;
        result.hasPassword = info.hasPassword;
        return result;
    });
}

void DrawSettingsScreen(App& app) {
    DrawSidebar(app, kSidebarWidth);

    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 origin(window.x + kSidebarWidth, window.y);
    float width = size.x - kSidebarWidth;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin,
                        ImVec2(origin.x + width, origin.y + kHeaderHeight),
                        Palette::HeaderBg);
    ui::DrawText(draw, app.fonts.heading,
                 ImVec2(origin.x + kPad, origin.y + 24), Palette::Text,
                 "Account Settings");
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 Palette::TextMuted,
                 "Manage your profile, password, and account.");

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##settings-content",
                      ImVec2(width, size.y - kHeaderHeight));
    float cardWidth = std::min(kCardWidth, width - kPad * 2);
    ImGui::SetCursorPos(ImVec2(kPad, 24));
    ImGui::BeginGroup();
    DrawProfile(app, cardWidth);
    DrawPassword(app, cardWidth);
    DrawLogOut(app, cardWidth);
    DrawDeleteAccount(app, cardWidth);
    ImGui::EndGroup();
    ImGui::EndChild();
}
