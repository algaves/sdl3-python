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
        PyErr_SetString(st->SdlError, errbuf);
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
    return Py_BuildValue("(ii)", x, y);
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
    if (parse_int_pair(value, &x, &y) < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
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

static PyMethodDef Window_methods[] = {{"show", Window_show, METH_NOARGS, Window_show_doc},
                                       {"hide", Window_hide, METH_NOARGS, Window_hide_doc},
                                       {"close", Window_close, METH_NOARGS, Window_close_doc},
                                       {"destroy", Window_destroy, METH_NOARGS, Window_destroy_doc},
                                       {"__enter__", Window_enter, METH_NOARGS, Window_enter_doc},
                                       {"__exit__", Window_exit, METH_VARARGS, Window_exit_doc},
                                       {NULL, NULL, 0, NULL}};

static PyGetSetDef Window_getset[] = {
    {"title", Window_get_title, Window_set_title, Window_title_doc, NULL},
    {"size", Window_get_size, Window_set_size, Window_size_doc, NULL},
    {"position", Window_get_position, Window_set_position, Window_position_doc, NULL},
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
