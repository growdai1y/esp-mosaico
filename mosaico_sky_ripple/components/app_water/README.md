# Water renderer

The shared controller schedules a 60 Hz fixed-step surface model and requests
a frame every 30 ms. A 96-point damped surface drives 1,200 tracers and up to
64 splash particles. The Canvas callback draws RGB565 directly into GSP’s
clip region. The controller is registered before the LCD's first frame. It redraws
the union of the old and new water bounds during animation. The sky and clock are redrawn when they change.

The device shows a loading screen until SNTP syncs, Wi-Fi cannot start, or the
12-second startup timeout elapses. Without sync it starts from the saved clock,
or 12:00 on 2027-01-01 when no valid saved value exists. It advances from a
monotonic tick. Synchronized and manually set times are saved to the app's NVS
namespace and updated every 15 minutes of use. A manual setting takes
precedence until the app restarts. The Sun and Moon use Schlyter's low-precision orbits and local horizontal
coordinates from Seoul. The lunar limb uses the Sun's apparent direction and
the Moon's illuminated fraction. The board provides tilt through the BSP IMU. The
board and host preview share the clock, touch and drag behavior.

A tap on the weather and region header opens the location page. Holding it for
650 ms opens weather settings. The editor starts from the displayed weather and
can set the weather code, temperature, wind speed and direction. Apply previews
the draft until the app restarts or live weather is restored. Live weather
continues refreshing while the draft is active. The editor limits temperature
to −40…45 °C and wind to 0…35 m/s. Weather tints the scene and softens sky
objects and reflections. Clouds, rain, and snow update at 15 Hz with bounded
counts. Wind affects tracer drift and small surface disturbances.

The bottom rail previews ±12 hours from the running clock. Dragging sets the
displayed date, sky, and reflected light. The preview time stays fixed on
release so the sky remains tappable. Tapping the rail eases the thumb and
scene back to the running clock in up to 1.5 seconds. Sunrise and
sunset use separate twilight palettes. The Sun and Moon rise and set independently, and both can appear when they
are above the horizon. Each visible body can reflect in the water. Broad ripples move through the reflection while narrower glints
fade in and out. Moonlight moves more slowly than sunlight. Both track the water
surface and fade with source brightness. Reflected sunlight is softly blended into the water.

The Sun and Moon move through the scene from rise at the left edge to
set at the right edge. Bright stars use a south-facing stereographic chart
to preserve the angles within constellations. Their catalogue coordinates
are precessed from J2000 to the selected date using IAU 1976 precession. Star
positions update every five minutes, or every two minutes
of preview time while using the rail. Daylight lines are pale white and use a
faint shadow for contrast against the bright sky.
Tapping near a figure shows its name for 1.6 seconds and fades it away over
the following second.
