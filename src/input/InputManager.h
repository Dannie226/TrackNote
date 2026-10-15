//
// Created by mt917 on 10/4/2026.
//

#ifndef TRACKNOTE_INPUTMANAGER_H
#define TRACKNOTE_INPUTMANAGER_H

#pragma once
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include <GLFW/glfw3.h>

enum class BrushSource
{

    Mouse,
    Touchpad
    //others later

};

enum class BrushPhase
{

    Up, // connects to endStroke
    Down, // connects to startStroke
    Drawing // connects to addPoint

};


enum class InputType {

    Draw,
    Scroll,
    Pinch

};


struct BrushDetails
{

    BrushSource source;
    int id;
    float x;
    float y;

};

struct BrushEvent
{

    BrushSource source;
    int id;
    BrushPhase phase;
    float x;
    float y;

};

struct InputContext {

    float canvasWidth;
    float canvasHeight;

};

class InputBackend
{
public:
    virtual ~InputBackend() = default;
    virtual void poll(const InputContext& ctx, std::vector<BrushDetails>& out) = 0;

};

class InputManager {
public:

    void addBackend(std::unique_ptr<InputBackend> backend);

    void update(const InputContext& ctx, bool uiWantsMouse);

    const std::vector<BrushEvent>& events() const {return event_vec; }

private:

    using Key = std::pair<int, int>;
    static Key keyOf(const BrushDetails& s)
    {
        return { (int)s.source, s.id };
    }

    std::vector<std::unique_ptr<InputBackend>> backends_vec;
    std::vector<BrushDetails> brushes_vec;
    std::vector<BrushEvent> event_vec;

    std::set<Key> blocked;
    std::set<Key> seen;

    bool hasPrimary = false;
    Key primary_{};
    BrushSource primarySource = BrushSource::Mouse;
    float last_x = 0;
    float last_y = 0;
    bool lockout = false; // if primary lifts. No one gets anything

};

#endif //TRACKNOTE_INPUTMANAGER_H