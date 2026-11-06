#pragma once

#include "plugins/PluginHost.hpp"

#include <deque>
#include <functional>
#include <map>
#include <string>

class Camera;
class Canvas;

struct PluginLogEntry {
    std::string pluginId;
    PluginLogLevel level;
    std::string message;
};

/*
 * The app side of the plugin API: plugins draw on the open note's canvas
 * and read its view. Asks for the canvas each time, so it never holds on
 * to one that was closed
 */
class CanvasPluginHost : public PluginHost {
public:
    // Keeps the newest this many log entries
    static constexpr size_t kMaxLogEntries = 200;

    /*
     * canvas gives the open note's canvas, or null when none is open.
     * camera gives the view onto it, or null when it isn't shown
     */
    CanvasPluginHost(std::function<Canvas*()> canvas,
                     std::function<const Camera*()> camera);

    void Log(const std::string& pluginId, PluginLogLevel level,
             const std::string& message) override;
    void BeginEdit(const std::string& pluginId) override;
    void EndEdit(const std::string& pluginId) override;
    bool AddStroke(Tool tool, Color color, float width,
                   const std::vector<InputPoint>& points) override;
    bool AddShape(const ShapeParams& shape) override;
    std::optional<PluginRect> SelectionBounds() override;
    std::optional<InputPoint> ViewCenter() override;

    // Oldest first
    const std::deque<PluginLogEntry>& Entries() const { return entries; }

    /*
     * Errors a plugin has logged, like failed commands, and the newest
     * one's message. Kept apart from Entries, so old errors still count
     * once they've scrolled out of the log
     */
    int ErrorCount(const std::string& pluginId) const;
    std::string LastError(const std::string& pluginId) const;

    // Forgets the log and the error counts, for when plugins reload
    void ClearLog();

private:
    struct ErrorTally {
        int count = 0;
        std::string last;
    };

    std::function<Canvas*()> canvas;
    std::function<const Camera*()> camera;
    Canvas* editing = nullptr; // the canvas grouping a command's changes
    std::deque<PluginLogEntry> entries;
    std::map<std::string, ErrorTally> errors; // by plugin id
};
