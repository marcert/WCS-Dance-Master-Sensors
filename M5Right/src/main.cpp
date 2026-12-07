// Right foot sensor (M5StickS3). The complete node firmware — display, buttons, battery, radio link
// to the master, fixed 100 Hz sampling — is shared with the other IMU nodes in
// ../shared/wcs_imu_node.h; this file only says which node it is and how its axes map.
#include <M5Unified.h>
#include "wcs_imu_node.h"

// IMU frame → wire fields (see WcsImuSample in wcs_protocol.h). Same mapping as the left foot —
// both feet send raw IMU axes; the mirrored mounting (left aY physically inverted) is handled in
// the dashboard JS (web/solo.html / web/index.html), not here.
static void mapAxes(const WcsImuData &imu, WcsImuSample &out) {
  out.gyro_x    = wcsGyroToWire(imu.gyro.y);    // pitch rate (roll-off)
  out.gyro_roll = wcsGyroToWire(imu.gyro.x);    // lateral roll rate (pronation/supination)
  out.accel_x   = wcsAccelToWire(imu.accel.x);  // lateral (for the 3D impact magnitude)
  out.accel_y   = wcsAccelToWire(imu.accel.y);  // longitudinal (forward/backward)
  out.accel_z   = wcsAccelToWire(imu.accel.z);  // vertical (impact)
}

static const WcsImuNodeConfig NODE = {WCS_ID_RIGHT, "FOOT: RIGHT", RED, mapAxes};

void setup() { wcsImuNodeSetup(NODE); }
void loop()  { wcsImuNodeLoop(); }
