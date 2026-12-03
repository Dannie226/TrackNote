#include "./SvgExport.hpp"

#include <cstdio>
#include <fstream>

static std::string Num(float value, const char* format = "%.2f") {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), format, value);
    return buffer;
}

static std::string Hex(Color color) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", color.r, color.g,
                  color.b);
    return buffer;
}

static std::string Opacity(int alpha) { return Num(alpha / 255.0f, "%.3f"); }

// Corners joined into one path, optionally closed back to the first
static std::string PathData(const std::vector<InkPoint>& ink, bool close) {
    std::string d;
    for (size_t i = 0; i < ink.size(); i++) {
        d += (i == 0 ? "M" : "L") + Num(ink[i].x) + " " + Num(ink[i].y);
        if (i + 1 < ink.size()) {
            d += " ";
        }
    }
    return close ? d + " Z" : d;
}

// A stroked path with the attributes every stroke shares
static std::string StrokedPath(const std::string& d, Color color, float width,
                               int alpha, const char* cap, const char* join) {
    return "<path d=\"" + d + "\" fill=\"none\" stroke=\"" + Hex(color) +
           "\" stroke-opacity=\"" + Opacity(alpha) + "\" stroke-width=\"" +
           Num(width) + "\" stroke-linecap=\"" + cap + "\" stroke-linejoin=\"" +
           join + "\"/>\n";
}

// Draws the strokes the way PdfExport's BuildContent does, so both
// exports match each other and the editor. Highlighter goes first so
// it sits under the ink
static std::string BuildContent(const std::vector<Stroke>& strokes) {
    std::string out;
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
                    out += "<path d=\"" + PathData(ink, true) + "\" fill=\"" +
                           Hex(shape.fillColor) + "\" fill-opacity=\"" +
                           Opacity(shape.fillColor.a) + "\"/>\n";
                }
                if (shape.borderWidth > 0.0f) {
                    // Sharp corners, like a shape drawn on screen
                    out += StrokedPath(PathData(ink, true), stroke.color,
                                       ink[0].width, ink[0].alpha, "butt",
                                       "miter");
                }
                continue;
            }

            const char* cap = style.roundCaps ? "round" : "butt";
            if (ink.size() == 1) {
                // A line with no length and round caps is a dot
                InkPoint p = ink[0];
                std::string d = "M" + Num(p.x) + " " + Num(p.y) + " L" +
                                Num(p.x) + " " + Num(p.y);
                out += StrokedPath(d, stroke.color, p.width, p.alpha, "round",
                                   "round");
            } else if (style.speedWidth || style.taper || style.grain) {
                // Width or opacity changes per point, so each segment
                // is its own line
                for (size_t i = 0; i + 1 < ink.size(); i++) {
                    std::string d = "M" + Num(ink[i].x) + " " + Num(ink[i].y) +
                                    " L" + Num(ink[i + 1].x) + " " +
                                    Num(ink[i + 1].y);
                    out += StrokedPath(d, stroke.color,
                                       (ink[i].width + ink[i + 1].width) / 2,
                                       ink[i].alpha, cap, "round");
                }
            } else {
                // One path, so see-through ink doesn't darken where
                // segments meet
                out += StrokedPath(PathData(ink, false), stroke.color,
                                   ink[0].width, ink[0].alpha, cap, "round");
            }
        }
    }
    return out;
}

std::string BuildSvg(const std::vector<Stroke>& strokes, float width,
                     float height) {
    std::string w = Num(width);
    std::string h = Num(height);
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" +
           w + "\" height=\"" + h + "\" viewBox=\"0 0 " + w + " " + h +
           "\">\n" + BuildContent(strokes) + "</svg>\n";
}

bool ExportSvg(const std::vector<Stroke>& strokes, float width, float height,
               const std::string& path) {
    if (width <= 0.0f || height <= 0.0f) {
        return false;
    }
    std::string svg = BuildSvg(strokes, width, height);
    std::ofstream file(path, std::ios::binary);
    file.write(svg.data(), static_cast<std::streamsize>(svg.size()));
    return static_cast<bool>(file);
}
