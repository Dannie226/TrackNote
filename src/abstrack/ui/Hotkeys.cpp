#include "abstrack/ui/Hotkeys.hpp"

int HotkeyMap::Add(const std::string& name, int defaultChord)
{
    hotkeys.push_back({ name, 0, defaultChord, 0 });
    const int id = static_cast<int>(hotkeys.size()) - 1;
    Bind(id, defaultChord);
    return id;
}

int HotkeyMap::Bind(int id, int chord)
{
    if (chord == 0)
    {
        Unbind(id);
        return -1;
    }

    Hotkey& hotkey = hotkeys[static_cast<size_t>(id)];
    if (hotkey.chord == chord)
        return -1;
    hotkey.chord   = chord;
    hotkey.boundAt = nextBindTime++;

    // Find the oldest binding sharing this chord, if there's a conflict at all
    int oldest = -1;
    int sharing = 0;
    for (size_t i = 0; i < hotkeys.size(); ++i)
    {
        if (hotkeys[i].chord != chord)
            continue;
        ++sharing;
        if (oldest < 0 || hotkeys[i].boundAt < hotkeys[static_cast<size_t>(oldest)].boundAt)
            oldest = static_cast<int>(i);
    }
    if (sharing < 2)
        return -1;
    Unbind(oldest);
    return oldest;
}

void HotkeyMap::Unbind(int id)
{
    Hotkey& hotkey = hotkeys[static_cast<size_t>(id)];
    hotkey.chord   = 0;
    hotkey.boundAt = 0;
}

void HotkeyMap::ResetToDefaults()
{
    for (Hotkey& hotkey : hotkeys)
        hotkey.chord = 0;
    for (size_t i = 0; i < hotkeys.size(); ++i)
        Bind(static_cast<int>(i), hotkeys[i].defaultChord);
}

int HotkeyMap::Find(int chord) const
{
    if (chord == 0)
        return -1;
    for (size_t i = 0; i < hotkeys.size(); ++i)
        if (hotkeys[i].chord == chord)
            return static_cast<int>(i);
    return -1;
}
