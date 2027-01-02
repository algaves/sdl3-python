#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>

/* Validates obj as an open Window. Must be called with st->lock held; on
   failure sets *errmsg to a static message (raise after unlocking). Shared
   with render.c. */
SDL_Window *
pysdl3_window_ptr(ModuleState *st, PyObject *obj, const char **errmsg, int *errkind)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_window)) {
        *errmsg = "expected a Window";
        *errkind = PYSDL3_ERR_TYPE;
        return NULL;
    }
    WindowObject *w = (WindowObject *)obj;
    if (w->gen != st->generation) {
        w->win = NULL; /* destroyed by quit() */
    }
    if (!w->win) {
        *errmsg = "Window is closed";
        *errkind = PYSDL3_ERR_VALUE;
        return NULL;
    }
    return w->win;
}

static int
parse_int_pair(PyObject *obj, int *a, int *b)
{
    PyObject *seq = PySequence_Fast(obj, "expected a sequence of 2 ints");
    if (!seq) {
        return -1;
    }
    if (PySequence_Fast_GET_SIZE(seq) != 2) {
        Py_DECREF(seq);
        PyErr_SetString(PyExc_ValueError, "expected exactly 2 values");
        return -1;
    }
    long x = PyLong_AsLong(PySequence_Fast_GET_ITEM(seq, 0));
    long y = PyLong_AsLong(PySequence_Fast_GET_ITEM(seq, 1));
    Py_DECREF(seq);
    if ((x == -1 && PyErr_Occurred()) || (y == -1 && PyErr_Occurred())) {
        return -1;
    }
    if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX) {
        PyErr_SetString(PyExc_OverflowError, "integer out of range");
        return -1;
    }
    *a = (int)x;
    *b = (int)y;
    return 0;
}

/* Must be called with st->lock held. */
static void
window_close_locked(WindowObject *self, ModuleState *st)
{
    if (self->win && self->gen == st->generation) {
        pysdl3_gpu_window_closing(st, self->win);
        SDL_DestroyWindow(self->win);
    }
    self->win = NULL;
    self->gen = 0;
}

static PyObject *
Window_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    WindowObject *self = (WindowObject *)type->tp_alloc(type, 0);
    if (self) {
        self->win = NULL;
    }
    return (PyObject *)self;
}

static int
Window_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"title", "width", "height", "flags", NULL};
    const char *title;
    int w, h;
    unsigned long long flags = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sii|K:Window", kwlist, &title, &w, &h, &flags)) {
        return -1;
    }
    WindowObject *self = (WindowObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    window_close_locked(self, st);
    self->win = SDL_CreateWindow(title, w, h, (SDL_WindowFlags)flags);
    if (!self->win) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else {
        self->gen = st->generation;
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
Window_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        window_close_locked((WindowObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Window_show_doc, "show() -> None\n\nShow the window.");

static PyObject *
Window_show(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else {
        ok = SDL_ShowWindow(self->win);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Window_hide_doc, "hide() -> None\n\nHide the window.");

static PyObject *
Window_hide(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else {
        ok = SDL_HideWindow(self->win);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Window_destroy_doc, "destroy() -> None\n\nDestroy the window.");

static PyObject *
Window_destroy(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    window_close_locked((WindowObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Window_close_doc, "close() -> None\n\nDestroy the window (alias for destroy()).");

static PyObject *
Window_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Window_destroy(self_obj, NULL);
}

PyDoc_STRVAR(Window_enter_doc,
             "__enter__() -> Window\n\nReturn self for use as a context manager.");

static PyObject *
Window_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok;
    PYSDL3_LOCK(st);
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    ok = self->win != NULL;
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Window_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the window on context exit.");

static PyObject *
Window_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Window_destroy(self_obj, NULL);
}

PyDoc_STRVAR(Window_title_doc, "Window title.");

static PyObject *
Window_get_title(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char title[256];
    bool ok = true;
    PYSDL3_LOCK(st);
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
    } else {
        const char *raw = SDL_GetWindowTitle(self->win);
        snprintf(title, sizeof title, "%s", raw ? raw : "");
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return PyUnicode_FromString(title);
}

static int
Window_set_title(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete title");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    const char *title = PyUnicode_AsUTF8(value);
    if (!title) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else {
        ok = SDL_SetWindowTitle(self->win, title);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_size_doc, "Window (width, height) in screen coordinates.");

static PyObject *
Window_get_size(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int w = 0, h = 0;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else if (!SDL_GetWindowSize(self->win, &w, &h)) {
        ok = false;
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, errbuf);
        return NULL;
    }
    return Py_BuildValue("(ii)", w, h);
}

static int
Window_set_size(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete size");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    int w, h;
    if (parse_int_pair(value, &w, &h) < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else {
        ok = SDL_SetWindowSize(self->win, w, h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_position_doc, "Window (x, y) position in screen coordinates.");

static PyObject *
Window_get_position(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int x = 0, y = 0;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else if (!SDL_GetWindowPosition(self->win, &x, &y)) {
        ok = false;
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, errbuf);
        return NULL;
    }
    return pysdl3_build_point(x, y);
}

static int
Window_set_position(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete position");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    int x, y;
    static const char *const names[] = {"x", "y"};
    PyObject *pair = pysdl3_parse_fields(value, names, 2, 2, "position");
    if (!pair) {
        return -1;
    }
    int parsed = parse_int_pair(pair, &x, &y);
    Py_DECREF(pair);
    if (parsed < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
        snprintf(errbuf, sizeof errbuf, "Window is closed");
    } else {
        ok = SDL_SetWindowPosition(self->win, x, y);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_id_doc, "SDL window ID (read-only).");

static PyObject *
Window_get_id(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    unsigned long id = 0;
    bool ok = true;
    PYSDL3_LOCK(st);
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
    } else {
        id = (unsigned long)SDL_GetWindowID(self->win);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return PyLong_FromUnsignedLong(id);
}

PyDoc_STRVAR(Window_flags_doc, "SDL window flags (read-only).");

static PyObject *
Window_get_flags(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    unsigned long long flags = 0;
    bool ok = true;
    PYSDL3_LOCK(st);
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (!self->win) {
        ok = false;
    } else {
        flags = (unsigned long long)SDL_GetWindowFlags(self->win);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return PyLong_FromUnsignedLongLong(flags);
}

/* Raise for an error captured by the helpers below: errmsg is the static
   message from pysdl3_window_ptr (if any), errbuf the SDL error. */
static void
window_raise(ModuleState *st, const char *errmsg, int errkind, const char *errbuf)
{
    if (errmsg) {
        PyErr_SetString(errkind == PYSDL3_ERR_TYPE ? PyExc_TypeError : PyExc_ValueError, errmsg);
    } else {
        pysdl3_raise(st, errbuf);
    }
}

/* Closures shared by the on/off window properties. */
typedef struct {
    const char *name;
    bool (*get)(SDL_Window *);
    bool(SDLCALL *set)(SDL_Window *, bool);
} WindowBoolProp;

static bool
get_fullscreen(SDL_Window *win)
{
    return (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0;
}

static bool
get_resizable(SDL_Window *win)
{
    return (SDL_GetWindowFlags(win) & SDL_WINDOW_RESIZABLE) != 0;
}

static bool
get_bordered(SDL_Window *win)
{
    return (SDL_GetWindowFlags(win) & SDL_WINDOW_BORDERLESS) == 0;
}

static bool
get_mouse_grab(SDL_Window *win)
{
    return SDL_GetWindowMouseGrab(win);
}

static bool
get_keyboard_grab(SDL_Window *win)
{
    return SDL_GetWindowKeyboardGrab(win);
}

static WindowBoolProp prop_fullscreen = {"fullscreen", get_fullscreen, SDL_SetWindowFullscreen};
static WindowBoolProp prop_resizable = {"resizable", get_resizable, SDL_SetWindowResizable};
static WindowBoolProp prop_bordered = {"bordered", get_bordered, SDL_SetWindowBordered};
static WindowBoolProp prop_mouse_grab = {"mouse_grab", get_mouse_grab, SDL_SetWindowMouseGrab};
static WindowBoolProp prop_keyboard_grab = {"keyboard_grab", get_keyboard_grab,
                                            SDL_SetWindowKeyboardGrab};

static PyObject *
Window_get_bool(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const WindowBoolProp *prop = (const WindowBoolProp *)closure;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    bool value = false;
    PYSDL3_LOCK(st);
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        value = prop->get(win);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        window_raise(st, errmsg, errkind, "");
        return NULL;
    }
    return PyBool_FromLong(value);
}

static int
Window_set_bool(PyObject *self_obj, PyObject *value, void *closure)
{
    const WindowBoolProp *prop = (const WindowBoolProp *)closure;
    if (!value) {
        PyErr_Format(PyExc_AttributeError, "cannot delete %s", prop->name);
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    int on = PyObject_IsTrue(value);
    if (on < 0) {
        return -1;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        ok = prop->set(win, on != 0);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        window_raise(st, errmsg, errkind, errbuf);
        return -1;
    }
    return 0;
}

/* Closures shared by minimum_size and maximum_size. */
typedef struct {
    const char *name;
    bool(SDLCALL *get)(SDL_Window *, int *, int *);
    bool(SDLCALL *set)(SDL_Window *, int, int);
} WindowLimitProp;

static WindowLimitProp prop_minimum_size = {"minimum_size", SDL_GetWindowMinimumSize,
                                            SDL_SetWindowMinimumSize};
static WindowLimitProp prop_maximum_size = {"maximum_size", SDL_GetWindowMaximumSize,
                                            SDL_SetWindowMaximumSize};

static PyObject *
Window_get_limit(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const WindowLimitProp *prop = (const WindowLimitProp *)closure;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    int w = 0, h = 0;
    bool ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        ok = prop->get(win, &w, &h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        window_raise(st, errmsg, errkind, errbuf);
        return NULL;
    }
    return Py_BuildValue("(ii)", w, h);
}

static int
Window_set_limit(PyObject *self_obj, PyObject *value, void *closure)
{
    const WindowLimitProp *prop = (const WindowLimitProp *)closure;
    if (!value) {
        PyErr_Format(PyExc_AttributeError, "cannot delete %s", prop->name);
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    int w, h;
    if (parse_int_pair(value, &w, &h) < 0) {
        return -1;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        ok = prop->set(win, w, h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        window_raise(st, errmsg, errkind, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_opacity_doc,
             "Window opacity from 0.0 (transparent) to 1.0 (opaque).\n\n"
             "Out-of-range values are clamped. Assignment raises SdlError where\n"
             "the video driver does not support opacity.");

static PyObject *
Window_get_opacity(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    float opacity = -1.0f;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        opacity = SDL_GetWindowOpacity(win);
        if (opacity < 0.0f) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (opacity < 0.0f) {
        window_raise(st, errmsg, errkind, errbuf);
        return NULL;
    }
    return PyFloat_FromDouble(opacity);
}

static int
Window_set_opacity(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete opacity");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    double opacity = PyFloat_AsDouble(value);
    if (opacity == -1.0 && PyErr_Occurred()) {
        return -1;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        ok = SDL_SetWindowOpacity(win, (float)opacity);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        window_raise(st, errmsg, errkind, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_set_icon_doc,
             "set_icon(surface: Surface) -> None\n\n"
             "Set the window icon. SDL copies the pixels, so the surface may be closed\n"
             "afterwards. Raises SdlError where the video driver does not support icons.");

static PyObject *
Window_set_icon(PyObject *self_obj, PyObject *surface)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    if (!PyObject_TypeCheck(surface, (PyTypeObject *)st->t_surface)) {
        PyErr_SetString(PyExc_TypeError, "expected a Surface");
        return NULL;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, self_obj, &errmsg, &errkind);
    if (win) {
        SDL_Surface *icon = pysdl3_surface_ptr(st, surface, &errmsg);
        if (icon) {
            ok = SDL_SetWindowIcon(win, icon);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        window_raise(st, errmsg, errkind, errbuf);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyMethodDef Window_methods[] = {{"show", Window_show, METH_NOARGS, Window_show_doc},
                                       {"hide", Window_hide, METH_NOARGS, Window_hide_doc},
                                       {"close", Window_close, METH_NOARGS, Window_close_doc},
                                       {"destroy", Window_destroy, METH_NOARGS, Window_destroy_doc},
                                       {"set_icon", Window_set_icon, METH_O, Window_set_icon_doc},
                                       {"__enter__", Window_enter, METH_NOARGS, Window_enter_doc},
                                       {"__exit__", Window_exit, METH_VARARGS, Window_exit_doc},
                                       {NULL, NULL, 0, NULL}};

static PyGetSetDef Window_getset[] = {
    {"title", Window_get_title, Window_set_title, Window_title_doc, NULL},
    {"size", Window_get_size, Window_set_size, Window_size_doc, NULL},
    {"position", Window_get_position, Window_set_position, Window_position_doc, NULL},
    {"minimum_size", Window_get_limit, Window_set_limit,
     "Minimum (width, height) of the client area; 0 means no limit.", &prop_minimum_size},
    {"maximum_size", Window_get_limit, Window_set_limit,
     "Maximum (width, height) of the client area; 0 means no limit.", &prop_maximum_size},
    {"opacity", Window_get_opacity, Window_set_opacity, Window_opacity_doc, NULL},
    {"fullscreen", Window_get_bool, Window_set_bool,
     "Whether the window is fullscreen. The change may be asynchronous, and on a\n"
     "hidden window it takes effect when the window is shown.",
     &prop_fullscreen},
    {"resizable", Window_get_bool, Window_set_bool, "Whether the user can resize the window.",
     &prop_resizable},
    {"bordered", Window_get_bool, Window_set_bool, "Whether the window has decorations.",
     &prop_bordered},
    {"mouse_grab", Window_get_bool, Window_set_bool,
     "Confine the mouse to the window. Reads True only while the grab is in\n"
     "effect, which requires input focus.",
     &prop_mouse_grab},
    {"keyboard_grab", Window_get_bool, Window_set_bool,
     "Capture system keyboard shortcuts. Reads True only while the grab is in\n"
     "effect, which requires input focus.",
     &prop_keyboard_grab},
    {"id", Window_get_id, NULL, Window_id_doc, NULL},
    {"flags", Window_get_flags, NULL, Window_flags_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Window_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char title[256];
    int w = 0, h = 0;
    bool open = false;
    PYSDL3_LOCK(st);
    WindowObject *self = (WindowObject *)self_obj;
    if (self->gen != st->generation) {
        self->win = NULL;
    }
    if (self->win) {
        const char *raw = SDL_GetWindowTitle(self->win);
        snprintf(title, sizeof title, "%s", raw ? raw : "");
        SDL_GetWindowSize(self->win, &w, &h);
        open = true;
    }
    PYSDL3_UNLOCK(st);
    if (!open) {
        return PyUnicode_FromString("<Window closed>");
    }
    PyObject *title_obj = PyUnicode_FromString(title);
    if (!title_obj) {
        return NULL;
    }
    PyObject *result = PyUnicode_FromFormat("<Window title=%R size=(%d, %d)>", title_obj, w, h);
    Py_DECREF(title_obj);
    return result;
}

static PyType_Slot Window_slots[] = {
    {Py_tp_doc, (void *)"Window(title: str, width: int, height: int, flags: int = 0)\n\n"
                        "An SDL3 window. Supports the context manager protocol, which destroys the "
                        "window on exit."},
    {Py_tp_new, Window_new},
    {Py_tp_init, Window_init},
    {Py_tp_dealloc, Window_dealloc},
    {Py_tp_repr, Window_repr},
    {Py_tp_methods, Window_methods},
    {Py_tp_getset, Window_getset},
    {0, NULL},
};

static PyType_Spec Window_spec = {
    "sdl3.Window", sizeof(WindowObject), 0, Py_TPFLAGS_DEFAULT, Window_slots,
};

/* ------------------------------------------------------------------------
 * Displays
 * ------------------------------------------------------------------------ */

static int
parse_display_id(PyObject *arg, SDL_DisplayID *out)
{
    unsigned long id = PyLong_AsUnsignedLong(arg);
    if (id == (unsigned long)-1 && PyErr_Occurred()) {
        return -1;
    }
    if ((unsigned long long)id > UINT32_MAX) {
        PyErr_SetString(PyExc_OverflowError, "display ID out of range");
        return -1;
    }
    *out = (SDL_DisplayID)id;
    return 0;
}

static PyObject *
display_mode_new(ModuleState *st, const SDL_DisplayMode *mode)
{
    return PyObject_CallFunction(st->t_display_mode, "IIiiffii", (unsigned int)mode->displayID,
                                 (unsigned int)mode->format, mode->w, mode->h,
                                 (double)mode->pixel_density, (double)mode->refresh_rate,
                                 mode->refresh_rate_numerator, mode->refresh_rate_denominator);
}

PyDoc_STRVAR(get_displays_doc,
             "get_displays() -> list[int]\n\nReturn the instance IDs of connected displays.");

static PyObject *
get_displays(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    SDL_DisplayID *ids;
    int count = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ids = SDL_GetDisplays(&count);
    if (!ids) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ids) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *list = PyList_New(count);
    for (int i = 0; list && i < count; i++) {
        PyObject *item = PyLong_FromUnsignedLong(ids[i]);
        if (!item) {
            Py_CLEAR(list);
            break;
        }
        PyList_SET_ITEM(list, i, item);
    }
    SDL_free(ids);
    return list;
}

PyDoc_STRVAR(get_primary_display_doc,
             "get_primary_display() -> int\n\nReturn the instance ID of the primary display.");

static PyObject *
get_primary_display(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    SDL_DisplayID id;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    id = SDL_GetPrimaryDisplay();
    if (!id) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromUnsignedLong(id);
}

PyDoc_STRVAR(get_display_name_doc,
             "get_display_name(display_id: int) -> str\n\nReturn the name of a display.");

static PyObject *
get_display_name(PyObject *module, PyObject *arg)
{
    ModuleState *st = pysdl3_state_from_module(module);
    SDL_DisplayID id;
    if (!st || parse_display_id(arg, &id) < 0) {
        return NULL;
    }
    char *name = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    const char *raw = SDL_GetDisplayName(id);
    if (raw) {
        name = SDL_strdup(raw);
    }
    if (!name) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!name) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyUnicode_FromString(name);
    SDL_free(name);
    return result;
}

static PyObject *
display_rect(PyObject *module, PyObject *arg, bool(SDLCALL *query)(SDL_DisplayID, SDL_Rect *))
{
    ModuleState *st = pysdl3_state_from_module(module);
    SDL_DisplayID id;
    if (!st || parse_display_id(arg, &id) < 0) {
        return NULL;
    }
    SDL_Rect rect = {0, 0, 0, 0};
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = query(id, &rect);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return pysdl3_build_rect(&rect);
}

PyDoc_STRVAR(get_display_bounds_doc, "get_display_bounds(display_id: int) -> tuple\n\n"
                                     "Return the (x, y, w, h) desktop area of a display.");

static PyObject *
get_display_bounds(PyObject *module, PyObject *arg)
{
    return display_rect(module, arg, SDL_GetDisplayBounds);
}

PyDoc_STRVAR(get_display_usable_bounds_doc,
             "get_display_usable_bounds(display_id: int) -> tuple\n\n"
             "Return the (x, y, w, h) area of a display minus system bars and docks.");

static PyObject *
get_display_usable_bounds(PyObject *module, PyObject *arg)
{
    return display_rect(module, arg, SDL_GetDisplayUsableBounds);
}

PyDoc_STRVAR(get_display_content_scale_doc,
             "get_display_content_scale(display_id: int) -> float\n\n"
             "Return the content scale of a display (1.0 is unscaled).");

static PyObject *
get_display_content_scale(PyObject *module, PyObject *arg)
{
    ModuleState *st = pysdl3_state_from_module(module);
    SDL_DisplayID id;
    if (!st || parse_display_id(arg, &id) < 0) {
        return NULL;
    }
    float scale;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    scale = SDL_GetDisplayContentScale(id);
    if (scale == 0.0f) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (scale == 0.0f) {
        return pysdl3_raise(st, errbuf);
    }
    return PyFloat_FromDouble(scale);
}

PyDoc_STRVAR(get_current_display_mode_doc,
             "get_current_display_mode(display_id: int) -> DisplayMode\n\n"
             "Return the current mode of a display.");

static PyObject *
get_current_display_mode(PyObject *module, PyObject *arg)
{
    ModuleState *st = pysdl3_state_from_module(module);
    SDL_DisplayID id;
    if (!st || parse_display_id(arg, &id) < 0) {
        return NULL;
    }
    SDL_DisplayMode mode;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    const SDL_DisplayMode *current = SDL_GetCurrentDisplayMode(id);
    if (current) {
        mode = *current;
        ok = true;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return display_mode_new(st, &mode);
}

PyDoc_STRVAR(get_fullscreen_display_modes_doc,
             "get_fullscreen_display_modes(display_id: int) -> list[DisplayMode]\n\n"
             "Return the exclusive fullscreen modes of a display. The list may be empty.");

static PyObject *
get_fullscreen_display_modes(PyObject *module, PyObject *arg)
{
    ModuleState *st = pysdl3_state_from_module(module);
    SDL_DisplayID id;
    if (!st || parse_display_id(arg, &id) < 0) {
        return NULL;
    }
    SDL_DisplayMode **modes;
    int count = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    modes = SDL_GetFullscreenDisplayModes(id, &count);
    if (!modes) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!modes) {
        return pysdl3_raise(st, errbuf);
    }
    /* A single allocation holding copies of the modes, owned by us. */
    PyObject *list = PyList_New(count);
    for (int i = 0; list && i < count; i++) {
        PyObject *item = display_mode_new(st, modes[i]);
        if (!item) {
            Py_CLEAR(list);
            break;
        }
        PyList_SET_ITEM(list, i, item);
    }
    SDL_free((void *)modes);
    return list;
}

static PyMethodDef video_methods[] = {
    {"get_displays", get_displays, METH_NOARGS, get_displays_doc},
    {"get_primary_display", get_primary_display, METH_NOARGS, get_primary_display_doc},
    {"get_display_name", get_display_name, METH_O, get_display_name_doc},
    {"get_display_bounds", get_display_bounds, METH_O, get_display_bounds_doc},
    {"get_display_usable_bounds", get_display_usable_bounds, METH_O, get_display_usable_bounds_doc},
    {"get_display_content_scale", get_display_content_scale, METH_O, get_display_content_scale_doc},
    {"get_current_display_mode", get_current_display_mode, METH_O, get_current_display_mode_doc},
    {"get_fullscreen_display_modes", get_fullscreen_display_modes, METH_O,
     get_fullscreen_display_modes_doc},
    {NULL, NULL, 0, NULL}};

/* DisplayMode is a plain read-only snapshot, so a namedtuple is enough. */
static PyObject *
make_display_mode_type(void)
{
    PyObject *collections = PyImport_ImportModule("collections");
    if (!collections) {
        return NULL;
    }
    PyObject *factory = PyObject_GetAttrString(collections, "namedtuple");
    Py_DECREF(collections);
    PyObject *args = Py_BuildValue("(ss)", "DisplayMode",
                                   "display_id format width height pixel_density refresh_rate "
                                   "refresh_rate_numerator refresh_rate_denominator");
    PyObject *kwargs = Py_BuildValue("{ss}", "module", "sdl3");
    PyObject *type = NULL;
    if (factory && args && kwargs) {
        type = PyObject_Call(factory, args, kwargs);
    }
    Py_XDECREF(factory);
    Py_XDECREF(args);
    Py_XDECREF(kwargs);
    return type;
}

static int
add_window_flag(PyObject *m, const char *name, SDL_WindowFlags flag)
{
    PyObject *val = PyLong_FromUnsignedLongLong((unsigned long long)flag);
    if (!val) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, val);
    Py_DECREF(val);
    return rc;
}

int
sdl_video_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_window = pysdl3_type_from_module(m, &Window_spec);
    if (!st->t_window) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Window", st->t_window) < 0) {
        return -1;
    }
    st->t_display_mode = make_display_mode_type();
    if (!st->t_display_mode || PyModule_AddObjectRef(m, "DisplayMode", st->t_display_mode) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, video_methods) < 0) {
        return -1;
    }
    struct {
        const char *name;
        SDL_WindowFlags flag;
    } flags[] = {
        {"WINDOW_FULLSCREEN", SDL_WINDOW_FULLSCREEN},
        {"WINDOW_OPENGL", SDL_WINDOW_OPENGL},
        {"WINDOW_HIDDEN", SDL_WINDOW_HIDDEN},
        {"WINDOW_BORDERLESS", SDL_WINDOW_BORDERLESS},
        {"WINDOW_RESIZABLE", SDL_WINDOW_RESIZABLE},
        {"WINDOW_MINIMIZED", SDL_WINDOW_MINIMIZED},
        {"WINDOW_MAXIMIZED", SDL_WINDOW_MAXIMIZED},
        {"WINDOW_ALWAYS_ON_TOP", SDL_WINDOW_ALWAYS_ON_TOP},
        {"WINDOW_VULKAN", SDL_WINDOW_VULKAN},
        {"WINDOW_METAL", SDL_WINDOW_METAL},
    };
    for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
        if (add_window_flag(m, flags[i].name, flags[i].flag) < 0) {
            return -1;
        }
    }
    return 0;
}
