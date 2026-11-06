#pragma once

#include "Camera.hpp"
#include "editor/Canvas.hpp"
#include "files/export/ScreenRect.hpp"
#include "model/Note.hpp"

#include "imgui.h"

#include <cstdint>

/*
 * What the editor shows for comments: pins on the canvas, the thread
 * window for reading and replying, and the panel that lists open and
 * resolved comments. The comments themselves are in Canvas::Comments()
 */
struct CommentUi {
    bool tool = false;        // a click on the note adds a comment
    bool showPanel = false;   // the list of comments
    bool showMarkers = true;  // pins on the canvas
    bool readOnly = false;    // a view only note, comments can only be read

    // A comment being written, pinned but not posted yet
    struct Draft {
        bool active = false;
        int page = 0;
        float x = 0.0f;
        float y = 0.0f;
        bool focus = false; // put the cursor in the text box
    } draft;

    uint64_t selected = 0;      // the thread that is open
    uint64_t editing = 0;       // the message being edited
    uint64_t confirmDelete = 0; // the message waiting for a yes
    uint64_t threadShown = 0;   // the thread the text boxes belong to

    // A press on the canvas that may turn out to be a click to place a
    // comment, and a press on a pin, which shouldn't draw
    bool pressing = false;
    bool swallowing = false;
    ImVec2 pressPoint = ImVec2(0, 0);
    ImVec2 lastPoint = ImVec2(0, 0);

    char draftText[1024] = "";
    char replyText[1024] = "";
    char editText[1024] = "";

    // Forgets everything about the note that was open
    void Reset();
};

/*
 * Where a point in the note is on screen, and the pin's hit test.
 * Points are in window coordinates. Returns the id of the comment
 * whose pin is under the point, or 0
 */
ImVec2 CommentToScreen(const Camera& camera, const ScreenRect& canvas,
                       float x, float y);
uint64_t CommentAtPoint(const Canvas& canvas, const Camera& camera,
                        const ScreenRect& rect, ImVec2 point);

/*
 * Starts a comment at a point in the note, replacing any being written
 */
void BeginComment(CommentUi& ui, const Canvas& canvas, float x, float y);

/*
 * Opens a comment's thread, taking the view to its page and spot
 */
void ShowComment(CommentUi& ui, Canvas& canvas, Camera& camera, uint64_t id);

/*
 * Pins for the comments that are open on the current page. Resolved
 * comments aren't drawn. Called with the canvas clip rect set
 */
void DrawCommentMarkers(ImDrawList* draw, const Camera& camera,
                        const ScreenRect& rect, const Canvas& canvas,
                        const CommentUi& ui, int64_t now);

/*
 * The windows for writing a comment and for reading one. user is whoever
 * is using the app, who is the only one who can change their own messages
 */
void DrawCommentWindows(CommentUi& ui, Canvas& canvas, const Camera& camera,
                        const ScreenRect& rect, const Person& user,
                        int64_t now);

/*
 * The list of open and resolved comments. Clicking one goes to it
 */
void DrawCommentsPanel(CommentUi& ui, Canvas& canvas, Camera& camera,
                       const Person& user, int64_t now);
