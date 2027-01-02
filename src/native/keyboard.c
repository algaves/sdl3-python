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

/* Range-check so that out-of-range values never wrap when narrowed to SDL types. */
static int
check_range(const char *what, long long value, long long max)
{
    if (value < 0 || value > max) {
        PyErr_Format(PyExc_ValueError, "%s must be in the range 0..%lld", what, max);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(get_mod_state_doc, "get_mod_state() -> int\n\n"
                                "Return the current modifier state as a mask of KMOD_* flags.");

static PyObject *
sdl_py_get_mod_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_Keymod mod = SDL_GetModState();
    PYSDL3_UNLOCK(st);
    return PyLong_FromLong(mod);
}

PyDoc_STRVAR(set_mod_state_doc,
             "set_mod_state(modstate: int) -> None\n\n"
             "Set the modifier state reported by SDL to a mask of KMOD_* flags. This does\n"
             "not change the state of the physical keyboard.");

static PyObject *
sdl_py_set_mod_state(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"modstate", NULL};
    long long mod = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L:set_mod_state", kwlist, &mod) ||
        check_range("modstate", mod, SDL_MAX_UINT16) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_SetModState((SDL_Keymod)mod);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(get_key_name_doc,
             "get_key_name(key: int) -> str\n\n"
             "Return the human-readable name of a K_* key code, or \"\" if it has none.");

static PyObject *
sdl_py_get_key_name(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"key", NULL};
    long long key = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L:get_key_name", kwlist, &key) ||
        check_range("key", key, SDL_MAX_UINT32) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    /* SDL may return a shared buffer: copy it before unlocking. */
    char name[128];
    PYSDL3_LOCK(st);
    SDL_strlcpy(name, SDL_GetKeyName((SDL_Keycode)key), sizeof name);
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(get_scancode_name_doc,
             "get_scancode_name(scancode: int) -> str\n\n"
             "Return the human-readable name of a SCANCODE_* value, or \"\" if it has none.");

static PyObject *
sdl_py_get_scancode_name(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"scancode", NULL};
    long long scancode = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L:get_scancode_name", kwlist, &scancode) ||
        check_range("scancode", scancode, SDL_SCANCODE_COUNT - 1) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char name[128];
    PYSDL3_LOCK(st);
    SDL_strlcpy(name, SDL_GetScancodeName((SDL_Scancode)scancode), sizeof name);
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(get_key_from_scancode_doc,
             "get_key_from_scancode(scancode: int, modstate: int = KMOD_NONE,"
             " key_event: bool = False) -> int\n\n"
             "Return the K_* key code that the current layout produces for a SCANCODE_*\n"
             "value with the given KMOD_* modifiers. Pass key_event=True to get the code\n"
             "that key events report in event.key; SDL then ignores the modifiers.");

static PyObject *
sdl_py_get_key_from_scancode(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"scancode", "modstate", "key_event", NULL};
    long long scancode = 0;
    long long mod = SDL_KMOD_NONE;
    int key_event = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L|Lp:get_key_from_scancode", kwlist, &scancode,
                                     &mod, &key_event) ||
        check_range("scancode", scancode, SDL_SCANCODE_COUNT - 1) < 0 ||
        check_range("modstate", mod, SDL_MAX_UINT16) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_Keycode key =
        SDL_GetKeyFromScancode((SDL_Scancode)scancode, (SDL_Keymod)mod, key_event != 0);
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLong(key);
}

PyDoc_STRVAR(get_scancode_from_key_doc,
             "get_scancode_from_key(key: int) -> tuple[int, int]\n\n"
             "Return (scancode, modstate): the SCANCODE_* value and KMOD_* modifiers that\n"
             "produce a K_* key code in the current layout. The scancode is\n"
             "SCANCODE_UNKNOWN if no key produces it.");

static PyObject *
sdl_py_get_scancode_from_key(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"key", NULL};
    long long key = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L:get_scancode_from_key", kwlist, &key) ||
        check_range("key", key, SDL_MAX_UINT32) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_Keymod mod = SDL_KMOD_NONE;
    PYSDL3_LOCK(st);
    SDL_Scancode scancode = SDL_GetScancodeFromKey((SDL_Keycode)key, &mod);
    PYSDL3_UNLOCK(st);
    return Py_BuildValue("(ii)", (int)scancode, (int)mod);
}

static PyObject *
raise_window_error(const char *errmsg, int errkind)
{
    PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
    return NULL;
}

/* Shared body of start_text_input() and stop_text_input(). */
static PyObject *
call_window_function(PyObject *self, PyObject *args, PyObject *kwds, const char *format,
                     bool(SDLCALL *function)(SDL_Window *))
{
    static char *kwlist[] = {"window", NULL};
    PyObject *window = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, format, kwlist, &window)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, window, &errmsg, &errkind);
    if (win) {
        ok = function(win);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!win) {
        return raise_window_error(errmsg, errkind);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(start_text_input_doc,
             "start_text_input(window: Window) -> None\n\n"
             "Start accepting Unicode text input in a window. This may show an on-screen\n"
             "keyboard or activate an input method. Call from the main thread.");

static PyObject *
sdl_py_start_text_input(PyObject *self, PyObject *args, PyObject *kwds)
{
    return call_window_function(self, args, kwds, "O:start_text_input", SDL_StartTextInput);
}

PyDoc_STRVAR(stop_text_input_doc, "stop_text_input(window: Window) -> None\n\n"
                                  "Stop accepting Unicode text input in a window. Call from the\n"
                                  "main thread.");

static PyObject *
sdl_py_stop_text_input(PyObject *self, PyObject *args, PyObject *kwds)
{
    return call_window_function(self, args, kwds, "O:stop_text_input", SDL_StopTextInput);
}

PyDoc_STRVAR(text_input_active_doc, "text_input_active(window: Window) -> bool\n\n"
                                    "Return whether text input is enabled for a window.");

static PyObject *
sdl_py_text_input_active(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", NULL};
    PyObject *window = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:text_input_active", kwlist, &window)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool active = false;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    PYSDL3_LOCK(st);
    SDL_Window *win = pysdl3_window_ptr(st, window, &errmsg, &errkind);
    if (win) {
        active = SDL_TextInputActive(win);
    }
    PYSDL3_UNLOCK(st);
    if (!win) {
        return raise_window_error(errmsg, errkind);
    }
    return PyBool_FromLong(active);
}

static int
parse_rect(PyObject *obj, SDL_Rect *rect)
{
    PyObject *seq = PySequence_Fast(obj, "rect must be a sequence of 4 ints or None");
    if (!seq) {
        return -1;
    }
    if (PySequence_Fast_GET_SIZE(seq) != 4) {
        Py_DECREF(seq);
        PyErr_SetString(PyExc_ValueError, "rect must have exactly 4 values");
        return -1;
    }
    int *fields[] = {&rect->x, &rect->y, &rect->w, &rect->h};
    for (int i = 0; i < 4; i++) {
        long value = PyLong_AsLong(PySequence_Fast_GET_ITEM(seq, i));
        if (value == -1 && PyErr_Occurred()) {
            Py_DECREF(seq);
            return -1;
        }
        if (value < SDL_MIN_SINT32 || value > SDL_MAX_SINT32) {
            Py_DECREF(seq);
            PyErr_SetString(PyExc_OverflowError, "integer out of range");
            return -1;
        }
        *fields[i] = (int)value;
    }
    Py_DECREF(seq);
    return 0;
}

PyDoc_STRVAR(set_text_input_area_doc,
             "set_text_input_area(window: Window, rect: Sequence[int] | None, cursor: int = 0)"
             " -> None\n\n"
             "Tell the input method where text is being typed: rect is (x, y, w, h) in\n"
             "window coordinates, or None to clear it, and cursor is the cursor offset\n"
             "relative to x. Call from the main thread.");

static PyObject *
sdl_py_set_text_input_area(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", "rect", "cursor", NULL};
    PyObject *window = NULL;
    PyObject *rect_obj = NULL;
    int cursor = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO|i:set_text_input_area", kwlist, &window,
                                     &rect_obj, &cursor)) {
        return NULL;
    }
    SDL_Rect rect = {0, 0, 0, 0};
    const bool clear = rect_obj == Py_None;
    if (!clear && parse_rect(rect_obj, &rect) < 0) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, window, &errmsg, &errkind);
    if (win) {
        ok = SDL_SetTextInputArea(win, clear ? NULL : &rect, cursor);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!win) {
        return raise_window_error(errmsg, errkind);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

/* clang-format off */
#define KEYWORD_METHOD(name)                                                                       \
    {#name, (PyCFunction)(void (*)(void))sdl_py_##name, METH_VARARGS | METH_KEYWORDS, name##_doc}
/* clang-format on */

static PyMethodDef keyboard_methods[] = {
    {"get_keyboard_state", sdl_py_get_keyboard_state, METH_NOARGS, get_keyboard_state_doc},
    {"get_mod_state", sdl_py_get_mod_state, METH_NOARGS, get_mod_state_doc},
    KEYWORD_METHOD(set_mod_state),
    KEYWORD_METHOD(get_key_name),
    KEYWORD_METHOD(get_scancode_name),
    KEYWORD_METHOD(get_key_from_scancode),
    KEYWORD_METHOD(get_scancode_from_key),
    KEYWORD_METHOD(start_text_input),
    KEYWORD_METHOD(stop_text_input),
    KEYWORD_METHOD(text_input_active),
    KEYWORD_METHOD(set_text_input_area),
    {NULL, NULL, 0, NULL}};

int
sdl_keyboard_module(PyObject *m)
{
    return PyModule_AddFunctions(m, keyboard_methods);
}
