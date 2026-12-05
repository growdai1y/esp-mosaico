# Device entry point

The device starts ESP-Iris boot validation and Recovery RPC, then initializes
the board display, GSP and screen mirroring. The IMU runs in a separate task and
passes the projected gravity vector to the shared water controller. The portable
gravity estimator predicts body-frame gravity with the gyroscope and corrects
drift slowly from three-axis acceleration near 1 g. Invalid gyro readings fall
back to acceleration; invalid accelerometer readings publish neutral input.
Sample gaps over 250 ms reacquire gravity instead of integrating stale motion.
Every two seconds the device logs raw acceleration, angular velocity and the
estimated down vector for mounting-axis validation. Run
`tools/quality/check-imu.ps1` for native estimator and surface regression checks.

The body-frame estimate is converted to screen coordinates separately: screen
gravity is `(sensor_gravity.x, -sensor_gravity.y)`. In the user's upright pose
(camera toward the viewer), measured acceleration is near `(0,+1,0)` g;
the screen's downward gravity must therefore be near `(0,+1000)` mg.

The device city-search worker uses Open-Meteo geocoding, a bundled Korean alias
index and request generations to reject stale replies. Complete city metadata
is saved as a versioned NVS record. Weather still uses only the chosen location;
the display's local date is derived from its IANA zone without changing UTC or
the astronomy reference. Unknown timezone identifiers are rejected. All network
search work runs outside the rendering task.
