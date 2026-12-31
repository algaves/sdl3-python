Creating your first window
==========================

This tutorial walks through opening a window, drawing a colored rectangle, and
shutting down cleanly. The complete script lives at
``examples/basics/hello_world.py``.

1. Initialize SDL
-----------------

Call :func:`sdl3.init` before creating any windows or renderers. With no
arguments, it initializes the video subsystem (:data:`sdl3.INIT_VIDEO`).
Always pair it with :func:`sdl3.quit` inside a ``try`` / ``finally`` block so
SDL cleans up even if an exception is raised:

.. code-block:: python

   import sdl3

   sdl3.init()
   try:
       ...
   finally:
       sdl3.quit()

2. Open a window and renderer
-----------------------------

Create a :class:`sdl3.Window` and a :class:`sdl3.Renderer` directly, then
close them inside a ``finally`` block before calling :func:`sdl3.quit`:

.. code-block:: python

   window = sdl3.Window(
       "Hello world from SDL3!", 640, 480, sdl3.WINDOW_RESIZABLE,
   )
   renderer = sdl3.Renderer(window)

Passing :data:`sdl3.WINDOW_RESIZABLE` lets the user resize the window. Combine
flags with bitwise OR (``|``), for example
``sdl3.WINDOW_RESIZABLE | sdl3.WINDOW_ALWAYS_ON_TOP``.

.. note::

   Both :class:`sdl3.Window` and :class:`sdl3.Renderer` optionally support the
   context manager protocol (``with sdl3.Window(...) as window:``) if you
   prefer automatic teardown on block exit.

3. Run the event and render loop
--------------------------------

Inside the loop:

1. Drain pending events with :func:`sdl3.poll_events`.
2. Set :attr:`renderer.draw_color <sdl3.Renderer.draw_color>` and clear the
   backbuffer with :meth:`renderer.clear() <sdl3.Renderer.clear>`.
3. Draw geometry with :meth:`renderer.fill_rect() <sdl3.Renderer.fill_rect>`
   or :meth:`renderer.draw_rect() <sdl3.Renderer.draw_rect>`.
4. Swap the frame to screen with
   :meth:`renderer.present() <sdl3.Renderer.present>`.

.. code-block:: python

   import time

   import sdl3


   def main() -> None:
       sdl3.init()
       try:
           window = sdl3.Window(
               "Hello world from SDL3!", 640, 480, sdl3.WINDOW_RESIZABLE,
           )
           renderer = sdl3.Renderer(window)
           try:
               running = True
               while running:
                   for event in sdl3.poll_events():
                       if event.type == sdl3.EVENT_QUIT or (
                           event.type == sdl3.EVENT_KEY_DOWN
                           and event.key == sdl3.SDLK_ESCAPE
                       ):
                           running = False

                   renderer.draw_color = (0, 0, 0)
                   renderer.clear()
                   renderer.draw_color = (255, 0, 0)
                   renderer.fill_rect(50, 50, 100, 100)
                   renderer.present()
                   time.sleep(0.016)
           finally:
               renderer.close()
               window.close()
       finally:
           sdl3.quit()


   if __name__ == "__main__":
       main()

Next steps
----------

Continue to :doc:`events_and_input` to move the rectangle smoothly with the
keyboard and read event payloads.
