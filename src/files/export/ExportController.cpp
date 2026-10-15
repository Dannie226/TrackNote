#include "./ExportController.hpp"

#include "files/export/PdfExport.hpp"
#include "files/export/SvgExport.hpp"

static std::string Result(bool saved, const std::string& path) {
    return (saved ? "Saved " : "Could not save ") + path;
}

bool ExportController::SavePdf(const std::vector<Stroke>& strokes,
                               const ScreenRect& canvas,
                               const std::string& path) {
    bool saved = ExportPdf(strokes, canvas.width, canvas.height, path);
    message = Result(saved, path);
    return saved;
}

bool ExportController::SaveSvg(const std::vector<Stroke>& strokes,
                               const ScreenRect& canvas,
                               const std::string& path) {
    bool saved = ExportSvg(strokes, canvas.width, canvas.height, path);
    message = Result(saved, path);
    return saved;
}

void ExportController::RequestPng(const std::string& path) {
    requested = true;
    pngPath = path;
}

void ExportController::BeginFrame() {
    capturing = requested;
    requested = false;
}

void ExportController::FinishFrame(const ScreenRect& canvas,
                                   const Capture& capture) {
    if (!capturing) {
        return;
    }
    capturing = false;
    message = Result(capture(canvas, pngPath), pngPath);
}

void ExportController::Cancel() {
    requested = false;
    capturing = false;
    message.clear();
}
