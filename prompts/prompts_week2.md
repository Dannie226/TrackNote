# Prompts Week 2, Pedro Ventura

## Color options (28d37d4)

**Prompt:** Let's do the color task. What's the best way to integrate it with the rest of the app? Look at the code that my teammates are making, I just don't have a clear picture of everything yet.

**Result:** I mapped out what each teammate's branch does and how a stroke will flow through it, then built shade, opacity, and a recent colors list on top of Daniel's `Color` type, with unit tests.

## Planning the port

**Prompt:** Look at the last changes in the ui-integration branch and at every teammate's branch. I want to bring my library UI prototype into the team app bit by bit instead of the vibe-coded version, then do the rest of my week 1 and 2 tasks on top of it. Keep it modular so my teammates' input, drawing, and file code can plug in, and plan it so I can commit one task at a time.

**Result:** A plan for 14 commits in story order, with the logic in plain C++ libraries the tests can link without a window, and only the UI files using ImGui. I wrote down how each piece connects to MT's input, Daniel's `Color`, stroke drawer, and file format, and David's tags.

**Prompt:** Just to confirm, this doesn't clash with the others' work, right? Is it just a matter of merging?

**Result:** Mostly new files, so a trial merge with MT's latest branch only conflicted in `CMakeLists.txt` and `main.cpp`, and it built and passed the tests once those were resolved. Some overlaps still need a team decision: MT's `DrawingController` and your `Canvas` both store strokes, his `DrawingController.h` defines a second `Color` type, and Daniel's stroke drawer only does constant width.

## Library logic (#01, b1adb44)

**Prompt:** Start with the library as plain C++, no UI yet.
- Notes and folders as data, without loading any strokes
- An interface the library loads from, so Daniel's file loader or a server can replace the sample notes later
- Search by title or tag, ignoring case
- Sort by date edited, opened, created, name, or tag, with a way to reverse it
- Folders inside folders, the path to a folder for breadcrumbs, and creating folders and notes

Add unit tests. We don't have a test framework, so keep it simple.

**Result:** `NoteSummary` and `Folder` hold what the library shows. `NoteSource` is the interface, and `MockNoteSource` gives 12 sample notes in 7 folders. `Library::Query` keeps the notes in a folder or any of its subfolders that match the tag and search, then sorts them, with dates newest first and names and tags A to Z. `FolderPath` walks up the parents for breadcrumbs. `CreateFolder` rejects blank names and names already used in that folder. Tests use a small `CHECK` macro in `tests/Check.hpp` and run with `ctest`.

**Prompt:** A few sorting details. When sorting by tag, notes with no tags should go last instead of first. Notes that tie should keep their order instead of jumping around. And a folder named "physics" should count as a duplicate of "Physics".

**Result:** Untagged notes sort under a key that comes after every letter, the sort is now stable so ties keep their order, and folder names are compared in lowercase.

**Prompt:** Two tests fail, the note count for Courses and the first child folder. Is the code wrong or the tests?

**Result:** The tests. Courses holds 8 notes once its subfolders are counted, and child folders sort by name, so Calculus comes before CS 307. I fixed the expected values and left the code alone.

**Prompt:** Review what's going in this commit before I commit it. Does anything look off?

**Result:** `AllTags` wasn't used anywhere, so I removed it, and `ContainsText` was in the header even though only `Library.cpp` uses it, so it's now a private helper there. An unrelated comment change in `CMakeLists.txt` moved to the commit that touches the tools target.

## Favorites (#02, 7738792)

**Prompt:** Add a way to tag notes as favorites. It should be saved through the note source so it lasts once notes come from disk, and the library needs a Favorites filter that still respects the open folder and the search.

**Result:** `NoteSummary` has a `favorite` flag. `Library::ToggleFavorite` flips it and saves the note through `NoteSource::SaveNote`. The query has a view, All or Favorites. Three sample notes start as favorites. Tests cover the filter, combining it with a folder and search, and toggling a note that doesn't exist.

## Note ownership (#03, 66a269b)

**Prompt:** Add a way to mark note ownership.
- Every note has an owner
- The app knows who is using it
- The library can tell which notes are shared with me, and filter to them

Compare ids, not names, and new notes should belong to whoever made them.

**Result:** `Person` is an id and a name, and each note has an `owner`. `NoteSource::GetCurrentUser()` says who is using the app. The library asks once when it loads, so it works the same for sample notes, disk, or a server later. `IsShared` is true when the owner's id isn't the current user's, and a new `Shared` view filters to those notes. Tests check the owners, the Shared view, and that a new note isn't shared.

## Notes on disk (#04, 46f0aef)

**Prompt:** Search the local disk for notes.
- The user picks a root folder. Find every note under it, and subfolders become library folders
- Only count real note files, using the TRKN magic number from Daniel's `NoteFileFormat.md`
- Favorites, owner, and last opened can't go in the note file since Daniel owns the format. Keep them somewhere else so they survive a restart
- New Folder and New Note should make a real folder and file

Test it with a temporary folder.

**Result:** `DiskNoteSource` walks the folder for `.trkn` files that start with the TRKN magic. A note's id is its path from the root and its title is the file name. Favorites, owners, and open times go in a `.tracknote-library` index file at the root, one tab-separated line per note, so the note format doesn't change. New Note writes the smallest valid note (the magic and an empty directory segment) until Daniel's writer exists. Tests check that real notes are found while broken and non-note files are ignored, that New Folder and New Note make real files, and that favorites survive a reload.

**Prompt:** Use the file's modified time as the edited date. The index should stay in sync with the folder: if a note is deleted or added outside the app, the next load should drop it or pick it up and give it a created date.

**Result:** C++17 can't convert a file's timestamp straight to a normal clock, so it shifts by the difference between the two clocks' "now". The index is rebuilt every time notes load: deleted notes drop out, and a note seen for the first time gets that moment as its created date.

**Prompt:** Skip hidden files and folders like `.git`. New Note shouldn't overwrite an existing "Untitled Note", it should count up instead. The current user should be whoever is logged in on the computer.

**Result:** Anything starting with a dot is skipped while walking the folder. The disk test now includes a hidden folder to check it's ignored. New notes are named "Untitled Note", then "Untitled Note 2", "Untitled Note 3", and so on. The current user comes from `$USER` (or `$USERNAME` on Windows).

## App shell and library screen (#05, 2fd9fb8)

**Prompt:** Now the UI. Replace the empty `main` with the GLFW and ImGui loop and port the library screen from my prototype.
- Notes as cards with tags, edited time, and the title on a dark name bar, or as a list
- A search bar
- Clicking a note opens the editor, which can be a stub for now

Keep the default ImGui look for now, the theme can come later.

**Result:** `App` holds the shared state and switches between the library and editor, and each screen is its own function. The cards sit in a grid, and the list view is a table with Title, Tags, and Edited columns. `.gitignore` now hides ImGui's `imgui.ini`.

**Prompt:** On the cards, show how long ago a note was edited ("5m ago", "3h ago", "2d ago") instead of a date, and show a message when a folder has no notes. The number of cards per row should follow the window width.

**Result:** `FormatAge` turns seconds into "just now", minutes, hours, or days ago, used on cards and in the list's Edited column. An empty folder shows "No notes here yet". The grid works out how many cards fit in the space left, so resizing the window reflows them.

**Prompt:** MT's main loop asks for GLSL 130, which won't open on my Mac. Make it work on macOS without breaking Windows and Linux.

**Result:** macOS only gives a modern OpenGL context when asked for a 3.2 core profile, so `main.cpp` sets those hints on Apple and uses `#version 150` there, and keeps 130 everywhere else.

## Sort controls (#06, 5994433)

**Prompt:** Add the sort button to the library: date edited, date opened, date created, name, or tag, plus a way to flip the order.

**Result:** A "Sort by" dropdown and a button that switches between the default and reversed order. Both only change the query, since sorting already lives in `Library`.

## Folders and breadcrumbs (#07, 36327fa)

**Prompt:** Add the directory system to the library screen.
- A folder tree in the sidebar
- Opening a folder changes which notes show
- A breadcrumb trail from the root that lets me click back to any parent
- Folder tiles with how many notes they hold
- New Folder, with an error for a blank or duplicate name

**Result:** The sidebar tree and the folder tiles both open a folder by setting it on the query. The breadcrumb trail is a row of small buttons from "Library" down to the open folder. New Folder opens a popup that shows "Name is empty or already used here" when the library refuses the name.

**Prompt:** The column math for the folder tiles is copied from the note grid, and some lines go past 80 columns. Clean that up.

**Result:** Both grids now call one `GridColumns()` helper, and the long lines are wrapped to the team's `.clang-format`.

## Choosing the notes folder (#08, 094807f)

**Prompt:** Let the user choose where the notes are: a path box in the sidebar, a way to go back to the sample notes, and an optional command line argument. A bad path should show an error and keep the current notes.

**Result:** The sidebar has a "Notes folder" box with Open and "Sample notes" buttons, and `./TrackNote <folder>` starts in that folder. `UseNotesFolder` loads the new folder before swapping it in, so the library never points at a source that was already freed. A path that isn't a folder shows "Not a folder" and nothing changes.

## Favorites UI (#09, 347f96a)

**Prompt:** Add the favorites UI from the acceptance criteria.
- Hovering a card shows an empty star in a color that stands out on the name bar
- Clicking the star fills it gold and favorites the note without opening it
- A star column in the list view
- A Favorites button in the sidebar that shows only starred notes

**Result:** ImGui only fills convex shapes, so the gold star is drawn as a fan of triangles. The star is its own button on top of the card, and `SetNextItemAllowOverlap` lets it take the click instead of the card. Hovering shows a white outline star on the dark bar and a tooltip. The sidebar now has Views, with "All notes" and "Favorites".

**Prompt:** It doesn't build, `IM_PI` is undeclared.

**Result:** `IM_PI` is only in ImGui's internal header, so the star uses its own `kPi` constant instead.

**Prompt:** In the Favorites view the subfolder tiles still show up above the starred notes.

**Result:** Folder tiles now only show in the plain library view with an empty search, so Favorites, and later Recent and Shared, only list notes.

## Recently edited (#10, bc6ef77)

**Prompt:** Add a recently edited view: notes edited in the last week, newest first. Keep the library testable without a real clock.

**Result:** The query carries `now`, so tests can pick any time. The Recent view keeps notes edited within `kRecentWindow` (7 days), and clicking it sorts by date edited. Tests check the 5 recent sample notes, an empty list a year later, and that a new note shows up.

## Shared with me (#11, 4a2feea)

**Prompt:** Add a "Shared with me" view, and show each note's owner on the card and in the list.

**Result:** Shared notes show the owner's initials in a colored circle and "Owner: name" on the card. The color comes from the owner's id, so each person keeps the same one. The list view has an Owner column that says "Me" for your own notes.

## Brush and tool options (#12, af41bc8)

**Prompt:** Create the brush and tool options.
- Pen, pencil, brush, highlighter, and eraser
- The same input has to give a different stroke for each tool, in that tool's style
- The eraser removes the strokes it touches instead of painting white
- Plain C++ fed by points, so the mouse, MT's `InputManager`, or the trackpad can drive it

Add tests.

**Result:** `ToolStyle` says how each tool shapes ink, and `ShapeStroke` turns the same points into different ink per tool. `Canvas` holds a note's strokes, and `EraseAt` removes any stroke that passes within the eraser's radius. 8 tests, including one that checks every pair of tools gives different output.

**Prompt:** Make the pencil look like graphite: thinner than the pen, a little see-through, with grain along the stroke. The grain can't flicker, since the stroke gets redrawn every frame.

**Result:** The pencil is 0.6x the chosen width at 85% opacity. Each point's opacity varies between 60% and 100% based on a hash of the point's index, so the grain is random looking but identical every frame.

**Prompt:** The brush should feel like ink: wider than the pen, thinner when I move fast and thicker when I move slowly, and pointed at both ends. The width shouldn't jump from point to point.

**Result:** The brush is 1.8x the chosen width. Points arrive once a frame, so the distance between two points stands in for speed, and the target width shrinks as that distance grows, between 45% and 130% of the base. Each point moves only 30% of the way toward its target, so the width changes smoothly. The first and last 6 points taper to a tip.

**Prompt:** Highlighter: much wider, see-through, flat ends instead of round ones, and it has to go under the ink instead of covering it.

**Result:** The highlighter is 4x the chosen width at 35% opacity, with flat caps. Its style is marked as under ink, so the canvas draws all highlighter strokes before everything else.

**Prompt:** If I pick a half-transparent color, that should carry into every tool, on top of the tool's own opacity.

**Result:** Each tool's opacity is multiplied into the color's own alpha, so a 50% pen is see-through and a 50% highlighter is lighter still. There's a test for it.

**Prompt:** The eraser should remove any stroke it touches, counting the stroke's width so I don't have to hit its exact center. It has to work on single dots too.

**Result:** `EraseAt` measures the distance from the eraser to each segment of a stroke and removes the stroke if it's within the eraser's radius plus half the stroke's width. A single dot is treated as a segment of length zero. Tests check erasing between two lines (nothing removed), on a line, and on a dot.

## Editor canvas and tool buttons (#13, cbf161b)

**Prompt:** Put a canvas in the editor that draws with the mouse, with one button per tool and a size slider. Each note should keep its own strokes while the app is open.

**Result:** The canvas is an ImGui invisible button, so it gets mouse presses and drags, and strokes are drawn with ImGui's draw list. Highlighter strokes are drawn first so they sit under the ink. The active tool's button is highlighted, and each note's strokes are kept in a map by note id until the app closes.

**Prompt:** Draw each tool the way it's shaped: the brush's width changes without gaps at the joints, the pencil keeps its grain, and the highlighter stays see-through without darker spots where it overlaps itself.

**Result:** The brush draws each segment as its own line with a circle at every point, so width changes have no gaps. The pencil draws each segment separately so every one keeps its own opacity. The pen and highlighter draw one path, so see-through ink doesn't get darker where segments meet. Round caps are added only for tools that have them.

**Prompt:** Holding the mouse still while drawing shouldn't keep adding points, and a single click should leave a dot.

**Result:** `Canvas::AddPoint` ignores points less than 1 px from the last one. A stroke with one point is drawn as a filled circle the size of the tool.

**Prompt:** The eraser circle should follow the mouse and grow with the size slider.

**Result:** The eraser's radius is twice the size slider, and the circle is drawn at the mouse whenever the eraser is selected and the mouse is over the canvas.

## Color buttons (#14, e59a58f)

**Prompt:** Add the buttons to switch colors.
- A palette and the current color
- A popup for any color, with shade and opacity using my color options from 10/8
- Recent colors

**Result:** Six palette swatches and a "More colors" popup. The popup uses ImGui's color picker for the hue, then the Shade and Opacity sliders go through `WithShade` and `WithOpacity`, so the result is still Daniel's `Color`. Recent colors show as a row of swatches in the popup.

**Prompt:** Picking a palette color shouldn't reset the opacity I set. And only add a color to recent colors when I actually draw with it, not every time I click a swatch.

**Result:** Palette swatches take the current opacity before they're shown or picked. The color goes into the recent list when a stroke starts, and `RecentColors` keeps it newest first without duplicates.

**Prompt:** Show transparency in the swatches, so I can tell a see-through color apart from a solid one, and mark which palette color is selected.

**Result:** Swatches use ImGui's half checkerboard preview, so transparent colors show the checkers through them. The selected palette swatch gets a blue outline.

**Prompt:** It fails to build with "redefinition of Color" once the editor and ColorOptions both include `Color.hpp`.

**Result:** Daniel's `Color.hpp` has a bare `#pragma` instead of `#pragma once`, so it gets included twice. I made that one-word fix and added it to the list of issues to send him.

**Prompt:** The last swatch looks like a duplicate of one of the palette colors.

**Result:** It's the current color, so it now has a "Current" label next to it.

