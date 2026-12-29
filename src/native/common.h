#ifndef PYSDL3_COMMON_H
#define PYSDL3_COMMON_H

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <SDL3/SDL.h>

extern PyObject *SdlError;

/* The generated bindings use post-3.8 C APIs; shim them so requires-python >=3.8 holds. */
#if PY_VERSION_HEX < 0x030A00F0
static inline PyObject *
Py_NewRef(PyObject *obj)
{
    Py_INCREF(obj);
    return obj;
}
#endif

#if PY_VERSION_HEX < 0x030D0000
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

/* Bumped whenever SDL bulk-destroys handles (quit/quit_subsystem). Objects keep the
   generation they were created in and stop calling into SDL once it no longer matches. */
extern unsigned long sdl_generation;

PyObject *sdl_raise_error(void);   /* sets SdlError from SDL_GetError(), returns NULL */
PyObject *sdl_check(int ok);       /* returns Py_None (new ref) if ok, else sdl_raise_error() */

int sdl_init_module(PyObject *m);
int sdl_events_module(PyObject *m);
int sdl_video_module(PyObject *m);
int sdl_render_module(PyObject *m);
int sdl_audio_module(PyObject *m);
int sdl_joystick_module(PyObject *m);

#endif
