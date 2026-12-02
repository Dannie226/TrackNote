#include "./App.hpp"
#include "./Widgets.hpp"

#include "account/Account.hpp"
#include "auth/Wipe.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

// Profile, password and account deletion, and the phone touchpad's address
// and code. Account changes are checked here first, and only sent once the
// app has signed in to the server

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
    // Wrapped at the card's edge, since some messages are long
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

// Changing the login after the email, with the password
static EmailChange ChangeLogin(const ServerClient& server,
                               const std::string& email,
                               const std::string& password) {
    std::string error = SendUsernameChange(server, email, password);
    return {error.empty() ? EmailChange::LoginChanged
                          : EmailChange::EmailChanged,
            error};
}

static void FinishEmailChange(AccountUi& ui) {
    if (!ui.emailSending.valid() ||
        ui.emailSending.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
        return;
    }
    EmailChange result = ui.emailSending.get();
    ui.emailError = !result.error.empty();
    ui.emailStatus = result.error;
    switch (result.reached) {
    case EmailChange::Nothing:
        break;
    case EmailChange::CodeSent:
        ui.emailCodeSent = true;
        if (!ui.emailError) {
            ui.emailStatus = "Check your email for the code. It works for "
                             "10 minutes";
        }
        break;
    case EmailChange::EmailChanged:
        // The code is used up, so only the login is left to try again
        ui.loginBehind = true;
        ui.changedEmail = ui.newEmail;
        ui.emailCodeSent = false;
        ui.emailCode[0] = '\0';
        ui.emailStatus = "Your email changed, but you still log in with the "
                         "old one. " + result.error;
        ui.refresh = true;
        break;
    case EmailChange::LoginChanged:
        ui.loginBehind = false;
        ui.emailCodeSent = false;
        ui.newEmail[0] = ui.emailCode[0] = '\0';
        Wipe(ui.emailPassword, sizeof(ui.emailPassword));
        ui.emailStatus = "Email changed. Log in with it next time";
        ui.refresh = true; // the greeting and sidebar show the new one
        break;
    }
}

// Takes a code emailed to the new address. The server keeps the login
// separate from the email, so the password changes the login too. Google
// accounts get their email from Google, so it can't change here
static void DrawEmailChange(App& app) {
    AccountUi& ui = app.accountUi;
    if (!app.server.Ready() || ui.email.empty()) {
        return;
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (!ui.hasPassword) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "You sign in with Google, so your email comes "
                           "from your Google account.");
        return;
    }
    FinishEmailChange(ui);
    bool busy = ui.emailSending.valid();
    ImGui::BeginDisabled(busy);
    if (ui.loginBehind) {
        Field("Current password", "##email-password", ui.emailPassword,
              sizeof(ui.emailPassword), ImGuiInputTextFlags_Password);
        if (ImGui::Button("Log in with the new email")) {
            ui.emailError = ui.emailPassword[0] == '\0';
            ui.emailStatus = ui.emailError ? "Enter your current password"
                                           : "Saving...";
            if (!ui.emailError) {
                ui.emailSending = std::async(
                    std::launch::async,
                    [server = app.server, email = ui.changedEmail,
                     password = std::string(ui.emailPassword)] {
                        return ChangeLogin(server, email, password);
                    });
            }
        }
        ImGui::EndDisabled();
        Status(ui.emailStatus, ui.emailError);
        return;
    }
    Field("New email", "##new-email", ui.newEmail, sizeof(ui.newEmail));
    if (ImGui::Button(ui.emailCodeSent ? "Send a new code" : "Send code")) {
        ui.emailStatus = NewEmailError(ui.email, ui.newEmail);
        ui.emailError = !ui.emailStatus.empty();
        if (!ui.emailError) {
            ui.emailStatus = "Sending...";
            ui.emailSending = std::async(
                std::launch::async,
                [server = app.server, email = std::string(ui.newEmail)] {
                    std::string error = RequestEmailChange(server, email);
                    return EmailChange{error.empty() ? EmailChange::CodeSent
                                                     : EmailChange::Nothing,
                                       error};
                });
        }
    }
    if (ui.emailCodeSent) {
        Field("Code from the email", "##email-code", ui.emailCode,
              sizeof(ui.emailCode));
        Field("Current password", "##email-password", ui.emailPassword,
              sizeof(ui.emailPassword), ImGuiInputTextFlags_Password);
        if (ImGui::Button("Change email")) {
            std::string code = TrimCode(ui.emailCode);
            ui.emailError = code.empty() || ui.emailPassword[0] == '\0';
            ui.emailStatus = code.empty() ? "Paste the code from the email"
                             : ui.emailError ? "Enter your current password"
                                             : "Saving...";
            if (!ui.emailError) {
                ui.emailSending = std::async(
                    std::launch::async,
                    [server = app.server, code,
                     email = std::string(ui.newEmail),
                     password = std::string(ui.emailPassword)] {
                        std::string error = ConfirmEmailChange(server, code);
                        if (!error.empty()) {
                            return EmailChange{EmailChange::CodeSent, error};
                        }
                        return ChangeLogin(server, email, password);
                    });
            }
        }
    }
    ImGui::EndDisabled();
    Status(ui.emailStatus, ui.emailError);
}

// The server has no display names, so the profile is the email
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
    DrawEmailChange(app);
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

struct LocalAddress {
    std::string iface;
    std::string ip;
};

// This computer's IPv4 addresses on each network that is up, skipping
// loopback. Asked again every couple of seconds, so a change of network
// shows up without asking the system every frame. Empty on Windows, which
// has no phone input to give an address for
static const std::vector<LocalAddress>& LocalAddresses() {
    static std::vector<LocalAddress> cache;
#ifndef _WIN32
    static double refreshed = -10.0;
    double now = ImGui::GetTime();
    if (now - refreshed < 2.0) {
        return cache;
    }
    refreshed = now;
    cache.clear();

    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) {
        return cache;
    }
    for (ifaddrs* entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            !(entry->ifa_flags & IFF_UP) || (entry->ifa_flags & IFF_LOOPBACK)) {
            continue;
        }
        char text[INET_ADDRSTRLEN];
        const auto* address =
            reinterpret_cast<const sockaddr_in*>(entry->ifa_addr);
        if (inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text))) {
            cache.push_back({entry->ifa_name, text});
        }
    }
    freeifaddrs(list);
#endif
    return cache;
}

// A line of text with a Copy button after it
static void CopyRow(const std::string& text, const std::string& note = "") {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text.c_str());
    if (!note.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "%s", note.c_str());
    }
    ImGui::SameLine();
    ImGui::PushID(text.c_str());
    if (ImGui::SmallButton("Copy")) {
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::PopID();
}

// What to type in the phone app, and whether it has connected
static void DrawPhone(App& app, float width) {
    const PhoneLink& phone = app.phoneLink;
    BeginCard(app, "##phone", "Phone touchpad",
              "Enter an address and the pairing code in the TrackNote phone "
              "app. The phone and this computer need to be on the same "
              "network.",
              width);
    if (!phone.available) {
        ImGui::PushStyleColor(ImGuiCol_Text,
                              phone.error.empty() ? Palette::TextMuted
                                                  : Palette::Error);
        ImGui::TextWrapped("%s", phone.error.empty()
                                     ? "Phone input isn't available on this "
                                       "computer yet."
                                     : phone.error.c_str());
        ImGui::PopStyleColor();
        EndCard();
        return;
    }

    ImGui::TextUnformatted("Device address");
    const std::vector<LocalAddress>& addresses = LocalAddresses();
    if (addresses.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "No network found. Connect to Wi-Fi or "
                           "Ethernet.");
    }
    for (const LocalAddress& address : addresses) {
        CopyRow(address.ip + ":" + std::to_string(phone.port),
                "(" + address.iface + ")");
    }

    ImGui::Dummy(ImVec2(0, 8));
    ImGui::TextUnformatted("Pairing code");
    CopyRow(phone.token);

    ImGui::Dummy(ImVec2(0, 8));
    bool connected = phone.connected && phone.connected();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                       "%s", connected ? "Phone connected"
                                       : "Waiting for a phone");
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
                 "Settings");
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 Palette::TextMuted,
                 "Manage your account and connected devices.");

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##settings-content",
                      ImVec2(width, size.y - kHeaderHeight));
    float cardWidth = std::min(kCardWidth, width - kPad * 2);
    ImGui::SetCursorPos(ImVec2(kPad, 24));
    ImGui::BeginGroup();
    if (ImGui::BeginTabBar("##settings-tabs")) {
        if (ImGui::BeginTabItem("Account")) {
            ImGui::Dummy(ImVec2(0, 8));
            DrawProfile(app, cardWidth);
            DrawPassword(app, cardWidth);
            DrawLogOut(app, cardWidth);
            DrawDeleteAccount(app, cardWidth);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Phone")) {
            ImGui::Dummy(ImVec2(0, 8));
            DrawPhone(app, cardWidth);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndGroup();
    ImGui::EndChild();
}
