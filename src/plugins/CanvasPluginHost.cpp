#include "plugins/CanvasPluginHost.hpp"

#include "Camera.hpp"
#include "editor/Canvas.hpp"

CanvasPluginHost::CanvasPluginHost(std::function<Canvas*()> canvas,
                                   std::function<const Camera*()> camera)
    : canvas(std::move(canvas)), camera(std::move(camera)) {}

void CanvasPluginHost::Log(const std::string& pluginId, PluginLogLevel level,
                           const std::string& message) {
    entries.push_back({pluginId, level, message});
    while (entries.size() > kMaxLogEntries) {
        entries.pop_front();
    }
    if (level == PluginLogLevel::Error) {
        ErrorTally& tally = errors[pluginId];
        tally.count++;
        tally.last = message;
    }
}

int CanvasPluginHost::ErrorCount(const std::string& pluginId) const {
    auto tally = errors.find(pluginId);
    return tally == errors.end() ? 0 : tally->second.count;
}

std::string CanvasPluginHost::LastError(const std::string& pluginId) const {
    auto tally = errors.find(pluginId);
    return tally == errors.end() ? "" : tally->second.last;
}

void CanvasPluginHost::ClearLog() {
    entries.clear();
    errors.clear();
}

void CanvasPluginHost::BeginEdit(const std::string&) {
    editing = canvas();
    if (editing) {
        editing->BeginGroup();
    }
}

void CanvasPluginHost::EndEdit(const std::string&) {
    if (editing) {
        editing->EndGroup();
    }
    editing = nullptr;
}

bool CanvasPluginHost::AddStroke(Tool tool, Color color, float width,
                                 const std::vector<InputPoint>& points) {
    Canvas* open = canvas();
    return open && open->AddStroke(tool, color, width, points);
}

bool CanvasPluginHost::AddShape(const ShapeParams& shape) {
    Canvas* open = canvas();
    // A shape being dragged out is the last stroke, which this would
    // put another one after
    if (!open || open->IsDrawing() || open->IsShaping()) {
        return false;
    }
    return open->AddShape(shape);
}

std::optional<PluginRect> CanvasPluginHost::SelectionBounds() {
    Canvas* open = canvas();
    Rect bounds;
    if (!open || !open->selectionBounds(bounds)) {
        return std::nullopt;
    }
    return PluginRect{bounds.x0, bounds.y0, bounds.x1, bounds.y1};
}

std::optional<InputPoint> CanvasPluginHost::ViewCenter() {
    const Camera* view = camera();
    if (!canvas() || !view) {
        return std::nullopt;
    }
    // The middle of the screen is 0, 0 in the camera's -1 to 1 space
    Vector2 center = view->LocalToWorldSpace(Vector2(0, 0));
    return InputPoint{static_cast<float>(center.x),
                      static_cast<float>(center.y)};
}
