#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Renderer *ren;
    PyObject *window;
    PyObject *target; /* Texture set as render target; kept alive while set */
    unsigned long gen;
    bool initialized;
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

/* Must be called with st->lock held. *to_unref and *target_unref receive owned
   references to release after unlocking. */
static void
renderer_close_locked(RendererObject *self, ModuleState *st, PyObject **to_unref,
                      PyObject **target_unref)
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
    *target_unref = self->target;
    self->target = NULL;
}

static PyObject *
Renderer_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    RendererObject *self = (RendererObject *)type->tp_alloc(type, 0);
    if (self) {
        self->ren = NULL;
        self->window = NULL;
        self->target = NULL;
        self->initialized = false;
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
    PYSDL3_LOCK(st);
    SDL_Window *win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
    /* Re-initialising would leave this object's textures pointing at freed memory. */
    if (self->initialized) {
        errmsg = "Renderer is already initialized";
        errkind = PYSDL3_ERR_VALUE;
    } else if (win) {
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
                self->initialized = true;
                self->ren = ren;
                self->gen = st->generation;
                self->window = Py_NewRef(window_obj);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return -1;
    }
    if (sdlmsg) {
        pysdl3_raise(st, sdlmsg);
        return -1;
    }
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static int
Renderer_traverse(PyObject *self_obj, visitproc visit, void *arg)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    Py_VISIT(Py_TYPE(self_obj));
#endif
    Py_VISIT(((RendererObject *)self_obj)->window);
    Py_VISIT(((RendererObject *)self_obj)->target);
    return 0;
}

/* Only the target can be part of a cycle; the renderer itself stays usable. */
static int
Renderer_gc_clear(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        RendererObject *self = (RendererObject *)self_obj;
        PYSDL3_LOCK(st);
        PyObject *target = self->target;
        self->target = NULL;
        PYSDL3_UNLOCK(st);
        Py_XDECREF(target);
    }
    return 0;
}

static void
Renderer_dealloc(PyObject *self_obj)
{
    PyObject_GC_UnTrack(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PyObject *to_unref = NULL;
        PyObject *target = NULL;
        PYSDL3_LOCK(st);
        renderer_close_locked((RendererObject *)self_obj, st, &to_unref, &target);
        PYSDL3_UNLOCK(st);
        Py_XDECREF(target);
        Py_XDECREF(to_unref);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

static const char *const foreign_texture_msg = "Texture belongs to a different Renderer";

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
    PyObject *single = NULL;
    if (pysdl3_single_arg(args, kwds, "color", &single)) {
        SDL_Color color;
        if (pysdl3_parse_color(single, &color, "color") < 0) {
            return -1;
        }
        *r = color.r;
        *g = color.g;
        *b = color.b;
        *a = color.a;
        return 0;
    }
    static char *kwlist[] = {"r", "g", "b", "a", NULL};
    long ir, ig, ib, ia = 255;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "lll|l", kwlist, &ir, &ig, &ib, &ia)) {
        return -1;
    }
    return parse_color_values(ir, ig, ib, ia, r, g, b, a);
}

PyDoc_STRVAR(Renderer_draw_color_doc,
             "Draw color as an (r, g, b, a) tuple. Assignment accepts a Color, an FColor or\n"
             "3 or 4 components from 0 to 255 as a sequence or dict; alpha defaults to 255.");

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
    SDL_ClearError();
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
    return pysdl3_build_color(r, g, b, a);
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
    SDL_Color color;
    if (pysdl3_parse_color(value, &color, "draw_color") < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (ren) {
        ok = SDL_SetRenderDrawColor(ren, color.r, color.g, color.b, color.a);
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
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(Renderer_clear_doc,
             "clear(r=None, g=None, b=None, a=255) -> None\nclear(color) -> None\n\n"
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    PyObject *single = NULL;
    if (pysdl3_single_arg(args, kwds, "rect", &single)) {
        return pysdl3_parse_frect(single, rect, "rect");
    }
    static char *kwlist[] = {"x", "y", "w", "h", NULL};
    return PyArg_ParseTupleAndKeywords(args, kwds, "ffff", kwlist, &rect->x, &rect->y, &rect->w,
                                       &rect->h)
               ? 0
               : -1;
}

PyDoc_STRVAR(Renderer_fill_rect_doc, "fill_rect(x: float, y: float, w: float, h: float) -> None\n"
                                     "fill_rect(rect) -> None\n\n"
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
    SDL_ClearError();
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

PyDoc_STRVAR(Renderer_draw_rect_doc, "draw_rect(x: float, y: float, w: float, h: float) -> None\n"
                                     "draw_rect(rect) -> None\n\n"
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
    SDL_ClearError();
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
    if (has_src && pysdl3_parse_frect(src_obj, &src, "src") < 0) {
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
        if (tex && ((TextureObject *)tex_obj)->renderer != self_obj) {
            errmsg = foreign_texture_msg;
        } else if (tex) {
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

/* Returns the renderer with st->lock HELD, or NULL (unlocked) with an exception
   set. Arguments must be converted before calling. */
static SDL_Renderer *
renderer_begin(PyObject *self_obj, ModuleState **st_out)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = renderer_state((RendererObject *)self_obj, st, &errmsg, &to_unref);
    if (!ren) {
        PYSDL3_UNLOCK(st);
        Py_XDECREF(to_unref);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    SDL_ClearError(); /* the caller reports through renderer_end() */
    *st_out = st;
    return ren;
}

/* Releases the lock taken by renderer_begin; 0 if ok, else raise SdlError. */
static int
renderer_end(ModuleState *st, bool ok)
{
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return 0;
}

static PyObject *
renderer_end_none(ModuleState *st, bool ok)
{
    if (renderer_end(st, ok) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

/* Must be called with st->lock held. Returns a live texture owned by self_obj,
   or NULL with *errmsg and *exc set. */
static SDL_Texture *
own_texture(ModuleState *st, PyObject *self_obj, PyObject *obj, const char **errmsg, PyObject **exc)
{
    SDL_Texture *tex = pysdl3_texture_ptr(st, obj, errmsg);
    if (!tex) {
        *exc = PyObject_TypeCheck(obj, (PyTypeObject *)st->t_texture) ? PyExc_ValueError
                                                                      : PyExc_TypeError;
        return NULL;
    }
    if (((TextureObject *)obj)->renderer != self_obj) {
        *errmsg = foreign_texture_msg;
        *exc = PyExc_ValueError;
        return NULL;
    }
    return tex;
}

/* Converts the items of any iterable snapshot into a tuple of exactly min..max
   items, so later conversions cannot observe concurrent mutation. */
static PyObject *
snapshot(PyObject *obj, Py_ssize_t min, Py_ssize_t max, const char *what)
{
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return NULL;
    }
    if (PyTuple_GET_SIZE(tup) < min || PyTuple_GET_SIZE(tup) > max) {
        Py_DECREF(tup);
        PyErr_Format(PyExc_ValueError, "%s has the wrong number of items", what);
        return NULL;
    }
    return tup;
}

static int
require_finite(const float *values, int count, const char *what)
{
    for (int i = 0; i < count; i++) {
        if (SDL_isnanf(values[i]) || SDL_isinff(values[i])) {
            PyErr_Format(PyExc_ValueError, "%s values must be finite", what);
            return -1;
        }
    }
    return 0;
}

static int
parse_finite_point(PyObject *obj, SDL_FPoint *out, const char *what)
{
    if (pysdl3_parse_fpoint(obj, out, what) < 0) {
        return -1;
    }
    const float values[] = {out->x, out->y};
    return require_finite(values, 2, what);
}

static int
require_value(PyObject *value, const char *name)
{
    if (!value) {
        PyErr_Format(PyExc_AttributeError, "cannot delete %s", name);
        return -1;
    }
    return 0;
}

static PyObject *
Renderer_get_blend_mode(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    SDL_BlendMode mode = SDL_BLENDMODE_NONE;
    if (renderer_end(st, SDL_GetRenderDrawBlendMode(ren, &mode)) < 0) {
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)mode);
}

static int
Renderer_set_blend_mode(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (require_value(value, "blend_mode") < 0) {
        return -1;
    }
    unsigned long long mode = PyLong_AsUnsignedLongLong(value);
    if (PyErr_Occurred()) {
        return -1;
    }
    if (mode > 0xFFFFFFFFULL || mode == SDL_BLENDMODE_INVALID) {
        PyErr_SetString(PyExc_ValueError, "invalid blend mode");
        return -1;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    return renderer_end(st, SDL_SetRenderDrawBlendMode(ren, (SDL_BlendMode)mode));
}

/* Shared by clip_rect and viewport: None, or an integer rectangle. */
static int
set_rect(PyObject *self_obj, PyObject *value, const char *name,
         bool (*apply)(SDL_Renderer *, const SDL_Rect *))
{
    if (require_value(value, name) < 0) {
        return -1;
    }
    SDL_Rect rect = {0, 0, 0, 0};
    bool has_rect = value != Py_None;
    if (has_rect) {
        if (pysdl3_parse_rect(value, &rect, name) < 0) {
            return -1;
        }
        if (rect.w < 0 || rect.h < 0) {
            PyErr_Format(PyExc_ValueError, "%s width and height must be >= 0", name);
            return -1;
        }
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    return renderer_end(st, apply(ren, has_rect ? &rect : NULL));
}

static PyObject *
get_rect(PyObject *self_obj, bool (*is_set)(SDL_Renderer *),
         bool (*query)(SDL_Renderer *, SDL_Rect *))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    SDL_Rect rect = {0, 0, 0, 0};
    bool set = is_set(ren);
    if (renderer_end(st, !set || query(ren, &rect)) < 0) {
        return NULL;
    }
    if (!set) {
        Py_RETURN_NONE;
    }
    return pysdl3_build_rect(&rect);
}

static PyObject *
Renderer_get_clip_rect(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return get_rect(self_obj, SDL_RenderClipEnabled, SDL_GetRenderClipRect);
}

static int
Renderer_set_clip_rect(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    return set_rect(self_obj, value, "clip_rect", SDL_SetRenderClipRect);
}

static PyObject *
Renderer_get_viewport(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return get_rect(self_obj, SDL_RenderViewportSet, SDL_GetRenderViewport);
}

static int
Renderer_set_viewport(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    return set_rect(self_obj, value, "viewport", SDL_SetRenderViewport);
}

static PyObject *
Renderer_get_scale(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    float x = 1.0f, y = 1.0f;
    if (renderer_end(st, SDL_GetRenderScale(ren, &x, &y)) < 0) {
        return NULL;
    }
    return pysdl3_build_fpoint(x, y);
}

static int
Renderer_set_scale(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    SDL_FPoint scale;
    if (require_value(value, "scale") < 0 || parse_finite_point(value, &scale, "scale") < 0) {
        return -1;
    }
    if (scale.x <= 0.0f || scale.y <= 0.0f) {
        PyErr_SetString(PyExc_ValueError, "scale values must be > 0");
        return -1;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    return renderer_end(st, SDL_SetRenderScale(ren, scale.x, scale.y));
}

static PyObject *
Renderer_get_logical_presentation(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    int w = 0, h = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (renderer_end(st, SDL_GetRenderLogicalPresentation(ren, &w, &h, &mode)) < 0) {
        return NULL;
    }
    if (mode == SDL_LOGICAL_PRESENTATION_DISABLED) {
        Py_RETURN_NONE;
    }
    return Py_BuildValue("(iii)", w, h, (int)mode);
}

static int
Renderer_set_logical_presentation(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (require_value(value, "logical_presentation") < 0) {
        return -1;
    }
    int w = 0, h = 0, mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (value != Py_None) {
        PyObject *tup = snapshot(value, 3, 3, "logical_presentation");
        if (!tup) {
            return -1;
        }
        int parsed = PyArg_ParseTuple(tup, "iii", &w, &h, &mode);
        Py_DECREF(tup);
        if (!parsed) {
            return -1;
        }
        if (mode < SDL_LOGICAL_PRESENTATION_DISABLED ||
            mode > SDL_LOGICAL_PRESENTATION_INTEGER_SCALE) {
            PyErr_SetString(PyExc_ValueError, "unknown logical presentation mode");
            return -1;
        }
        if (mode != SDL_LOGICAL_PRESENTATION_DISABLED && (w <= 0 || h <= 0)) {
            PyErr_SetString(PyExc_ValueError, "logical width and height must be > 0");
            return -1;
        }
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    return renderer_end(
        st, SDL_SetRenderLogicalPresentation(ren, w, h, (SDL_RendererLogicalPresentation)mode));
}

static PyObject *
Renderer_get_vsync(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    int vsync = 0;
    if (renderer_end(st, SDL_GetRenderVSync(ren, &vsync)) < 0) {
        return NULL;
    }
    return PyLong_FromLong(vsync);
}

static int
Renderer_set_vsync(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (require_value(value, "vsync") < 0) {
        return -1;
    }
    long vsync = PyLong_AsLong(value);
    if (vsync == -1 && PyErr_Occurred()) {
        return -1;
    }
    if (vsync < INT_MIN || vsync > INT_MAX) {
        PyErr_SetString(PyExc_OverflowError, "vsync out of range");
        return -1;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    return renderer_end(st, SDL_SetRenderVSync(ren, (int)vsync));
}

static PyObject *
Renderer_get_target(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    /* SDL is authoritative: closing the target texture resets it to the window. */
    PyObject *target = ((RendererObject *)self_obj)->target;
    SDL_Texture *current = SDL_GetRenderTarget(ren);
    if (current && target && ((TextureObject *)target)->tex == current) {
        Py_INCREF(target);
    } else {
        target = NULL;
    }
    PYSDL3_UNLOCK(st);
    if (!target) {
        Py_RETURN_NONE;
    }
    return target;
}

static int
Renderer_set_target(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (require_value(value, "target") < 0) {
        return -1;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return -1;
    }
    RendererObject *self = (RendererObject *)self_obj;
    SDL_Texture *tex = NULL;
    const char *errmsg = NULL;
    PyObject *exc = NULL;
    if (value != Py_None) {
        tex = own_texture(st, self_obj, value, &errmsg, &exc);
        if (!tex) {
            PYSDL3_UNLOCK(st);
            PyErr_SetString(exc, errmsg);
            return -1;
        }
    }
    bool ok = SDL_SetRenderTarget(ren, tex);
    PyObject *old = NULL;
    if (ok) {
        old = self->target;
        self->target = tex ? Py_NewRef(value) : NULL;
    }
    int result = renderer_end(st, ok);
    Py_XDECREF(old); /* after unlocking: Texture dealloc takes the lock */
    return result;
}

PyDoc_STRVAR(Renderer_create_texture_doc,
             "create_texture(width, height, access=TEXTUREACCESS_TARGET,\n"
             "               format=PIXELFORMAT_RGBA8888) -> Texture\n\n"
             "Create an empty texture. Only TEXTUREACCESS_TARGET textures can be assigned\n"
             "to the target property.");

static PyObject *
Renderer_create_texture(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"width", "height", "access", "format", NULL};
    int w, h;
    int access = SDL_TEXTUREACCESS_TARGET;
    unsigned int format = SDL_PIXELFORMAT_RGBA8888;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii|iI:create_texture", kwlist, &w, &h, &access,
                                     &format)) {
        return NULL;
    }
    if (w <= 0 || h <= 0) {
        PyErr_SetString(PyExc_ValueError, "width and height must be > 0");
        return NULL;
    }
    if (access < SDL_TEXTUREACCESS_STATIC || access > SDL_TEXTUREACCESS_TARGET) {
        PyErr_SetString(PyExc_ValueError, "unknown texture access");
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TextureObject *wrapped = pysdl3_texture_alloc(st);
    if (!wrapped) {
        return NULL;
    }
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        Py_DECREF(wrapped);
        return NULL;
    }
    SDL_Texture *tex =
        SDL_CreateTexture(ren, (SDL_PixelFormat)format, (SDL_TextureAccess)access, w, h);
    if (tex) {
        wrapped->tex = tex;
        wrapped->renderer = Py_NewRef(self_obj);
        wrapped->gen = st->generation;
    }
    if (renderer_end(st, tex != NULL) < 0) {
        Py_DECREF(wrapped);
        return NULL;
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(Renderer_draw_texture_rotated_doc,
             "draw_texture_rotated(texture, x=0.0, y=0.0, w=None, h=None, src=None, angle=0.0,\n"
             "                     center=None, flip=FLIP_NONE) -> None\n\n"
             "Draw a texture like draw_texture(), flipped and then rotated clockwise by angle\n"
             "degrees around center, a point relative to (x, y) that defaults to the middle of\n"
             "the destination. flip is a FLIP_* value.");

static PyObject *
Renderer_draw_texture_rotated(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"texture", "x", "y", "w", "h", "src", "angle", "center", "flip", NULL};
    PyObject *tex_obj;
    SDL_FRect dst = {0.0f, 0.0f, 0.0f, 0.0f};
    double angle = 0.0;
    int flip = SDL_FLIP_NONE;
    PyObject *w_obj = Py_None, *h_obj = Py_None, *src_obj = Py_None, *center_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|ffOOOdOi:draw_texture_rotated", kwlist,
                                     &tex_obj, &dst.x, &dst.y, &w_obj, &h_obj, &src_obj, &angle,
                                     &center_obj, &flip)) {
        return NULL;
    }
    double w = 0.0, h = 0.0;
    SDL_FRect src = {0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FPoint center = {0.0f, 0.0f};
    bool has_w = w_obj != Py_None, has_h = h_obj != Py_None;
    bool has_src = src_obj != Py_None, has_center = center_obj != Py_None;
    if (parse_optional_float(w_obj, 0.0, &w) < 0 || parse_optional_float(h_obj, 0.0, &h) < 0 ||
        (has_src && pysdl3_parse_frect(src_obj, &src, "src") < 0) ||
        (has_center && parse_finite_point(center_obj, &center, "center") < 0)) {
        return NULL;
    }
    dst.w = (float)w;
    dst.h = (float)h;
    const float values[] = {dst.x, dst.y, dst.w, dst.h, src.x, src.y, src.w, src.h};
    if (require_finite(values, 8, "position and size") < 0) {
        return NULL;
    }
    if (dst.w < 0.0f || dst.h < 0.0f) {
        PyErr_SetString(PyExc_ValueError, "w and h must be >= 0; use flip to mirror");
        return NULL;
    }
    if (SDL_isnan(angle) || SDL_isinf(angle)) {
        PyErr_SetString(PyExc_ValueError, "angle must be finite");
        return NULL;
    }
    if (flip < SDL_FLIP_NONE || flip > SDL_FLIP_HORIZONTAL_AND_VERTICAL) {
        PyErr_SetString(PyExc_ValueError, "unknown flip mode");
        return NULL;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    const char *errmsg = NULL;
    PyObject *exc = NULL;
    SDL_Texture *tex = own_texture(st, self_obj, tex_obj, &errmsg, &exc);
    if (!tex) {
        PYSDL3_UNLOCK(st);
        PyErr_SetString(exc, errmsg);
        return NULL;
    }
    if (!has_w) {
        dst.w = has_src ? src.w : (float)tex->w;
    }
    if (!has_h) {
        dst.h = has_src ? src.h : (float)tex->h;
    }
    /* SDL converts angle / 360 to int, which a large angle would overflow. */
    return renderer_end_none(
        st, SDL_RenderTextureRotated(ren, tex, has_src ? &src : NULL, &dst, SDL_fmod(angle, 360.0),
                                     has_center ? &center : NULL, (SDL_FlipMode)flip));
}

PyDoc_STRVAR(Renderer_draw_point_doc, "draw_point(x: float, y: float) -> None\n"
                                      "draw_point(point) -> None\n\nDraw a point.");

static PyObject *
Renderer_draw_point(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"x", "y", NULL};
    SDL_FPoint p;
    PyObject *single = NULL;
    if (pysdl3_single_arg(args, kwds, "point", &single)) {
        if (pysdl3_parse_fpoint(single, &p, "point") < 0) {
            return NULL;
        }
    } else if (!PyArg_ParseTupleAndKeywords(args, kwds, "ff:draw_point", kwlist, &p.x, &p.y)) {
        return NULL;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    return renderer_end_none(st, SDL_RenderPoint(ren, p.x, p.y));
}

PyDoc_STRVAR(Renderer_draw_line_doc,
             "draw_line(x1: float, y1: float, x2: float, y2: float) -> None\n"
             "draw_line(start, end) -> None\n\nDraw a line between two points.");

static PyObject *
Renderer_draw_line(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"x1", "y1", "x2", "y2", NULL};
    float x1, y1, x2, y2;
    if (PyTuple_GET_SIZE(args) + (kwds ? PyDict_GET_SIZE(kwds) : 0) == 2) {
        static char *points_kwlist[] = {"start", "end", NULL};
        PyObject *start_obj, *end_obj;
        SDL_FPoint start, end;
        if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO:draw_line", points_kwlist, &start_obj,
                                         &end_obj) ||
            pysdl3_parse_fpoint(start_obj, &start, "start") < 0 ||
            pysdl3_parse_fpoint(end_obj, &end, "end") < 0) {
            return NULL;
        }
        x1 = start.x;
        y1 = start.y;
        x2 = end.x;
        y2 = end.y;
    } else if (!PyArg_ParseTupleAndKeywords(args, kwds, "ffff:draw_line", kwlist, &x1, &y1, &x2,
                                            &y2)) {
        return NULL;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        return NULL;
    }
    return renderer_end_none(st, SDL_RenderLine(ren, x1, y1, x2, y2));
}

static PyObject *
draw_point_list(PyObject *self_obj, PyObject *obj,
                bool (*draw)(SDL_Renderer *, const SDL_FPoint *, int))
{
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return NULL;
    }
    Py_ssize_t count = PyTuple_GET_SIZE(tup);
    if (count > INT_MAX) {
        Py_DECREF(tup);
        PyErr_SetString(PyExc_OverflowError, "too many points");
        return NULL;
    }
    SDL_FPoint *points = PyMem_New(SDL_FPoint, count);
    if (!points) {
        Py_DECREF(tup);
        return PyErr_NoMemory();
    }
    PyObject *result = NULL;
    Py_ssize_t i = 0;
    for (; i < count; i++) {
        if (parse_finite_point(PyTuple_GET_ITEM(tup, i), &points[i], "point") < 0) {
            break;
        }
    }
    Py_DECREF(tup);
    if (i == count) {
        ModuleState *st;
        SDL_Renderer *ren = renderer_begin(self_obj, &st);
        if (ren) {
            result = renderer_end_none(st, draw(ren, points, (int)count));
        }
    }
    PyMem_Free(points);
    return result;
}

PyDoc_STRVAR(Renderer_draw_points_doc,
             "draw_points(points) -> None\n\nDraw a sequence of (x, y) points.");

static PyObject *
Renderer_draw_points(PyObject *self_obj, PyObject *obj)
{
    return draw_point_list(self_obj, obj, SDL_RenderPoints);
}

PyDoc_STRVAR(Renderer_draw_lines_doc,
             "draw_lines(points) -> None\n\n"
             "Draw connected lines through a sequence of (x, y) points. Fewer than two\n"
             "points draw nothing.");

static PyObject *
Renderer_draw_lines(PyObject *self_obj, PyObject *obj)
{
    return draw_point_list(self_obj, obj, SDL_RenderLines);
}

/* vertex = ((x, y), (r, g, b[, a])[, (u, v)]), a dict or a Vertex; a tex_coord of
   None counts as missing. */
static int
parse_vertex(PyObject *obj, SDL_Vertex *out, bool textured)
{
    static const char *const names[] = {"position", "color", "tex_coord"};
    PyObject *tup = pysdl3_parse_fields(obj, names, 2, 3, "vertex");
    if (!tup) {
        return -1;
    }
    PyObject *uv = PyTuple_GET_SIZE(tup) == 3 ? PyTuple_GET_ITEM(tup, 2) : Py_None;
    out->tex_coord.x = 0.0f;
    out->tex_coord.y = 0.0f;
    int result = -1;
    if (uv == Py_None && textured) {
        PyErr_SetString(PyExc_ValueError, "vertex needs a tex_coord to draw with a texture");
    } else if (parse_finite_point(PyTuple_GET_ITEM(tup, 0), &out->position, "vertex position") ==
                   0 &&
               pysdl3_parse_fcolor(PyTuple_GET_ITEM(tup, 1), &out->color, "vertex color") == 0 &&
               (uv == Py_None ||
                parse_finite_point(uv, &out->tex_coord, "vertex tex_coord") == 0)) {
        const float rgba[] = {out->color.r, out->color.g, out->color.b, out->color.a};
        result = require_finite(rgba, 4, "vertex color");
    }
    Py_DECREF(tup);
    return result;
}

/* Returns a PyMem array of *count vertices, or NULL with an exception set. */
static SDL_Vertex *
parse_vertices(PyObject *obj, bool textured, int *count)
{
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return NULL;
    }
    Py_ssize_t n = PyTuple_GET_SIZE(tup);
    SDL_Vertex *vertices = n > INT_MAX ? NULL : PyMem_New(SDL_Vertex, n);
    if (n > INT_MAX) {
        PyErr_SetString(PyExc_OverflowError, "too many vertices");
    } else if (!vertices) {
        PyErr_NoMemory();
    } else {
        for (Py_ssize_t i = 0; i < n; i++) {
            if (parse_vertex(PyTuple_GET_ITEM(tup, i), &vertices[i], textured) < 0) {
                PyMem_Free(vertices);
                vertices = NULL;
                break;
            }
        }
        *count = (int)n;
    }
    Py_DECREF(tup);
    return vertices;
}

/* Returns a PyMem array of *count indices, each in [0, num_vertices). */
static int *
parse_indices(PyObject *obj, int num_vertices, int *count)
{
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return NULL;
    }
    Py_ssize_t n = PyTuple_GET_SIZE(tup);
    int *indices = n > INT_MAX ? NULL : PyMem_New(int, n);
    if (n > INT_MAX) {
        PyErr_SetString(PyExc_OverflowError, "too many indices");
    } else if (!indices) {
        PyErr_NoMemory();
    } else {
        for (Py_ssize_t i = 0; i < n; i++) {
            /* A NULL exception type clamps huge ints, which the range check rejects. */
            Py_ssize_t v = PyNumber_AsSsize_t(PyTuple_GET_ITEM(tup, i), NULL);
            if (v == -1 && PyErr_Occurred()) {
                PyMem_Free(indices);
                indices = NULL;
                break;
            }
            if (v < 0 || v >= num_vertices) {
                PyErr_Format(PyExc_IndexError, "index %zd is out of range for %d vertices", v,
                             num_vertices);
                PyMem_Free(indices);
                indices = NULL;
                break;
            }
            indices[i] = (int)v;
        }
        *count = (int)n;
    }
    Py_DECREF(tup);
    return indices;
}

PyDoc_STRVAR(Renderer_draw_geometry_doc,
             "draw_geometry(vertices, indices=None, texture=None) -> None\n\n"
             "Draw triangles. Each vertex is a Vertex, a dict with its fields, or\n"
             "((x, y), (r, g, b[, a])[, (u, v)]), with color components as floats (1.0\n"
             "is full intensity; a Color is converted) and normalized texture coordinates,\n"
             "which are required when texture is given. Without indices, every three\n"
             "vertices form a triangle.");

static PyObject *
Renderer_draw_geometry(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"vertices", "indices", "texture", NULL};
    PyObject *vertices_obj;
    PyObject *indices_obj = Py_None;
    PyObject *texture_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|OO:draw_geometry", kwlist, &vertices_obj,
                                     &indices_obj, &texture_obj)) {
        return NULL;
    }
    int num_vertices = 0, num_indices = 0;
    SDL_Vertex *vertices = parse_vertices(vertices_obj, texture_obj != Py_None, &num_vertices);
    if (!vertices) {
        return NULL;
    }
    int *indices = NULL;
    PyObject *result = NULL;
    if (indices_obj != Py_None) {
        indices = parse_indices(indices_obj, num_vertices, &num_indices);
        if (!indices) {
            goto done;
        }
    }
    int count = indices ? num_indices : num_vertices;
    if (count % 3 != 0) {
        PyErr_Format(PyExc_ValueError, "number of %s must be a multiple of 3",
                     indices ? "indices" : "vertices");
        goto done;
    }
    ModuleState *st;
    SDL_Renderer *ren = renderer_begin(self_obj, &st);
    if (!ren) {
        goto done;
    }
    SDL_Texture *tex = NULL;
    const char *errmsg = NULL;
    PyObject *exc = NULL;
    if (texture_obj != Py_None) {
        tex = own_texture(st, self_obj, texture_obj, &errmsg, &exc);
        if (!tex) {
            PYSDL3_UNLOCK(st);
            PyErr_SetString(exc, errmsg);
            goto done;
        }
    }
    result =
        renderer_end_none(st, count == 0 || SDL_RenderGeometry(ren, tex, vertices, num_vertices,
                                                               indices, num_indices));
done:
    PyMem_Free(indices);
    PyMem_Free(vertices);
    return result;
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
    PyObject *target = NULL;
    PYSDL3_LOCK(st);
    renderer_close_locked((RendererObject *)self_obj, st, &to_unref, &target);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(target);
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
    {"draw_texture_rotated", (PyCFunction)(void (*)(void))Renderer_draw_texture_rotated,
     METH_VARARGS | METH_KEYWORDS, Renderer_draw_texture_rotated_doc},
    {"create_texture", (PyCFunction)(void (*)(void))Renderer_create_texture,
     METH_VARARGS | METH_KEYWORDS, Renderer_create_texture_doc},
    {"draw_point", (PyCFunction)(void (*)(void))Renderer_draw_point, METH_VARARGS | METH_KEYWORDS,
     Renderer_draw_point_doc},
    {"draw_points", Renderer_draw_points, METH_O, Renderer_draw_points_doc},
    {"draw_line", (PyCFunction)(void (*)(void))Renderer_draw_line, METH_VARARGS | METH_KEYWORDS,
     Renderer_draw_line_doc},
    {"draw_lines", Renderer_draw_lines, METH_O, Renderer_draw_lines_doc},
    {"draw_geometry", (PyCFunction)(void (*)(void))Renderer_draw_geometry,
     METH_VARARGS | METH_KEYWORDS, Renderer_draw_geometry_doc},
    {"destroy", Renderer_destroy, METH_NOARGS, Renderer_destroy_doc},
    {"close", Renderer_close, METH_NOARGS, Renderer_close_doc},
    {"__enter__", Renderer_enter, METH_NOARGS, Renderer_enter_doc},
    {"__exit__", Renderer_exit, METH_VARARGS, Renderer_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Renderer_getset[] = {
    {"draw_color", Renderer_get_draw_color, Renderer_set_draw_color_property,
     Renderer_draw_color_doc, NULL},
    {"blend_mode", Renderer_get_blend_mode, Renderer_set_blend_mode,
     "Blend mode for drawing operations (see sdl3.blendmode).", NULL},
    {"clip_rect", Renderer_get_clip_rect, Renderer_set_clip_rect,
     "Clip rectangle (x, y, w, h) of the current target, or None when disabled.", NULL},
    {"viewport", Renderer_get_viewport, Renderer_set_viewport,
     "Viewport (x, y, w, h) of the current target, or None for the whole target.", NULL},
    {"scale", Renderer_get_scale, Renderer_set_scale, "Drawing scale (x, y) of the current target.",
     NULL},
    {"logical_presentation", Renderer_get_logical_presentation, Renderer_set_logical_presentation,
     "(width, height, LOGICAL_PRESENTATION_*) of the current target, or None when disabled.", NULL},
    {"vsync", Renderer_get_vsync, Renderer_set_vsync,
     "Vertical sync interval; see RENDERER_VSYNC_DISABLED and RENDERER_VSYNC_ADAPTIVE.", NULL},
    {"target", Renderer_get_target, Renderer_set_target,
     "Texture being rendered to, or None for the window. The renderer keeps it alive\n"
     "while set; closing it resets the target to the window.",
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
    {Py_tp_traverse, Renderer_traverse},
    {Py_tp_clear, Renderer_gc_clear},
    {Py_tp_repr, Renderer_repr},
    {Py_tp_methods, Renderer_methods},
    {Py_tp_getset, Renderer_getset},
    {0, NULL},
};

static PyType_Spec Renderer_spec = {
    "sdl3.Renderer", sizeof(RendererObject), 0, Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC,
    Renderer_slots,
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
    static const struct {
        const char *name;
        long value;
    } constants[] = {
        {"TEXTUREACCESS_STATIC", (long)SDL_TEXTUREACCESS_STATIC},
        {"TEXTUREACCESS_STREAMING", (long)SDL_TEXTUREACCESS_STREAMING},
        {"TEXTUREACCESS_TARGET", (long)SDL_TEXTUREACCESS_TARGET},
        {"SCALEMODE_NEAREST", (long)SDL_SCALEMODE_NEAREST},
        {"SCALEMODE_LINEAR", (long)SDL_SCALEMODE_LINEAR},
        {"SCALEMODE_PIXELART", (long)SDL_SCALEMODE_PIXELART},
        {"FLIP_NONE", (long)SDL_FLIP_NONE},
        {"FLIP_HORIZONTAL", (long)SDL_FLIP_HORIZONTAL},
        {"FLIP_VERTICAL", (long)SDL_FLIP_VERTICAL},
        {"FLIP_HORIZONTAL_AND_VERTICAL", (long)SDL_FLIP_HORIZONTAL_AND_VERTICAL},
        {"LOGICAL_PRESENTATION_DISABLED", (long)SDL_LOGICAL_PRESENTATION_DISABLED},
        {"LOGICAL_PRESENTATION_STRETCH", (long)SDL_LOGICAL_PRESENTATION_STRETCH},
        {"LOGICAL_PRESENTATION_LETTERBOX", (long)SDL_LOGICAL_PRESENTATION_LETTERBOX},
        {"LOGICAL_PRESENTATION_OVERSCAN", (long)SDL_LOGICAL_PRESENTATION_OVERSCAN},
        {"LOGICAL_PRESENTATION_INTEGER_SCALE", (long)SDL_LOGICAL_PRESENTATION_INTEGER_SCALE},
        {"RENDERER_VSYNC_DISABLED", (long)SDL_RENDERER_VSYNC_DISABLED},
        {"RENDERER_VSYNC_ADAPTIVE", (long)SDL_RENDERER_VSYNC_ADAPTIVE},
        {"PIXELFORMAT_RGBA8888", (long)SDL_PIXELFORMAT_RGBA8888},
        {"PIXELFORMAT_ARGB8888", (long)SDL_PIXELFORMAT_ARGB8888},
        {"PIXELFORMAT_ABGR8888", (long)SDL_PIXELFORMAT_ABGR8888},
        {"PIXELFORMAT_BGRA8888", (long)SDL_PIXELFORMAT_BGRA8888},
        {"PIXELFORMAT_RGBA32", (long)SDL_PIXELFORMAT_RGBA32},
        {"PIXELFORMAT_RGB24", (long)SDL_PIXELFORMAT_RGB24},
    };
    for (size_t i = 0; i < SDL_arraysize(constants); i++) {
        if (PyModule_AddIntConstant(m, constants[i].name, constants[i].value) < 0) {
            return -1;
        }
    }
    return PyModule_AddObjectRef(m, "Renderer", st->t_renderer);
}
