//
// Created by mt917 on 10/3/2026.
//
#include "InputManager.h"
#include <iterator>

void InputManager::addBackend(std::unique_ptr<InputBackend> backend)
{
    backends_vec.push_back(std::move(backend));
}

void InputManager::update(const InputContext& ctx, bool uiWantsMouse)
{
    event_vec.clear();
    brushes_vec.clear();

    std::vector<BrushDetails> raw;
    for (auto& backend : backends_vec)
    {
        backend->poll(ctx, raw);
    }

    // Ignore mouse presses that began on an ImGui widget, until released
    std::set<Key> nowDown;
    for (const BrushDetails& brush : raw)
    {
        Key k = keyOf(brush);
        nowDown.insert(k);

        if (brush.source == BrushSource::Mouse && !seen.count(k) && uiWantsMouse)
        {
            blocked.insert(k);
        }

        if (!blocked.count(k))
        {
            brushes_vec.push_back(brush);
        }
    }

    for (auto it = blocked.begin(); it != blocked.end();)
    {
        it = nowDown.count(*it) ? std::next(it) : blocked.erase(it);
    }
    seen = nowDown;

    // Stay with one primary pointer until it lifts
    const BrushDetails* primary = nullptr;
    if (hasPrimary)
    {
        for (const auto& s : brushes_vec)
        {
            if (keyOf(s) == primary_)
            {
                primary = &s;
                break;
            }
        }
    }

    if (hasPrimary && !primary)
    {
        event_vec.push_back({ primarySource, primary_.second, BrushPhase::Up, last_x, last_y });
        hasPrimary = false;
        lockout = true;
    }

    if (brushes_vec.empty())
    {
        lockout = false;
    }

    if (!hasPrimary && !lockout && !brushes_vec.empty())
    {
        // Touchpad beats mouse, since Windows also moves the cursor for the pad
        const BrushDetails* pick = &brushes_vec.front();
        for (const auto& s : brushes_vec)
        {
            if (s.source == BrushSource::Touchpad)
            {
                pick = &s;
                break;
            }
        }

        hasPrimary = true;
        primary_ = keyOf(*pick);
        primarySource = pick->source;
        last_x = pick->x;
        last_y = pick->y;
        event_vec.push_back({ pick->source, pick->id, BrushPhase::Down, pick->x, pick->y });
    }
    else if (primary && (primary->x != last_x || primary->y != last_y))
    {
        last_x = primary->x;
        last_y = primary->y;
        event_vec.push_back({ primary->source, primary->id, BrushPhase::Drawing, primary->x, primary->y });
    }
}