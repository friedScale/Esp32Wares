// =============================================================================
// Scene — declaration. The code is in Scene.cpp.
// =============================================================================
#pragma once  // makes sure this file is only included once per build
#include <TFT_eSPI.h>

namespace transitInfo {

// One picture in sprites.h: its pixels and size.
struct Sprite {
  const uint16_t *px;
  int w, h;
};

// Where things go in a scene, in screen coordinates. Filled in main.cpp for
// the train screen and the bus screen.
struct SceneLayout {
  int top, bottom;       // screen rows the scene owns: [top, bottom); include the sign label
  Sprite ground;         // railway or road, drawn across the full width
  int groundY;           // top of the ground strip
  Sprite sign;           // station sign / bus stop, stands behind the vehicle
  int signY;             // top of the sign
  int vehicleY;          // top of the vehicle (its wheels sit on the ground)
  int stopCenterLtr;     // vehicle center at the stop, running left to right
  int stopCenterRtl;     // ... running right to left (mirrored)
};

// Pixel-art scene: ground, sign and a vehicle whose position shows how far
// away the real one is (set with setProgress). Vehicle images face right;
// they are mirrored in code when running right to left. The sign stands
// where the vehicle's front stops. Drawn in small row chunks, so no
// full-screen buffer is needed.
//
// How the animation works: loop() in main.cpp calls setProgress() every few
// seconds and step() about 30 times a second while moving() is true. Each
// step slides the vehicle a few pixels toward its target and redraws only
// the strip of screen it covers.
class Scene {
 public:
  static constexpr int SCREEN_W = 320;

  // Remembers the display and the layout (both must outlive the scene).
  Scene(TFT_eSPI &tft, const SceneLayout &layout) : tft_(tft), lay_(layout) {}

  // First screen row the scene uses; text above it is main.cpp's.
  int top() const { return lay_.top; }

  // Text picture drawn just above the sign, centered on it (e.g. the bus
  // stop's name and number). Empty = none. Call drawAll() to show a change.
  void setSignLabel(const Sprite &l) { label_ = l; }

  // Which vehicle picture to draw (e.g. a different bus color). Call
  // reset() or drawAll() afterwards to show it.
  void setVehicle(const Sprite &v) { vehicle_ = v; }

  // Draws the whole scene at the vehicle's current spot.
  void drawAll();

  // Sets the direction, hides the vehicle just off-screen and redraws.
  void reset(bool leftToRight);

  // Where the vehicle should be: 0 = hidden off-screen, 1 = at the stop.
  // It then slides there in step(). If the new spot is a little behind the
  // vehicle (an estimate was corrected), it waits instead of backing up; if
  // far behind (a different, farther vehicle), it restarts off-screen.
  void setProgress(float p);

  // True while the vehicle hasn't reached its target position yet.
  bool moving() const { return x_ != targetX_; }

  // Moves the vehicle one small step toward its target and redraws it.
  void step();

 private:
  void compose(int rx, int ry, int rw, int rh);  // draw one screen rectangle, all layers
  int startX() const;  // hidden position, just off the edge it comes from
  int stopX() const;   // position at the stop (kept fully on screen)
  int signX() const;   // sign's left edge: centered where the vehicle's front stops

  TFT_eSPI &tft_;
  const SceneLayout &lay_;
  Sprite vehicle_ = {nullptr, 0, 0};
  Sprite label_ = {nullptr, 0, 0};
  bool leftToRight_ = true;
  int x_ = 0, targetX_ = 0;  // vehicle's left edge, screen coordinates
};

}  // namespace transitInfo
