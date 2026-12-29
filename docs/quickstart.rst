Quickstart
==========

A minimal windowed event loop:

.. code-block:: python

   import sdl3

   sdl3.init(sdl3.INIT_VIDEO)

   window = sdl3.Window("Hello py-sdl3", 640, 480, sdl3.WINDOW_RESIZABLE)
   renderer = sdl3.Renderer(window)

   running = True
   while running:
       while (event := sdl3.poll_event()) is not None:
           if event.type == sdl3.EVENT_QUIT:
               running = False

       renderer.clear(0, 0, 0, 255)
       renderer.set_draw_color(30, 144, 255, 255)
       renderer.fill_rect(20, 20, 100, 100)
       renderer.present()

   sdl3.quit()

Resources
---------

* :func:`sdl3.init` / :func:`sdl3.quit` initialize and shut down SDL subsystems.
* :func:`sdl3.poll_event`, :func:`sdl3.wait_event`, and :func:`sdl3.pump_events`
  drive the event queue; :class:`sdl3.Event` exposes ``type`` and payload data.
* :class:`sdl3.Window` and :class:`sdl3.Renderer` handle drawing; SDL errors
  are raised as :class:`sdl3.SdlError`.
