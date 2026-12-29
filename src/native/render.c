#define PY_SSIZE_T_CLEAN
#include "common.h"

/* Defined in video.c; returns NULL with an exception set if invalid/closed. */
extern SDL_Window *sdl_window_ptr(PyObject *obj);

typedef struct {
    PyObject_HEAD
    SDL_Renderer *ren;
    PyObject *window;
    unsigned long gen;
} RendererObject;

static PyTypeObject RendererType;

static SDL_Renderer *
renderer_get(RendererObject *self)
{
    if (self->gen != sdl_generation) {
        self->ren = NULL;
        Py_CLEAR(self->window);
    }
    if (!self->ren) {
        PyErr_SetString(PyExc_ValueError, "Renderer is destroyed");
        return NULL;
    }
    /* SDL_DestroyWindow also destroys its renderer, so clear ours first. */
    if (!self->window || !sdl_window_ptr(self->window)) {
        SDL_DestroyRenderer(self->ren);
        self->ren = NULL;
        Py_CLEAR(self->window);
        self->gen = 0;
        if (!PyErr_Occurred()) {
            PyErr_SetString(PyExc_ValueError, "Renderer is destroyed");
        }
        return NULL;
    }
    return self->ren;
}

static void
Renderer_close_impl(RendererObject *self)
{
    if (self->ren && self->gen == sdl_generation) {
        SDL_DestroyRenderer(self->ren);
    }
    self->ren = NULL;
    self->gen = 0;
    Py_CLEAR(self->window);
}

static PyObject *
Renderer_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    RendererObject *self = (RendererObject *)type->tp_alloc(type, 0);
    if (self) {
        self->ren = NULL;
        self->window = NULL;
    }
    return (PyObject *)self;
}

static int
Renderer_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", "name", NULL};
    PyObject *window_obj;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|z:Renderer", kwlist,
                                     &window_obj, &name)) {
        return -1;
    }
    SDL_Window *win = sdl_window_ptr(window_obj);
    if (!win) {
        return -1;
    }
    /* SDL3 destroys only the window's current renderer, so a second Renderer
       over the same window would leave the first one dangling after teardown. */
    if (SDL_GetRenderer(win)) {
        PyErr_SetString(SdlError, "Window already has a Renderer");
        return -1;
    }
    SDL_ClearError();
    SDL_Renderer *ren = SDL_CreateRenderer(win, name);
    if (!ren) {
        sdl_raise_error();
        return -1;
    }
    RendererObject *self = (RendererObject *)self_obj;
    Renderer_close_impl(self);
    self->ren = ren;
    self->gen = sdl_generation;
    self->window = Py_NewRef(window_obj);
    return 0;
}

static void
Renderer_dealloc(PyObject *self_obj)
{
    Renderer_close_impl((RendererObject *)self_obj);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

static int
parse_color(PyObject *args, PyObject *kwds,
            Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    static char *kwlist[] = {"r", "g", "b", "a", NULL};
    int ir, ig, ib, ia = 255;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "iii|i", kwlist,
                                     &ir, &ig, &ib, &ia)) {
        return -1;
    }
    if (ir < 0 || ir > 255 || ig < 0 || ig > 255 ||
        ib < 0 || ib > 255 || ia < 0 || ia > 255) {
        PyErr_SetString(PyExc_ValueError, "color components must be in range 0..255");
        return -1;
    }
    *r = (Uint8)ir;
    *g = (Uint8)ig;
    *b = (Uint8)ib;
    *a = (Uint8)ia;
    return 0;
}

static int
parse_frect(PyObject *args, PyObject *kwds, SDL_FRect *rect)
{
    static char *kwlist[] = {"x", "y", "w", "h", NULL};
    return PyArg_ParseTupleAndKeywords(args, kwds, "ffff", kwlist,
                                       &rect->x, &rect->y, &rect->w, &rect->h)
               ? 0 : -1;
}

PyDoc_STRVAR(Renderer_set_draw_color_doc,
    "set_draw_color(r: int, g: int, b: int, a: int = 255) -> None\n\n"
    "Set the color used for drawing operations (each component 0..255).");

static PyObject *
Renderer_set_draw_color(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    SDL_Renderer *ren = renderer_get((RendererObject *)self_obj);
    if (!ren) {
        return NULL;
    }
    Uint8 r, g, b, a;
    if (parse_color(args, kwds, &r, &g, &b, &a) < 0) {
        return NULL;
    }
    return sdl_check(SDL_SetRenderDrawColor(ren, r, g, b, a));
}

PyDoc_STRVAR(Renderer_clear_doc,
    "clear(r: int, g: int, b: int, a: int = 255) -> None\n\n"
    "Set the draw color and clear the current rendering target.");

static PyObject *
Renderer_clear(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    SDL_Renderer *ren = renderer_get((RendererObject *)self_obj);
    if (!ren) {
        return NULL;
    }
    Uint8 r, g, b, a;
    if (parse_color(args, kwds, &r, &g, &b, &a) < 0) {
        return NULL;
    }
    if (!SDL_SetRenderDrawColor(ren, r, g, b, a)) {
        return sdl_raise_error();
    }
    return sdl_check(SDL_RenderClear(ren));
}

PyDoc_STRVAR(Renderer_present_doc, "present() -> None\n\nUpdate the screen with rendered content.");

static PyObject *
Renderer_present(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    SDL_Renderer *ren = renderer_get((RendererObject *)self_obj);
    if (!ren) {
        return NULL;
    }
    return sdl_check(SDL_RenderPresent(ren));
}

PyDoc_STRVAR(Renderer_fill_rect_doc,
    "fill_rect(x: float, y: float, w: float, h: float) -> None\n\n"
    "Fill a rectangle on the current rendering target.");

static PyObject *
Renderer_fill_rect(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    SDL_Renderer *ren = renderer_get((RendererObject *)self_obj);
    if (!ren) {
        return NULL;
    }
    SDL_FRect rect;
    if (parse_frect(args, kwds, &rect) < 0) {
        return NULL;
    }
    return sdl_check(SDL_RenderFillRect(ren, &rect));
}

PyDoc_STRVAR(Renderer_draw_rect_doc,
    "draw_rect(x: float, y: float, w: float, h: float) -> None\n\n"
    "Draw an outlined rectangle on the current rendering target.");

static PyObject *
Renderer_draw_rect(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    SDL_Renderer *ren = renderer_get((RendererObject *)self_obj);
    if (!ren) {
        return NULL;
    }
    SDL_FRect rect;
    if (parse_frect(args, kwds, &rect) < 0) {
        return NULL;
    }
    /* SDL3 renamed SDL_RenderDrawRect to SDL_RenderRect. */
    return sdl_check(SDL_RenderRect(ren, &rect));
}

PyDoc_STRVAR(Renderer_destroy_doc, "destroy() -> None\n\nDestroy the renderer.");

static PyObject *
Renderer_destroy(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    Renderer_close_impl((RendererObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Renderer_close_doc, "close() -> None\n\nDestroy the renderer (alias for destroy()).");

static PyObject *
Renderer_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Renderer_destroy(self_obj, NULL);
}

PyDoc_STRVAR(Renderer_enter_doc, "__enter__() -> Renderer\n\nReturn self for use as a context manager.");

static PyObject *
Renderer_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (!renderer_get((RendererObject *)self_obj)) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Renderer_exit_doc, "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the renderer on context exit.");

static PyObject *
Renderer_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    Renderer_close_impl((RendererObject *)self_obj);
    Py_RETURN_NONE;
}

static PyMethodDef Renderer_methods[] = {
    {"set_draw_color", (PyCFunction)(void (*)(void))Renderer_set_draw_color, METH_VARARGS | METH_KEYWORDS, Renderer_set_draw_color_doc},
    {"clear", (PyCFunction)(void (*)(void))Renderer_clear, METH_VARARGS | METH_KEYWORDS, Renderer_clear_doc},
    {"present", Renderer_present, METH_NOARGS, Renderer_present_doc},
    {"fill_rect", (PyCFunction)(void (*)(void))Renderer_fill_rect, METH_VARARGS | METH_KEYWORDS, Renderer_fill_rect_doc},
    {"draw_rect", (PyCFunction)(void (*)(void))Renderer_draw_rect, METH_VARARGS | METH_KEYWORDS, Renderer_draw_rect_doc},
    {"destroy", Renderer_destroy, METH_NOARGS, Renderer_destroy_doc},
    {"close", Renderer_close, METH_NOARGS, Renderer_close_doc},
    {"__enter__", Renderer_enter, METH_NOARGS, Renderer_enter_doc},
    {"__exit__", Renderer_exit, METH_VARARGS, Renderer_exit_doc},
    {NULL, NULL, 0, NULL}
};

PyDoc_STRVAR(Renderer_doc,
    "Renderer(window: Window, name: str | None = None)\n\n"
    "An SDL3 2D renderer bound to a Window. Supports the context manager protocol.");

static PyTypeObject RendererType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.Renderer",
    .tp_doc = Renderer_doc,
    .tp_basicsize = sizeof(RendererObject),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = Renderer_new,
    .tp_init = (initproc)Renderer_init,
    .tp_dealloc = Renderer_dealloc,
    .tp_methods = Renderer_methods,
};

int
sdl_render_module(PyObject *m)
{
    if (PyType_Ready(&RendererType) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "Renderer", (PyObject *)&RendererType);
}
