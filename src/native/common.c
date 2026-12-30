#include "common.h"
#include <stdio.h>

ModuleState *
pysdl3_state_from_module(PyObject *module)
{
    ModuleState *st = (ModuleState *)PyModule_GetState(module);
    if (!st) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
    }
    return st;
}

ModuleState *
pysdl3_state(PyObject *self)
{
    ModuleState *st = (ModuleState *)PyType_GetModuleState(Py_TYPE(self));
    if (!st) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
    }
    return st;
}

void
pysdl3_capture_error(char *buf, size_t size)
{
    const char *msg = SDL_GetError();
    if (!msg) {
        msg = "";
    }
    snprintf(buf, size, "%s", msg);
}

PyObject *
pysdl3_raise(ModuleState *st, const char *msg)
{
    PyErr_SetString(st->SdlError, msg ? msg : "");
    return NULL;
}

PyObject *
pysdl3_check_result(ModuleState *st, bool ok, const char *errbuf)
{
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}
