#include "./UndoHistory.hpp"
#include "./Theme.hpp"

#include "imgui.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using Node = UndoTree::Node;

static std::string ActionLabel(const Action& a) {
    switch (a.data.index()) {
    case 0:
        return "Start";
    case 1:
        return std::string(ToolName(std::get<StrokeData>(a.data).strokeType)) +
               " stroke";
    case 2:
        return "Box";
    case 3:
        return "Ellipse";
    case 4:
        return "Move";
    case 5:
        return "Resize";
    case 6:
        return "Recolor";
    case 7:
        return "Erase";
    case 8:
        // Only the eraser groups changes, one group per drag
        return "Erase " +
               std::to_string(std::get<GroupData>(a.data).actions.size());
    case 9:
        return ShapeName(std::get<ShapeData>(a.data).params.kind);
    case 10: {
        const TextBoxData& d = std::get<TextBoxData>(a.data);
        if (d.before.text.empty()) {
            return "Add text";
        }
        if (d.after.text.empty()) {
            return "Delete text";
        }
        if (d.before.text != d.after.text) {
            return "Edit text";
        }
        return d.before.width != d.after.width ? "Resize text" : "Move text";
    }
    default:
        return "Change";
    }
}

void DrawUndoHistory(Canvas& canvas, bool& open,
                     const std::function<void()>& beforeJump) {
    if (!open) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(260, 340), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Undo history", &open)) {
        ImGui::End();
        return;
    }
    ImGui::TextDisabled("Click a change to go back to it");

    // Rows in tree order. A first child continues its parent's column
    // and every other child starts a new one, so branches sit side by side
    struct Row {
        SharedRef<Node> node;
        int column;
        int parent;
    };
    std::vector<Row> rows;
    std::unordered_map<const Node*, int> rowOf;
    int columns = 1;
    canvas.GetTree().TraverseFullTree(
        [&](SharedRef<Node> n, size_t depth, size_t index) {
            Row row{n, 0, -1};
            if (depth > 0) {
                row.parent = rowOf.at(n->parentRef.Lock().Data());
                row.column = index == 0 ? rows[row.parent].column : columns++;
            }
            rowOf[n.Data()] = static_cast<int>(rows.size());
            rows.push_back(row);
        });

    // The applied changes, from the current one back to the start
    SharedRef<Node> current = canvas.GetTree().GetCurrent();
    std::unordered_set<const Node*> applied;
    for (SharedRef<Node> n = current; n; n = n->parentRef.Lock()) {
        applied.insert(n.Data());
    }

    constexpr float kRow = 24.0f;
    constexpr float kColumn = 16.0f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float width = std::max(ImGui::GetContentRegionAvail().x,
                           columns * kColumn + 120.0f);
    float textX = origin.x + columns * kColumn + 8.0f;
    auto Dot = [&](const Row& row, int i) {
        return ImVec2(origin.x + kColumn / 2 + row.column * kColumn,
                      origin.y + kRow / 2 + i * kRow);
    };

    // Lines first so the dots sit on top. A branch leaves its parent
    // sideways, then runs down its own column
    for (int i = 0; i < static_cast<int>(rows.size()); i++) {
        if (rows[i].parent < 0) {
            continue;
        }
        ImVec2 from = Dot(rows[rows[i].parent], rows[i].parent);
        ImVec2 to = Dot(rows[i], i);
        ImU32 color = applied.count(rows[i].node.Data()) ? Palette::Accent
                                                         : Palette::TextFaint;
        draw->AddLine(from, ImVec2(to.x, from.y), color, 2.0f);
        draw->AddLine(ImVec2(to.x, from.y), to, color, 2.0f);
    }

    SharedRef<Node> clicked;
    for (int i = 0; i < static_cast<int>(rows.size()); i++) {
        const Row& row = rows[i];
        bool isCurrent = row.node == current;
        bool isApplied = applied.count(row.node.Data()) > 0;

        ImVec2 top(origin.x, origin.y + i * kRow);
        ImGui::SetCursorScreenPos(top);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##change", ImVec2(width, kRow))) {
            clicked = row.node;
        }
        ImGui::PopID();
        if (ImGui::IsItemHovered()) {
            draw->AddRectFilled(top, ImVec2(top.x + width, top.y + kRow),
                                Palette::AccentSoft, 4);
        }

        ImVec2 dot = Dot(row, i);
        if (isCurrent) {
            draw->AddCircleFilled(dot, 6, Palette::Accent);
        } else if (isApplied) {
            draw->AddCircleFilled(dot, 4.5f, Palette::Accent);
        } else {
            draw->AddCircleFilled(dot, 4.5f, Palette::CardBg);
            draw->AddCircle(dot, 4.5f, Palette::TextFaint, 0, 1.5f);
        }

        std::string label = ActionLabel(*row.node->action);
        if (isCurrent) {
            label += "  (now)";
        }
        float textY = top.y + (kRow - ImGui::GetTextLineHeight()) / 2;
        draw->AddText(ImVec2(textX, textY),
                      isCurrent    ? Palette::Accent
                      : isApplied  ? Palette::Text
                                   : Palette::TextMuted,
                      label.c_str());
    }
    // Gives the window the rows' size so it scrolls
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, rows.size() * kRow));

    // Not while a stroke is being drawn, it isn't in the tree yet
    if (clicked && !canvas.IsDrawing() && !canvas.IsShaping()) {
        beforeJump();
        canvas.GoTo(clicked);
    }
    ImGui::End();
}
