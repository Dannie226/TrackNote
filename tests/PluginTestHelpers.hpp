#pragma once

// A fake app for plugins to talk to, and plugin folders written to a
// temporary folder that's removed afterwards

#include "plugins/PluginHost.hpp"

#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

struct FakeStroke {
    Tool tool;
    Color color;
    float width;
    std::vector<InputPoint> points;
};

class FakeHost : public PluginHost {
public:
    bool noteOpen = true;
    std::optional<PluginRect> selection;
    InputPoint center{50, 60};

    std::vector<std::string> infos;
    std::vector<std::string> errors;
    std::vector<FakeStroke> strokes;
    std::vector<ShapeParams> shapes;
    int edits = 0;
    bool editing = false;

    void Log(const std::string&, PluginLogLevel level,
             const std::string& message) override {
        (level == PluginLogLevel::Error ? errors : infos).push_back(message);
    }
    void BeginEdit(const std::string&) override {
        editing = true;
        edits++;
    }
    void EndEdit(const std::string&) override { editing = false; }
    bool AddStroke(Tool tool, Color color, float width,
                   const std::vector<InputPoint>& points) override {
        if (noteOpen) {
            strokes.push_back({tool, color, width, points});
        }
        return noteOpen;
    }
    bool AddShape(const ShapeParams& shape) override {
        if (noteOpen) {
            shapes.push_back(shape);
        }
        return noteOpen;
    }
    std::optional<PluginRect> SelectionBounds() override {
        return noteOpen ? selection : std::nullopt;
    }
    std::optional<InputPoint> ViewCenter() override {
        if (!noteOpen) {
            return std::nullopt;
        }
        return center;
    }

    bool Logged(const std::string& part) const { return Has(infos, part); }
    bool Errored(const std::string& part) const { return Has(errors, part); }

private:
    static bool Has(const std::vector<std::string>& lines,
                    const std::string& part) {
        for (const std::string& line : lines) {
            if (line.find(part) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
};

/*
 * A new empty folder under the system's temp folder, removed with
 * everything in it when this goes away
 */
class TempFolder {
public:
    TempFolder() {
        std::random_device random;
        path = std::filesystem::temp_directory_path() /
               ("tracknote-plugin-test-" + std::to_string(random()));
        std::filesystem::create_directories(path);
    }
    ~TempFolder() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    /*
     * Writes text to relative, making its folders
     */
    void Write(const std::string& relative, const std::string& text) const {
        std::filesystem::path file = path / std::filesystem::u8path(relative);
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << text;
    }

    /*
     * A plugin folder named id with a plugin.json and a main.lua
     */
    void WritePlugin(const std::string& id, const std::string& main,
                     const std::string& dependencies = "{}",
                     const std::string& version = "1.0.0") const {
        Write(id + "/plugin.json",
              "{\"id\": \"" + id + "\", \"name\": \"" + id +
                  "\", \"version\": \"" + version +
                  "\", \"apiVersion\": 1, \"dependencies\": " + dependencies +
                  "}");
        Write(id + "/main.lua", main);
    }

    std::string Path() const { return path.u8string(); }
    std::string Path(const std::string& relative) const {
        return (path / std::filesystem::u8path(relative)).u8string();
    }

private:
    std::filesystem::path path;
};
