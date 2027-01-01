#define PY_SSIZE_T_CLEAN
#include "common.h"

static void
surface_close_locked(SurfaceObject *self)
{
    if (self->surface) {
        SDL_DestroySurface(self->surface);
    }
    self->surface = NULL;
    self->gen = 0;
}

SDL_Surface *
pysdl3_surface_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_surface)) {
        *errmsg = "expected a Surface";
        return NULL;
    }
    SurfaceObject *s = (SurfaceObject *)obj;
    if (s->gen != st->generation) {
        s->surface = NULL;
    }
    if (!s->surface) {
        *errmsg = "Surface is closed";
        return NULL;
    }
    return s->surface;
}

SurfaceObject *
pysdl3_surface_alloc(ModuleState *st)
{
    return (SurfaceObject *)((PyTypeObject *)st->t_surface)
        ->tp_alloc((PyTypeObject *)st->t_surface, 0);
}

PyObject *
pysdl3_surface_wrap(ModuleState *st, SDL_Surface *surface)
{
    SurfaceObject *self = pysdl3_surface_alloc(st);
    if (!self) {
        if (surface) {
            PYSDL3_LOCK(st);
            SDL_DestroySurface(surface);
            PYSDL3_UNLOCK(st);
        }
        return NULL;
    }
    self->surface = surface;
    self->gen = st->generation;
    return (PyObject *)self;
}

static PyObject *
Surface_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    SurfaceObject *self = (SurfaceObject *)type->tp_alloc(type, 0);
    if (self) {
        self->surface = NULL;
    }
    return (PyObject *)self;
}

static void
Surface_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        surface_close_locked((SurfaceObject *)self_obj);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Surface_width_doc, "Surface width in pixels (read-only).");

static PyObject *
Surface_get_width(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int width = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        width = s->w;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(width);
}

PyDoc_STRVAR(Surface_height_doc, "Surface height in pixels (read-only).");

static PyObject *
Surface_get_height(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int height = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        height = s->h;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(height);
}

PyDoc_STRVAR(Surface_pitch_doc, "Surface row pitch in bytes (read-only).");

static PyObject *
Surface_get_pitch(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int pitch = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        pitch = s->pitch;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(pitch);
}

PyDoc_STRVAR(Surface_format_doc, "SDL_PixelFormat of the surface (read-only).");

static PyObject *
Surface_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int format = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        format = (int)s->format;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(format);
}

PyDoc_STRVAR(Surface_close_doc, "close() -> None\n\nFree the surface.");

static PyObject *
Surface_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    surface_close_locked((SurfaceObject *)self_obj);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Surface_enter_doc,
             "__enter__() -> Surface\n\nReturn self for use as a context manager.");

static PyObject *
Surface_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    pysdl3_surface_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Surface_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nFree the surface on context exit.");

static PyObject *
Surface_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Surface_close(self_obj, NULL);
}

static PyMethodDef Surface_methods[] = {
    {"close", Surface_close, METH_NOARGS, Surface_close_doc},
    {"__enter__", Surface_enter, METH_NOARGS, Surface_enter_doc},
    {"__exit__", Surface_exit, METH_VARARGS, Surface_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Surface_getset[] = {
    {"width", Surface_get_width, NULL, Surface_width_doc, NULL},
    {"height", Surface_get_height, NULL, Surface_height_doc, NULL},
    {"pitch", Surface_get_pitch, NULL, Surface_pitch_doc, NULL},
    {"format", Surface_get_format, NULL, Surface_format_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Surface_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int w = 0, h = 0, format = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        w = s->w;
        h = s->h;
        format = (int)s->format;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Surface closed>");
    }
    return PyUnicode_FromFormat("<Surface size=(%d, %d) format=%d>", w, h, format);
}

static PyType_Slot Surface_slots[] = {
    {Py_tp_doc, (void *)"An SDL3 pixel surface (owned). Supports the context manager protocol."},
    {Py_tp_new, Surface_new},
    {Py_tp_dealloc, Surface_dealloc},
    {Py_tp_repr, Surface_repr},
    {Py_tp_methods, Surface_methods},
    {Py_tp_getset, Surface_getset},
    {0, NULL},
};

static PyType_Spec Surface_spec = {
    "sdl3.Surface", sizeof(SurfaceObject), 0, Py_TPFLAGS_DEFAULT, Surface_slots,
};

static void
texture_close_locked(TextureObject *self, ModuleState *st, PyObject **to_unref)
{
    if (self->tex && self->gen == st->generation && self->renderer &&
        pysdl3_renderer_valid(st, self->renderer)) {
        SDL_DestroyTexture(self->tex);
    }
    self->tex = NULL;
    self->gen = 0;
    if (self->renderer) {
        *to_unref = self->renderer;
        self->renderer = NULL;
    }
}

SDL_Texture *
pysdl3_texture_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_texture)) {
        *errmsg = "expected a Texture";
        return NULL;
    }
    TextureObject *t = (TextureObject *)obj;
    if (t->gen != st->generation || !t->renderer || !pysdl3_renderer_valid(st, t->renderer)) {
        t->tex = NULL;
    }
    if (!t->tex) {
        *errmsg = "Texture is closed";
        return NULL;
    }
    return t->tex;
}

TextureObject *
pysdl3_texture_alloc(ModuleState *st)
{
    return (TextureObject *)((PyTypeObject *)st->t_texture)
        ->tp_alloc((PyTypeObject *)st->t_texture, 0);
}

PyObject *
pysdl3_texture_wrap(ModuleState *st, SDL_Texture *tex, PyObject *renderer)
{
    TextureObject *self = pysdl3_texture_alloc(st);
    if (!self) {
        if (tex) {
            PYSDL3_LOCK(st);
            SDL_DestroyTexture(tex);
            PYSDL3_UNLOCK(st);
        }
        return NULL;
    }
    self->tex = tex;
    self->renderer = Py_NewRef(renderer);
    self->gen = st->generation;
    return (PyObject *)self;
}

static PyObject *
Texture_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    TextureObject *self = (TextureObject *)type->tp_alloc(type, 0);
    if (self) {
        self->tex = NULL;
        self->renderer = NULL;
    }
    return (PyObject *)self;
}

/* GC-tracked because Renderer.target closes a Renderer <-> Texture cycle. */
static int
Texture_traverse(PyObject *self_obj, visitproc visit, void *arg)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    Py_VISIT(Py_TYPE(self_obj));
#endif
    Py_VISIT(((TextureObject *)self_obj)->renderer);
    return 0;
}

static void
Texture_dealloc(PyObject *self_obj)
{
    PyObject_GC_UnTrack(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    PyObject *to_unref = NULL;
    if (st) {
        PYSDL3_LOCK(st);
        texture_close_locked((TextureObject *)self_obj, st, &to_unref);
        PYSDL3_UNLOCK(st);
    }
    Py_XDECREF(to_unref);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Texture_width_doc, "Texture width in pixels (read-only).");

static PyObject *
Texture_get_width(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float width = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Texture *t = pysdl3_texture_ptr(st, self_obj, &errmsg);
    if (t) {
        SDL_GetTextureSize(t, &width, NULL);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong((long)width);
}

PyDoc_STRVAR(Texture_height_doc, "Texture height in pixels (read-only).");

static PyObject *
Texture_get_height(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float height = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Texture *t = pysdl3_texture_ptr(st, self_obj, &errmsg);
    if (t) {
        SDL_GetTextureSize(t, NULL, &height);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong((long)height);
}

PyDoc_STRVAR(Texture_size_doc, "Texture (width, height) in pixels (read-only).");

static PyObject *
Texture_get_size(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float width = 0.0f, height = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Texture *t = pysdl3_texture_ptr(st, self_obj, &errmsg);
    if (t) {
        SDL_GetTextureSize(t, &width, &height);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_BuildValue("(ii)", (int)width, (int)height);
}

PyDoc_STRVAR(Texture_close_doc, "close() -> None\n\nDestroy the texture.");

static PyObject *
Texture_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    texture_close_locked((TextureObject *)self_obj, st, &to_unref);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Texture_enter_doc,
             "__enter__() -> Texture\n\nReturn self for use as a context manager.");

static PyObject *
Texture_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    pysdl3_texture_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Texture_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the texture on context exit.");

static PyObject *
Texture_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Texture_close(self_obj, NULL);
}

static PyMethodDef Texture_methods[] = {
    {"close", Texture_close, METH_NOARGS, Texture_close_doc},
    {"__enter__", Texture_enter, METH_NOARGS, Texture_enter_doc},
    {"__exit__", Texture_exit, METH_VARARGS, Texture_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Texture_getset[] = {
    {"width", Texture_get_width, NULL, Texture_width_doc, NULL},
    {"height", Texture_get_height, NULL, Texture_height_doc, NULL},
    {"size", Texture_get_size, NULL, Texture_size_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Texture_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float w = 0.0f, h = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Texture *t = pysdl3_texture_ptr(st, self_obj, &errmsg);
    if (t) {
        SDL_GetTextureSize(t, &w, &h);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Texture closed>");
    }
    return PyUnicode_FromFormat("<Texture size=(%d, %d)>", (int)w, (int)h);
}

static PyType_Slot Texture_slots[] = {
    {Py_tp_doc,
     (void *)"An SDL3 texture owned by a Renderer. Supports the context manager protocol."},
    {Py_tp_new, Texture_new},
    {Py_tp_dealloc, Texture_dealloc},
    {Py_tp_traverse, Texture_traverse},
    {Py_tp_repr, Texture_repr},
    {Py_tp_methods, Texture_methods},
    {Py_tp_getset, Texture_getset},
    {0, NULL},
};

static PyType_Spec Texture_spec = {
    "sdl3.Texture", sizeof(TextureObject), 0, Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC,
    Texture_slots,
};

int
sdl_surface_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_surface = pysdl3_type_from_module(m, &Surface_spec);
    if (!st->t_surface) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Surface", st->t_surface) < 0) {
        return -1;
    }
    st->t_texture = pysdl3_type_from_module(m, &Texture_spec);
    if (!st->t_texture) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "Texture", st->t_texture);
}
