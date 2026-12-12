cmake_minimum_required(VERSION 3.20)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# set(CMAKE_BUILD_TYPE DEBUG)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Oldest macOS the app runs on. Set before project(), ignored elsewhere
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS to run on")

# Raise for each release. The macOS installer is named after it
project(TrackNote VERSION 0.1.0)

# MinGW: put libstdc++, libgcc and libwinpthread inside the .exe, so it
# doesn't load another toolchain's DLL (Git Bash's) or need them shipped
# next to it. -static covers all three. Windows' own DLLs and PDFium are
# still loaded from their import libraries
if(MINGW)
    add_link_options(-static)
endif()

add_subdirectory(libraries/glfw)
add_subdirectory(libraries/imgui)
add_subdirectory(libraries/glad)
add_subdirectory(libraries/lua)

add_executable(TrackNote
    src/main.cpp
    src/auth/Auth.cpp
    src/auth/Http.cpp
    src/auth/DuplexStream.cpp
    src/auth/CollaborationSession.cpp
    src/auth/ProviderLogin.cpp
    src/auth/Session.cpp
    src/ui/App.cpp
    src/ui/LoginScreen.cpp
    src/ui/LibraryScreen.cpp
    src/ui/CanvasCue.cpp
    src/ui/PageBackground.cpp
    src/ui/TemplatePicker.cpp
    src/ui/Theme.cpp
    src/ui/Widgets.cpp
    src/ui/Sidebar.cpp
    src/ui/MarketplaceScreen.cpp
    src/ui/PluginsScreen.cpp
    src/ui/PluginCommandsWindow.cpp
    src/ui/ManualScreen.cpp
    src/ui/OpenFolder.cpp
    src/ui/AccountScreen.cpp
    src/ui/SettingsScreen.cpp
    src/ui/SavePrompt.cpp
    src/ui/RecoveryPrompt.cpp
    src/ui/ShareDialog.cpp
    src/ui/MarkdownView.cpp
    src/ui/EditorScreen.cpp
    src/ui/CommentsUi.cpp
    src/ui/UndoHistory.cpp
    src/ui/ExportMenu.cpp
    src/ui/ImportMenu.cpp
    src/ui/ImageTexture.cpp
    src/ui/TrackpadAreaWindow.cpp
    src/ui/Shortcuts.cpp
    src/ui/ScreenOverlay.cpp
    src/ui/GlobalHotkey.cpp
    src/ui/AppearanceSettings.cpp

    src/abstrack/Launcher.cpp
    src/abstrack/ui/AreaEditor.cpp
    src/abstrack/ui/HotkeyEditor.cpp
    src/abstrack/ui/Hotkeys.cpp

    src/input/InputManager.cpp
    src/input/InputManager.h
    src/input/GlfwMouseBackend.h

    src/gestures/GestureMatcher.cpp
    src/gestures/GestureBridge.cpp

    src/math/Color.cpp
    src/math/Matrix2.cpp
    src/math/Matrix3.cpp
    src/math/Vector2.cpp
    src/math/Vector3.cpp
    
    src/Camera.cpp

    src/ui/ScreenCapture.cpp

    src/files/export/ExportController.cpp
    src/files/export/ExportPath.cpp
    src/files/export/PdfExport.cpp
    src/files/export/SvgExport.cpp

    src/files/import/FileImporter.cpp
    src/files/import/ImportController.cpp

    # Documentation code
    src/docs/suffix.cpp
    src/docs/highlight.cpp

    # Lets plugins draw on the open note
    src/plugins/CanvasPluginHost.cpp

        src/ml/GlyphImage.cpp

        ../packaging/AppPaths.cpp
        src/ml/StrokeExport.h
        src/ml/NoteIndex.h
        src/ml/TextIndex.h
        src/ml/Speech.h
        src/audio/Audio.cpp

)
# MT's DrawingController isn't built into the app. Its Stroke and Color
# share names with the app's, and two types with one name crash at runtime

target_include_directories(TrackNote PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/glfw/deps
    $<TARGET_PROPERTY:glfw,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:glad,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:imgui,INTERFACE_INCLUDE_DIRECTORIES>
)

target_include_directories(TrackNote PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/nanosvg
)

target_include_directories(TrackNote PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/libraries/miniaudio
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/stb_image
)

find_package(CURL REQUIRED)

target_link_libraries(TrackNote PRIVATE CURL::libcurl)

# Provider sign-in helpers (nonce, base64url, URL checks). No networking,
# so the tests link it on its own. The wait nonce comes from OpenSSL's
# RAND_bytes. Install it with MSYS2 (mingw-w64-x86_64-openssl) on Windows,
# Homebrew (openssl@3) on macOS, or libssl-dev on Linux
find_package(OpenSSL REQUIRED)
add_library(tracknote_oidc STATIC
    src/auth/Oidc.cpp
    src/auth/Wipe.cpp
)
target_include_directories(tracknote_oidc PUBLIC src)
target_link_libraries(tracknote_oidc PUBLIC OpenSSL::Crypto)
if (WIN32)
    # ShellExecute opens the sign-in page in the browser
    target_link_libraries(TrackNote PRIVATE shell32 ole32)
endif()
target_link_libraries(TrackNote PRIVATE tracknote_oidc)

# PDF import renders with PDFium (BSD-3-Clause / Apache-2.0). Download a build
# from https://github.com/bblanchon/pdfium-binaries/releases (MIT packaging)
# and unpack it to libraries/pdfium, or point PDFium_DIR at the folder that
# holds PDFiumConfig.cmake. Without it, importing a PDF shows an error
# message and everything else still works.
if(WIN32)
    set(PDFium_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libraries/pdfium-win-x64"
        CACHE PATH "Folder with PDFiumConfig.cmake")
elseif(APPLE)
    set(PDFium_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libraries/pdfium-mac-univ"
        CACHE PATH "Folder with PDFiumConfig.cmake")
elseif(UNIX)
    set(PDFium_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libraries/pdfium-linux-x64"
        CACHE PATH "Folder with PDFiumConfig.cmake")
endif()
find_package(PDFium QUIET)
if (TARGET pdfium)
    message(STATUS "PDFium found: PDF import enabled")
    target_compile_definitions(TrackNote PRIVATE FILEIMPORTER_WITH_PDF)
    target_link_libraries(TrackNote PRIVATE pdfium)
    # Find libpdfium.so next to the build, and copy the DLL on Windows
    set_target_properties(TrackNote PROPERTIES BUILD_RPATH "${PDFium_DIR}/lib")
    if (APPLE)
        # The dylib calls itself ./libpdfium.dylib, which only loads when
        # the app starts from the dylib's folder. Point it at the rpath.
        # The bundle is signed again once it's complete, further down
        add_custom_command(TARGET TrackNote POST_BUILD
            COMMAND install_name_tool -change ./libpdfium.dylib
                    @rpath/libpdfium.dylib $<TARGET_FILE:TrackNote>)
    endif()
    if (WIN32)
        add_custom_command(TARGET TrackNote POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${PDFium_LIBRARY}" $<TARGET_FILE_DIR:TrackNote>)
    endif()
else()
    message(STATUS "PDFium not found: PDF import disabled")
endif()

target_link_libraries(TrackNote PRIVATE
        glfw
        imgui
        glad
        tracknote_library
        tracknote_tools
        tracknote_plugin_runtime
        tracknote_account
        tracknote_settings
        tracknote_templates
        tracknote_recovery
)

# Add linux install directory, other operating systems build
# in their own way

if (TRACKNOTE_INSTALL STREQUAL ON)
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(ASSET_DIRECTORY "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/tracknote/assets")
    else()

    # Let other OS's figure it out
        set(ASSET_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    endif()
else()
    set(ASSET_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets")
endif()

# Fonts are read from the source tree, so the app runs from any folder

target_compile_definitions(TrackNote PRIVATE TRACKNOTE_ASSETS="${ASSET_DIRECTORY}")

# Absolute tracking app (src/abstrack): maps the trackpad onto the screen
# for every app. Its own program, since it moves the system cursor and
# Windows only gives one window per process the touchpad's raw input.
# The editor's "Absolute tracking" button starts it from where it's built
add_executable(AbsTrackGui
    src/abstrack/main.cpp
    src/abstrack/ui/Gui.cpp
    src/abstrack/ui/AreaEditor.cpp
    src/abstrack/ui/HotkeyEditor.cpp
    src/abstrack/ui/Hotkeys.cpp
    src/abstrack/ui/ScreenOutline.cpp
    # TrackNote's look: fonts, colors and spacing
    src/ui/Theme.cpp
)
target_include_directories(AbsTrackGui PRIVATE src)
target_link_libraries(AbsTrackGui PRIVATE glfw imgui glad tracknote_settings)
target_compile_definitions(AbsTrackGui PRIVATE
    TRACKNOTE_ASSETS="${ASSET_DIRECTORY}"
)
# Its own folder, so its linux_poll helper doesn't replace TrackNote's
set_target_properties(AbsTrackGui PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/abstrack")

# One tracking backend per OS, the fake one anywhere else
if(APPLE)
    target_sources(AbsTrackGui PRIVATE src/abstrack/tracking/MacTrackingBackend.cpp)
    target_compile_definitions(AbsTrackGui PRIVATE GL_SILENCE_DEPRECATION)
    # MultitouchSupport is private, so it lives outside the default search path
    target_link_options(AbsTrackGui PRIVATE
        -F/System/Library/PrivateFrameworks
        "SHELL:-framework MultitouchSupport"
        "SHELL:-framework ApplicationServices"
        "SHELL:-framework CoreFoundation")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(AbsTrackGui PRIVATE src/abstrack/tracking/LinuxTrackingBackend.cpp)
    find_package(Threads REQUIRED)
    target_link_libraries(AbsTrackGui PRIVATE Threads::Threads)

    # Helper that reads /dev/input for the app (see src/abstrack/tracking/README.md).
    # It's built next to AbsTrackGui, which is where the app looks for it.
    add_executable(abstrack_linux_poll
        src/abstrack/tracking/linux_poll/poll.c
        src/abstrack/tracking/linux_poll/device.c
        src/abstrack/tracking/linux_poll/write.c
    )
    set_target_properties(abstrack_linux_poll PROPERTIES
        OUTPUT_NAME linux_poll
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/abstrack")
    add_dependencies(AbsTrackGui abstrack_linux_poll)

    # Run once, and again whenever the helper is rebuilt: cmake --build build --target linux_poll_permissions
    add_custom_target(linux_poll_permissions
        COMMAND sudo chown :input $<TARGET_FILE:abstrack_linux_poll>
        COMMAND sudo chmod g+s $<TARGET_FILE:abstrack_linux_poll>
        DEPENDS abstrack_linux_poll
        COMMENT "Giving linux_poll read access to /dev/input (setgid input)")
elseif(WIN32)
    target_sources(AbsTrackGui PRIVATE
        src/abstrack/tracking/WindowsTrackingBackend.cpp
        src/abstrack/tracking/windows_touchpad/WindowsTouchpadReader.cpp)
    # HidP_* functions for parsing the touchpad's reports
    target_link_libraries(AbsTrackGui PRIVATE hid)
else()
    target_sources(AbsTrackGui PRIVATE src/abstrack/tracking/FakeTrackingBackend.cpp)
endif()

if(MSVC)
    target_link_options(AbsTrackGui PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()

add_dependencies(TrackNote AbsTrackGui)
target_compile_definitions(TrackNote PRIVATE
    TRACKNOTE_ABSTRACK_APP="$<TARGET_FILE:AbsTrackGui>"
)

# Plain C++ tool logic, kept out of the app target so tests
# can link it without a window
add_library(tracknote_tools STATIC
    src/math/Color.cpp
    src/math/Vector2.cpp
    src/math/Vector3.cpp
    src/math/Matrix3.cpp
    src/Camera.cpp
    src/tools/ColorOptions.cpp
    src/tools/Tool.cpp
    src/tools/Shape.cpp
    src/tools/Cue.cpp
    src/editor/Canvas.cpp
    src/editor/CommentBoard.cpp
    src/editor/PageJump.cpp
    src/editor/Autosave.cpp
    src/editor/Overlay.cpp
    src/editor/SaveRules.cpp
    src/undo/Tree.cpp
)

target_include_directories(tracknote_tools PUBLIC src)

enable_testing()

add_executable(OidcTests tests/OidcTests.cpp)
target_link_libraries(OidcTests PRIVATE tracknote_oidc)
add_test(NAME OidcTests COMMAND OidcTests)

# MinGW: put the curl and OpenSSL DLLs (and their dependencies) next to
# the exes after each build, so they start without the compiler's bin
# folder on PATH
if (MINGW)
    get_filename_component(TRACKNOTE_COMPILER_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(target TrackNote OidcTests)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                    -DEXE=$<TARGET_FILE:${target}>
                    "-DSEARCH_DIRS=${TRACKNOTE_COMPILER_BIN}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyRuntimeDlls.cmake"
            VERBATIM)
    endforeach()
endif()

add_executable(ColorOptionsTests tests/ColorOptionsTests.cpp)
target_link_libraries(ColorOptionsTests PRIVATE tracknote_tools)
add_test(NAME ColorOptionsTests COMMAND ColorOptionsTests)
# 
add_executable(ToolTests tests/ToolTests.cpp)
target_link_libraries(ToolTests PRIVATE tracknote_tools)
add_test(NAME ToolTests COMMAND ToolTests)
# 
add_executable(CueTests tests/CueTests.cpp)
target_link_libraries(CueTests PRIVATE tracknote_tools)
add_test(NAME CueTests COMMAND CueTests)
# 
add_executable(ShapeTests tests/ShapeTests.cpp)
target_link_libraries(ShapeTests PRIVATE tracknote_tools)
add_test(NAME ShapeTests COMMAND ShapeTests)
# # Notes, folders, and library queries. No UI code
add_library(tracknote_library STATIC
    src/model/DiskNoteSource.cpp
    src/library/Library.cpp
    src/file/FileUtils.cpp
    src/file/FileWriter.cpp
    src/file/FileParser.cpp
    src/file/NoteFile.cpp
)

target_include_directories(tracknote_library PUBLIC src)
# The note file holds the undo tree
target_link_libraries(tracknote_library PUBLIC tracknote_tools)

# Settings kept between runs, for TrackNote and the absolute tracking app,
# and the user folder they and plugins go in. No UI code. The hotkey map
# it reads and writes (src/abstrack/ui/Hotkeys.cpp) is built into each
# program that uses it
add_library(tracknote_settings STATIC
    src/settings/AppPaths.cpp
    src/settings/SettingsFile.cpp
)
target_include_directories(tracknote_settings PUBLIC src)
target_include_directories(tracknote_settings PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/json/include
)

add_executable(SettingsFileTests
    tests/SettingsFileTests.cpp
    src/abstrack/ui/Hotkeys.cpp
)
target_link_libraries(SettingsFileTests PRIVATE tracknote_settings)
add_test(NAME SettingsFileTests COMMAND SettingsFileTests)

# Templates new notes start from, kept in the user folder. No UI code
add_library(tracknote_templates STATIC
    src/templates/Templates.cpp
)
target_include_directories(tracknote_templates PUBLIC src)
target_link_libraries(tracknote_templates PUBLIC
    tracknote_library
    tracknote_settings
)

# Recovery copies of unsaved notes, kept in the user's TrackNote folder
# so a crash doesn't lose them. Plain files, no UI code
add_library(tracknote_recovery STATIC
    src/recovery/RecoveryStore.cpp
    src/recovery/RestoreRules.cpp
)
target_include_directories(tracknote_recovery PUBLIC src)
target_include_directories(tracknote_recovery PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/json/include
)
target_link_libraries(tracknote_recovery PUBLIC tracknote_settings)

add_executable(RecoveryStoreTests
    tests/RecoveryStoreTests.cpp
    src/abstrack/ui/Hotkeys.cpp
)
target_link_libraries(RecoveryStoreTests PRIVATE tracknote_recovery
                      tracknote_library)
add_test(NAME RecoveryStoreTests COMMAND RecoveryStoreTests)

add_executable(RestoreRulesTests
    tests/RestoreRulesTests.cpp
    src/abstrack/ui/Hotkeys.cpp
)
target_link_libraries(RestoreRulesTests PRIVATE tracknote_recovery
                      tracknote_tools)
add_test(NAME RestoreRulesTests COMMAND RestoreRulesTests)

# Plugin manifests (see PluginFormat.md). No Lua or UI code, so tests
# can link it without a window
add_library(tracknote_plugins STATIC
    src/plugins/PluginManifest.cpp
    src/plugins/Version.cpp
    src/plugins/DependencyResolver.cpp
    src/plugins/PluginPaths.cpp
    # Checks a downloaded plugin and installs it (marketplace)
    src/plugins/Sha256.cpp
    src/plugins/PluginIntegrity.cpp
    src/plugins/PluginImporter.cpp
)

target_include_directories(tracknote_plugins PUBLIC src)
# The plugins folder is in the user folder AppDataFolder finds
target_link_libraries(tracknote_plugins PUBLIC tracknote_settings)
# nlohmann/json reads plugin.json. Only the .cpp files include it
target_include_directories(tracknote_plugins PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/json/include
)

foreach(test PluginVersionTests PluginManifestTests DependencyResolverTests
             PluginIntegrityTests)
    add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE tracknote_plugins)
    add_test(NAME ${test} COMMAND ${test})
endforeach()

# Runs plugins: a sandboxed Lua state each, and the tracknote API they
# call (see PluginApi.md). Reaches the app only through PluginHost, so
# tests run it without a window
add_library(tracknote_plugin_runtime STATIC
    src/plugins/LuaPlugin.cpp
    src/plugins/PluginApi.cpp
    src/plugins/PluginRuntime.cpp
)

target_link_libraries(tracknote_plugin_runtime PUBLIC
    tracknote_plugins
    tracknote_tools
    lua
)

# PluginImporterTests also loads what it installs, so it needs the runtime
foreach(test PluginSandboxTests PluginRuntimeTests PluginImporterTests)
    add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE tracknote_plugin_runtime)
    add_test(NAME ${test} COMMAND ${test})
    # These run plugins that never end on purpose. If the time limit
    # breaks, fail instead of hanging
    set_tests_properties(${test} PROPERTIES TIMEOUT 60)
endforeach()

# The example plugins in plugins/examples, against a real canvas through
# the app's host. Canvas needs the camera and math code, which aren't in
# a library
add_executable(ExamplePluginsTests
    tests/ExamplePluginsTests.cpp
    src/plugins/CanvasPluginHost.cpp
    src/Camera.cpp
    src/math/Matrix2.cpp
    src/math/Matrix3.cpp
    src/math/Vector2.cpp
    src/math/Vector3.cpp
)
target_link_libraries(ExamplePluginsTests PRIVATE tracknote_plugin_runtime)
target_compile_definitions(ExamplePluginsTests PRIVATE
    TRACKNOTE_EXAMPLE_PLUGINS="${CMAKE_CURRENT_SOURCE_DIR}/plugins/examples"
)
add_test(NAME ExamplePluginsTests COMMAND ExamplePluginsTests)
set_tests_properties(ExamplePluginsTests PROPERTIES TIMEOUT 60)
#
add_executable(LibraryTests tests/LibraryTests.cpp tests/MockSource.cpp)
target_link_libraries(LibraryTests PRIVATE tracknote_library)
add_test(NAME LibraryTests COMMAND LibraryTests)
# 
add_executable(DiskNoteSourceTests tests/DiskNoteSourceTests.cpp)
target_link_libraries(DiskNoteSourceTests PRIVATE tracknote_library)
add_test(NAME DiskNoteSourceTests COMMAND DiskNoteSourceTests)

# Comments: who can change them, threads, resolving, and saving
add_executable(CommentTests tests/CommentTests.cpp)
target_link_libraries(CommentTests PRIVATE tracknote_library)
add_test(NAME CommentTests COMMAND CommentTests)

add_executable(SessionTests
    tests/SessionTests.cpp
    src/auth/Auth.cpp
    src/auth/Http.cpp
    src/auth/Session.cpp
    src/auth/Wipe.cpp
)
target_include_directories(SessionTests PRIVATE src)
target_link_libraries(SessionTests PRIVATE CURL::libcurl)
add_test(NAME SessionTests COMMAND SessionTests)

# Text boxes in the undo tree and the note file
add_executable(TextBoxSaveTests tests/TextBoxSaveTests.cpp)
target_link_libraries(TextBoxSaveTests PRIVATE tracknote_library)
add_test(NAME TextBoxSaveTests COMMAND TextBoxSaveTests)

# The screen overlay's state and saving its drawing as a note
add_executable(OverlayTests tests/OverlayTests.cpp)
target_link_libraries(OverlayTests PRIVATE tracknote_library)
add_test(NAME OverlayTests COMMAND OverlayTests)

# Templates, making notes from them, and page backgrounds
add_executable(TemplateTests tests/TemplateTests.cpp)
target_link_libraries(TemplateTests PRIVATE tracknote_templates)
add_test(NAME TemplateTests COMMAND TemplateTests)

# When autosave decides the open note should be saved
add_executable(AutosaveTests tests/AutosaveTests.cpp)
target_link_libraries(AutosaveTests PRIVATE tracknote_tools)
add_test(NAME AutosaveTests COMMAND AutosaveTests)

add_executable(ViewZoomTests tests/ViewZoomTests.cpp)
target_link_libraries(ViewZoomTests PRIVATE tracknote_tools)
add_test(NAME ViewZoomTests COMMAND ViewZoomTests)

add_executable(SaveRulesTests tests/SaveRulesTests.cpp)
target_link_libraries(SaveRulesTests PRIVATE tracknote_tools)
add_test(NAME SaveRulesTests COMMAND SaveRulesTests)

# Typing a page number to jump to in quick view
add_executable(PageJumpTests tests/PageJumpTests.cpp)
target_link_libraries(PageJumpTests PRIVATE tracknote_tools)
add_test(NAME PageJumpTests COMMAND PageJumpTests)

# Read mode in the input manager. GLFW only for its clock, on the null
# platform, so no display is needed
add_executable(ReadModeTests
    tests/ReadModeTests.cpp
    src/input/InputManager.cpp
    src/gestures/GestureMatcher.cpp
    src/gestures/GestureBridge.cpp
)
target_include_directories(ReadModeTests PRIVATE src)
target_link_libraries(ReadModeTests PRIVATE tracknote_tools glfw)
add_test(NAME ReadModeTests COMMAND ReadModeTests)

if (CMAKE_SYSTEM_NAME STREQUAL Linux)
    find_package(Threads REQUIRED)
    add_executable(MobileInputTests
        tests/MobileInputTests.cpp
        src/input/AndroidTouchBackend.cpp
        src/input/InputManager.cpp
        src/gestures/GestureMatcher.cpp
        src/gestures/GestureBridge.cpp
    )
    target_include_directories(MobileInputTests PRIVATE src libraries/json/include)
    # GLFW is only here for its clock, so no OpenGL headers are needed
    target_compile_definitions(MobileInputTests PRIVATE GLFW_INCLUDE_NONE)
    target_link_libraries(MobileInputTests PRIVATE
        tracknote_tools glfw OpenSSL::Crypto Threads::Threads)
    add_test(NAME MobileInputTests COMMAND MobileInputTests)
endif()


# The editor's shortcuts, the app settings' defaults and zooming about the
# canvas center. ImGui only for key names, so no window is needed
add_executable(ShortcutsTests
    tests/ShortcutsTests.cpp
    src/ui/Shortcuts.cpp
    src/abstrack/ui/HotkeyEditor.cpp
    src/abstrack/ui/Hotkeys.cpp
)
target_include_directories(ShortcutsTests PRIVATE src)
target_link_libraries(ShortcutsTests PRIVATE tracknote_tools imgui)
add_test(NAME ShortcutsTests COMMAND ShortcutsTests)

# Switching themes, the accent and the UI scale. ImGui only for its
# style, so no window is needed. The fonts aren't loaded
add_executable(ThemeTests tests/ThemeTests.cpp src/ui/Theme.cpp
    src/ui/PageBackground.cpp)
if(APPLE)
    target_sources(ThemeTests PRIVATE src/MacBundle/BundlePaths.cpp)
endif()
target_include_directories(ThemeTests PRIVATE src)
target_compile_definitions(ThemeTests PRIVATE
    TRACKNOTE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
target_link_libraries(ThemeTests PRIVATE imgui tracknote_tools)
add_test(NAME ThemeTests COMMAND ThemeTests)

# Markdown for text boxes. No UI code
add_library(tracknote_markdown STATIC
    src/markdown/Markdown.cpp
)

target_include_directories(tracknote_markdown PUBLIC src)

target_link_libraries(TrackNote PRIVATE tracknote_markdown)

add_executable(MarkdownTests tests/MarkdownTests.cpp)
target_link_libraries(MarkdownTests PRIVATE tracknote_markdown)
add_test(NAME MarkdownTests COMMAND MarkdownTests)

# Plugin market listings. No UI code
add_library(tracknote_market STATIC
    src/market/PluginListing.cpp
    src/market/PluginTransfer.cpp
)

target_include_directories(tracknote_market PUBLIC src)
target_include_directories(tracknote_market PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/json/include
)
# Downloads go through the plugin checks, uploads use the account's token
target_link_libraries(tracknote_market PUBLIC tracknote_plugins
                      tracknote_account)
target_link_libraries(TrackNote PRIVATE tracknote_market)

add_executable(MarketTests tests/MarketTests.cpp)
target_link_libraries(MarketTests PRIVATE tracknote_market)
add_test(NAME MarketTests COMMAND MarketTests)

add_executable(PluginTransferTests tests/PluginTransferTests.cpp)
target_link_libraries(PluginTransferTests PRIVATE tracknote_market)
add_test(NAME PluginTransferTests COMMAND PluginTransferTests)

# Account checks done before anything goes to the server
add_library(tracknote_account STATIC
    src/account/Account.cpp
    src/account/Collaboration.cpp
    src/account/CollaborationLog.cpp
    src/account/CollaborationProtocol.cpp
    src/account/CollaborationEvents.cpp
    src/account/Sharing.cpp
    src/account/SharedNotes.cpp
    src/account/CloudNotes.cpp
)

target_include_directories(tracknote_account PUBLIC src)
# nlohmann/json reads the server's replies. Only the .cpp files include it
target_include_directories(tracknote_account PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libraries/json/include
)

add_executable(AccountTests tests/AccountTests.cpp)
target_link_libraries(AccountTests PRIVATE tracknote_account)
add_test(NAME AccountTests COMMAND AccountTests)

add_executable(SharingTests tests/SharingTests.cpp)
target_link_libraries(SharingTests PRIVATE tracknote_account)
add_test(NAME SharingTests COMMAND SharingTests)

add_executable(SharedNotesTests tests/SharedNotesTests.cpp tests/MockSource.cpp)
target_link_libraries(SharedNotesTests PRIVATE tracknote_account
                      tracknote_library)
add_test(NAME SharedNotesTests COMMAND SharedNotesTests)

add_executable(CloudNotesTests tests/CloudNotesTests.cpp)
target_link_libraries(CloudNotesTests PRIVATE tracknote_account)
target_include_directories(CloudNotesTests PRIVATE libraries/json/include)
add_test(NAME CloudNotesTests COMMAND CloudNotesTests)

add_executable(SubstringTests)
target_sources(SubstringTests PRIVATE
    tests/SubstringTests.cpp
    src/docs/suffix.cpp
)
target_include_directories(SubstringTests PRIVATE src)
add_test(NAME SubstringTests COMMAND SubstringTests)

add_executable(CollaborationLogTests tests/CollaborationLogTests.cpp)
target_link_libraries(CollaborationLogTests PRIVATE tracknote_account)
add_test(NAME CollaborationLogTests COMMAND CollaborationLogTests)

add_executable(CollaborationProtocolTests tests/CollaborationProtocolTests.cpp)
target_link_libraries(CollaborationProtocolTests PRIVATE tracknote_account)
target_include_directories(CollaborationProtocolTests PRIVATE libraries/json/include)
add_test(NAME CollaborationProtocolTests COMMAND CollaborationProtocolTests)

add_executable(CollaborationSessionTests
    tests/CollaborationSessionTests.cpp
    src/auth/CollaborationSession.cpp
    src/auth/DuplexStream.cpp
    src/auth/Http.cpp
    src/auth/Session.cpp
)
target_link_libraries(CollaborationSessionTests PRIVATE tracknote_account tracknote_tools tracknote_oidc CURL::libcurl)
target_include_directories(CollaborationSessionTests PRIVATE libraries/json/include)
add_test(NAME CollaborationSessionTests COMMAND CollaborationSessionTests)

if (CMAKE_SYSTEM_NAME STREQUAL Linux)
        target_sources(TrackNote PRIVATE
                src/LinuxDrawing/LinuxDrawingBackend.hpp
                src/LinuxDrawing/LinuxDrawingBackend.cpp
                src/input/AndroidTouchBackend.cpp
        )
        target_include_directories(TrackNote PRIVATE libraries/json/include)
        target_compile_definitions(TrackNote PRIVATE TRACK_LINUX)
        target_compile_definitions(TrackNote PRIVATE TRACK_LOCAL_DIR="$ENV{HOME}/.local/share/TrackNote")
        add_subdirectory(src/LinuxDrawing/poll)
        add_dependencies(TrackNote linux_poll)
        # OpenFolder waits for xdg-open on a thread
        find_package(Threads REQUIRED)
        target_link_libraries(TrackNote PRIVATE Threads::Threads)
        # The overlay's key in every app, with XGrabKey. Without Xlib it
        # works in TrackNote only, like on Wayland
        find_package(X11)
        if (X11_FOUND)
                target_link_libraries(TrackNote PRIVATE X11::X11)
                target_compile_definitions(TrackNote PRIVATE TRACKNOTE_X11)
        endif()
        target_link_libraries(TrackNote PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

        install(TARGETS TrackNote linux_poll DESTINATION "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}")
        install(CODE "execute_process (
        COMMAND sudo chown :input ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/linux_poll
        )
        execute_process (
            COMMAND sudo chmod g+s ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/linux_poll
        )")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/libraries/pdfium-linux-x64/lib/libpdfium.so" DESTINATION "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}")
        install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/" DESTINATION "${ASSET_DIRECTORY}")
elseif (CMAKE_SYSTEM_NAME STREQUAL Windows)
        # Touchpad contacts are read with the tracking app's reader
        target_sources(TrackNote PRIVATE
                src/abstrack/tracking/windows_touchpad/WindowsTouchpadReader.cpp
                src/WindowsTrackpad/WindowsTouchpadBackend.h
        )

        # windows.h otherwise defines min and max as macros, which
        # breaks std::min
        target_compile_definitions(TrackNote PRIVATE TRACK_WINDOWS
                NOMINMAX)
        target_link_libraries(TrackNote PRIVATE
                hid
                comctl32
                shell32 # ShellExecuteW, for Open folder
        )
        if (MINGW)
            # So users don't need the compiler's runtime DLLs
            target_link_options(TrackNote PRIVATE -static-libgcc -static-libstdc++ -static)
            target_link_options(AbsTrackGui PRIVATE -static-libgcc -static-libstdc++ -static)
        endif()

        install(TARGETS TrackNote AbsTrackGui RUNTIME DESTINATION .)
        if (TARGET pdfium)
            install(FILES "${PDFium_DIR}/bin/pdfium.dll" DESTINATION .)
        endif()
        install(DIRECTORY assets/ DESTINATION assets)
        install(FILES libraries/LICENSES.md DESTINATION .)
elseif (CMAKE_SYSTEM_NAME STREQUAL Darwin)
    target_sources(TrackNote PRIVATE
        src/MacTrackpad/MacTouchpadBackend.cpp
        src/MacTrackpad/MacTouchpadBackend.h
    )
    target_compile_definitions(TrackNote PRIVATE TRACK_MACOS)
    # MultitouchSupport is private, so it isn't on the default path
    target_link_options(TrackNote PRIVATE
            -F/System/Library/PrivateFrameworks
            "SHELL:-framework MultitouchSupport"
            "SHELL:-framework CoreFoundation"
            "SHELL:-framework CoreAudio"
            "SHELL:-framework AudioToolbox"
    )
    target_link_options(TrackNote PRIVATE
        -F/System/Library/PrivateFrameworks
        "SHELL:-framework MultitouchSupport"
        "SHELL:-framework CoreFoundation"
        # Hot keys for the overlay's key in every app
        "SHELL:-framework Carbon"
    )
endif()

# macOS: TrackNote builds as TrackNote.app, holding everything it needs, and
# `cpack` turns it into a .dmg to drag into Applications. See
# packaging/macos/README.md. Other platforms package their own way
if(APPLE)
    # Finds the assets and AbsTrackGui inside the bundle
    target_sources(TrackNote PRIVATE src/MacBundle/BundlePaths.cpp)
    target_sources(AbsTrackGui PRIVATE src/MacBundle/BundlePaths.cpp)

    set_target_properties(TrackNote PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "TrackNote"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.tracknote.TrackNote"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        # libpdfium.dylib goes in Contents/Frameworks, in the build too
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "@executable_path/../Frameworks")

    set(TRACKNOTE_CONTENTS "$<TARGET_BUNDLE_CONTENT_DIR:TrackNote>")
    add_custom_command(TARGET TrackNote POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/assets"
                "${TRACKNOTE_CONTENTS}/Resources/assets"
        COMMAND ${CMAKE_COMMAND} -E copy
                $<TARGET_FILE:AbsTrackGui> "${TRACKNOTE_CONTENTS}/MacOS/"
        COMMAND codesign --force -s - "${TRACKNOTE_CONTENTS}/MacOS/AbsTrackGui")
    if(TARGET pdfium)
        add_custom_command(TARGET TrackNote POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${TRACKNOTE_CONTENTS}/Frameworks"
            COMMAND ${CMAKE_COMMAND} -E copy
                    "${PDFium_LIBRARY}" "${TRACKNOTE_CONTENTS}/Frameworks/"
            COMMAND codesign --force -s -
                    "${TRACKNOTE_CONTENTS}/Frameworks/libpdfium.dylib")
    endif()
    # Ad hoc signature over the whole bundle, after everything is copied in.
    # Signing to share without warnings is in packaging/macos/README.md
    # codesign refuses Finder and iCloud attributes, which the bundle picks
    # up in a synced folder like Desktop, so they're cleared first
    add_custom_command(TARGET TrackNote POST_BUILD
        COMMAND xattr -cr "$<TARGET_BUNDLE_DIR:TrackNote>"
        COMMAND codesign --force -s - "$<TARGET_BUNDLE_DIR:TrackNote>")

    install(TARGETS TrackNote BUNDLE DESTINATION .)
    set(CPACK_GENERATOR DragNDrop)
    set(CPACK_PACKAGE_NAME "TrackNote")
    set(CPACK_PACKAGE_FILE_NAME "TrackNote-${PROJECT_VERSION}-macOS")
    set(CPACK_DMG_VOLUME_NAME "TrackNote")
    include(CPack)
endif()
