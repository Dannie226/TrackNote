#include "./PdfExport.hpp"

#include <cstdio>
#include <fstream>
#include <set>

static std::string Num(float value, const char* format = "%.2f") {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), format, value);
    return buffer;
}

static std::string Rgb(Color color, const char* op) {
    return Num(color.GetFloatR(), "%.3f") + " " +
           Num(color.GetFloatG(), "%.3f") + " " +
           Num(color.GetFloatB(), "%.3f") + " " + op + "\n";
}

static std::string Point(float x, float y, const char* op) {
    return Num(x) + " " + Num(y) + " " + op + "\n";
}

// Corners joined into one path, optionally closed back to the first
static std::string Path(const std::vector<InkPoint>& ink, bool close) {
    std::string path;
    for (size_t i = 0; i < ink.size(); i++) {
        path += Point(ink[i].x, ink[i].y, i == 0 ? "m" : "l");
    }
    return close ? path + "h\n" : path;
}

// Draws the strokes the way EditorScreen's DrawStroke does. Opacity
// is a graphics state named for its alpha, and every alpha that gets
// used is added to alphas so the page can declare it
static std::string BuildContent(const std::vector<Stroke>& strokes,
                                float height, std::set<int>& alphas) {
    auto opacity = [&](int alpha) {
        alphas.insert(alpha);
        return "/G" + std::to_string(alpha) + " gs\n";
    };
    auto setWidth = [](float width) { return Num(width) + " w\n"; };

    // PDF counts y upward from the bottom, the canvas counts downward
    std::string out = "1 0 0 -1 0 " + Num(height) + " cm\n";

    // Highlighter goes first so it sits under the ink
    for (bool under : {true, false}) {
        for (const Stroke& stroke : strokes) {
            ToolStyle style = GetToolStyle(stroke.tool);
            const std::vector<InkPoint>& ink = stroke.ink;
            if (style.underInk != under || ink.empty()) {
                continue;
            }

            if (stroke.shape) {
                const ShapeParams& shape = *stroke.shape;
                if (shape.filled) {
                    out += opacity(shape.fillColor.a) +
                           Rgb(shape.fillColor, "rg") + Path(ink, true) +
                           "f\n";
                }
                if (shape.borderWidth > 0.0f) {
                    // Sharp corners, like a shape drawn on screen
                    out += "0 J 0 j\n" + opacity(ink[0].alpha) +
                           Rgb(stroke.color, "RG") + setWidth(ink[0].width) +
                           Path(ink, true) + "S\n";
                }
                continue;
            }

            out += std::string(style.roundCaps ? "1" : "0") + " J 1 j\n" +
                   Rgb(stroke.color, "RG");
            if (ink.size() == 1) {
                // A line with no length and round caps is a dot
                out += opacity(ink[0].alpha) + setWidth(ink[0].width) +
                       Point(ink[0].x, ink[0].y, "m") +
                       Point(ink[0].x, ink[0].y, "l") + "S\n";
            } else if (style.speedWidth || style.taper || style.grain) {
                // Width or opacity changes per point, so each segment
                // is its own line
                for (size_t i = 0; i + 1 < ink.size(); i++) {
                    out += opacity(ink[i].alpha) +
                           setWidth((ink[i].width + ink[i + 1].width) / 2) +
                           Point(ink[i].x, ink[i].y, "m") +
                           Point(ink[i + 1].x, ink[i + 1].y, "l") + "S\n";
                }
            } else {
                // One path, so see-through ink doesn't darken where
                // segments meet
                out += opacity(ink[0].alpha) + setWidth(ink[0].width) +
                       Path(ink, false) + "S\n";
            }
        }
    }
    return out;
}

std::string BuildPdf(const std::vector<Stroke>& strokes, float width,
                     float height) {
    std::set<int> alphas;
    std::string content = BuildContent(strokes, height, alphas);

    std::string states;
    for (int alpha : alphas) {
        std::string value = Num(alpha / 255.0f, "%.3f");
        states += "/G" + std::to_string(alpha) + " << /CA " + value +
                  " /ca " + value + " >> ";
    }

    std::vector<std::string> objects = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + Num(width) + " " +
            Num(height) + "] /Contents 4 0 R /Resources << /ExtGState << " +
            states + ">> >> >>",
        "<< /Length " + std::to_string(content.size()) + " >>\nstream\n" +
            content + "endstream"};

    std::string pdf = "%PDF-1.4\n";
    std::vector<size_t> offsets;
    for (size_t i = 0; i < objects.size(); i++) {
        offsets.push_back(pdf.size());
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }

    // Each cross reference entry is exactly 20 bytes
    size_t xref = pdf.size();
    pdf += "xref\n0 " + std::to_string(objects.size() + 1) +
           "\n0000000000 65535 f \n";
    for (size_t offset : offsets) {
        char entry[32];
        std::snprintf(entry, sizeof(entry), "%010zu 00000 n \n", offset);
        pdf += entry;
    }
    pdf += "trailer\n<< /Size " + std::to_string(objects.size() + 1) +
           " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return pdf;
}

bool ExportPdf(const std::vector<Stroke>& strokes, float width, float height,
               const std::string& path) {
    if (width <= 0.0f || height <= 0.0f) {
        return false;
    }
    std::string pdf = BuildPdf(strokes, width, height);
    std::ofstream file(path, std::ios::binary);
    file.write(pdf.data(), static_cast<std::streamsize>(pdf.size()));
    return static_cast<bool>(file);
}
