Quickstart
==========

A minimal windowed event loop:

.. code-block:: python

   import sdl3

   sdl3.init(sdl3.INIT_VIDEO)

   window = sdl3.Window("Hello sdl3-python", 640, 480, sdl3.WINDOW_RESIZABLE)
   renderer = sdl3.Renderer(window)

   running = True
   while running:
       for event in sdl3.poll_events():
           if event.type == sdl3.EVENT_QUIT or (
               event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
           ):
               running = False

       renderer.draw_color = (30, 144, 255)
       renderer.clear()
       renderer.fill_rect(20, 20, 100, 100)
       renderer.present()

   sdl3.quit()

``poll_events()`` returns an iterator that drains the event queue: each
iteration yields one :class:`sdl3.Event` until no events are pending, so it can
be used directly in a ``for`` loop. :func:`sdl3.poll_event` returns a single
``Event | None`` when you only want one event at a time.

Attributes are exposed as Python properties: ``window.title``,
``window.size``, ``window.position``, ``renderer.draw_color``, and more.

Resources
---------

* :func:`sdl3.init` / :func:`sdl3.quit` initialize and shut down SDL subsystems.
* :func:`sdl3.poll_events`, :func:`sdl3.poll_event`, and :func:`sdl3.pump_events`
  drive the event queue; :class:`sdl3.Event` exposes ``type`` and payload data.
* ``sdl3.SDLK_*`` constants identify keys (for example ``sdl3.SDLK_ESCAPE``).
* :class:`sdl3.Window` and :class:`sdl3.Renderer` handle drawing; SDL errors
  are raised as :class:`sdl3.SdlError`.
