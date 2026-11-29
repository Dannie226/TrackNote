#include "templates/Templates.hpp"

#include "file/NoteFile.hpp"
#include "settings/AppPaths.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

static constexpr const char* kExtension = ".trkn";

std::string TemplatesFolder() {
    std::string base = AppDataFolder();
    if (base.empty()) {
        return "";
    }
    return (fs::u8path(base) / "templates").u8string();
}

static std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// The name without surrounding spaces, or empty if it can't be a file
// name. Same rules as a note's title
static std::string CleanName(const std::string& name) {
    size_t first = name.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "";
    }
    std::string clean =
        name.substr(first, name.find_last_not_of(' ') + 1 - first);
    if (clean[0] == '.' || clean.find_first_of("/\\:") != std::string::npos) {
        return "";
    }
    return clean;
}

// Cornell and meeting notes are ruled into sections with these, on the
// background's lines
static const Color kInk = Color(71, 85, 105);
static constexpr float kPageWidth = 1088.0f;

static void AddLine(Canvas& canvas, float x0, float y0, float x1, float y1) {
    canvas.AddStroke(Tool::Pen, kInk, 2.0f, {{x0, y0}, {x1, y1}});
}

// Added like a typed one, so it can be edited, moved and undone
static void AddText(Canvas& canvas, float x, float y, const char* text) {
    TextBox box{x, y, 400.0f, 18.0f, ""};
    box.id = canvas.NewTextBoxId();
    TextBox typed = box;
    typed.text = text;
    canvas.TextBoxes(0).push_back(typed);
    canvas.RecordTextBox(0, box, typed);
}

// Cues on the left, notes on the right, a summary at the bottom. The
// notes area has that many of the background's lines
static void DrawCornell(Canvas& canvas, int lines) {
    float bottom = 64 + 32.0f * (lines + 1);
    AddText(canvas, 16, 8, "# Title");
    AddLine(canvas, 0, 64, kPageWidth, 64);
    AddLine(canvas, 256, 64, 256, bottom);
    AddLine(canvas, 0, bottom, kPageWidth, bottom);
    AddText(canvas, 16, 72, "**Cues**");
    AddText(canvas, 272, 72, "**Notes**");
    AddText(canvas, 16, bottom + 8, "**Summary**");
}

static void DrawMeeting(Canvas& canvas, int) {
    AddText(canvas, 16, 8, "# Meeting Notes");
    AddLine(canvas, 0, 64, kPageWidth, 64);
    AddText(canvas, 16, 72, "**Date:**");
    AddText(canvas, 16, 104, "**Attendees:**");
    AddText(canvas, 16, 168, "**Agenda**");
    AddText(canvas, 16, 328, "**Notes**");
    AddText(canvas, 16, 488, "**Action Items**");
}

struct BuiltIn {
    const char* name;
    const char* category;
    PageBackground background;
    void (*draw)(Canvas&, int lines);
    int lines; // the default, 0 when it has no notes area to size
};

static const BuiltIn kBuiltIns[] = {
    {"Blank", "Basic", PageBackground::Blank, nullptr, 0},
    {"Lined", "Basic", PageBackground::Lined, nullptr, 0},
    {"Grid", "Basic", PageBackground::Grid, nullptr, 0},
    {"Dotted", "Basic", PageBackground::Dotted, nullptr, 0},
    {"Cornell Notes", "Structured", PageBackground::Lined, DrawCornell, 14},
    {"Meeting Notes", "Structured", PageBackground::Lined, DrawMeeting, 0},
};

std::vector<Template> TemplateStore::List() const {
    std::vector<Template> list;
    for (const BuiltIn& b : kBuiltIns) {
        list.push_back({b.name, b.name, b.category, true, b.lines});
    }
    std::vector<Template> mine;
    std::error_code error;
    for (const auto& entry :
         fs::directory_iterator(fs::u8path(folder), error)) {
        const fs::path& path = entry.path();
        if (path.extension() == kExtension && entry.is_regular_file(error)) {
            mine.push_back({path.filename().u8string(), path.stem().u8string(),
                            kMyTemplates});
        }
    }
    std::sort(mine.begin(), mine.end(),
              [](const Template& a, const Template& b) {
                  return Lower(a.name) < Lower(b.name);
              });
    list.insert(list.end(), mine.begin(), mine.end());
    return list;
}

bool TemplateStore::Load(const Template& t, NoteSummary& note,
                         Canvas& canvas) const {
    if (t.builtIn) {
        for (const BuiltIn& b : kBuiltIns) {
            if (t.id == b.name) {
                note.background = b.background;
                if (b.draw) {
                    int lines = b.lines > 0 ? std::clamp(t.lines, kMinLines,
                                                         kMaxLines)
                                            : 0;
                    b.draw(canvas, lines);
                }
                return true;
            }
        }
        return false;
    }
    fs::path path = fs::u8path(folder) / fs::u8path(t.id);
    if (!ReadNoteFile(path.string(), note, &canvas.GetTree())) {
        return false;
    }
    canvas.Replay();
    return true;
}

Template TemplateStore::Save(const std::string& name, const NoteSummary& note,
                             const UndoTree& tree) {
    std::string clean = CleanName(name);
    if (clean.empty() || folder.empty()) {
        return {};
    }
    for (const Template& t : List()) {
        if (Lower(t.name) == Lower(clean)) {
            return {};
        }
    }
    std::error_code error;
    fs::create_directories(fs::u8path(folder), error);
    Template saved{clean + kExtension, clean, kMyTemplates};
    fs::path path = fs::u8path(folder) / fs::u8path(saved.id);
    // Comments are about the note, so the template doesn't keep them
    if (!WriteNoteFile(path.string(), note, tree)) {
        return {};
    }
    return saved;
}

bool TemplateStore::Rename(Template& t, const std::string& name) {
    std::string clean = CleanName(name);
    if (t.builtIn || clean.empty()) {
        return false;
    }
    for (const Template& other : List()) {
        if (other.id != t.id && Lower(other.name) == Lower(clean)) {
            return false;
        }
    }
    std::string id = clean + kExtension;
    std::error_code error;
    fs::rename(fs::u8path(folder) / fs::u8path(t.id),
               fs::u8path(folder) / fs::u8path(id), error);
    if (error) {
        return false;
    }
    t.id = id;
    t.name = clean;
    return true;
}

bool TemplateStore::Delete(const Template& t) {
    std::error_code error;
    return !t.builtIn &&
           fs::remove(fs::u8path(folder) / fs::u8path(t.id), error);
}
