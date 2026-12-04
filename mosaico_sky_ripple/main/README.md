# Device entry point

The device starts ESP-Iris boot validation and Recovery RPC, then initializes
the board display, GSP and screen mirroring. The IMU runs in a separate task and
passes the projected gravity vector to the shared water controller.
