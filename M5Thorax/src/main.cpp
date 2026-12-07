// Thorax sensor (M5StickS3, upper trunk at C7–T1). The complete node firmware — display, buttons,
// battery, radio link to the master, fixed 100 Hz sampling — is shared with the other IMU nodes in
// ../shared/wcs_imu_node.h; this file only says which node it is and how its axes map.
#include <M5Unified.h>
#include "wcs_imu_node.h"

// IMU frame → body frame. Same hardware and mounting as the pelvis node (long side vertical,
// display outward, USB down, flat against the spine at C7–T1). Measured on hardware (2026-12-07,
// IMU frame):
//   upright          x = -0.03  y = 0.93  z = 0.36  → IMU y points UP (upper back tilts ~21°)
//   hip hinge        x =  0.04  y = 0.44  z = 0.90  → z grows when leaning forward
//   side bend right  x = -0.46  y = 0.80  z = 0.40  → x is lateral, negative = tilt right
// z is the display normal (front/back — never vertical with this mounting).
// See M5Pelvic/src/main.cpp for the gyro sign derivation.
// Master JSON keys: gyro_x → tYaw (not used for poise; drift-prone), gyro_roll → tG,
// accel_z → tA, accel_y → tAy, accel_x → tAx.
static void mapAxes(const WcsImuData &imu, WcsImuSample &out) {
  out.gyro_x    = wcsGyroToWire(imu.gyro.y);    // yaw rate (rotation about vertical)
  out.gyro_roll = wcsGyroToWire(-imu.gyro.x);   // sagittal pitch rate, + = tilting forward
  out.accel_z   = wcsAccelToWire(imu.accel.y);  // vertical, +1 g at rest
  out.accel_y   = wcsAccelToWire(imu.accel.z);  // sagittal, + = forward lean
  out.accel_x   = wcsAccelToWire(imu.accel.x);  // lateral, + = tilted left
}

static const WcsImuNodeConfig NODE = {WCS_ID_THORAX, "THORAX", NAVY, mapAxes};

void setup() { wcsImuNodeSetup(NODE); }
void loop()  { wcsImuNodeLoop(); }
