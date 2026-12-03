#pragma once

#include "../math/Color.hpp"
#include "../math/Vector2.hpp"
#include "../tools/Shape.hpp"
#include "../tools/Tool.hpp"

#include <string>
#include <variant>
#include <vector>

struct StrokeData {
    double strokeWidth;
    std::vector<Vector2> points;
    Color strokeColor;
    Tool strokeType;
};

struct BoxData {
    Vector2 position;
    Vector2 size;
    BoxData() {}
};

struct EllipseData {
    Vector2 position;
    Vector2 size;
    EllipseData() {}
};

struct MoveData {
    Vector2 positionDelta;
};

struct ResizeData {
    Vector2 sizeDelta;
};

struct RecolorData {
    Color previous;
    Color current;
};

struct DeleteData {};

// Everything needed to rebuild a shape, since Box and Ellipse only
// keep a position and size
struct ShapeData {
    ShapeParams params;
};

// A text box as it's saved. No text means there's no box
struct TextBoxState {
    Vector2 position;
    double width = 0;
    double size = 0;
    bool fixedWidth = false;
    std::string text;
};

// A text box before and after a change, so adding and removing one are
// changes too
struct TextBoxData {
    TextBoxState before;
    TextBoxState after;
};

/*
 * Forward declarations so I can use Action in
 * group data
 */
struct GroupData;
struct Action;

using ActionData = std::variant<std::monostate, StrokeData, BoxData,
                                EllipseData, MoveData, ResizeData, RecolorData,
                                DeleteData, GroupData, ShapeData, TextBoxData>;

struct GroupData {
    std::vector<Action> actions;
};

struct Action {
    Action()
        : itemId(0), pageNumber(0), layerNumber(0), data(std::monostate{}) {}
    Action(uint64_t itemId, ActionData data, uint32_t pageNumber,
           uint32_t layerNumber)
        : itemId(itemId), data(std::move(data)), pageNumber(pageNumber),
          layerNumber(layerNumber) {}
    Action(const Action& other) = delete;
    Action(Action&& other) = default;

    Action& operator=(const Action& other) = delete;
    Action& operator=(Action&& other) = default;

    uint64_t itemId;
    uint32_t pageNumber;
    uint32_t layerNumber;
    ActionData data;
    uint64_t collaborationPage = 0, collaborationLayer = 0;
};
