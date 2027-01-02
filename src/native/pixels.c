#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <string.h>

/* Indexed formats have 8 bits at most, and SDL looks colors up into a Uint8. */
#define PALETTE_MAX_COLORS 256

typedef struct {
    PyObject_HEAD
    SDL_Palette *palette; /* one SDL reference; surfaces hold their own */
    unsigned long gen;
} PaletteObject;

typedef struct {
    PyObject_HEAD
    SDL_PixelFormatDetails details; /* a copy: SDL frees its own in SDL_Quit() */
} FormatDetailsObject;

/* Must be called with st->lock held. */
static SDL_Palette *
palette_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    PaletteObject *self = (PaletteObject *)obj;
    if (!self->palette || self->gen != st->generation) {
        *errmsg = "Palette is closed";
        return NULL;
    }
    return self->palette;
}

/* ---- Palette ------------------------------------------------------------- */

static PyObject *
Palette_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ncolors", NULL};
    int ncolors = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:Palette", kwlist, &ncolors)) {
        return NULL;
    }
    if (ncolors < 1 || ncolors > PALETTE_MAX_COLORS) {
        PyErr_SetString(PyExc_ValueError, "ncolors must be in range 1..256");
        return NULL;
    }
    PaletteObject *self = (PaletteObject *)type->tp_alloc(type, 0);
    if (!self) {
        return NULL;
    }
    ModuleState *st = pysdl3_state((PyObject *)self);
    if (!st) {
        Py_DECREF(self);
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    self->palette = SDL_CreatePalette(ncolors);
    if (self->palette) {
        self->gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!self->palette) {
        Py_DECREF(self);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)self;
}

/* A palette is plain memory that SDL_Quit() does not free, so release our
   reference even after quit(). */
static void
palette_release(ModuleState *st, PaletteObject *self)
{
    PYSDL3_LOCK(st);
    SDL_DestroyPalette(self->palette);
    self->palette = NULL;
    PYSDL3_UNLOCK(st);
}

static void
Palette_dealloc(PyObject *self_obj)
{
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        palette_release(st, (PaletteObject *)self_obj);
    }
    type->tp_free(self_obj);
    Py_DECREF(type);
}

PyDoc_STRVAR(Palette_close_doc, "close() -> None\n\n"
                                "Release the palette. Surfaces using it keep their own reference.");

static PyObject *
Palette_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    palette_release(st, (PaletteObject *)self_obj);
    Py_RETURN_NONE;
}

static Py_ssize_t
Palette_length(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    Py_ssize_t count = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Palette *p = palette_ptr(st, self_obj, &errmsg);
    if (p) {
        count = p->ncolors;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    return count;
}

static PyObject *
Palette_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (Palette_length(self_obj) < 0) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

static PyObject *
Palette_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Palette_close(self_obj, NULL);
}

static PyObject *
Palette_item(PyObject *self_obj, Py_ssize_t index)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_Color c = {0, 0, 0, 0};
    bool in_range = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Palette *p = palette_ptr(st, self_obj, &errmsg);
    if (p && index >= 0 && index < p->ncolors) {
        c = p->colors[index];
        in_range = true;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!in_range) {
        PyErr_SetString(PyExc_IndexError, "palette index out of range");
        return NULL;
    }
    return pysdl3_build_color(c.r, c.g, c.b, c.a);
}

/* Replace `count` entries from `first` on. SDL_SetPaletteColors() does not check
   for a negative start and reports no error when it truncates. */
static int
palette_write(PyObject *self_obj, const SDL_Color *colors, Py_ssize_t first, Py_ssize_t count,
              PyObject *range_error)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    bool in_range = false;
    bool ok = true;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Palette *p = palette_ptr(st, self_obj, &errmsg);
    if (p && first >= 0 && first <= p->ncolors && count <= p->ncolors - first) {
        in_range = true;
        SDL_ClearError();
        ok = !count || SDL_SetPaletteColors(p, colors, (int)first, (int)count);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    if (!in_range) {
        PyErr_SetString(range_error, "colors do not fit in the palette");
        return -1;
    }
    if (!ok) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return 0;
}

static int
Palette_ass_item(PyObject *self_obj, Py_ssize_t index, PyObject *value)
{
    if (!value) {
        PyErr_SetString(PyExc_TypeError, "palette colors cannot be deleted");
        return -1;
    }
    SDL_Color color;
    if (pysdl3_parse_color(value, &color, "color") < 0) {
        return -1;
    }
    return palette_write(self_obj, &color, index, 1, PyExc_IndexError);
}

PyDoc_STRVAR(Palette_set_colors_doc,
             "set_colors(colors, first=0) -> None\n\n"
             "Replace consecutive entries, starting at index first, with a sequence of colors.");

static PyObject *
Palette_set_colors(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"colors", "first", NULL};
    PyObject *colors_obj = NULL;
    Py_ssize_t first = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|n:set_colors", kwlist, &colors_obj, &first)) {
        return NULL;
    }
    PyObject *items = PySequence_Tuple(colors_obj);
    if (!items) {
        return NULL;
    }
    Py_ssize_t count = PyTuple_GET_SIZE(items);
    SDL_Color colors[PALETTE_MAX_COLORS];
    bool ok = count <= PALETTE_MAX_COLORS;
    if (!ok) {
        PyErr_SetString(PyExc_ValueError, "colors do not fit in the palette");
    }
    for (Py_ssize_t i = 0; ok && i < count; i++) {
        ok = pysdl3_parse_color(PyTuple_GET_ITEM(items, i), &colors[i], "colors item") == 0;
    }
    Py_DECREF(items);
    if (!ok || palette_write(self_obj, colors, first, count, PyExc_ValueError) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject *
Palette_repr(PyObject *self_obj)
{
    Py_ssize_t count = Palette_length(self_obj);
    if (count < 0) {
        if (!PyErr_ExceptionMatches(PyExc_ValueError)) {
            return NULL;
        }
        PyErr_Clear();
        return PyUnicode_FromString("<Palette closed>");
    }
    return PyUnicode_FromFormat("<Palette colors=%zd>", count);
}

static PyMethodDef Palette_methods[] = {
    {"set_colors", (PyCFunction)(void (*)(void))Palette_set_colors, METH_VARARGS | METH_KEYWORDS,
     Palette_set_colors_doc},
    {"close", Palette_close, METH_NOARGS, Palette_close_doc},
    {"__enter__", Palette_enter, METH_NOARGS, "__enter__() -> Palette"},
    {"__exit__", Palette_exit, METH_VARARGS, "__exit__(exc_type, exc_value, traceback) -> None"},
    {NULL, NULL, 0, NULL}};

static PyType_Slot Palette_slots[] = {
    {Py_tp_doc, (void *)"Palette(ncolors)\n\n"
                        "A table of 1 to 256 colors for indexed surfaces, initially opaque white.\n"
                        "palette[i] reads a ColorTuple; assigning accepts any color."},
    {Py_tp_new, Palette_new},
    {Py_tp_dealloc, Palette_dealloc},
    {Py_tp_repr, Palette_repr},
    {Py_tp_methods, Palette_methods},
    {Py_sq_length, Palette_length},
    {Py_sq_item, Palette_item},
    {Py_sq_ass_item, Palette_ass_item},
    {0, NULL},
};

static PyType_Spec Palette_spec = {
    "sdl3.Palette", sizeof(PaletteObject), 0, Py_TPFLAGS_DEFAULT, Palette_slots,
};

/* ---- Surface.palette ----------------------------------------------------- */

PyObject *
pysdl3_surface_get_palette(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyTypeObject *type = (PyTypeObject *)st->t_palette;
    PaletteObject *result = (PaletteObject *)type->tp_alloc(type, 0);
    if (!result) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        result->palette = SDL_GetSurfacePalette(s);
        if (result->palette) {
            /* SDL has no "add a reference" call; SDL_SetSurfacePalette() does
               the same, and SDL_DestroyPalette() drops it. */
            result->palette->refcount++;
            result->gen = st->generation;
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        Py_DECREF(result);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!result->palette) {
        Py_DECREF(result);
        Py_RETURN_NONE;
    }
    return (PyObject *)result;
}

int
pysdl3_surface_set_palette(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    if (!value || (value != Py_None && !PyObject_TypeCheck(value, (PyTypeObject *)st->t_palette))) {
        PyErr_SetString(PyExc_TypeError, "palette must be a Palette or None");
        return -1;
    }
    bool ok = true;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    SDL_Palette *p = s && value != Py_None ? palette_ptr(st, value, &errmsg) : NULL;
    Uint32 key = 0;
    if (p && SDL_GetSurfaceColorKey(s, &key) && key >= (Uint32)p->ncolors) {
        /* SDL_ConvertSurface() and friends would write past the palette. */
        errmsg = "the surface color key is not an index into this palette";
    }
    if (s && !errmsg) {
        SDL_ClearError();
        ok = SDL_SetSurfacePalette(s, p);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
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

/* ---- PixelFormatDetails -------------------------------------------------- */

#define DETAILS(obj) (&((FormatDetailsObject *)(obj))->details)

/* The palette argument of map_rgba()/get_rgba(): checks it and returns it in
   *out, NULL for None. Must be called with st->lock held. Returns a static
   ValueError message, or NULL. */
static const char *
details_palette(ModuleState *st, const SDL_PixelFormatDetails *d, PyObject *obj, SDL_Palette **out)
{
    const char *errmsg = NULL;
    *out = NULL;
    if (obj != Py_None) {
        *out = palette_ptr(st, obj, &errmsg);
        if (!*out) {
            return errmsg;
        }
    }
    if (SDL_ISPIXELFORMAT_INDEXED(d->format)) {
        if (!*out) {
            return "a palette is required for indexed formats";
        }
        if ((*out)->ncolors > (1 << d->bits_per_pixel)) {
            return "palette has more colors than the format can index";
        }
    } else if (!(d->Rmask | d->Gmask | d->Bmask | d->Amask)) {
        return "this pixel format has no packed color channels";
    }
    return NULL;
}

static int
details_check_palette_type(ModuleState *st, PyObject *obj)
{
    if (obj != Py_None && !PyObject_TypeCheck(obj, (PyTypeObject *)st->t_palette)) {
        PyErr_SetString(PyExc_TypeError, "palette must be a Palette or None");
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(
    map_rgba_doc,
    "map_rgba(r, g, b, a=255, *, palette=None) -> int\n"
    "map_rgba(color, *, palette=None) -> int\n\n"
    "Return the pixel value of a color. Indexed formats need a palette and give the index\n"
    "of the closest entry.");

static PyObject *
FormatDetails_map_rgba(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"r", "g", "b", "a", "palette", NULL};
    PyObject *r = NULL;
    PyObject *g = NULL;
    PyObject *b = NULL;
    PyObject *a = NULL;
    PyObject *palette = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|OOO$O:map_rgba", kwlist, &r, &g, &b, &a,
                                     &palette)) {
        return NULL;
    }
    SDL_Color c;
    if (!g && !b && !a) {
        if (pysdl3_parse_color(r, &c, "color") < 0) {
            return NULL;
        }
    } else if (!g || !b) {
        PyErr_SetString(PyExc_TypeError, "map_rgba() takes a color or r, g, b[, a]");
        return NULL;
    } else {
        PyObject *values = a ? PyTuple_Pack(4, r, g, b, a) : PyTuple_Pack(3, r, g, b);
        int failed = values ? pysdl3_parse_color(values, &c, "color") : -1;
        Py_XDECREF(values);
        if (failed) {
            return NULL;
        }
    }
    if (details_check_palette_type(st, palette) < 0) {
        return NULL;
    }
    const SDL_PixelFormatDetails *d = DETAILS(self_obj);
    Uint32 pixel = 0;
    PYSDL3_LOCK(st);
    SDL_Palette *p = NULL;
    const char *errmsg = details_palette(st, d, palette, &p);
    if (!errmsg) {
        pixel = SDL_MapRGBA(d, p, c.r, c.g, c.b, c.a);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLong(pixel);
}

PyDoc_STRVAR(get_rgba_doc, "get_rgba(pixel, palette=None) -> ColorTuple\n\n"
                           "Return the (r, g, b, a) color of a pixel value. Indexed formats need\n"
                           "a palette.");

static PyObject *
FormatDetails_get_rgba(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"pixel", "palette", NULL};
    PyObject *pixel_obj = NULL;
    PyObject *palette = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|O:get_rgba", kwlist, &pixel_obj, &palette)) {
        return NULL;
    }
    unsigned long long pixel = PyLong_AsUnsignedLongLong(pixel_obj);
    if (PyErr_Occurred()) {
        return NULL;
    }
    if (pixel > SDL_MAX_UINT32) {
        PyErr_SetString(PyExc_OverflowError, "pixel does not fit in 32 bits");
        return NULL;
    }
    if (details_check_palette_type(st, palette) < 0) {
        return NULL;
    }
    const SDL_PixelFormatDetails *d = DETAILS(self_obj);
    SDL_Color c = {0, 0, 0, 0};
    PYSDL3_LOCK(st);
    SDL_Palette *p = NULL;
    const char *errmsg = details_palette(st, d, palette, &p);
    if (!errmsg && SDL_ISPIXELFORMAT_INDEXED(d->format) && pixel >= (unsigned)p->ncolors) {
        errmsg = "pixel is not an index into the palette";
    }
    if (!errmsg) {
        SDL_GetRGBA((Uint32)pixel, d, p, &c.r, &c.g, &c.b, &c.a);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_build_color(c.r, c.g, c.b, c.a);
}

static PyObject *
FormatDetails_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return PyLong_FromUnsignedLong((unsigned long)DETAILS(self_obj)->format);
}

static PyObject *
FormatDetails_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return PyUnicode_FromString(SDL_GetPixelFormatName(DETAILS(self_obj)->format));
}

static PyObject *
FormatDetails_get_bits_per_pixel(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return PyLong_FromLong(DETAILS(self_obj)->bits_per_pixel);
}

static PyObject *
FormatDetails_get_bytes_per_pixel(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return PyLong_FromLong(DETAILS(self_obj)->bytes_per_pixel);
}

static PyObject *
FormatDetails_get_masks(PyObject *self_obj, void *Py_UNUSED(closure))
{
    const SDL_PixelFormatDetails *d = DETAILS(self_obj);
    return Py_BuildValue("(IIII)", d->Rmask, d->Gmask, d->Bmask, d->Amask);
}

static PyObject *
FormatDetails_get_bits(PyObject *self_obj, void *Py_UNUSED(closure))
{
    const SDL_PixelFormatDetails *d = DETAILS(self_obj);
    return Py_BuildValue("(BBBB)", d->Rbits, d->Gbits, d->Bbits, d->Abits);
}

static PyObject *
FormatDetails_get_shifts(PyObject *self_obj, void *Py_UNUSED(closure))
{
    const SDL_PixelFormatDetails *d = DETAILS(self_obj);
    return Py_BuildValue("(BBBB)", d->Rshift, d->Gshift, d->Bshift, d->Ashift);
}

static PyObject *
FormatDetails_new(PyTypeObject *Py_UNUSED(type), PyObject *Py_UNUSED(args),
                  PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_TypeError, "use sdl3.get_pixel_format_details()");
    return NULL;
}

static void
FormatDetails_dealloc(PyObject *self_obj)
{
    PyTypeObject *type = Py_TYPE(self_obj);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

static PyObject *
FormatDetails_repr(PyObject *self_obj)
{
    return PyUnicode_FromFormat("<PixelFormatDetails %s>",
                                SDL_GetPixelFormatName(DETAILS(self_obj)->format));
}

static PyMethodDef FormatDetails_methods[] = {
    {"map_rgba", (PyCFunction)(void (*)(void))FormatDetails_map_rgba, METH_VARARGS | METH_KEYWORDS,
     map_rgba_doc},
    {"get_rgba", (PyCFunction)(void (*)(void))FormatDetails_get_rgba, METH_VARARGS | METH_KEYWORDS,
     get_rgba_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef FormatDetails_getset[] = {
    {"format", FormatDetails_get_format, NULL, "SDL_PixelFormat value.", NULL},
    {"name", FormatDetails_get_name, NULL, "SDL name of the format.", NULL},
    {"bits_per_pixel", FormatDetails_get_bits_per_pixel, NULL, "Bits per pixel.", NULL},
    {"bytes_per_pixel", FormatDetails_get_bytes_per_pixel, NULL, "Bytes per pixel.", NULL},
    {"masks", FormatDetails_get_masks, NULL, "(r, g, b, a) bit masks.", NULL},
    {"bits", FormatDetails_get_bits, NULL, "(r, g, b, a) channel widths in bits.", NULL},
    {"shifts", FormatDetails_get_shifts, NULL, "(r, g, b, a) channel shifts.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot FormatDetails_slots[] = {
    {Py_tp_doc, (void *)"Immutable description of a pixel format, from\n"
                        "get_pixel_format_details()."},
    {Py_tp_new, FormatDetails_new},
    {Py_tp_dealloc, FormatDetails_dealloc},
    {Py_tp_repr, FormatDetails_repr},
    {Py_tp_methods, FormatDetails_methods},
    {Py_tp_getset, FormatDetails_getset},
    {0, NULL},
};

static PyType_Spec FormatDetails_spec = {
    "sdl3.PixelFormatDetails", sizeof(FormatDetailsObject), 0,
    Py_TPFLAGS_DEFAULT,        FormatDetails_slots,
};

/* ---- Module functions ---------------------------------------------------- */

PyDoc_STRVAR(get_pixel_format_name_doc,
             "get_pixel_format_name(format) -> str\n\n"
             "SDL name of a pixel format, \"SDL_PIXELFORMAT_UNKNOWN\" if it is not one.");

static PyObject *
get_pixel_format_name(PyObject *Py_UNUSED(module), PyObject *args)
{
    unsigned int format = 0;
    if (!PyArg_ParseTuple(args, "I:get_pixel_format_name", &format)) {
        return NULL;
    }
    return PyUnicode_FromString(SDL_GetPixelFormatName((SDL_PixelFormat)format));
}

PyDoc_STRVAR(get_pixel_format_details_doc,
             "get_pixel_format_details(format) -> PixelFormatDetails\n\n"
             "Describe a pixel format. Raises ValueError for an unknown format.");

static PyObject *
get_pixel_format_details(PyObject *module, PyObject *args)
{
    unsigned int format = 0;
    if (!PyArg_ParseTuple(args, "I:get_pixel_format_details", &format)) {
        return NULL;
    }
    /* Other values can describe channels too wide for SDL_GetRGBA()'s tables. */
    if (strcmp(SDL_GetPixelFormatName((SDL_PixelFormat)format), "SDL_PIXELFORMAT_UNKNOWN") == 0) {
        PyErr_Format(PyExc_ValueError, "unknown pixel format: %u", format);
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    PyTypeObject *type = (PyTypeObject *)st->t_pixel_format_details;
    FormatDetailsObject *self = (FormatDetailsObject *)type->tp_alloc(type, 0);
    if (!self) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    const SDL_PixelFormatDetails *d = SDL_GetPixelFormatDetails((SDL_PixelFormat)format);
    if (d) {
        self->details = *d;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!d) {
        Py_DECREF(self);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)self;
}

static PyMethodDef pixels_methods[] = {
    {"get_pixel_format_name", get_pixel_format_name, METH_VARARGS, get_pixel_format_name_doc},
    {"get_pixel_format_details", get_pixel_format_details, METH_VARARGS,
     get_pixel_format_details_doc},
    {NULL, NULL, 0, NULL}};

int
sdl_pixels_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_palette = pysdl3_type_from_module(m, &Palette_spec);
    if (!st->t_palette || PyModule_AddObjectRef(m, "Palette", st->t_palette) < 0) {
        return -1;
    }
    st->t_pixel_format_details = pysdl3_type_from_module(m, &FormatDetails_spec);
    if (!st->t_pixel_format_details ||
        PyModule_AddObjectRef(m, "PixelFormatDetails", st->t_pixel_format_details) < 0) {
        return -1;
    }
    /* The other PIXELFORMAT_* constants are added by render.c. */
#define PYSDL3_FORMAT(name)                                                                        \
    {                                                                                              \
        "PIXELFORMAT_" #name, SDL_PIXELFORMAT_##name                                               \
    }
    static const struct {
        const char *name;
        SDL_PixelFormat value;
    } formats[] = {
        PYSDL3_FORMAT(UNKNOWN),     PYSDL3_FORMAT(INDEX1LSB),     PYSDL3_FORMAT(INDEX1MSB),
        PYSDL3_FORMAT(INDEX2LSB),   PYSDL3_FORMAT(INDEX2MSB),     PYSDL3_FORMAT(INDEX4LSB),
        PYSDL3_FORMAT(INDEX4MSB),   PYSDL3_FORMAT(INDEX8),        PYSDL3_FORMAT(RGB332),
        PYSDL3_FORMAT(XRGB4444),    PYSDL3_FORMAT(ARGB4444),      PYSDL3_FORMAT(ARGB1555),
        PYSDL3_FORMAT(RGB565),      PYSDL3_FORMAT(BGR565),        PYSDL3_FORMAT(BGR24),
        PYSDL3_FORMAT(XRGB8888),    PYSDL3_FORMAT(XBGR8888),      PYSDL3_FORMAT(RGBX8888),
        PYSDL3_FORMAT(ARGB2101010), PYSDL3_FORMAT(RGBA128_FLOAT), PYSDL3_FORMAT(ARGB32),
        PYSDL3_FORMAT(BGRA32),      PYSDL3_FORMAT(ABGR32),
    };
#undef PYSDL3_FORMAT
    for (size_t i = 0; i < SDL_arraysize(formats); i++) {
        if (PyModule_AddIntConstant(m, formats[i].name, (long)formats[i].value) < 0) {
            return -1;
        }
    }
    return PyModule_AddFunctions(m, pixels_methods);
}
