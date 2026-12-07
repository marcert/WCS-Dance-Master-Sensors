// Pelvis sensor (M5StickS3). The complete node firmware — display, buttons, battery, radio link
// to the master, fixed 100 Hz sampling — is shared with the other IMU nodes in
// ../shared/wcs_imu_node.h; this file only says which node it is and how its axes map.
#include <M5Unified.h>
#include "wcs_imu_node.h"

// IMU frame → body frame for the documented mounting: upright on the waistband at the sacrum,
// long side vertical, display facing outward, USB port DOWN. Measured on hardware (2026-12-07,
// pelvis + thorax worn this way, IMU frame):
//   pelvis upright          x = -0.06  y = 0.96  z = 0.27  → IMU y points UP (belt tilts ~15°)
//   pelvis hip hinge        x = -0.05  y = 0.74  z = 0.69  → z grows when tilting forward
//   pelvis whole body right x = -0.36  y = 0.90  z = 0.27  → x is lateral, negative = tilt right
//   thorax whole body right x = -0.31  y = 0.85  z = 0.46  → same roll as the pelvis (-22° / -20°)
// The display normal (z) is always front/back with this mounting — it can never be vertical.
// NOTE: clipped sideways (long side horizontal) x and y swap roles and every pelvis metric breaks.
// Gyro shares the IMU frame: yaw = rotation about y, pitch = rotation about x. Gyro signs are
// derived for a right-handed frame (x right, y up, z back) and not yet verified; dashboards
// only use |yaw|.
// Master JSON keys: gyro_x → pYaw, gyro_roll → pG, accel_z → pA, accel_y → pAy, accel_x → pAx.
static void mapAxes(const WcsImuData &imu, WcsImuSample &out) {
  out.gyro_x    = wcsGyroToWire(imu.gyro.y);    // yaw rate (rotation about vertical)
  out.gyro_roll = wcsGyroToWire(-imu.gyro.x);   // sagittal pitch rate, + = tilting forward
  out.accel_z   = wcsAccelToWire(imu.accel.y);  // vertical, +1 g at rest
  out.accel_y   = wcsAccelToWire(imu.accel.z);  // sagittal, + = forward lean / anterior pelvic tilt
  out.accel_x   = wcsAccelToWire(imu.accel.x);  // lateral, + = tilted left
}

static const WcsImuNodeConfig NODE = {WCS_ID_PELVIS, "PELVIS", PURPLE, mapAxes};

void setup() { wcsImuNodeSetup(NODE); }
void loop()  { wcsImuNodeLoop(); }
