#pragma once

#include "../math/Color.hpp"
#include "../math/Vector2.hpp"
#include "../tools/Shape.hpp"
#include "../tools/Tool.hpp"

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

/*
 * Forward declarations so I can use Action in
 * group data
 */
struct GroupData;
struct Action;

using ActionData =
    std::variant<std::monostate, StrokeData, BoxData, EllipseData, MoveData,
                 ResizeData, RecolorData, DeleteData, GroupData,
                 ShapeData>;

struct GroupData {
    std::vector<Action> actions;
};

struct Action {
    Action() : itemId(0), data(std::monostate{}) {}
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
};
