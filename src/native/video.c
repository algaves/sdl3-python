#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>

typedef struct {
    PyObject_HEAD
    SDL_Window *win;
    unsigned long gen;
} WindowObject;

static PyTypeObject WindowType;

static void Window_close_impl(WindowObject *self);

/* Shared with render.c; validates the object and returns a live SDL_Window*. */
SDL_Window *
sdl_window_ptr(PyObject *obj)
{
    if (!PyObject_TypeCheck(obj, &WindowType)) {
        PyErr_SetString(PyExc_TypeError, "expected a Window");
        return NULL;
    }
    WindowObject *self = (WindowObject *)obj;
    if (!self->win) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return self->win;
}

static SDL_Window *
window_get(WindowObject *self)
{
    if (self->gen != sdl_generation) {
        self->win = NULL;
    }
    if (!self->win) {
        PyErr_SetString(PyExc_ValueError, "Window is closed");
        return NULL;
    }
    return self->win;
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
    static char *kwlist[] = {"title", "width", "height", "flags", NULL};
    const char *title;
    int w, h;
    unsigned long long flags = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sii|K:Window", kwlist,
                                     &title, &w, &h, &flags)) {
        return -1;
    }
    WindowObject *self = (WindowObject *)self_obj;
    Window_close_impl(self);
    self->win = SDL_CreateWindow(title, w, h, (SDL_WindowFlags)flags);
    if (!self->win) {
        self->gen = 0;
        sdl_raise_error();
        return -1;
    }
    self->gen = sdl_generation;
    return 0;
}

static void
Window_dealloc(PyObject *self_obj)
{
    WindowObject *self = (WindowObject *)self_obj;
    if (self->win && self->gen == sdl_generation) {
        SDL_DestroyWindow(self->win);
    }
    Py_TYPE(self)->tp_free(self_obj);
}

static void
Window_close_impl(WindowObject *self)
{
    if (self->win && self->gen == sdl_generation) {
        SDL_DestroyWindow(self->win);
    }
    self->win = NULL;
    self->gen = 0;
}

PyDoc_STRVAR(Window_show_doc, "show() -> None\n\nShow the window.");

static PyObject *
Window_show(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    return sdl_check(SDL_ShowWindow(win));
}

PyDoc_STRVAR(Window_hide_doc, "hide() -> None\n\nHide the window.");

static PyObject *
Window_hide(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    return sdl_check(SDL_HideWindow(win));
}

PyDoc_STRVAR(Window_destroy_doc, "destroy() -> None\n\nDestroy the window.");

static PyObject *
Window_destroy(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    Window_close_impl((WindowObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Window_close_doc, "close() -> None\n\nDestroy the window (alias for destroy()).");

static PyObject *
Window_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Window_destroy(self_obj, NULL);
}

PyDoc_STRVAR(Window_enter_doc, "__enter__() -> Window\n\nReturn self for use as a context manager.");

static PyObject *
Window_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (!window_get((WindowObject *)self_obj)) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Window_exit_doc, "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the window on context exit.");

static PyObject *
Window_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    Window_close_impl((WindowObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Window_title_doc, "Window title.");

static PyObject *
Window_get_title(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    const char *title = SDL_GetWindowTitle(win);
    if (!title) {
        return sdl_raise_error();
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
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return -1;
    }
    const char *title = PyUnicode_AsUTF8(value);
    if (!title) {
        return -1;
    }
    if (!SDL_SetWindowTitle(win, title)) {
        sdl_raise_error();
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_size_doc, "Window (width, height) in screen coordinates.");

static PyObject *
Window_get_size(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    int w, h;
    if (!SDL_GetWindowSize(win, &w, &h)) {
        return sdl_raise_error();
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
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return -1;
    }
    int w, h;
    if (parse_int_pair(value, &w, &h) < 0) {
        return -1;
    }
    if (!SDL_SetWindowSize(win, w, h)) {
        sdl_raise_error();
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Window_position_doc, "Window (x, y) position in screen coordinates (read-only).");

static PyObject *
Window_get_position(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    int x, y;
    if (!SDL_GetWindowPosition(win, &x, &y)) {
        return sdl_raise_error();
    }
    return Py_BuildValue("(ii)", x, y);
}

PyDoc_STRVAR(Window_id_doc, "SDL window ID (read-only).");

static PyObject *
Window_get_id(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)SDL_GetWindowID(win));
}

PyDoc_STRVAR(Window_flags_doc, "SDL window flags (read-only).");

static PyObject *
Window_get_flags(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Window *win = window_get((WindowObject *)self_obj);
    if (!win) {
        return NULL;
    }
    return PyLong_FromUnsignedLongLong((unsigned long long)SDL_GetWindowFlags(win));
}

static PyMethodDef Window_methods[] = {
    {"show", Window_show, METH_NOARGS, Window_show_doc},
    {"hide", Window_hide, METH_NOARGS, Window_hide_doc},
    {"close", Window_close, METH_NOARGS, Window_close_doc},
    {"destroy", Window_destroy, METH_NOARGS, Window_destroy_doc},
    {"__enter__", Window_enter, METH_NOARGS, Window_enter_doc},
    {"__exit__", Window_exit, METH_VARARGS, Window_exit_doc},
    {NULL, NULL, 0, NULL}
};

static PyGetSetDef Window_getset[] = {
    {"title", Window_get_title, Window_set_title, Window_title_doc, NULL},
    {"size", Window_get_size, Window_set_size, Window_size_doc, NULL},
    {"position", Window_get_position, NULL, Window_position_doc, NULL},
    {"id", Window_get_id, NULL, Window_id_doc, NULL},
    {"flags", Window_get_flags, NULL, Window_flags_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}
};

PyDoc_STRVAR(Window_doc,
    "Window(title: str, width: int, height: int, flags: int = 0)\n\n"
    "An SDL3 window. Supports the context manager protocol, which destroys the "
    "window on exit.");

static PyTypeObject WindowType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.Window",
    .tp_doc = Window_doc,
    .tp_basicsize = sizeof(WindowObject),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = Window_new,
    .tp_init = (initproc)Window_init,
    .tp_dealloc = Window_dealloc,
    .tp_methods = Window_methods,
    .tp_getset = Window_getset,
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
    if (PyType_Ready(&WindowType) < 0) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Window", (PyObject *)&WindowType) < 0) {
        return -1;
    }
    struct { const char *name; SDL_WindowFlags flag; } flags[] = {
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
