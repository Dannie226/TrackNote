#pragma once

#include "editor/Canvas.hpp"
#include "files/export/ScreenRect.hpp"

#include <functional>
#include <string>
#include <vector>

/*
 * Everything about exporting that isn't drawing or OpenGL: what was
 * asked for, whether this frame is being captured, and what to tell
 * the person afterwards.
 *
 * A PDF or SVG is built from the strokes straight away. A PNG is read back
 * from the screen, so it takes three steps across two frames:
 *
 *   RequestPng()   from the menu, in frame N
 *   BeginFrame()   at the top of frame N+1, which makes IsCapturing()
 *                  true so the editor can leave overlays out
 *   FinishFrame()  after frame N+1 is rendered, which does the capture
 */
class ExportController {
  public:
    /*
     * Reads the pixels in the rect from the screen and writes them
     * to the path. Returns false if that failed
     */
    using Capture = std::function<bool(const ScreenRect&, const std::string&)>;

    /*
     * Writes the strokes as a PDF the size of the canvas. Returns
     * false if it couldn't be saved. Either way the message is set
     */
    bool SavePdf(const std::vector<Stroke>& strokes, const ScreenRect& canvas,
                 const std::string& path);

    /*
     * Writes the strokes as a vector SVG the size of the canvas.
     * Returns false if it couldn't be saved. Either way the message
     * is set
     */
    bool SaveSvg(const std::vector<Stroke>& strokes, const ScreenRect& canvas,
                 const std::string& path);

    // A second request before the capture replaces the first
    void RequestPng(const std::string& path);

    void BeginFrame();
    bool IsCapturing() const { return capturing; }
    void FinishFrame(const ScreenRect& canvas, const Capture& capture);

    /*
     * Drops a pending capture and the message, for when the editor
     * is left
     */
    void Cancel();

    const std::string& GetMessage() const { return message; }

  private:
    bool requested = false;
    bool capturing = false;
    std::string pngPath;
    std::string message;
};
