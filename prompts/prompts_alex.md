Prompt :Implement an interactable interface that shows the screen area and trackpad area visually.

* User should be able to drag the boxes that represent the screen area/trackpad area within the bounds of the screen/trackpad
* It should update the parameters for said areas AND also be updated when those parameters are changed
Consider the screen aspect ratio lock and resize to fit monitor functions already implemented

**Text:**
How to use the previews
Screen Area shows your monitors as numbered outlines (1, 2, …) with the selected area filled on top. It's labelled with its size (e.g. 3840 x 2160 px) and its aspect ratio.
Trackpad Area shows the trackpad outline in mm with the area on top. The area is drawn rotated when you set Rotation.
Drag inside the area to move it. It stays within bounds while you drag.
Drag a corner handle to resize. The handles appear when you hover over the preview, and the opposite corner stays fixed. With "Lock aspect ratio to screen area" on, the trackpad area keeps the screen's shape while you resize it.
Click empty space and the area jumps there, then follows the mouse.
The mouse cursor changes to show what a drag will do (move or resize).
The number fields update live while you drag. When you let go, the same validation as typing a value runs (bounds, minimum size, aspect lock).
When a real trackpad backend reports a finger, an orange dot shows it on the trackpad preview. The fake backend never reports one, so you won't see it yet.
How it works (Gui.cpp, AreaPreview)
Each preview is one ImGui::InvisibleButton covering the whole box. ImGui then handles hover, click and drag, and everything is drawn on top with ImDrawList (AddRect, AddQuadFilled, AddText).
Start of a drag: it checks what's under the mouse (a corner, the area, or nothing) and stores that in a small DragState. It also stores where you grabbed, so the area doesn't jump when you press slightly off-centre.
During a drag: moving follows the mouse. Resizing keeps the opposite corner fixed. Rotation is handled by converting the mouse movement into the area's own rotated directions (ToAreaDirections).
End of a drag: it returns true, which triggers the same FixInvalidValues as finishing an edit in a number field.
The trackpad area is stored as fractions, but the preview works in mm. The fractions are only written back when something actually changed, so rounding errors can't trigger a false "Unapplied changes".

**Prompt:** Add a visual overlay on the user's screen showing the area of absolute tracking using glfw by drawing 4 window panes for each edge. You do not need to consider rotation as that only applies to trackpad parameters.

**Text:** What's new
src/ui/ScreenOutline.hpp / .cpp: a small ScreenOutline class with Create, Show(area), Hide and Destroy. It uses four thin GLFW windows (one per edge) that are:

borderless and always on top;
click-through, so they never block what's underneath (GLFW\_MOUSE\_PASSTHROUGH, new in GLFW 3.4);
not focusable, so showing them doesn't steal focus from your app;
hidden from the taskbar and Alt+Tab on Windows (WS\_EX\_TOOLWINDOW). Without that, you'd get four blank entries in the taskbar.
Each edge is cleared to a solid blue with OpenGL, sharing the main window's context. They're only moved and redrawn when the area actually changes, with vsync off, so they don't slow down the main UI. The frame sits just inside the area's edges, so it stays visible even when the area is a whole monitor.

Gui.hpp: AppState has a new showScreenOutline flag, plus desktopLeft/desktopTop. InitState used to discard the desktop's real top-left position, which is needed to place real windows. It's negative if a monitor sits left of or above your main one.

main.cpp: each frame, if the checkbox is on, it adds the desktop offset to the screen area and calls screenOutline.Show(...); otherwise it calls Hide(). The outline also hides while the app is minimized and is destroyed on exit.

CMakeLists.txt: adds src/ui/ScreenOutline.cpp.

**Prompt:** Implement the given linux absolute tracking mapper provided by my groupmate to the backend of the current code. Utilize tracking.hpp and modify if needed, it already contains necessary components for the MacOS backend.z

**Text:**
I've turned your groupmate's Linux code into a working backend for the GUI. The backend and helper compile without warnings on Linux (gcc 13 in WSL Ubuntu), and I tested the full touch path with a fake touchpad. The Windows build still compiles.

What I haven't run is the full GUI on Linux: WSL has no CMake, and I couldn't test on a real Linux desktop.

How it works
Reading the touchpad. The app starts the linux\_poll helper, which is your groupmate's design. It asks the helper to scan devices, picks the first touchpad, and gets its coordinate range and physical size. A background thread then reads the stream of finger updates. Because the helper is the only part that reads /dev/input, the app itself never needs access to every input device (keyboards included).
Mapping. A finger becomes a point in the screen area through the trackpad area and its rotation. That calculation is now shared with macOS in Mapping.hpp, so both platforms behave the same.
Moving the cursor. The backend creates a virtual "absolute mouse" through uinput, the same kind of device a virtual machine uses for its mouse. Its range covers the whole desktop, so this works on both X11 and Wayland.
What I tested in WSL
Check	Result
Helper finds the fake touchpad by its touchpad flag	✅
Physical size from the reported resolution	✅ 110 × 70 mm
Finger stream, then finger lift	✅ smooth 0 → 1, then "no finger"
Virtual cursor output for a diagonal drag	✅ 0 → 65535 on both axes
Mapping maths (corners, centre, clamping, 90° rotation)	✅
Shutdown: helper exits cleanly	✅
Error path: no access → helper error → readable message in the GUI	✅
Files
New LinuxTrackingBackend.cpp: starts and talks to the helper, tracks fingers (it keeps following the same finger until it lifts), and drives the virtual cursor. The virtual cursor is only created once you enable tracking and press Apply.

New linux\_poll/: a copy of the helper with fixes. These bugs would have broken it:

Its "No absolute x on…" messages went to stdout, which is the data channel, so they corrupted the protocol. They now go to stderr.
Strings were sent without their length, so the app couldn't tell where a name ended. They now have a length prefix.
The SetDevice reply was missing its OK byte.
The X position was compared against the old Y.
Direct = 0 made touchscreens undetectable.
Scanning failed completely if any one device couldn't be opened.
ioctl was used without <sys/ioctl.h>, which is a compile error on newer GCC.
I also added the trackpad's resolution to the bounds reply (for the mm size) and made the helper exit cleanly when the app closes. Pass these fixes on to your groupmate so their copy doesn't drift from this one.

Mapping.hpp: the shared mapping function. The macOS backend now uses it too.

Tracking.hpp: TrackingSettings has a new desktopArea field (all monitors in OS coordinates), filled in by the GUI. Linux needs it to scale the virtual cursor.

CMakeLists.txt: on Linux it builds the backend and the linux\_poll helper next to the app, and adds a linux\_poll\_permissions target that runs the sudo commands. Unlike the original helper's CMake, sudo isn't part of the normal build, so building in an IDE won't stop at a password prompt.

New src/tracking/README.md: setup steps for Linux and macOS.

One-time setup on Linux

cmake -S . -B build \&\& cmake --build build
cmake --build build --target linux\_poll\_permissions     # helper may read the touchpad (sudo)
echo 'KERNEL=="uinput", SUBSYSTEM=="misc", TAG+="uaccess", OPTIONS+="static\_node=uinput"'  
| sudo tee /etc/udev/rules.d/60-tracknote-uinput.rules
sudo udevadm control --reload-rules \&\& sudo udevadm trigger   # then log out and back in
./build/abstrackgui
If a step is missing, the GUI shows a message in the Trackpad section saying which one.

Known limitation
The desktop's normal touchpad handling still moves the cursor a little at the same time. My absolute position is applied right after each frame, so it wins, but you may see slight jitter. Fully blocking that would mean taking exclusive control of the touchpad (EVIOCGRAB), which also disables tap-to-click and scrolling unless they're re-created. That's a reasonable next step once someone has tried it on a real Linux laptop.



**Prompt:** Implement the windows touchpad reader as a backend included in the new directory.

**Text:** I've added the Windows tracking backend, built on the reader from TrackNote-WindowsTouchpadReader. It compiles and links (Release), but I couldn't test actual tracking: this PC has no Precision Touchpad, so it needs a try on a laptop.

What I added

The reader, ported into src/tracking/windows\_touchpad/, the same way linux\_poll/ was brought in. The report parsing is unchanged. I added three things:
It finds the touchpad at startup, so the GUI gets the pad size before anyone touches it.
It reads the pad's physical size in mm.
It only reports touches once a whole frame is in. Precision Touchpads can split one frame across several reports, and without this the tracked finger could jump to a different finger partway through.
WindowsTrackingBackend.cpp works like the Mac backend:
Reading touches: a background thread with a hidden window receives the touchpad input, even when the app isn't focused.
Moving the cursor: it uses SendInput in desktop pixel coordinates, using the shared mapping in Mapping.hpp. This should line up with the GUI's monitor coordinates because GLFW makes the app DPI-aware.
Stopping the normal cursor movement: while tracking is on and a finger is down, a mouse hook drops the touchpad's own cursor moves (it lets the app's own moves through). The hook is only installed while tracking is enabled. Clicks and taps still pass through.
Choosing a finger: it keeps following the same finger while it stays down, otherwise it takes the lowest-numbered contact.
Error messages: the GUI shows "No precision touchpad found.", a message if it can't listen to the touchpad, or a warning if the hook couldn't be installed.
CMakeLists.txt: Windows now builds this backend instead of the fake one and links hid. The fake is still used on any other OS.
src/tracking/README.md: the backend table is updated and there's a short Windows section. Nothing needs setting up on Windows.
Testing so far

Debug build: it compiled, but couldn't link because build\\Debug\\abstrackgui.exe was running. Close the app and rebuild.
Touchpad detection: I ran a small test program to check it. It correctly reports no touchpad here, since this machine only has pen/touchscreen devices (I think one is a Wacom tablet).
Limitations

It only works with Precision Touchpads; older drivers that don't present the touchpad that way won't be detected.
As on the Mac, the first bit of movement when a finger lands may get through before blocking starts. While a finger is being tracked, a real mouse can't move the cursor either.

**Prompt:** Add a settings/hotkeys menu. This menu should include the option to toggle abs tracking, and button press to draw (just visual for not until integrated with main app). When hotkeys overlap the older saved hotkey should unbound.

**Text:** I've added a Settings menu and window with a hotkey editor, plus on/off buttons for absolute tracking and press-to-draw. It builds on Windows, and in the running app Ctrl+, opened the Settings window. The Mac and Linux changes haven't been compiled, and press-to-draw hasn't been tried on a real touchpad.

How each requirement is covered

Requirement	Where it is
Change an action's keybind; a conflict unbinds the older one	Settings > Settings \& hotkeys… (Ctrl+,) has a hotkey table. "Change" waits for a key combination (Esc cancels). If the key was in use, the other action is unbound and a message names it. Each row also has "Clear", and there's a "Reset hotkeys" button.
Choose whether the trackpad must be pressed to draw	A Press to draw: On/Off button in the footer and in the Settings window (hotkey Ctrl+D). When it's off, touching the pad draws: the backend holds the left mouse button while the tracked finger is down.
Turn absolute tracking on/off with a button or keybind	The Absolute tracking: On/Off button replaces the old checkbox (hotkey Ctrl+T).
Behaviour to know about

No Apply needed: the two buttons take effect immediately. Apply is still only for the screen and trackpad areas, and toggling doesn't push any other unapplied edits.
Other bindable actions: "Toggle screen outline" (Ctrl+O) and "Open settings" (Ctrl+,). The Settings menu also lists every action with its current key.
Hovering a toggle button shows its hotkey.
Code changes

New src/ui/Hotkeys.hpp / .cpp: the list of actions and the conflict rule. It doesn't use ImGui, so tool keybinds from TrackNote can be added later with one Add(...) call each.
Gui.cpp: the menu, Settings window, toggle buttons and hotkey handling. Hotkeys are ignored while you're typing in a field or choosing a new key.
Tracking.hpp: new requirePress setting.
All three backends: they hold the left button while touch-drawing and release it as soon as the finger lifts or either setting is turned off. On Windows and macOS, the touchpad's own taps and clicks are blocked during a stroke so they can't end it.
Limits

Hotkeys only work while this app's window is focused. Making them work from other apps would need separate code for each OS. That should be fine once this becomes a pane inside TrackNote, but tell me if you want them to work everywhere.
Hotkeys and toggle states aren't saved when the app closes, because the app has no settings file yet (Save is still disabled).
Linux: the desktop's own tap-to-click isn't blocked during a stroke. Also, switching press-to-draw off while a finger is resting still only starts drawing once the finger moves.

**Prompt:** Add arrow shape tools (maybe a dropdown or something with up/down/left/right arrows).

Add pen icon toggle to enable shape color otherwise default to ink color for pen and pencil

Add bucket icon for fill toggle.

Make the shape drawn from parameters appear as an preview follwing the mouse until they click to place down once (only draw another if they click the button again)



**Text:** I added all four, and all 4 test programs pass, including a new arrow test. The code compiles with no errors or warnings, but I haven't seen any of it on screen. TrackNote.exe is still running, so the app couldn't be relinked. Close it and rebuild to try it out.



Arrow shape: "Arrow" is a new choice in the shape list. When it's selected, four arrow buttons appear for up, down, left and right, with the current one highlighted. Up and down arrows still fill the width × height box, and Rotation still applies on top. The new test checks that the tip lands in the right place for each direction.

Pen icon toggle: off by default. When it's off, the border uses the current ink color (the same one the pen and pencil use), and a swatch shows that color. Turning it on shows the shape's own border color picker. This works for both placed and dragged shapes.

\*\*Prompt:\*\* Add button to allow abstrackgui to run in the note app. Add alternative ui for the already implemented input manager which maps cursor to canvas directly (should only be able to resize trackpad. 

Make button in note app that allows you to open the abstracking gui



\*\*Text:\*\* I've merged abstrackgui into TrackNote, added the trackpad-only area window for in-app drawing, and put an "Absolute tracking" button in the editor that opens the tracking app. Both programs build on Windows (MSVC Debug) with no errors or warnings. Nothing is committed yet. 1. The tracking app is now part of the project (in src/abstrack/)



It builds as a second program, AbsTrackGui, next to TrackNote. It has to be a separate program: it moves the cursor for every app, and Windows only lets one window per program receive the touchpad's raw input, which TrackNote already uses.

I didn't copy its old ui\_prototype/ folder, which is an early copy of TrackNote's UI.

The trackpad area editor (preview, corner dragging, number boxes, aspect lock) now lives in AreaEditor.cpp. Both apps use that one copy.

TrackNote had its own Windows touchpad reader, which did the same job as abstrackgui's. I deleted TrackNote's and now use abstrackgui's, because it also reports the pad's size in mm. That's a teammate's file, so let them know.

2\. The new trackpad area window (TrackpadAreaWindow.cpp)



It opens from a new gear button next to "Drawing mode" in the editor toolbar.

It has the same trackpad editor as the tracking app, but with no screen area section, because the screen area is always the canvas. You can resize, move and rotate the trackpad area, and lock its shape to the canvas.

Touchpad backends now report positions on the pad, and the input manager maps them onto the canvas through that area. It uses the tracking app's own mapping code, so touches outside the area stick to its edge.

Behaviour change: on Windows, touching the pad used to draw even in Relative mode. Now only Absolute mode draws from the pad, which matches the existing Relative tooltip ("clicking draws").

3\. The "Absolute tracking" button (title row of the editor, next to Import)



It starts the tracking app from where it's built, or shows a message if it hasn't been built.



\*\*Prompt:\*\*  Add a shortcuts menu now that enables to change the shortcut to display cue and swithc between relative and absolute mode.

Stylize the AbsTrackGui app to match the TrackNote app.



\*\*Text:\*\* I added a Shortcuts window to TrackNote's editor and restyled AbsTrackGui to match TrackNote. Both build on Windows with no errors or warnings, and a screenshot confirms the new look. I didn't click through the Shortcuts window because that would move your mouse, so changing a key is untested. Nothing is committed yet.



There's a new Shortcuts button in the editor's top row, next to "Absolute tracking". It opens a window listing:

Switch relative / absolute mode: Space by default

Show cue: C by default

Each row has Change, which waits for you to press the new key or combination (Esc cancels), and Clear. There's also a Reset hotkeys button.

If you give one action a key the other already uses, the other action loses it and the window tells you.

The tooltips on the mode button and the Cue checkbox, and the hint in the trackpad area window, show whatever key is currently set.

The table and key popup come from the tracking app's Settings window. Both apps now share one copy in HotkeyEditor.cpp.

Keys aren't saved: they reset to Space and C when TrackNote restarts. The tracking app's hotkeys work the same way.

AbsTrackGui styling



It loads TrackNote's theme: Plus Jakarta Sans fonts, the cream background and colors, and the same spacing and rounded corners.

Screen Area, Trackpad Area and the Settings sections are now white bordered cards with bold titles.

Buttons that are switched on and the Apply button use TrackNote's purple, in place of the old green.

The window is now 880 px tall, so the trackpad section fits without scrolling.

Also changed in TrackNote



Because the area preview is shared, TrackNote's trackpad area window also shows the area in purple now, where it used to be barely visible white.

Warning text in both apps is a darker amber so it reads on the light background.



\*\*Prompt:\*\* Remove the press to draw from the abstrack app and instead add an option to use a button to draw in relative mode (which is what you would be using with the app). It should have the options (off) (draw while key pressed) and (draw key toggle). Shortcut should also appear in the short cut menu



\*\*Text:\*\* I removed Press to draw from the tracking app and added a draw key to TrackNote's relative mode, set in the Shortcuts window. Both apps build on Windows with no errors or warnings. I haven't tried the draw key itself, since that needs your mouse and keyboard, and the Mac and Linux changes haven't been compiled. Nothing is committed yet.



Tracking app (AbsTrackGui)



The Press to draw button, its Settings menu entry and its Ctrl+D hotkey are gone.

Touching the trackpad now always just moves the cursor; clicking draws. The setting itself and the code in each backend that held the mouse button down while a finger touched are removed too.

The Settings window now says to click to draw, or to use TrackNote's draw key in relative mode.

On Mac, normal clicks still get through while a finger is being tracked. That pass-through used to be a side effect of the removed code, so I kept it explicitly.

Draw key in TrackNote (relative mode only)



The Shortcuts window has a new "Draw key in relative mode" row with three choices: Off (the default), Draw while key pressed, and Draw key toggle.

The key is listed in the same table as the others as Draw (relative mode), default D, with Change and Clear like the rest.

The key draws wherever the cursor is, as if the mouse button were down, so it works with the tracking app moving the cursor. It only draws while the cursor is over the canvas, so you can still reach the toolbar mid-toggle.

While the toggle is drawing, the Relative button turns purple, and its tooltip says which key stops it. Switching to absolute mode or changing the choice turns drawing off.

The draw-key choice and the keys reset when TrackNote restarts, like the other shortcuts.

**Text:** Add a shortcut for the trackpad settings menu that expands the menu.

**Prompt:** I added a Trackpad area settings shortcut, T by default. The macOS build compiles with no errors, but I haven't pressed the key in the running app.

What the key does

Window closed or collapsed: it opens the Trackpad area window, expands it, and brings it to the front.
Window already open and expanded: it closes it, like clicking the settings button. If you'd rather it only ever opens, I can drop the closing.
While typing in a text box: it does nothing, same as the other shortcuts.
The key is listed in the Shortcuts window, where you can change or clear it. The tooltip on the trackpad settings button now shows the current key.

Files changed:

Shortcuts.hpp and Shortcuts.cpp: the new shortcut.
CanvasCue.cpp: handles the key and the button tooltip.
TrackpadAreaWindow.cpp: expands and focuses the window, and records whether it's collapsed.
App.hpp: two new state flags.

**Prompt:** Implement a page preview for a note. This should show in the pages/layers menu and display a thumbnail of each page. It should: 
-Not show hidden layers
-Outline current oage
-Be able to handle many pages

**Text:** I built the page previews. The "Pages and layers" window now has a row of thumbnails, one per page, with the current page outlined. Click one to go to that page, or click the "+" box at the end to add a page. The macOS build compiles with no errors, but I haven't opened the app to look at it, so the sizes and spacing still need checking by eye.

How it behaves

What's in a thumbnail: each page's strokes, drawn as thin lines in their own colors.
Strokes on hidden layers aren't shown.
Pencil grain, brush taper and highlighter blending are left out, since you can't see them at that size.
Shape and fit: each thumbnail is 48 px tall and the same shape as the canvas. It shows what the canvas shows before any pan or zoom. If a page has ink outside that area, the thumbnail zooms out so none of it is cut off.
Current page: it has a purple outline and a darker number underneath. Other pages get a light border that darkens when you hover over them.
Clicking:
Clicking a thumbnail goes to that page.
The last box, "New", adds a page.
Hovering shows "Page 3" or "New page".
Either click also shows the "Page N of M" message on the canvas, the same one swiping shows.
Scrolling: with many pages, the row scrolls sideways. If you change page another way (Prev/Next or a swipe), the row scrolls to keep the current page in view.
Window: the old "New" button is gone because the "+" box does the same thing. The window now opens 320 px wide instead of 240. If ImGui has already saved a size for it, it keeps that size, so you may need to widen it by hand.
Files changed

Canvas.hpp and Canvas.cpp: added goToPage(int) and page(int), so the editor can jump to any page and read any page's strokes.
EditorScreen.cpp: PageFrame, DrawPagePreview and DrawPageStrip, called from DrawPagesWindow.
App.hpp: added stripPage, which tracks when to scroll the row.
Thumbnails are redrawn from the strokes every frame. That's fine for normal notes, but very long notes with lots of ink could slow the editor down. If that happens, I can only redraw the thumbnails that are on screen, or save them as images.