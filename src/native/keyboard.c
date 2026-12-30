#define PY_SSIZE_T_CLEAN
#include "common.h"

PyDoc_STRVAR(get_keyboard_state_doc,
             "get_keyboard_state() -> set[int]\n\n"
             "Return the set of SDLK_* key codes for the keys currently held down.\n"
             "Call pump_events() first so the state reflects the latest input. Key codes\n"
             "match the values reported in key events (event.key).");

static PyObject *
sdl_py_get_keyboard_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    /* Collect pressed key codes into a plain C buffer under the lock; the
       Python set is built afterwards (allocations stay outside the lock). */
    int codes[SDL_SCANCODE_COUNT];
    int count = 0;
    const bool *state = NULL;
    PYSDL3_LOCK(st);
    int numkeys = 0;
    state = SDL_GetKeyboardState(&numkeys);
    if (state) {
        int limit = numkeys < SDL_SCANCODE_COUNT ? numkeys : SDL_SCANCODE_COUNT;
        for (int scancode = 0; scancode < limit; scancode++) {
            if (!state[scancode]) {
                continue;
            }
            SDL_Keycode key = SDL_GetKeyFromScancode((SDL_Scancode)scancode, SDL_KMOD_NONE, true);
            if (key == SDLK_UNKNOWN) {
                continue;
            }
            codes[count++] = (int)key;
        }
    }
    PYSDL3_UNLOCK(st);
    if (!state) {
        return pysdl3_raise(st, "SDL_GetKeyboardState failed");
    }
    PyObject *keys = PySet_New(NULL);
    if (!keys) {
        return NULL;
    }
    for (int i = 0; i < count; i++) {
        PyObject *item = PyLong_FromLong(codes[i]);
        if (!item || PySet_Add(keys, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(keys);
            return NULL;
        }
        Py_DECREF(item);
    }
    return keys;
}

static PyMethodDef keyboard_methods[] = {
    {"get_keyboard_state", sdl_py_get_keyboard_state, METH_NOARGS, get_keyboard_state_doc},
    {NULL, NULL, 0, NULL}};

int
sdl_keyboard_module(PyObject *m)
{
    return PyModule_AddFunctions(m, keyboard_methods);
}
