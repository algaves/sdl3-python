Handling events and input
=========================

``sdl3-python`` exposes two complementary ways to read keyboard input, plus
joystick and gamepad APIs. The full keyboard example lives at
``examples/basics/keyboard.py``.

1. Choosing an event function
-----------------------------

Use the event function that best matches your loop:

* :func:`sdl3.poll_events` — iterator that drains every pending
  :class:`sdl3.Event` (recommended for real-time loops).
* :func:`sdl3.poll_event` — returns a single ``Event | None`` per call.
* :func:`sdl3.wait_event` — blocks up to ``timeout_ms`` milliseconds (useful
  for event-driven tools that don't need to redraw every frame).
* :func:`sdl3.pump_events` — polls the OS and updates the internal keyboard
  state without consuming events.

2. Discrete key events
----------------------

Use :data:`sdl3.EVENT_KEY_DOWN` and :data:`sdl3.EVENT_KEY_UP` for one-shot
actions such as toggling pause, confirming menus, or quitting on Escape:

.. code-block:: python

   for event in sdl3.poll_events():
       if event.type == sdl3.EVENT_QUIT:
           running = False
       elif event.type == sdl3.EVENT_KEY_DOWN:
           print(
               f"key down key={event.key} "
               f"scancode={event.scancode} mod={event.mod}"
           )
           if event.key == sdl3.K_ESCAPE:
               running = False

Each :class:`sdl3.Event` is an immutable snapshot with properties for its
payload: :attr:`~sdl3.Event.key`, :attr:`~sdl3.Event.scancode`,
:attr:`~sdl3.Event.mod`, :attr:`~sdl3.Event.x`, :attr:`~sdl3.Event.y`,
:attr:`~sdl3.Event.button`, :attr:`~sdl3.Event.clicks`, and
:attr:`~sdl3.Event.which`.

3. Continuous movement with ``get_keyboard_state()``
----------------------------------------------------

For smooth movement while a key is held down, call :func:`sdl3.pump_events`
and inspect the ``set[int]`` returned by :func:`sdl3.get_keyboard_state`.
Multiply speed by elapsed frame time (``dt``) so movement stays independent of
frame rate:

.. code-block:: python

   sdl3.pump_events()
   held = sdl3.get_keyboard_state()

   if sdl3.K_A in held or sdl3.K_LEFT in held:
       x -= SPEED * dt
   if sdl3.K_D in held or sdl3.K_RIGHT in held:
       x += SPEED * dt
   if sdl3.K_W in held or sdl3.K_UP in held:
       y -= SPEED * dt
   if sdl3.K_S in held or sdl3.K_DOWN in held:
       y += SPEED * dt

   # Keep the square inside the current window bounds.
   width, height = map(float, window.size)
   x = max(0.0, min(x, width - SQUARE))
   y = max(0.0, min(y, height - SQUARE))

   window.title = f"sdl3-python keyboard ({len(held)} held)"

4. Joysticks and gamepads
-------------------------

To read controllers, initialize :data:`sdl3.INIT_JOYSTICK` or
:data:`sdl3.INIT_GAMEPAD`, query connected instance IDs with
:func:`sdl3.get_joysticks` / :func:`sdl3.get_gamepads`, and open a
:class:`sdl3.Joystick` or :class:`sdl3.Gamepad` using a context manager:

.. code-block:: python

   sdl3.init_subsystem(sdl3.INIT_GAMEPAD)
   for instance_id in sdl3.get_gamepads():
       with sdl3.Gamepad(instance_id) as pad:
           print(pad.name, list(pad.axes), list(pad.buttons))

The :attr:`~sdl3.Gamepad.axes` and :attr:`~sdl3.Gamepad.buttons` properties
query live values on each access.

5. Sensors (``sdl3.sensor``)
----------------------------

SDL3 models device motion sensors (such as accelerometers and gyroscopes on
phones, tablets, handhelds, and modern controllers) as an independent subsystem
initialized with :data:`sdl3.INIT_SENSOR`. Use the Pythonic
``sdl3.sensor`` submodule to enumerate, open, update, and read sensors:

.. code-block:: python

   import sdl3
   from sdl3 import sensor

   sdl3.init_subsystem(sdl3.INIT_SENSOR)

   for info in sensor.list_sensors():
       print(info.id, info.name, info.type.name)

   ids = sensor.get_ids()
   if ids:
       # Direct instantiation (close() is optional; GC also releases the handle)
       dev = sensor.Sensor(ids[0])
       sensor.update()
       x, y, z = dev.data       # latest 3-axis sample
       values = dev.read(6)     # explicit N-axis read
       print(repr(dev), x, y, z, values)
       dev.close()

       # Or as a context manager:
       with sensor.Sensor(ids[0]) as dev:
           sensor.update()
           print(dev.data)

   sdl3.quit_subsystem(sdl3.INIT_SENSOR)

You can also react to :data:`sdl3.EVENT_SENSOR_UPDATE` events inside your main
event loop, reading ``event.which`` (the sensor instance ID) and ``event.data``
(a 6-tuple of floats).

Next steps
----------

Continue to :doc:`audio_playback` to synthesize and play sound effects.
