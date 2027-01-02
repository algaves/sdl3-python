#define PY_SSIZE_T_CLEAN
#include "common.h"

static PyObject *
ui_message_box(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"flags", "title", "message", "window", NULL};
    unsigned int flags = 0;
    const char *title = NULL;
    const char *message = NULL;
    PyObject *window_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "Iss|O:ui_message_box", kwlist, &flags, &title,
                                     &message, &window_obj)) {
        return NULL;
    }
#if defined(PYSDL3_OS_EMSCRIPTEN)
    /* SDL's message box sleeps with Asyncify, which Pyodide is built without. */
    PyErr_SetString(PyExc_NotImplementedError, "Message boxes are not supported on Emscripten");
    return NULL;
#endif
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_Window *win = NULL;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (window_obj != Py_None) {
        win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
        if (!win) {
            PYSDL3_UNLOCK(st);
            PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError,
                            errmsg);
            return NULL;
        }
    }
    ok = SDL_ShowSimpleMessageBox((SDL_MessageBoxFlags)flags, title, message, win);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
ui_tray_supported(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
#if defined(PYSDL3_OS_EMSCRIPTEN) || defined(PYSDL3_OS_ANDROID)
    Py_RETURN_FALSE;
#else
    Py_RETURN_TRUE;
#endif
}

static PyMethodDef ui_module_methods[] = {
    {"ui_message_box", (PyCFunction)(void (*)(void))ui_message_box, METH_VARARGS | METH_KEYWORDS,
     "ui_message_box(flags, title, message, window=None) -> None\n\n"
     "Show a simple modal message box."},
    {"ui_tray_supported", ui_tray_supported, METH_NOARGS,
     "ui_tray_supported() -> bool\n\nReturn True if system tray APIs are supported on this "
     "platform."},
    {NULL, NULL, 0, NULL}};

int
sdl_ui_module(PyObject *m)
{
    if (PyModule_AddFunctions(m, ui_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "MESSAGEBOX_ERROR", SDL_MESSAGEBOX_ERROR) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_WARNING", SDL_MESSAGEBOX_WARNING) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_INFORMATION", SDL_MESSAGEBOX_INFORMATION) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT",
                                SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT",
                                SDL_MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT) < 0) {
        return -1;
    }
    return 0;
}
