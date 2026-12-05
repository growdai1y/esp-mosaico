# Water renderer

The shared controller schedules a 60 Hz fixed-step surface model and requests
a frame every 30 ms. A 96-point damped surface drives 1,200 tracers and up to
64 splash particles. The Canvas callback draws RGB565 directly into GSP’s
clip region. The controller is registered before the LCD's first frame. It redraws
the union of the old and new water bounds during animation. With the display
upright, clouds and the water surface share the clipped renderer even when
spray reaches the sky. Touch creates ripples and spray even when
the view is tilted. Tilted frames cast the water layer only into screen
spans that can contain water or spray. The sky and clock are redrawn when they change.

The device shows a loading screen until SNTP syncs, Wi-Fi cannot start, or the
12-second startup timeout elapses. Without sync the clock advances from
12:00 KST on 2027-01-01 using monotonic time. It adjusts to the synchronized
clock once SNTP succeeds. The Sun and Moon use Schlyter's low-precision orbits and local horizontal
coordinates from the selected global city. The lunar limb uses the Sun's apparent direction and
the Moon's illuminated fraction. The BSP IMU supplies in-plane gravity. The water settles perpendicular to the gravity projection
and responds with damped waves. Changes in the direction measured by the
filtered gravity estimate provide the angular rate and acceleration. Below a
0.16 g in-plane projection, the surface returns to its default presentation;
it needs 0.24 g to acquire a direction again. This avoids retaining an upside-down
surface on a nearly flat display. Fast turns drive a
larger wave across the tank that rebounds and settles after the turn.
The sky, clock and controls stay in screen coordinates as the water moves in
front of the sky. The Sun and Moon follow full projected orbits, including the
return arcs below the horizon. The opaque water covers whichever parts of
their disks lie on the submerged side of the moving surface. Daylight and reflections continue to follow the local horizon. The host preview shares the touch and drag behavior.

A tap on the weather and city header opens a map-free global search page. English
and Korean touch keyboards compose the query; results display English city,
administrative area, country and IANA timezone. Search runs asynchronously and
ignores replies to older queries. The applied city remains until a result is
selected. Local time and the UTC offset use bundled IANA rules, including DST;
astronomy retains a fixed absolute reference independent of the selected zone.
Holding the header for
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
Hold a constellation's star or line for about 650 ms to open the display
settings for all constellations. Set name visibility, star color and size, and
line color and thickness. Reset restores the original star and line styling
and hides the labels. Apply saves the selection to NVS on the board.
With names hidden, tap a figure to show its name for 1.6 seconds before it
fades out over one second. Tap the same figure again while its name is
visible to open its details. Labels are drawn directly over the sky.
When names are visible, tap a constellation's label, star, or line to see an
enlarged figure and a short English description from the built-in catalogue.
Tap the information screen to close it.
