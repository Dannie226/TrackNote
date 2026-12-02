#include "./CommentsUi.hpp"
#include "./Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>
#include <vector>

namespace {

constexpr float kPinRadius = 11.0f;
constexpr float kPinLift = 16.0f;   // from the spot to the middle of the pin
constexpr float kPinHit = 14.0f;
constexpr float kWindowWidth = 320.0f;
constexpr float kClickSlop = 6.0f;  // a press that moves more is a drag

bool IsBlank(const char* text) {
    for (; *text; text++) {
        if (*text != ' ' && *text != '\t' && *text != '\r' && *text != '\n') {
            return false;
        }
    }
    return true;
}

// "Today, 2:14 PM", "Yesterday, 9:05 AM" or "Sep 24, 4:30 PM"
std::string FormatTime(int64_t time, int64_t now) {
    std::time_t t = static_cast<std::time_t>(time);
    std::tm local = *std::localtime(&t);
    char clock[16];
    std::strftime(clock, sizeof(clock), "%I:%M %p", &local);
    const char* hour = clock[0] == '0' ? clock + 1 : clock;
    return ui::RelativeDate(time, now) + ", " + hour;
}

std::string OneLine(std::string text) {
    std::replace(text.begin(), text.end(), '\n', ' ');
    std::replace(text.begin(), text.end(), '\r', ' ');
    return text;
}

void CopyText(char* to, size_t size, const std::string& from) {
    std::snprintf(to, size, "%s", from.c_str());
}

ImVec2 PinCenter(ImVec2 spot) { return ImVec2(spot.x, spot.y - kPinLift); }

// What the thread window shows for one message. The root comment and its
// replies look alike, so they share one row
struct Message {
    uint64_t id = 0;
    Person author;
    int64_t createdAt = 0;
    int64_t editedAt = 0;
    std::string text;
    bool root = false;
};

// Draws one message. Returns true if it changed the board, in which case
// the caller stops, since the thread it was drawing may be gone
bool DrawMessage(CommentUi& ui, CommentBoard& board, const Message& message,
                 const Person& user, int64_t now) {
    ImGui::PushID(static_cast<int>(message.id));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    bool changed = false;

    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::Avatar(draw, font, ImVec2(p.x + 12, p.y + 12), 12.0f,
               message.author.id, message.author.name);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 32, p.y));
    ImGui::TextUnformatted(message.author.name.empty()
                               ? "Unknown"
                               : message.author.name.c_str());
    ImGui::SetCursorScreenPos(ImVec2(p.x + 32, p.y + ImGui::GetTextLineHeight()));
    std::string when = FormatTime(message.createdAt, now);
    if (message.editedAt != 0) {
        when += " (edited)";
    }
    ImGui::TextDisabled("%s", when.c_str());
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 30));

    if (ui.editing == message.id) {
        ImGui::SetNextItemWidth(-1);
        bool send = ImGui::InputTextMultiline(
            "##edit", ui.editText, sizeof(ui.editText), ImVec2(-1, 64),
            ImGuiInputTextFlags_EnterReturnsTrue |
                ImGuiInputTextFlags_CtrlEnterForNewLine);
        ImGui::BeginDisabled(IsBlank(ui.editText));
        if (ImGui::Button("Save") || (send && !IsBlank(ui.editText))) {
            changed = board.Edit(message.id, user, ui.editText, now);
            ui.editing = 0;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ui.editing = 0;
        }
    } else {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(message.text.c_str());
        ImGui::PopTextWrapPos();

        // Only whoever wrote a message can change it
        if (!ui.readOnly && CommentBoard::CanModify(user, message.author)) {
            if (ui.confirmDelete == message.id) {
                const Comment* owner = board.Find(message.id);
                ImGui::TextDisabled("%s", message.root && owner && !owner->replies.empty()
                                        ? "Delete this comment and its replies?"
                                        : "Delete?");
                ImGui::SameLine();
                if (ImGui::SmallButton("Yes")) {
                    changed = board.Delete(message.id, user);
                    ui.confirmDelete = 0;
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("No")) {
                    ui.confirmDelete = 0;
                }
            } else {
                if (ImGui::SmallButton("Edit")) {
                    ui.editing = message.id;
                    ui.confirmDelete = 0;
                    CopyText(ui.editText, sizeof(ui.editText), message.text);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Delete")) {
                    ui.confirmDelete = message.id;
                    ui.editing = 0;
                }
            }
        }
    }
    ImGui::PopID();
    return changed;
}

// The text boxes belong to one thread, so they start empty for the next
void SwitchThread(CommentUi& ui) {
    if (ui.threadShown != ui.selected) {
        ui.threadShown = ui.selected;
        ui.editing = 0;
        ui.confirmDelete = 0;
        ui.replyText[0] = '\0';
    }
}

void DrawThreadWindow(CommentUi& ui, Canvas& canvas, const Camera& camera,
                      const ScreenRect& rect, const Person& user,
                      int64_t now) {
    CommentBoard& board = canvas.Comments();
    const Comment* found = board.Find(ui.selected);
    // Gone (deleted here or by a page being deleted), or on another page
    if (!found || found->page != canvas.curPageIndex()) {
        ui.selected = 0;
        return;
    }
    SwitchThread(ui);

    // A copy, so deleting from inside the loop can't pull it out from
    // under the drawing
    Comment thread = *found;
    ImVec2 spot = CommentToScreen(camera, rect, thread.x, thread.y);
    float x = std::clamp(spot.x + 22.0f, rect.x,
                         std::max(rect.x, rect.x + rect.width - kWindowWidth - 8));
    float y = std::clamp(spot.y - 40.0f, rect.y,
                         std::max(rect.y, rect.y + rect.height - 120.0f));
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSizeConstraints(ImVec2(kWindowWidth, 0),
                                        ImVec2(kWindowWidth, 440));

    bool open = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("Comment###commentThread", &open, flags)) {
        ImGui::End();
        return;
    }

    // Resolving takes the pin off the canvas but keeps the thread
    if (thread.resolved) {
        ImGui::TextDisabled("Resolved by %s, %s",
                            thread.resolvedBy.name.empty()
                                ? "someone"
                                : thread.resolvedBy.name.c_str(),
                            FormatTime(thread.resolvedAt, now).c_str());
        if (!ui.readOnly) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Reopen")) {
                board.Reopen(thread.id);
            }
        }
    } else if (!ui.readOnly && ImGui::SmallButton("Resolve")) {
        board.Resolve(thread.id, user, now);
        ui.selected = 0;
        ImGui::End();
        return;
    }
    ImGui::Separator();

    std::vector<Message> messages;
    messages.push_back({thread.id, thread.author, thread.createdAt,
                        thread.editedAt, thread.text, true});
    for (const CommentReply& reply : thread.replies) {
        messages.push_back({reply.id, reply.author, reply.createdAt,
                            reply.editedAt, reply.text, false});
    }

    for (size_t i = 0; i < messages.size(); i++) {
        if (i > 0) {
            ImGui::Separator();
        }
        if (DrawMessage(ui, board, messages[i], user, now)) {
            // The comment itself was deleted, or a reply was
            if (i == 0) {
                ui.selected = 0;
            }
            ImGui::End();
            return;
        }
    }

    if (!thread.resolved && !ui.readOnly) {
        ImGui::Separator();
        ImGui::SetNextItemWidth(-1);
        bool send = ImGui::InputTextMultiline(
            "##reply", ui.replyText, sizeof(ui.replyText), ImVec2(-1, 52),
            ImGuiInputTextFlags_EnterReturnsTrue |
                ImGuiInputTextFlags_CtrlEnterForNewLine);
        ImGui::BeginDisabled(IsBlank(ui.replyText));
        if (ImGui::Button("Reply") || (send && !IsBlank(ui.replyText))) {
            if (board.Reply(thread.id, user, ui.replyText, now) != 0) {
                ui.replyText[0] = '\0';
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("Enter to send");
    }
    ImGui::End();

    if (!open) {
        ui.selected = 0;
    }
}

void DrawDraftWindow(CommentUi& ui, Canvas& canvas, const Camera& camera,
                     const ScreenRect& rect, const Person& user,
                     int64_t now) {
    // A comment being written belongs to the page it was started on
    if (ui.draft.page != canvas.curPageIndex()) {
        ui.draft.active = false;
        return;
    }
    ImVec2 spot = CommentToScreen(camera, rect, ui.draft.x, ui.draft.y);
    float x = std::clamp(spot.x + 22.0f, rect.x,
                         std::max(rect.x, rect.x + rect.width - kWindowWidth - 8));
    float y = std::clamp(spot.y - 40.0f, rect.y,
                         std::max(rect.y, rect.y + rect.height - 140.0f));
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSizeConstraints(ImVec2(kWindowWidth, 0),
                                        ImVec2(kWindowWidth, 440));

    bool open = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("New comment###commentDraft", &open, flags)) {
        ImGui::End();
        return;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::Avatar(draw, ImGui::GetFont(), ImVec2(p.x + 12, p.y + 12), 12.0f,
               user.id, user.name);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 32, p.y + 4));
    ImGui::TextUnformatted(user.name.empty() ? "Me" : user.name.c_str());
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 30));

    if (ui.draft.focus) {
        ImGui::SetKeyboardFocusHere();
        ui.draft.focus = false;
    }
    ImGui::SetNextItemWidth(-1);
    bool send = ImGui::InputTextMultiline(
        "##draft", ui.draftText, sizeof(ui.draftText), ImVec2(-1, 64),
        ImGuiInputTextFlags_EnterReturnsTrue |
            ImGuiInputTextFlags_CtrlEnterForNewLine);
    bool post = false;
    ImGui::BeginDisabled(IsBlank(ui.draftText));
    post = ImGui::Button("Post") || (send && !IsBlank(ui.draftText));
    ImGui::EndDisabled();
    ImGui::SameLine();
    bool cancel = ImGui::Button("Cancel") ||
                  (ImGui::IsWindowFocused() &&
                   ImGui::IsKeyPressed(ImGuiKey_Escape));
    ImGui::SameLine();
    ImGui::TextDisabled("Shift+Enter for a new line");
    ImGui::End();

    if (post) {
        uint64_t id = canvas.Comments().Add(ui.draft.page, ui.draft.x,
                                            ui.draft.y, user, ui.draftText,
                                            now);
        if (id != 0) {
            ui.selected = id;
            ui.draft.active = false;
            ui.draftText[0] = '\0';
        }
    } else if (cancel || !open) {
        ui.draft.active = false;
        ui.draftText[0] = '\0';
    }
}

} // namespace

void CommentUi::Reset() {
    tool = false;
    draft = Draft{};
    selected = 0;
    editing = 0;
    confirmDelete = 0;
    threadShown = 0;
    pressing = false;
    swallowing = false;
    draftText[0] = '\0';
    replyText[0] = '\0';
    editText[0] = '\0';
}

ImVec2 CommentToScreen(const Camera& camera, const ScreenRect& canvas,
                       float x, float y) {
    Vector2 local = camera.WorldSpaceToLocal(Vector2(x, y));
    return ImVec2(
        canvas.x + static_cast<float>((local.x + 1) * canvas.width / 2),
        canvas.y + static_cast<float>((local.y + 1) * canvas.height / 2));
}

uint64_t CommentAtPoint(const Canvas& canvas, const Camera& camera,
                        const ScreenRect& rect, ImVec2 point) {
    // The pin drawn last is on top, so look from the end
    std::vector<const Comment*> pins =
        canvas.Comments().OpenOnPage(canvas.curPageIndex());
    for (auto it = pins.rbegin(); it != pins.rend(); ++it) {
        ImVec2 center =
            PinCenter(CommentToScreen(camera, rect, (*it)->x, (*it)->y));
        float dx = point.x - center.x;
        float dy = point.y - center.y;
        if (dx * dx + dy * dy <= kPinHit * kPinHit) {
            return (*it)->id;
        }
    }
    return 0;
}

void BeginComment(CommentUi& ui, const Canvas& canvas, float x, float y) {
    ui.draft.active = true;
    ui.draft.page = canvas.curPageIndex();
    ui.draft.x = x;
    ui.draft.y = y;
    ui.draft.focus = true;
    ui.draftText[0] = '\0';
    ui.selected = 0;
}

void ShowComment(CommentUi& ui, Canvas& canvas, Camera& camera, uint64_t id) {
    const Comment* comment = canvas.Comments().Find(id);
    if (!comment) {
        return;
    }
    if (comment->page != canvas.curPageIndex()) {
        canvas.goToPage(comment->page);
    }
    camera.SetPosition(Vector2(comment->x, comment->y));
    ui.draft.active = false;
    ui.selected = id;
}

void DrawCommentMarkers(ImDrawList* draw, const Camera& camera,
                        const ScreenRect& rect, const Canvas& canvas,
                        const CommentUi& ui, int64_t now) {
    if (!ui.showMarkers && !ui.draft.active) {
        return;
    }
    ImFont* font = ImGui::GetFont();

    auto pin = [&](ImVec2 spot, const std::string& id,
                   const std::string& name, bool selected, bool faded) {
        ImVec2 c = PinCenter(spot);
        int alpha = faded ? 110 : 255;
        draw->AddCircleFilled(ImVec2(c.x + 1, c.y + 2), kPinRadius + 2,
                              IM_COL32(0, 0, 0, faded ? 20 : 50));
        draw->AddTriangleFilled(ImVec2(c.x - 6, c.y + 8), ImVec2(c.x + 6, c.y + 8),
                                spot, IM_COL32(255, 255, 255, alpha));
        draw->AddCircleFilled(c, kPinRadius + 2, IM_COL32(255, 255, 255, alpha));
        ui::Avatar(draw, font, c, kPinRadius, id, name);
        if (selected) {
            draw->AddCircle(c, kPinRadius + 4, Palette::Accent, 0, 2.0f);
        }
    };

    if (ui.showMarkers) {
        for (const Comment* comment :
             canvas.Comments().OpenOnPage(canvas.curPageIndex())) {
            ImVec2 spot = CommentToScreen(camera, rect, comment->x, comment->y);
            pin(spot, comment->author.id, comment->author.name,
                comment->id == ui.selected, false);

            // The author and when, beside the pin
            std::string label = comment->author.name.empty()
                                    ? "Unknown"
                                    : comment->author.name;
            label += "  " + FormatTime(comment->createdAt, now);
            if (!comment->replies.empty()) {
                label += "  +" + std::to_string(comment->replies.size());
            }
            ImVec2 size = ui::Measure(font, label.c_str());
            ImVec2 c = PinCenter(spot);
            ImVec2 a(c.x + kPinRadius + 6, c.y - size.y / 2 - 3);
            ImVec2 b(a.x + size.x + 10, a.y + size.y + 6);
            // The theme's card, since the text is light in the dark theme
            draw->AddRectFilled(a, b, Palette::CardBg, 6.0f);
            draw->AddRect(a, b,
                          comment->id == ui.selected ? Palette::Accent
                                                     : Palette::CardBorder,
                          6.0f);
            ui::DrawText(draw, font, ImVec2(a.x + 5, a.y + 3), Palette::Text,
                         label.c_str());
        }
    }

    if (ui.draft.active && ui.draft.page == canvas.curPageIndex()) {
        pin(CommentToScreen(camera, rect, ui.draft.x, ui.draft.y), "", "+",
            false, true);
    }
}

void DrawCommentWindows(CommentUi& ui, Canvas& canvas, const Camera& camera,
                        const ScreenRect& rect, const Person& user,
                        int64_t now) {
    if (ui.draft.active) {
        DrawDraftWindow(ui, canvas, camera, rect, user, now);
    }
    if (ui.selected != 0) {
        DrawThreadWindow(ui, canvas, camera, rect, user, now);
    }
}

void DrawCommentsPanel(CommentUi& ui, Canvas& canvas, Camera& camera,
                       const Person& user, int64_t now) {
    if (!ui.showPanel) {
        return;
    }
    (void)user;
    ImGui::SetNextWindowSize(ImVec2(340, 440), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Comments", &ui.showPanel)) {
        ImGui::End();
        return;
    }

    CommentBoard& board = canvas.Comments();
    ImGui::Checkbox("Show on canvas", &ui.showMarkers);
    ImGui::Separator();

    uint64_t go = 0;
    uint64_t reopen = 0;
    ImFont* font = ImGui::GetFont();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float line = ImGui::GetTextLineHeight();
    float rowHeight = line * 3 + 14;

    auto list = [&](const std::vector<const Comment*>& comments,
                    bool resolved) {
        if (comments.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled(resolved ? "Nothing has been resolved."
                                         : "No open comments.");
            if (!resolved) {
                ImGui::TextDisabled("Pick Comment and click the note to add one.");
            }
            return;
        }
        for (const Comment* comment : comments) {
            ImGui::PushID(static_cast<int>(comment->id));
            ImVec2 p = ImGui::GetCursorScreenPos();
            float width = ImGui::GetContentRegionAvail().x;

            // The whole row is the click target. Drawn first with overlap
            // allowed so the Reopen button on top still gets its click
            if (ImGui::Selectable("##row", comment->id == ui.selected,
                                  ImGuiSelectableFlags_AllowOverlap,
                                  ImVec2(0, rowHeight))) {
                go = comment->id;
            }

            ui::Avatar(draw, font, ImVec2(p.x + 10, p.y + 10), 9.0f,
                       comment->author.id, comment->author.name);
            ui::DrawText(draw, font, ImVec2(p.x + 26, p.y + 3), Palette::Text,
                         comment->author.name.empty()
                             ? "Unknown"
                             : comment->author.name.c_str());
            std::string page = "Page " + std::to_string(comment->page + 1);
            ImVec2 pageSize = ui::Measure(font, page.c_str());
            ui::DrawText(draw, font, ImVec2(p.x + width - pageSize.x - 4, p.y + 3),
                         Palette::TextMuted, page.c_str());

            std::string snippet = ui::Ellipsize(
                font, OneLine(comment->text), width - 8);
            ui::DrawText(draw, font, ImVec2(p.x + 4, p.y + line + 6),
                         Palette::Text, snippet.c_str());

            std::string meta;
            if (resolved) {
                meta = "Resolved by " +
                       (comment->resolvedBy.name.empty()
                            ? std::string("someone")
                            : comment->resolvedBy.name) +
                       ", " + FormatTime(comment->resolvedAt, now);
            } else {
                meta = FormatTime(comment->createdAt, now);
            }
            if (!comment->replies.empty()) {
                meta += comment->replies.size() == 1
                            ? "  1 reply"
                            : "  " + std::to_string(comment->replies.size()) +
                                  " replies";
            }
            ui::DrawText(draw, font, ImVec2(p.x + 4, p.y + line * 2 + 9),
                         Palette::TextMuted,
                         ui::Ellipsize(font, meta, width - (resolved ? 70 : 8))
                             .c_str());

            if (resolved && !ui.readOnly) {
                ImGui::SetCursorScreenPos(
                    ImVec2(p.x + width - 58, p.y + line * 2 + 6));
                if (ImGui::SmallButton("Reopen")) {
                    reopen = comment->id;
                }
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowHeight));
            ImGui::Dummy(ImVec2(0, 4));
            ImGui::Separator();
            ImGui::PopID();
        }
    };

    std::vector<const Comment*> open = board.Open();
    std::vector<const Comment*> done = board.Resolved();
    if (ImGui::BeginTabBar("##commentTabs")) {
        std::string openLabel =
            "Open (" + std::to_string(open.size()) + ")###commentsOpen";
        if (ImGui::BeginTabItem(openLabel.c_str())) {
            list(open, false);
            ImGui::EndTabItem();
        }
        std::string doneLabel =
            "Resolved (" + std::to_string(done.size()) + ")###commentsResolved";
        if (ImGui::BeginTabItem(doneLabel.c_str())) {
            list(done, true);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();

    // After the lists are drawn, since both change what they point at
    if (reopen != 0) {
        board.Reopen(reopen);
    }
    if (go != 0) {
        ShowComment(ui, canvas, camera, go);
    }
}
