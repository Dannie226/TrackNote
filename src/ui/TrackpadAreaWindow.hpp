#pragma once

#include "./App.hpp"

/*
 * Which part of the trackpad maps onto the canvas in absolute mode. The
 * absolute tracking app's trackpad editor, with the canvas standing in
 * for its screen area, so only the trackpad side can be changed. Drawn
 * in the Settings window's Trackpad tab
 */
void DrawTrackpadAreaEditor(EditorUi& ui, const InputManager& input);

/*
 * While the aspect ratio is locked, gives the trackpad area the canvas's
 * shape. Called every frame since the canvas changes with the window
 */
void KeepTrackpadAreaShape(EditorUi& ui, const InputManager& input,
                           float canvasWidth, float canvasHeight);
