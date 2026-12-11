// Right foot sensor (M5StickS3). The complete node firmware — display, buttons, battery, radio link
// to the master, fixed 100 Hz sampling — is shared with the other IMU nodes in
// ../shared/wcs_imu_node.h; this file only says which node it is and how its axes map.
#include <M5Unified.h>
#include "wcs_imu_node.h"

// IMU frame → wire fields (see WcsImuSample in wcs_protocol.h). Both feet are mounted the same way and
// use the same mapping: on the laces, display up, button toward the toes. The IMU's x axis then runs
// across the foot and its y axis toward the heel, so this turns the frame 180° about z: pitch (toes
// up/down) is the rotation about x, and y points to the toes. Checked against the accel angle on
// recordings from 2026-12-07 and 2026-12-11 — the earlier mapping sent the roll axis (gy) as pitch.
// The instep tilts the sensor ~30–40° (shoe-dependent); the dashboards take it out with ZERO.
static void mapAxes(const WcsImuData &imu, WcsImuSample &out) {
  out.gyro_x    = wcsGyroToWire(-imu.gyro.x);    // pitch rate, + = toes up (heel strike)
  out.gyro_roll = wcsGyroToWire(-imu.gyro.y);    // roll rate (pronation/supination)
  out.accel_x   = wcsAccelToWire(-imu.accel.x);  // lateral
  out.accel_y   = wcsAccelToWire(-imu.accel.y);  // toward the toes
  out.accel_z   = wcsAccelToWire(imu.accel.z);   // out of the instep (vertical when the instep is level)
}

static const WcsImuNodeConfig NODE = {WCS_ID_RIGHT, "FOOT: RIGHT", RED, mapAxes};

void setup() { wcsImuNodeSetup(NODE); }
void loop()  { wcsImuNodeLoop(); }
