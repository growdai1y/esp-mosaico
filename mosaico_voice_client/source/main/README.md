# main

Composition root initializes NVS, retained Recovery/Iris, the display, GSP scene,
screen mirror, MOCHI controller, its UI owner task and the voice transport.
Display/face failure leaves the transport and retained Recovery initialization
reachable. Owned opaque handles live until reboot.

Transport callbacks copy bounded state snapshots to a one-slot overwrite queue.
The face task serializes updates and 20ms animation ticks. GSP pointer callbacks
only enqueue START/END to the transport worker. No UI/network callback waits for
capture, playback, inference or rendering to complete.

Dependencies are explicit in CMake. Central managed dependency pins remain in
idf_component.yml. No public interface is exported from main.
