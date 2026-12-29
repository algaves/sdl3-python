#include "common.h"

static struct PyModuleDef sdl3_module = {
    .m_base = PyModuleDef_HEAD_INIT,
    .m_name = "sdl3._sdl3",
    .m_doc = "Thin, SDL3-faithful Python bindings.",
    .m_size = -1
};

PyMODINIT_FUNC
PyInit__sdl3(void)
{
    PyObject *m = PyModule_Create(&sdl3_module);
    if (m == NULL) {
        return NULL;
    }

    SdlError = PyErr_NewException("sdl3.SdlError", PyExc_RuntimeError, NULL);
    if (SdlError == NULL) {
        Py_DECREF(m);
        return NULL;
    }
    Py_INCREF(SdlError);
    if (PyModule_AddObject(m, "SdlError", SdlError) < 0) {
        Py_DECREF(SdlError);
        Py_DECREF(m);
        return NULL;
    }

    if (sdl_init_module(m) < 0 ||
        sdl_events_module(m) < 0 ||
        sdl_video_module(m) < 0 ||
        sdl_render_module(m) < 0 ||
        sdl_audio_module(m) < 0 ||
        sdl_joystick_module(m) < 0) {
        Py_DECREF(m);
        return NULL;
    }
    return m;
}
