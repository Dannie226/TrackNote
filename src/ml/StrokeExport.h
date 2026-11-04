//
// Created by mt917 on 11/3/2026.
//

#ifndef TRACKNOTE_STROKEEXPORT_H
#define TRACKNOTE_STROKEEXPORT_H

#pragma once
#include "editor/Canvas.hpp"
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>

// Writes strokes as {"strokes": [[[x,y],[x,y],...], ...]}, in the order they were drawn
inline bool WriteStrokesJson(const std::vector<const Stroke*>& strokes, const std::string& path) {
    std::ofstream out(path);
    if (!out) return false;
    out << std::setprecision(8) << "{\"strokes\":[";
    for (size_t i = 0; i < strokes.size(); i++) {
        if (i) out << ",";
        out << "[";
        const std::vector<InputPoint>& pts = strokes[i]->input;
        for (size_t j = 0; j < pts.size(); j++) {
            if (j) out << ",";
            out << "[" << pts[j].x << "," << pts[j].y << "]";
        }
        out << "]";
    }
    out << "]}";
    return true;
}

// The strokes inside the lasso (active layer)
inline std::vector<const Stroke*> LassoedStrokes(const Canvas& canvas) {
    std::vector<const Stroke*> out;
    const std::vector<Stroke>& all = canvas.GetStrokes();
    for (int i : canvas.selection())
        if (i >= 0 && i < static_cast<int>(all.size())) out.push_back(&all[i]);
    return out;
}

// Every pen or pencil stroke on the current page's visible layers
inline std::vector<const Stroke*> PageStrokes(const Canvas& canvas) {
    std::vector<const Stroke*> out;
    for (const Layer& layer : canvas.layers()) {
        if (!layer.visible) continue;
        for (const Stroke& s : layer.strokes)
            if (!s.shape && !s.input.empty() && !GetToolStyle(s.tool).underInk)
                out.push_back(&s);
    }
    return out;
}

#endif //TRACKNOTE_STROKEEXPORT_H