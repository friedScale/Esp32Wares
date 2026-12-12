// =============================================================================
// TrainScene — declaration. The code is in TrainScene.cpp.
// =============================================================================
#pragma once  // makes sure this file is only included once per build
#include <TFT_eSPI.h>

namespace transitInfo {

// Pixel-art train scene: 영통 sign, railway and a train whose position shows
// how far away the real train is (set with setProgress). The train image
// faces right; it is mirrored in code when it runs right to left. Drawn in
// small row chunks so no full-screen buffer is needed.
//
// How the animation works: loop() in main.cpp calls step() about 30 times a
// second while moving() is true. Each step slides the train a few pixels
// toward its target and redraws only the strip of screen the train covers.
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

  // Sets the direction, hides the train just off-screen and redraws.
  // leftToRight: train drawn as-is, its stop has the center at 1/3 width;
  // otherwise mirrored, its stop has the center at 2/3 width.
  void reset(bool leftToRight);

  // Where the train should be: 0 = hidden off-screen, 1 = at the station,
  // in between = partly on screen. The train then slides there in step().
  // Called every frame with a slowly growing value, so the train creeps in.
  // If the new spot is a little behind the train (an estimate was
  // corrected), the train waits instead of backing up. If it is far behind
  // (a different, farther train), the train restarts off-screen.
  void setProgress(float p);

  // True while the train hasn't reached its target position yet.
  bool moving() const { return x_ != targetX_; }

  // Moves the train one small step toward its target and redraws it.
  void step();                  // advance one animation frame and redraw

 private:
  // Draws the rectangle (rx, ry, rw, rh) of the scene: background color,
  // then sign, railway and train on top, then sends it to the display.
  void compose(int rx, int ry, int rw, int rh);
  int startX() const;  // hidden position, just off the edge it comes from
  int stopX() const;   // position at the station
  int stationX() const;  // sign's left edge: centered where the cab stops

  TFT_eSPI &tft_;               // the display to draw on
  bool leftToRight_ = true;     // current direction (false = mirrored train)
  int x_ = 0, targetX_ = 0;     // train's left edge, screen coordinates
};

}  // namespace transitInfo
