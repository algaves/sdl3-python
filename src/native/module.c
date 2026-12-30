#include "common.h"

static int
sdl3_exec(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->generation = 1;
    st->lock = PyThread_allocate_lock();
    if (!st->lock) {
        PyErr_NoMemory();
        return -1;
    }
    st->SdlError = PyErr_NewException("sdl3.SdlError", PyExc_RuntimeError, NULL);
    if (!st->SdlError) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "SdlError", st->SdlError) < 0) {
        return -1;
    }

    if (sdl_init_module(m) < 0 ||
        sdl_events_module(m) < 0 ||
        sdl_video_module(m) < 0 ||
        sdl_render_module(m) < 0 ||
        sdl_audio_module(m) < 0 ||
        sdl_joystick_module(m) < 0 ||
        sdl_keyboard_module(m) < 0 ||
        sdl_keycodes_module(m) < 0) {
        return -1;
    }
    return 0;
}

static int
sdl3_clear(PyObject *m)
{
    ModuleState *st = (ModuleState *)PyModule_GetState(m);
    if (!st) {
        return 0;
    }
    Py_CLEAR(st->SdlError);
    Py_CLEAR(st->t_window);
    Py_CLEAR(st->t_renderer);
    Py_CLEAR(st->t_event);
    Py_CLEAR(st->t_event_iterator);
    Py_CLEAR(st->t_audio_device);
    Py_CLEAR(st->t_joystick);
    Py_CLEAR(st->t_gamepad);
    Py_CLEAR(st->t_device_sequence);
    return 0;
}

static void
sdl3_free(void *m)
{
    ModuleState *st = (ModuleState *)PyModule_GetState((PyObject *)m);
    if (st && st->lock) {
        PyThread_free_lock(st->lock);
        st->lock = NULL;
    }
}

static struct PyModuleDef sdl3_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "sdl3._sdl3",
    .m_doc = "Thin, SDL3-faithful Python bindings.",
    .m_size = sizeof(ModuleState),
    .m_clear = sdl3_clear,
    .m_free = sdl3_free,
    .m_slots = (PyModuleDef_Slot[]){
#if PY_VERSION_HEX >= 0x030D0000
        {Py_mod_gil, Py_MOD_GIL_NOT_USED},
#endif
#if PY_VERSION_HEX >= 0x030C0000
        /* SDL is process-global: init/quit from several interpreters would
           conflict, so reject subinterpreters instead of corrupting state. */
        {Py_mod_multiple_interpreters, Py_MOD_MULTIPLE_INTERPRETERS_NOT_SUPPORTED},
#endif
        {Py_mod_exec, sdl3_exec},
        {0, NULL}
    },
};

PyMODINIT_FUNC
PyInit__sdl3(void)
{
    return PyModuleDef_Init(&sdl3_module);
}
