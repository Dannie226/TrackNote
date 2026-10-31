#pragma once

#include "math/Color.hpp"
#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

enum class PluginLogLevel : uint8_t { Info, Error };

struct PluginRect {
    float x0;
    float y0;
    float x1;
    float y1;
};

/*
 * Everything plugins can see and change in the app. The app implements
 * it over the open note, and tests with a fake. Plugins reach the app
 * only through this, so it's the whole list of what they're allowed to do.
 * Positions are canvas coordinates
 */
class PluginHost {
public:
    virtual ~PluginHost() = default;

    virtual void Log(const std::string& pluginId, PluginLogLevel level,
                     const std::string& message) = 0;

    // A command runs between these, so the host can make all its changes
    // one undo step
    virtual void BeginEdit(const std::string& pluginId) {}
    virtual void EndEdit(const std::string& pluginId) {}

    // These return false when no note is open, or nothing can be added
    // to it right now, like when the active layer is hidden
    virtual bool AddStroke(Tool tool, Color color, float width,
                           const std::vector<InputPoint>& points) = 0;
    virtual bool AddShape(const ShapeParams& shape) = 0;

    // Empty when nothing is selected or no note is open
    virtual std::optional<PluginRect> SelectionBounds() = 0;
    // The middle of what's on screen. Empty when no note is open
    virtual std::optional<InputPoint> ViewCenter() = 0;
};
