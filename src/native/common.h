#ifndef PYSDL3_COMMON_H
#define PYSDL3_COMMON_H

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <stdbool.h>
#include <stdio.h>
#include <SDL3/SDL.h>

/* Optional satellite modules (injected by CMake; 0 when not built). */
#ifndef PYSDL3_HAS_IMAGE
#define PYSDL3_HAS_IMAGE 0
#endif
#ifndef PYSDL3_HAS_TTF
#define PYSDL3_HAS_TTF 0
#endif
#ifndef PYSDL3_HAS_MIXER
#define PYSDL3_HAS_MIXER 0
#endif
#ifndef PYSDL3_HAS_NET
#define PYSDL3_HAS_NET 0
#endif
#ifndef PYSDL3_HAS_SHADERCROSS
#define PYSDL3_HAS_SHADERCROSS 0
#endif
#if PYSDL3_HAS_IMAGE
#include <SDL3_image/SDL_image.h>
#endif
#if PYSDL3_HAS_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#if PYSDL3_HAS_MIXER
#include <SDL3_mixer/SDL_mixer.h>
#endif
#if PYSDL3_HAS_NET
#include <SDL3_net/SDL_net.h>
#endif
#if PYSDL3_HAS_SHADERCROSS
#include <SDL3_shadercross/SDL_shadercross.h>
#endif

/*
 * Version/platform compatibility macros (injected by CMake, with fallback for
 * standalone builds, clang-tidy without a build dir, and IDEs). The numeric
 * encoding is major * 100 + minor: 3.8 -> 308, 3.14 -> 314. Comparisons use
 * PYSDL3_PY_AT_LEAST / PYSDL3_PY_BEFORE; platform code checks exactly one
 * PYSDL3_OS_* macro (the others remain undefined). Free-threading stays on the
 * Python header's Py_GIL_DISABLED, which is orthogonal to version and platform.
 */
#ifndef PYSDL3_PY_VERSION
#define PYSDL3_PY_VERSION (PY_MAJOR_VERSION * 100 + PY_MINOR_VERSION)
#elif PYSDL3_PY_VERSION != (PY_MAJOR_VERSION * 100 + PY_MINOR_VERSION)
#error "PYSDL3_PY_VERSION does not match the Python headers; reconfigure the CMake build dir"
#endif
#define PYSDL3_PY_AT_LEAST(major, minor) (PYSDL3_PY_VERSION >= (major) * 100 + (minor))
#define PYSDL3_PY_BEFORE(major, minor)   (!PYSDL3_PY_AT_LEAST(major, minor))

/* Heap types of sdl3.gpu besides Device (GpuKind in gpu.c). */
#define PYSDL3_GPU_TYPE_COUNT 12

/* Per-module state (PEP 489 multi-phase init). Everything formerly global
   lives here, so a free-threaded interpreter can run without the GIL once
   Py_mod_gil declares support. */
typedef struct {
    PyThread_type_lock lock;  /* serializes SDL access and handle state */
    unsigned long generation; /* bumped by quit(); objects older than this are dead */
    PyObject *SdlError;
    PyObject *SdlMemoryError;
    PyObject *t_error_scope;
    PyObject *t_window;
    PyObject *t_display_mode;
    PyObject *t_renderer;
    PyObject *t_event;
    PyObject *t_event_iterator; /* internal; kept so event_from_sdl/iterators can build objects */
    struct EventHooks *events;  /* event filter, watchers and pushed strings (events.c) */
    PyObject *t_audio_device;
    PyObject *t_audio_stream;
    PyObject *t_joystick;
    PyObject *t_gamepad;
    PyObject *t_device_sequence;
    PyObject *t_surface;
    PyObject *t_surface_bytes;
    PyObject *t_texture;
    PyObject *t_font;
    PyObject *t_mixer;
    PyObject *t_mix_audio;
    PyObject *t_mix_track;
    PyObject *t_net_address;
    PyObject *t_net_server;
    PyObject *t_net_stream;
    PyObject *t_net_datagram;
    PyObject *t_gpu_device;
    PyObject *t_gpu_types[PYSDL3_GPU_TYPE_COUNT]; /* indexed by GpuKind in gpu.c */
    struct GpuDeviceObject *gpu_devices;          /* open devices, linked through gpu.c */
    PyObject *t_iostream;
    PyObject *t_asyncio_queue;
    PyObject *t_asyncio;
    PyObject *t_sensor;
    PyObject *t_cursor;
    PyObject *t_storage;
    PyObject *t_process;
    int mixer_initialized;
    int net_initialized;
    int ttf_initialized;
    int shadercross_initialized;
} ModuleState;

/* Critical-section discipline (required for Py_MOD_GIL_NOT_USED):
 *
 *  - Parse arguments, allocate Python objects and raise exceptions OUTSIDE
 *    the lock. PyErr_SetString/PyObject creation can trigger the GC, whose
 *    finalizers could re-enter the lock.
 *  - Inside the lock: SDL calls, generation checks/updates, copying scalar
 *    results into locals, and copying SDL_GetError() into a stack buffer via
 *    pysdl3_capture_error().
 *  - Defer Py_DECREF/Py_CLEAR of owned Python references (e.g. Renderer's
 *    window, sequence-view owner) until after unlocking; dealloc takes the
 *    lock only around SDL teardown, so no decref under the lock can deadlock.
 *  - Blocking calls that do not touch handles (wait_event) run without the
 *    lock so other threads keep working.
 */
#define PYSDL3_ERROR_BUFFER_SIZE 1024

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
/* Single-threaded WebAssembly (Pyodide without pthreads) has no locking. */
#define PYSDL3_LOCK(st)   ((void)(st))
#define PYSDL3_UNLOCK(st) ((void)(st))
#else
#define PYSDL3_LOCK(st)   PyThread_acquire_lock((st)->lock, WAIT_LOCK)
#define PYSDL3_UNLOCK(st) PyThread_release_lock((st)->lock)
#endif

/* Module state accessors; return NULL with an exception set on failure. */
ModuleState *pysdl3_state_from_module(PyObject *module);
ModuleState *pysdl3_state(PyObject *self); /* instance -> owning module state */

/* Create a heap type bound to `module`'s ModuleState (see common.c).
   Every type in this extension must be created through this wrapper. */
PyObject *pysdl3_type_from_module(PyObject *module, PyType_Spec *spec);

/* Must be called while the lock is held: copies SDL_GetError() into buf. */
void pysdl3_capture_error(char *buf, size_t size);

/* The message SDL_OutOfMemory() leaves behind (SDL exposes no error code). */
#define PYSDL3_OOM_MESSAGE "Out of memory"

/* Decode an SDL message; never fails on invalid or truncated UTF-8. */
PyObject *pysdl3_error_string(const char *msg);

/* Raise sdl3.SdlError (SdlMemoryError on OOM) from a message captured during
   the locked section. */
PyObject *pysdl3_raise(ModuleState *st, const char *msg);

/* After unlocking: return None if ok, else raise the captured error. */
PyObject *pysdl3_check_result(ModuleState *st, bool ok, const char *errbuf);

/* Shared window struct: render.c reaches the owning window's lifetime state. */
typedef struct {
    PyObject_HEAD
    SDL_Window *win;
    unsigned long gen;
} WindowObject;

typedef struct {
    PyObject_HEAD
    SDL_Surface *surface;
    unsigned long gen;
    Py_ssize_t exports; /* live buffer views; the surface outlives close() */
    bool closed;
    bool locked; /* SDL_LockSurface() held for the views */
    Py_ssize_t shape[3];
    Py_ssize_t strides[3];
} SurfaceObject;

typedef struct {
    PyObject_HEAD
    SDL_Texture *tex;
    PyObject *renderer;
    unsigned long gen;
} TextureObject;

/* Must be called with st->lock held; validate objects and return native
   pointers or set *errmsg to a static message. */
SDL_Surface *pysdl3_surface_ptr(ModuleState *st, PyObject *obj, const char **errmsg);
SDL_Texture *pysdl3_texture_ptr(ModuleState *st, PyObject *obj, const char **errmsg);
SDL_Renderer *pysdl3_renderer_valid(ModuleState *st, PyObject *obj);

/* Allocate wrapper objects and take ownership of the SDL handle (caller must
   hold no lock; wrapper starts with the module's current generation). */
PyObject *pysdl3_surface_wrap(ModuleState *st, SDL_Surface *surface);
PyObject *pysdl3_texture_wrap(ModuleState *st, SDL_Texture *tex, PyObject *renderer);
SurfaceObject *pysdl3_surface_alloc(ModuleState *st);
TextureObject *pysdl3_texture_alloc(ModuleState *st);

/* Validates obj as an open Window. Must be called with st->lock held; on
   failure sets *errmsg to a static message and *errkind to PYSDL3_ERR_TYPE
   (TypeError) or PYSDL3_ERR_VALUE (ValueError) — raise after unlocking.
   Shared with render.c. */
#define PYSDL3_ERR_TYPE  0
#define PYSDL3_ERR_VALUE 1
SDL_Window *pysdl3_window_ptr(ModuleState *st, PyObject *obj, const char **errmsg, int *errkind);

/* Full SDL teardown (init.c), shared by quit() and app_run: invalidates every
   handle and shuts down SDL and the satellite libraries. Call without the lock. */
void pysdl3_quit_all(ModuleState *st);

/* gpu.c teardown hooks; call with st->lock held, before SDL destroys the window
   or the video subsystem that GPU devices still use. pysdl3_gpu_quit() may shut
   down the event subsystem; see pysdl3_events_before_quit(). */
void pysdl3_gpu_window_closing(ModuleState *st, SDL_Window *window);
void pysdl3_gpu_quit(ModuleState *st);

PyObject *pysdl3_event_from_sdl(ModuleState *st, const SDL_Event *ev);

/* Event filter/watcher lifetime (events.c). before_quit/after_quit surround any
   SDL call that may shut down the event subsystem, with the lock held; release
   the two references (possibly NULL) after unlocking. The app_* functions are
   called by app_run without the lock. */
int pysdl3_events_init(ModuleState *st);
void pysdl3_events_clear(ModuleState *st);
void pysdl3_events_free(ModuleState *st);
void pysdl3_events_before_quit(ModuleState *st);
void pysdl3_events_after_quit(ModuleState *st, PyObject *released[2]);
void pysdl3_events_app_begin(ModuleState *st);
void pysdl3_events_app_end(ModuleState *st);
void pysdl3_events_app_iterate(ModuleState *st);
/* Calls callback(Event) unless the event filter rejects the event (None). */
PyObject *pysdl3_events_app_call(ModuleState *st, PyObject *callback, const SDL_Event *ev);

/* Per-subsystem registration functions; each stores heap types in the state. */
int sdl_init_module(PyObject *m);
int sdl_error_module(PyObject *m);
int sdl_events_module(PyObject *m);
int sdl_video_module(PyObject *m);
int sdl_render_module(PyObject *m);
int sdl_audio_module(PyObject *m);
int sdl_joystick_module(PyObject *m);
int sdl_keyboard_module(PyObject *m);
int sdl_keycodes_module(PyObject *m);
int sdl_surface_module(PyObject *m);
int sdl_image_module(PyObject *m);
int sdl_ttf_module(PyObject *m);
int sdl_mixer_module(PyObject *m);
int sdl_net_module(PyObject *m);
int sdl_gpu_module(PyObject *m);
int sdl_shadercross_module(PyObject *m);
int sdl_iostream_module(PyObject *m);
int sdl_asyncio_module(PyObject *m);
int sdl_sensor_module(PyObject *m);
int sdl_app_module(PyObject *m);
int sdl_mouse_module(PyObject *m);
int sdl_touch_module(PyObject *m);
int sdl_haptic_module(PyObject *m);
int sdl_timer_module(PyObject *m);
int sdl_system_module(PyObject *m);
int sdl_ui_module(PyObject *m);
int sdl_io_extra_module(PyObject *m);
int sdl_media_gfx_module(PyObject *m);
int sdl_lowlevel_module(PyObject *m);

/*
 * Python version compatibility shims.
 *
 * Keep ALL interpreter-version-dependent C API differences here (plus the
 * Py_mod_* slot guards in module.c). The rest of the extension is written
 * against the C API available in Python 3.8, the oldest supported version.
 */

#if PYSDL3_PY_BEFORE(3, 10)
/* Py_NewRef() was added in Python 3.10. */
static inline PyObject *
Py_NewRef(PyObject *obj)
{
    Py_INCREF(obj);
    return obj;
}

/* PyModule_AddObjectRef() was added in Python 3.10. PyModule_AddObject()
   steals the reference only on success, so roll ours back on failure. */
static inline int
PyModule_AddObjectRef(PyObject *mod, const char *name, PyObject *value)
{
    if (!value) {
        PyErr_SetString(PyExc_SystemError, "PyModule_AddObjectRef: value must not be NULL");
        return -1;
    }
    Py_INCREF(value);
    if (PyModule_AddObject(mod, name, value) < 0) {
        Py_DECREF(value);
        return -1;
    }
    return 0;
}
#endif

#endif
