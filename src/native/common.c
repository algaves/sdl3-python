#include "common.h"

PyObject *SdlError = NULL;
unsigned long sdl_generation = 1;

PyObject *
sdl_raise_error(void)
{
    const char *msg = SDL_GetError();
    PyErr_SetString(SdlError, msg ? msg : "");
    return NULL;
}

PyObject *
sdl_check(int ok)
{
    if (!ok) {
        return sdl_raise_error();
    }
    Py_RETURN_NONE;
}
