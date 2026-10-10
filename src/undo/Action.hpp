#pragma once

#include "../math/Color.hpp"
#include "../math/Vector2.hpp"

#include <variant>
#include <vector>

struct StrokeData {
    double strokeWidth;
    std::vector<Vector2> points;
    size_t firstPoint;
    size_t firstTriangle;
    size_t triangleCount;
    Color strokeColor;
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

/*
 * Forward declarations so I can use Action in
 * group data
 */
struct GroupData;
struct Action;

using ActionData =
    std::variant<std::monostate, StrokeData, BoxData, EllipseData, MoveData,
                 ResizeData, RecolorData, GroupData>;

struct GroupData {
    std::vector<Action> actions;
};

struct Action {
    Action() : itemId(0), data(std::monostate{}) {}
    Action(uint64_t itemId, ActionData data)
        : itemId(itemId), data(std::move(data)) {}
    Action(const Action& other) = delete;
    Action(Action&& other) = default;

    Action& operator=(const Action& other) = delete;
    Action& operator=(Action&& other) = default;

    uint64_t itemId;
    ActionData data;
};
