#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_TTF

typedef struct {
    PyObject_HEAD
    TTF_Font *font;
    unsigned long gen;
} FontObject;

static void
font_close_locked(FontObject *self, ModuleState *st)
{
    if (self->font && self->gen == st->generation) {
        TTF_CloseFont(self->font);
    }
    self->font = NULL;
    self->gen = 0;
}

static TTF_Font *
font_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_font)) {
        *errmsg = "expected a Font";
        return NULL;
    }
    FontObject *f = (FontObject *)obj;
    if (f->gen != st->generation) {
        f->font = NULL;
    }
    if (!f->font) {
        *errmsg = "Font is closed";
        return NULL;
    }
    return f->font;
}

static int
ensure_ttf_init_locked(ModuleState *st, char *errbuf, size_t errbuf_size)
{
    if (st->ttf_initialized) {
        return 0;
    }
    SDL_ClearError();
    if (!TTF_Init()) {
        pysdl3_capture_error(errbuf, errbuf_size);
        return -1;
    }
    st->ttf_initialized = 1;
    return 0;
}

static PyObject *
Font_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    FontObject *self = (FontObject *)type->tp_alloc(type, 0);
    if (self) {
        self->font = NULL;
    }
    return (PyObject *)self;
}

static int
Font_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"path", "size", NULL};
    PyObject *path_bytes = NULL;
    float size = 24.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|f:Font", kwlist, PyUnicode_FSConverter,
                                     &path_bytes, &size)) {
        return -1;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    FontObject *self = (FontObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_ttf_init_locked(st, errbuf, sizeof errbuf) < 0) {
        result = -1;
    } else {
        font_close_locked(self, st);
        SDL_ClearError();
        self->font = TTF_OpenFont(path, size);
        if (!self->font) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else {
            self->gen = st->generation;
        }
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
Font_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        font_close_locked((FontObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Font_size_doc, "Font point size (read/write).");

static PyObject *
Font_get_size(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float size = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        size = TTF_GetFontSize(font);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyFloat_FromDouble((double)size);
}

static int
Font_set_size(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete size");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    float size = (float)PyFloat_AsDouble(value);
    if (PyErr_Occurred()) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        ok = TTF_SetFontSize(font, size);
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

PyDoc_STRVAR(Font_style_doc, "Font style flags (read/write).");

static PyObject *
Font_get_style(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    long style = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        style = (long)TTF_GetFontStyle(font);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(style);
}

static int
Font_set_style(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete style");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    long style = PyLong_AsLong(value);
    if (style == -1 && PyErr_Occurred()) {
        return -1;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        TTF_SetFontStyle(font, (TTF_FontStyleFlags)style);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(
    Font_measure_doc,
    "measure(text: str) -> tuple[int, int]\n\nReturn the rendered (width, height) of text.");

static PyObject *
Font_measure(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"text", NULL};
    const char *text;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:measure", kwlist, &text)) {
        return NULL;
    }
    int w = 0, h = 0;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        SDL_ClearError();
        ok = TTF_GetStringSize(font, text, 0, &w, &h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return Py_BuildValue("(ii)", w, h);
}

PyDoc_STRVAR(Font_render_text_doc,
             "render_text(text: str, color=(255, 255, 255, 255)) -> Surface\n\n"
             "Render text to a new blended Surface.");

static PyObject *
Font_render_text(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"text", "color", NULL};
    const char *text;
    PyObject *color_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|O:render_text", kwlist, &text, &color_obj)) {
        return NULL;
    }
    SDL_Color color = {255, 255, 255, 255};
    if (color_obj != Py_None) {
        PyObject *seq = PySequence_Fast(color_obj, "color must be a sequence of 3 or 4 ints");
        if (!seq) {
            return NULL;
        }
        Py_ssize_t n = PySequence_Fast_GET_SIZE(seq);
        if (n != 3 && n != 4) {
            Py_DECREF(seq);
            PyErr_SetString(PyExc_ValueError, "color must have 3 or 4 components");
            return NULL;
        }
        long comps[4] = {0, 0, 0, 255};
        for (Py_ssize_t i = 0; i < n; i++) {
            comps[i] = PyLong_AsLong(PySequence_Fast_GET_ITEM(seq, i));
            if ((comps[i] == -1 && PyErr_Occurred()) || comps[i] < 0 || comps[i] > 255) {
                Py_DECREF(seq);
                if (!PyErr_Occurred()) {
                    PyErr_SetString(PyExc_ValueError, "color components must be in range 0..255");
                }
                return NULL;
            }
        }
        Py_DECREF(seq);
        color.r = (Uint8)comps[0];
        color.g = (Uint8)comps[1];
        color.b = (Uint8)comps[2];
        color.a = (Uint8)comps[3];
    }
    SurfaceObject *wrapped = pysdl3_surface_alloc(st);
    if (!wrapped) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        SDL_ClearError();
        SDL_Surface *surface = TTF_RenderText_Blended(font, text, 0, color);
        if (!surface) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            wrapped->surface = surface;
            wrapped->gen = st->generation;
            ok = true;
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        Py_DECREF(wrapped);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(Font_close_doc, "close() -> None\n\nClose and free the font.");

static PyObject *
Font_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    font_close_locked((FontObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Font_enter_doc, "__enter__() -> Font\n\nReturn self for use as a context manager.");

static PyObject *
Font_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    font_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Font_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the font on context exit.");

static PyObject *
Font_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Font_close(self_obj, NULL);
}

static PyMethodDef Font_methods[] = {{"measure", (PyCFunction)(void (*)(void))Font_measure,
                                      METH_VARARGS | METH_KEYWORDS, Font_measure_doc},
                                     {"render_text", (PyCFunction)(void (*)(void))Font_render_text,
                                      METH_VARARGS | METH_KEYWORDS, Font_render_text_doc},
                                     {"close", Font_close, METH_NOARGS, Font_close_doc},
                                     {"__enter__", Font_enter, METH_NOARGS, Font_enter_doc},
                                     {"__exit__", Font_exit, METH_VARARGS, Font_exit_doc},
                                     {NULL, NULL, 0, NULL}};

static PyGetSetDef Font_getset[] = {{"size", Font_get_size, Font_set_size, Font_size_doc, NULL},
                                    {"style", Font_get_style, Font_set_style, Font_style_doc, NULL},
                                    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Font_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float size = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        size = TTF_GetFontSize(font);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Font closed>");
    }
    char buf[64];
    snprintf(buf, sizeof buf, "<Font size=%.1f>", (double)size);
    return PyUnicode_FromString(buf);
}

static PyType_Slot Font_slots[] = {
    {Py_tp_doc, (void *)"Font(path: str | os.PathLike[str], size: float = 24.0)\n\n"
                        "An SDL3_ttf font. Supports the context manager protocol."},
    {Py_tp_new, Font_new},
    {Py_tp_init, Font_init},
    {Py_tp_dealloc, Font_dealloc},
    {Py_tp_repr, Font_repr},
    {Py_tp_methods, Font_methods},
    {Py_tp_getset, Font_getset},
    {0, NULL},
};

static PyType_Spec Font_spec = {
    "sdl3.ttf.Font", sizeof(FontObject), 0, Py_TPFLAGS_DEFAULT, Font_slots,
};

static int
add_const(PyObject *m, const char *name, long value)
{
    PyObject *v = PyLong_FromLong(value);
    if (!v) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, v);
    Py_DECREF(v);
    return rc;
}

#endif /* PYSDL3_HAS_TTF */

int
sdl_ttf_module(PyObject *m)
{
#if PYSDL3_HAS_TTF
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_font = pysdl3_type_from_module(m, &Font_spec);
    if (!st->t_font) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Font", st->t_font) < 0) {
        return -1;
    }
    if (add_const(m, "TTF_STYLE_NORMAL", TTF_STYLE_NORMAL) < 0 ||
        add_const(m, "TTF_STYLE_BOLD", TTF_STYLE_BOLD) < 0 ||
        add_const(m, "TTF_STYLE_ITALIC", TTF_STYLE_ITALIC) < 0 ||
        add_const(m, "TTF_STYLE_UNDERLINE", TTF_STYLE_UNDERLINE) < 0 ||
        add_const(m, "TTF_STYLE_STRIKETHROUGH", TTF_STYLE_STRIKETHROUGH) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_ttf_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
