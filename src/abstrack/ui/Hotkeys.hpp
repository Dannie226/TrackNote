#pragma once
// Actions that can be triggered with a key. No ImGui here: a chord is just an
// int (ImGuiKey | ImGuiMod_* in the GUI), 0 means unbound.
#include <cstdint>
#include <string>
#include <vector>

struct Hotkey {
    std::string name;
    int chord = 0;
    int defaultChord = 0;
    uint64_t boundAt = 0; // when the current chord was bound, the oldest
                          // binding loses a conflict
};

class HotkeyMap {
public:
    // Returns the new action's id (its index)
    int Add(const std::string& name, int defaultChord);

    // Binds chord to the action. If another action already uses the chord, the
    // older of the two bindings is removed. Returns the id of the action that
    // got unbound, or -1.
    int Bind(int id, int chord);
    void Unbind(int id);
    void ResetToDefaults();

    // Action using this chord, or -1
    int Find(int chord) const;

    const std::vector<Hotkey>& All() const { return hotkeys; }
    const Hotkey& Get(int id) const { return hotkeys[static_cast<size_t>(id)]; }

private:
    std::vector<Hotkey> hotkeys;
    uint64_t nextBindTime = 1;
};
