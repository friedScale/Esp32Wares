// =============================================================================
// TrainScene — declaration. The code is in TrainScene.cpp.
// =============================================================================
#pragma once  // makes sure this file is only included once per build
#include <TFT_eSPI.h>

namespace transitInfo {

// Pixel-art train scene: 영통 sign, railway and a train that rolls in and
// stops. The train image faces right; it is mirrored in code when it runs
// right to left. Drawn in small row chunks so no full-screen buffer is needed.
//
// How the animation works: loop() in main.cpp calls step() about 30 times a
// second while moving() is true. Each step moves the train a few pixels and
// redraws only the strip of screen the train covers.
class TrainScene {
 public:
  static constexpr int SCREEN_W = 320, SCREEN_H = 240;  // screen size in pixels

  // Constructor: remembers which display to draw on. `TFT_eSPI &tft` means
  // it uses the existing display object rather than making a copy.
  // `explicit` just stops C++ from creating a TrainScene by accident.
  explicit TrainScene(TFT_eSPI &tft) : tft_(tft) {}

  // Returns the y position of the scene's top edge. main.cpp uses it to know
  // where its text area must stop.
  int top() const;              // first screen row the scene uses

  // Draws the whole scene (sign, railway, train) at the train's current spot.
  void drawAll();               // background + train at its current position

  // Puts the train just off-screen and starts it rolling toward its stop.
  // leftToRight: train drawn as-is, stops with its center at 1/3 width;
  // otherwise mirrored, stops with its center at 2/3 width.
  void startArrival(bool leftToRight);

  // True while the train hasn't reached its stop yet.
  bool moving() const { return x_ != targetX_; }

  // Moves the train one small step toward its stop and redraws it.
  void step();                  // advance one animation frame and redraw

 private:
  // Draws the rectangle (rx, ry, rw, rh) of the scene: background color,
  // then sign, railway and train on top, then sends it to the display.
  void compose(int rx, int ry, int rw, int rh);

  TFT_eSPI &tft_;               // the display to draw on
  bool leftToRight_ = true;     // current direction (false = mirrored train)
  int x_ = 0, targetX_ = 0;     // train's left edge, screen coordinates
};

}  // namespace transitInfo
