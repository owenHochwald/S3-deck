// DODGE - tilt-controlled arcade game driven by the QMI8658 gyro/accel.
// Tilt the board left/right to steer the ship between falling blocks.
// The BOOT button is the app switcher, so there's no in-game input: after a
// crash it counts down and restarts itself.
#include "apps.h"
#include "ui.h"
#include "imu.h"

static const int kMaxBlocks = 7;
static const int16_t kShipW = 22, kShipH = 10;
static const int16_t kPlayTop = 30, kPlayBottom = 300;

class DodgeGame : public App {
 public:
  const char *name() const override { return "GAME"; }

  void onEnter() override { reset(); last_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (last_ == 0) last_ = now;
    float dt = (now - last_) / 1000.0f;
    if (dt < 0.033f) return false;   // ~30fps
    if (dt > 0.1f) dt = 0.1f;        // don't let a stall teleport everything
    last_ = now;

    if (dead_) {
      if (now - deadAt_ > 2500) reset();
    } else {
      step(dt);
    }

    draw();
    return true;
  }

 private:
  struct Block { float x, y, vy; int16_t w; bool live; };

  Block blocks_[kMaxBlocks];
  float shipX_ = 0;
  float shipVX_ = 0;
  float score_ = 0;
  int best_ = 0;
  float speed_ = 60.0f;
  float spawnTimer_ = 0;
  bool dead_ = false;
  uint32_t deadAt_ = 0;
  uint32_t last_ = 0;

  void reset() {
    for (auto &b : blocks_) b.live = false;
    shipX_ = (PANEL_W - kShipW) / 2.0f;
    shipVX_ = 0;
    score_ = 0;
    speed_ = 60.0f;
    spawnTimer_ = 0;
    dead_ = false;
    setLed(0x00FF00);
  }

  void step(float dt) {
    // --- steering: roll tilts the ship, with a small dead zone so a board
    // sitting flat doesn't drift.
    ImuSample s;
    if (imuRead(s)) {
      float pitch, roll;
      imuTilt(s, pitch, roll);
      if (roll > 90) roll = 90;
      if (roll < -90) roll = -90;
      if (fabsf(roll) < 4.0f) roll = 0;
      shipVX_ = roll * 3.2f;   // deg -> px/sec
    }
    shipX_ += shipVX_ * dt;
    if (shipX_ < 0) { shipX_ = 0; shipVX_ = 0; }
    if (shipX_ > PANEL_W - kShipW) { shipX_ = PANEL_W - kShipW; shipVX_ = 0; }

    // --- spawn ---
    spawnTimer_ -= dt;
    if (spawnTimer_ <= 0) {
      spawn();
      spawnTimer_ = 0.75f - (speed_ - 60.0f) / 400.0f;
      if (spawnTimer_ < 0.22f) spawnTimer_ = 0.22f;
    }

    // --- move + collide ---
    const float shipY = kPlayBottom - kShipH;
    for (auto &b : blocks_) {
      if (!b.live) continue;
      b.y += b.vy * dt;
      if (b.y > kPlayBottom) { b.live = false; continue; }

      bool overlapX = (b.x < shipX_ + kShipW) && (b.x + b.w > shipX_);
      bool overlapY = (b.y + 8 > shipY) && (b.y < shipY + kShipH);
      if (overlapX && overlapY) {
        dead_ = true;
        deadAt_ = millis();
        if ((int)score_ > best_) best_ = (int)score_;
        setLed(0xFF0000);
        return;
      }
    }

    score_ += dt * 10.0f;
    speed_ += dt * 6.0f;      // difficulty ramp
    if (speed_ > 260.0f) speed_ = 260.0f;
  }

  void spawn() {
    for (auto &b : blocks_) {
      if (b.live) continue;
      b.w = 18 + (esp_random() % 30);
      b.x = (float)(esp_random() % (PANEL_W - b.w));
      b.y = kPlayTop;
      b.vy = speed_ * (0.85f + (esp_random() % 30) / 100.0f);
      b.live = true;
      return;
    }
  }

  void draw() {
    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ dodge");
    tRule(20, C_PHOS_DARK);

    // Falling hazards.
    for (auto &b : blocks_) {
      if (!b.live) continue;
      gfx->fillRect((int16_t)b.x, (int16_t)b.y, b.w, 8, C_PHOS_MID);
      gfx->drawRect((int16_t)b.x, (int16_t)b.y, b.w, 8, C_PHOS);
    }

    // Ship.
    const int16_t sy = kPlayBottom - kShipH;
    uint16_t shipCol = dead_ ? C_ALERT : C_PHOS;
    gfx->fillRect((int16_t)shipX_, sy, kShipW, kShipH, shipCol);
    gfx->fillRect((int16_t)shipX_ + kShipW / 2 - 2, sy - 4, 4, 4, shipCol);

    gfx->drawFastHLine(0, kPlayBottom + 2, PANEL_W, C_PHOS_DARK);

    // HUD.
    char v[16];
    snprintf(v, sizeof(v), "%d", (int)score_);
    tFieldFit(8, kPlayBottom + 8, 2, "SCORE", v, C_PHOS);
    snprintf(v, sizeof(v), "%d", best_);
    tFieldFit(8, kPlayBottom + 30, 2, "BEST", v, C_PHOS_MID);

    if (dead_) {
      // Panel behind the text so it stays readable over the debris.
      gfx->fillRect(6, 120, PANEL_W - 12, 92, C_BLACK);
      gfx->drawRect(6, 120, PANEL_W - 12, 92, C_ALERT);
      tPrint(20, 134, 3, C_ALERT, "CRASHED");
      snprintf(v, sizeof(v), "%d", (int)score_);
      tPrintFit(20, 166, 2, C_PHOS, "SCORE %s", v);
      int left = (int)((2500 - (millis() - deadAt_)) / 1000) + 1;
      tPrintFit(20, 188, 2, C_PHOS_DARK, "RESTART %d", left < 0 ? 0 : left);
    }

    tCorners(C_PHOS_DARK);
    tScanlines();
  }
};

App *makeGame() { return new DodgeGame(); }
