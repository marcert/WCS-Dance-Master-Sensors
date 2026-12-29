#pragma once
// =============================================================================================
// Smoothed battery percentage, shared by the IMU nodes, the hand unit and the master.
//
// M5Unified's getBatteryLevel() is a straight line over one voltage reading
// (3.3 V = 0 %, 4.1 V = 100 %, so 1 % = 8 mV). A single reading moves by tens of mV with the radio
// and CPU load, so the old once-per-30-s readings jumped around (66 → 59 → 64 %).
//
// Here the voltage is read once per second and averaged (running mean for the first minute, then
// an exponential average with a 60 s time constant), and the shown percentage
//   - goes down as soon as the average is a whole percent below it,
//   - goes up only on a clear rise (≥ 3 %): charger plugged in. Small recoveries after a load
//     no longer make the number wander up and down.
// The percentage uses the same voltage line as M5Unified, so the numbers stay comparable.
// =============================================================================================
#include <M5Unified.h>

class WcsBattery {
public:
  static const uint32_t SAMPLE_MS   = 1000;  // one voltage reading per second (a few hundred µs)
  static const int      EMA_SAMPLES = 60;    // ≈ 60 s time constant
  static const int      SETTLE      = 10;    // first 10 readings: the shown value follows freely
  static constexpr float MV_EMPTY   = 3300.0f;  // 0 %   (same line as M5.Power.getBatteryLevel())
  static constexpr float MV_FULL    = 4100.0f;  // 100 %
  static constexpr float RISE_PCT   = 3.0f;     // a rise this large counts (charging)

  // Call every loop (or at least once per second). Returns true when level() changed.
  bool update() {
    const uint32_t now = millis();
    if (n_ > 0 && now - lastSample_ < SAMPLE_MS) return false;
    lastSample_ = now;

    const int mv = M5.Power.getBatteryVoltage();
    if (mv < 2500 || mv > 4500) return false;   // no battery / not yet known / read error

    if (n_ < EMA_SAMPLES) n_++;
    mvAvg_ += (mv - mvAvg_) / n_;                // running mean, then EMA with 1/EMA_SAMPLES

    float pct = (mvAvg_ - MV_EMPTY) * 100.0f / (MV_FULL - MV_EMPTY);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    int next = level_;
    if (n_ <= SETTLE || level_ == 0) next = (int)lroundf(pct);
    else if (pct <= level_ - 1.0f)       next = (int)lroundf(pct);   // discharging
    else if (pct >= level_ + RISE_PCT)   next = (int)lroundf(pct);   // charging
    if (next < 1) next = 1;                      // 0 means "unknown" on the wire
    if (next == level_) return false;
    level_ = (uint8_t)next;
    return true;
  }

  uint8_t level() const { return level_; }      // 1..100, 0 = no reading yet
  int millivolts() const { return (int)lroundf(mvAvg_); }

private:
  uint32_t lastSample_ = 0;
  int      n_ = 0;
  float    mvAvg_ = 0;
  uint8_t  level_ = 0;
};
