#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Renderer *ren;
    PyObject *window;
    unsigned long gen;
} RendererObject;

/* Must be called with st->lock held. Validates the renderer and its window;
   on failure sets *errmsg (static message) and queues owned references into
   *to_unref (Py_XDECREF after unlocking). */
static SDL_Renderer *
renderer_state(RendererObject *self, ModuleState *st, const char **errmsg, PyObject **to_unref)
{
    *errmsg = NULL;
    *to_unref = NULL;
    if (self->gen != st->generation) {
        self->ren = NULL;
        self->gen = 0;
        if (self->window) {
            *to_unref = self->window;
            self->window = NULL;
        }
    }
    if (!self->ren || !self->window) {
        *errmsg = "Renderer is destroyed";
        return NULL;
    }
    /* SDL_DestroyWindow already destroys its renderer; do not call SDL_DestroyRenderer here. */
    if (!((WindowObject *)self->window)->win) {
        self->ren = NULL;
        self->gen = 0;
        if (self->window) {
            *to_unref = self->window;
            self->window = NULL;
        }
        *errmsg = "Renderer is destroyed";
        return NULL;
    }
    return self->ren;
}

SDL_Renderer *
pysdl3_renderer_valid(ModuleState *st, PyObject *obj)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_renderer)) {
        return NULL;
    }
    RendererObject *r = (RendererObject *)obj;
    if (!r->ren || !r->window || r->gen != st->generation) {
        return NULL;
    }
    if (!((WindowObject *)r->window)->win) {
        return NULL;
    }
    return r->ren;
}

/* Must be called with st->lock held. *to_unref receives owned references to
   release after unlocking. */
static void
renderer_close_locked(RendererObject *self, ModuleState *st, PyObject **to_unref)
{
    if (self->ren && self->gen == st->generation) {
        SDL_DestroyRenderer(self->ren);
    }
    self->ren = NULL;
    self->gen = 0;
    if (self->window) {
        *to_unref = self->window;
        self->window = NULL;
    }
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
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"window", "name", NULL};
    PyObject *window_obj;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|z:Renderer", kwlist, &window_obj, &name)) {
        return -1;
    }
    RendererObject *self = (RendererObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    const char *sdlmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Window *win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
    if (win) {
        /* SDL3 destroys only the window's current renderer, so a second
           Renderer over the same window would leave the first one dangling. */
        if (SDL_GetRenderer(win)) {
            sdlmsg = "Window already has a Renderer";
        } else {
            SDL_ClearError();
            SDL_Renderer *ren = SDL_CreateRenderer(win, name);
            if (!ren) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                result = -1;
            } else {
                renderer_close_locked(self, st, &to_unref);
                self->ren = ren;
                self->gen = st->generation;
                self->window = Py_NewRef(window_obj);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return -1;
    }
    if (sdlmsg) {
        PyErr_SetString(st->SdlError, sdlmsg);
        return -1;
    }
    if (result < 0) {
        PyErr_SetString(st->SdlError, errbuf);
    }
    return result;
}

static void
Renderer_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PyObject *to_unref = NULL;
        PYSDL3_LOCK(st);
        renderer_close_locked((RendererObject *)self_obj, st, &to_unref);
        PYSDL3_UNLOCK(st);
        Py_XDECREF(to_unref);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

static int
parse_color_values(long ir, long ig, long ib, long ia, Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    if (ir < 0 || ir > 255 || ig < 0 || ig > 255 || ib < 0 || ib > 255 || ia < 0 || ia > 255) {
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
parse_color(PyObject *args, PyObject *kwds, Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    static char *kwlist[] = {"r", "g", "b", "a", NULL};
    long ir, ig, ib, ia = 255;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "lll|l", kwlist, &ir, &ig, &ib, &ia)) {
        return -1;
    }
    return parse_color_values(ir, ig, ib, ia, r, g, b, a);
}

/* Accepts (r, g, b) or (r, g, b, a) sequences for the draw_color setter. */
static int
parse_color_sequence(PyObject *obj, Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    PyObject *seq = PySequence_Fast(obj, "draw_color must be a sequence of 3 or 4 ints");
    if (!seq) {
        return -1;
    }
    Py_ssize_t size = PySequence_Fast_GET_SIZE(seq);
    if (size != 3 && size != 4) {
        Py_DECREF(seq);
        PyErr_SetString(PyExc_ValueError, "draw_color must have 3 or 4 components");
        return -1;
    }
    long comps[4];
    for (Py_ssize_t i = 0; i < size; i++) {
        long v = PyLong_AsLong(PySequence_Fast_GET_ITEM(seq, i));
        if (v == -1 && PyErr_Occurred()) {
            Py_DECREF(seq);
            return -1;
        }
        comps[i] = v;
    }
    Py_DECREF(seq);
    return parse_color_values(comps[0], comps[1], comps[2], size == 4 ? comps[3] : 255, r, g, b, a);
}

PyDoc_STRVAR(Renderer_draw_color_doc,
             "Draw color as an (r, g, b, a) tuple. Assignment accepts a 3- or 4-component\n"
             "sequence (each component 0..255; alpha defaults to 255).");

static PyObject *
Renderer_get_draw_color(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Uint8 r = 0, g = 0, b = 0, a = 0;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren && !SDL_GetRenderDrawColor(ren, &r, &g, &b, &a)) {
        ok = false;
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return Py_BuildValue("(BBBB)", r, g, b, a);
}

static int
Renderer_set_draw_color_property(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete draw_color");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    Uint8 r, g, b, a;
    if (parse_color_sequence(value, &r, &g, &b, &a) < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        ok = SDL_SetRenderDrawColor(ren, r, g, b, a);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    if (!ok) {
        PyErr_SetString(st->SdlError, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Renderer_clear_doc,
             "clear(r=None, g=None, b=None, a=255) -> None\n\n"
             "Clear the current rendering target. With no arguments the current draw\n"
             "color is used; with color arguments the draw color is set first.");

static PyObject *
Renderer_clear(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Py_ssize_t nargs = args ? PyTuple_GET_SIZE(args) : 0;
    Py_ssize_t nkwds = (kwds && PyDict_Check(kwds)) ? PyDict_GET_SIZE(kwds) : 0;
    bool with_color = !(nargs == 0 && nkwds == 0);
    Uint8 r = 0, g = 0, b = 0, a = 255;
    if (with_color && parse_color(args, kwds, &r, &g, &b, &a) < 0) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        if (with_color) {
            if (!SDL_SetRenderDrawColor(ren, r, g, b, a)) {
                ok = false;
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        } else if (!SDL_GetRenderDrawColor(ren, &r, &g, &b, &a)) {
            ok = false;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
        if (ok && !SDL_RenderClear(ren)) {
            ok = false;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Renderer_present_doc, "present() -> None\n\nUpdate the screen with rendered content.");

static PyObject *
Renderer_present(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        ok = SDL_RenderPresent(ren);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static int
parse_frect(PyObject *args, PyObject *kwds, SDL_FRect *rect)
{
    static char *kwlist[] = {"x", "y", "w", "h", NULL};
    return PyArg_ParseTupleAndKeywords(args, kwds, "ffff", kwlist, &rect->x, &rect->y, &rect->w,
                                       &rect->h)
               ? 0
               : -1;
}

PyDoc_STRVAR(Renderer_fill_rect_doc, "fill_rect(x: float, y: float, w: float, h: float) -> None\n\n"
                                     "Fill a rectangle on the current rendering target.");

static PyObject *
Renderer_fill_rect(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_FRect rect;
    if (parse_frect(args, kwds, &rect) < 0) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        ok = SDL_RenderFillRect(ren, &rect);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Renderer_draw_rect_doc, "draw_rect(x: float, y: float, w: float, h: float) -> None\n\n"
                                     "Draw an outlined rectangle on the current rendering target.");

static PyObject *
Renderer_draw_rect(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_FRect rect;
    if (parse_frect(args, kwds, &rect) < 0) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        /* SDL3 renamed SDL_RenderDrawRect to SDL_RenderRect. */
        ok = SDL_RenderRect(ren, &rect);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Renderer_create_texture_from_surface_doc,
             "create_texture_from_surface(surface: Surface) -> Texture\n\n"
             "Create a texture copied from a Surface.");

static PyObject *
Renderer_create_texture_from_surface(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"surface", NULL};
    PyObject *surface_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:create_texture_from_surface", kwlist,
                                     &surface_obj)) {
        return NULL;
    }
    TextureObject *wrapped = pysdl3_texture_alloc(st);
    if (!wrapped) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    const char *surfmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        SDL_Surface *surf = pysdl3_surface_ptr(st, surface_obj, &surfmsg);
        if (surf) {
            SDL_ClearError();
            SDL_Texture *tex = SDL_CreateTextureFromSurface(ren, surf);
            if (!tex) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            } else {
                wrapped->tex = tex;
                wrapped->renderer = Py_NewRef(self_obj);
                wrapped->gen = st->generation;
                ok = true;
            }
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (surfmsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_TypeError, surfmsg);
        return NULL;
    }
    if (!ok) {
        Py_DECREF(wrapped);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

static int
parse_optional_float(PyObject *obj, double default_value, double *out)
{
    if (!obj || obj == Py_None) {
        *out = default_value;
        return 0;
    }
    *out = PyFloat_AsDouble(obj);
    return PyErr_Occurred() ? -1 : 0;
}

static int
parse_src_rect(PyObject *obj, SDL_FRect *dst)
{
    if (!obj || obj == Py_None) {
        return 0;
    }
    PyObject *seq = PySequence_Fast(obj, "src must be a sequence of 4 numbers");
    if (!seq) {
        return -1;
    }
    if (PySequence_Fast_GET_SIZE(seq) != 4) {
        Py_DECREF(seq);
        PyErr_SetString(PyExc_ValueError, "src must have 4 values (x, y, w, h)");
        return -1;
    }
    double vals[4];
    for (int i = 0; i < 4; i++) {
        vals[i] = PyFloat_AsDouble(PySequence_Fast_GET_ITEM(seq, i));
        if (vals[i] == -1.0 && PyErr_Occurred()) {
            Py_DECREF(seq);
            return -1;
        }
    }
    Py_DECREF(seq);
    dst->x = (float)vals[0];
    dst->y = (float)vals[1];
    dst->w = (float)vals[2];
    dst->h = (float)vals[3];
    return 0;
}

PyDoc_STRVAR(Renderer_draw_texture_doc,
             "draw_texture(texture, x=0.0, y=0.0, w=None, h=None, src=None) -> None\n\n"
             "Draw a texture at (x, y). By default the whole texture is drawn at its\n"
             "natural size; w/h scale the destination and src=(sx, sy, sw, sh) selects\n"
             "a source rectangle.");

static PyObject *
Renderer_draw_texture(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"texture", "x", "y", "w", "h", "src", NULL};
    PyObject *tex_obj;
    double x = 0.0, y = 0.0;
    PyObject *w_obj = Py_None, *h_obj = Py_None, *src_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|ddOOO:draw_texture", kwlist, &tex_obj, &x, &y,
                                     &w_obj, &h_obj, &src_obj)) {
        return NULL;
    }
    double w = 0.0, h = 0.0;
    if (parse_optional_float(w_obj, -1.0, &w) < 0 || parse_optional_float(h_obj, -1.0, &h) < 0) {
        return NULL;
    }
    SDL_FRect src = {0.0f, 0.0f, 0.0f, 0.0f};
    bool has_src = src_obj && src_obj != Py_None;
    if (parse_src_rect(src_obj, &src) < 0) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    const char *texmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        SDL_Texture *tex = pysdl3_texture_ptr(st, tex_obj, &texmsg);
        if (tex) {
            if (w < 0.0 || h < 0.0) {
                float tw = 0.0f, th = 0.0f;
                SDL_GetTextureSize(tex, &tw, &th);
                if (has_src) {
                    if (w < 0.0) {
                        w = src.w;
                    }
                    if (h < 0.0) {
                        h = src.h;
                    }
                } else {
                    if (w < 0.0) {
                        w = tw;
                    }
                    if (h < 0.0) {
                        h = th;
                    }
                }
            }
            SDL_FRect dst = {(float)x, (float)y, (float)w, (float)h};
            SDL_ClearError();
            ok = SDL_RenderTexture(ren, tex, has_src ? &src : NULL, &dst);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (texmsg) {
        PyErr_SetString(PyExc_TypeError, texmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Renderer_destroy_doc, "destroy() -> None\n\nDestroy the renderer.");

static PyObject *
Renderer_destroy(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    renderer_close_locked((RendererObject *)self_obj, st, &to_unref);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Renderer_close_doc, "close() -> None\n\nDestroy the renderer (alias for destroy()).");

static PyObject *
Renderer_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Renderer_destroy(self_obj, NULL);
}

PyDoc_STRVAR(Renderer_enter_doc,
             "__enter__() -> Renderer\n\nReturn self for use as a context manager.");

static PyObject *
Renderer_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (!ren) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Renderer_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the renderer on context exit.");

static PyObject *
Renderer_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Renderer_destroy(self_obj, NULL);
}

static PyMethodDef Renderer_methods[] = {
    {"clear", (PyCFunction)(void (*)(void))Renderer_clear, METH_VARARGS | METH_KEYWORDS,
     Renderer_clear_doc},
    {"present", Renderer_present, METH_NOARGS, Renderer_present_doc},
    {"fill_rect", (PyCFunction)(void (*)(void))Renderer_fill_rect, METH_VARARGS | METH_KEYWORDS,
     Renderer_fill_rect_doc},
    {"draw_rect", (PyCFunction)(void (*)(void))Renderer_draw_rect, METH_VARARGS | METH_KEYWORDS,
     Renderer_draw_rect_doc},
    {"create_texture_from_surface",
     (PyCFunction)(void (*)(void))Renderer_create_texture_from_surface,
     METH_VARARGS | METH_KEYWORDS, Renderer_create_texture_from_surface_doc},
    {"draw_texture", (PyCFunction)(void (*)(void))Renderer_draw_texture,
     METH_VARARGS | METH_KEYWORDS, Renderer_draw_texture_doc},
    {"destroy", Renderer_destroy, METH_NOARGS, Renderer_destroy_doc},
    {"close", Renderer_close, METH_NOARGS, Renderer_close_doc},
    {"__enter__", Renderer_enter, METH_NOARGS, Renderer_enter_doc},
    {"__exit__", Renderer_exit, METH_VARARGS, Renderer_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Renderer_getset[] = {{"draw_color", Renderer_get_draw_color,
                                         Renderer_set_draw_color_property, Renderer_draw_color_doc,
                                         NULL},
                                        {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Renderer_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[128] = "";
    bool open = false;
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        const char *raw = SDL_GetRendererName(ren);
        if (raw) {
            SDL_strlcpy(name, raw, sizeof name);
        }
        open = true;
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    if (!open) {
        return PyUnicode_FromString("<Renderer closed>");
    }
    if (!name[0]) {
        return PyUnicode_FromString("<Renderer>");
    }
    PyObject *name_obj = PyUnicode_FromString(name);
    if (!name_obj) {
        return NULL;
    }
    PyObject *result = PyUnicode_FromFormat("<Renderer name=%R>", name_obj);
    Py_DECREF(name_obj);
    return result;
}

static PyType_Slot Renderer_slots[] = {
    {Py_tp_doc,
     (void *)"Renderer(window: Window, name: str | None = None)\n\n"
             "An SDL3 2D renderer bound to a Window. The drawing color is exposed as the "
             "draw_color property. Supports the context manager protocol."},
    {Py_tp_new, Renderer_new},
    {Py_tp_init, Renderer_init},
    {Py_tp_dealloc, Renderer_dealloc},
    {Py_tp_repr, Renderer_repr},
    {Py_tp_methods, Renderer_methods},
    {Py_tp_getset, Renderer_getset},
    {0, NULL},
};

static PyType_Spec Renderer_spec = {
    "sdl3.Renderer", sizeof(RendererObject), 0, Py_TPFLAGS_DEFAULT, Renderer_slots,
};

int
sdl_render_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_renderer = pysdl3_type_from_module(m, &Renderer_spec);
    if (!st->t_renderer) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "Renderer", st->t_renderer);
}
