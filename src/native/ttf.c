#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>
#include <string.h>

#if PYSDL3_HAS_TTF

typedef struct FontObject {
    PyObject_HEAD
    TTF_Font *font;
    void *data; /* SDL_malloc'd copy of the font file; SDL_ttf reads it until closed */
    struct FontObject *prev, *next; /* open fonts, st->fonts */
} FontObject;

/* Returns the data the font was reading from: SDL_free() it after unlocking. */
static void *
font_close_locked(FontObject *self, ModuleState *st)
{
    if (self->font) {
        TTF_CloseFont(self->font);
        self->font = NULL;
        if (self->prev) {
            self->prev->next = self->next;
        } else {
            st->fonts = self->next;
        }
        if (self->next) {
            self->next->prev = self->prev;
        }
        self->prev = self->next = NULL;
    }
    void *data = self->data;
    self->data = NULL;
    return data;
}

/* quit(): TTF_CloseFont() is not safe after TTF_Quit(). The data stays with its
   object until close() or dealloc. */
void
pysdl3_ttf_quit(ModuleState *st)
{
    while (st->fonts) {
        FontObject *font = st->fonts;
        void *data = font->data;
        font->data = NULL;
        font_close_locked(font, st);
        font->data = data;
    }
}

static TTF_Font *
font_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_font)) {
        *errmsg = "expected a Font";
        return NULL;
    }
    FontObject *f = (FontObject *)obj;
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

/* Open from `path`, or from `size` bytes at `data` (which the font then owns).
   Call with the lock held; the new font is linked into st->fonts. */
static int
font_open_locked(FontObject *self, ModuleState *st, const char *path, void *data, size_t size,
                 float ptsize, char *errbuf, size_t errbuf_size)
{
    if (ensure_ttf_init_locked(st, errbuf, errbuf_size) < 0) {
        return -1;
    }
    SDL_ClearError();
    if (path) {
        self->font = TTF_OpenFont(path, ptsize);
    } else {
        /* closeio: SDL_ttf closes the stream, also when opening fails. */
        SDL_IOStream *io = SDL_IOFromConstMem(data, size);
        self->font = io ? TTF_OpenFontIO(io, true, ptsize) : NULL;
    }
    if (!self->font) {
        pysdl3_capture_error(errbuf, errbuf_size);
        return -1;
    }
    self->data = data;
    self->prev = NULL;
    self->next = st->fonts;
    if (self->next) {
        self->next->prev = self;
    }
    st->fonts = self;
    return 0;
}

static PyObject *
Font_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0); /* zeroed */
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
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    void *old = font_close_locked(self, st);
    int result = font_open_locked(self, st, path, NULL, 0, size, errbuf, sizeof errbuf);
    PYSDL3_UNLOCK(st);
    SDL_free(old);
    Py_DECREF(path_bytes);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

PyDoc_STRVAR(Font_from_bytes_doc,
             "from_bytes(data, size: float = 24.0) -> Font\n\n"
             "Open a font from the contents of a font file in a bytes-like object. The font\n"
             "keeps its own copy of the data.");

static PyObject *
Font_from_bytes(PyObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", "size", NULL};
    Py_buffer view;
    float size = 24.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|f:from_bytes", kwlist, &view, &size)) {
        return NULL;
    }
    size_t length = (size_t)view.len;
    void *data = NULL;
    FontObject *self = NULL;
    if (!length) {
        PyErr_SetString(PyExc_ValueError, "font data is empty");
    } else {
        data = SDL_malloc(length);
        if (!data) {
            PyErr_NoMemory();
        } else {
            memcpy(data, view.buf, length);
            self = (FontObject *)Font_new((PyTypeObject *)cls, NULL, NULL);
        }
    }
    PyBuffer_Release(&view);
    ModuleState *st = self ? pysdl3_state((PyObject *)self) : NULL;
    if (!st) {
        SDL_free(data);
        Py_XDECREF(self);
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    int result = font_open_locked(self, st, NULL, data, length, size, errbuf, sizeof errbuf);
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        SDL_free(data);
        Py_DECREF(self);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)self;
}

PyDoc_STRVAR(Font_from_io_doc,
             "from_io(stream: IOStream, size: float = 24.0) -> Font\n\n"
             "Open a font from an IOStream. Everything from the current position to the end is\n"
             "read into memory at once; the stream is not closed and is no longer needed.");

static PyObject *
Font_from_io(PyObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"stream", "size", NULL};
    PyObject *stream;
    float size = 24.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|f:from_io", kwlist, &stream, &size)) {
        return NULL;
    }
    FontObject *self = (FontObject *)Font_new((PyTypeObject *)cls, NULL, NULL);
    ModuleState *st = self ? pysdl3_state((PyObject *)self) : NULL;
    if (!st) {
        Py_XDECREF(self);
        return NULL;
    }
    if (!PyObject_TypeCheck(stream, (PyTypeObject *)st->t_iostream)) {
        Py_DECREF(self);
        PyErr_SetString(PyExc_TypeError, "stream must be an IOStream");
        return NULL;
    }
    void *data = NULL;
    int result = -1;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_IOStream *io = pysdl3_iostream_ptr(st, stream, &errmsg);
    if (io) {
        size_t length = 0;
        SDL_ClearError();
        data = SDL_LoadFile_IO(io, &length, false);
        SDL_IOStatus status = SDL_GetIOStatus(io);
        if (!data || status == SDL_IO_STATUS_ERROR || status == SDL_IO_STATUS_WRITEONLY) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else if (!length) {
            errmsg = "font data is empty";
        } else {
            result = font_open_locked(self, st, NULL, data, length, size, errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        SDL_free(data);
        Py_DECREF(self);
        if (errmsg) {
            PyErr_SetString(PyExc_ValueError, errmsg);
            return NULL;
        }
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)self;
}

static void
Font_dealloc(PyObject *self_obj)
{
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        void *data = font_close_locked((FontObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
        SDL_free(data);
    }
    type->tp_free(self_obj);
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

/* Integer and boolean properties, told apart by the getset closure. */
enum {
    FONT_ASCENT,
    FONT_DESCENT,
    FONT_HEIGHT,
    FONT_LINE_SKIP,
    FONT_OUTLINE,
    FONT_KERNING,
    FONT_HINTING,
};

static int font_metric_ids[] = {FONT_ASCENT,  FONT_DESCENT, FONT_HEIGHT, FONT_LINE_SKIP,
                                FONT_OUTLINE, FONT_KERNING, FONT_HINTING};

static PyObject *
Font_get_metric(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int which = *(const int *)closure;
    long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        switch (which) {
        case FONT_ASCENT:
            value = TTF_GetFontAscent(font);
            break;
        case FONT_DESCENT:
            value = TTF_GetFontDescent(font);
            break;
        case FONT_HEIGHT:
            value = TTF_GetFontHeight(font);
            break;
        case FONT_LINE_SKIP:
            value = TTF_GetFontLineSkip(font);
            break;
        case FONT_OUTLINE:
            value = TTF_GetFontOutline(font);
            break;
        case FONT_KERNING:
            value = TTF_GetFontKerning(font);
            break;
        default:
            value = (long)TTF_GetFontHinting(font);
            break;
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return which == FONT_KERNING ? PyBool_FromLong(value) : PyLong_FromLong(value);
}

/* An integer in 0..max, or -1 with an exception set. */
static int
parse_bounded_int(PyObject *obj, int max, const char *what)
{
    PyObject *index = PyNumber_Index(obj);
    if (!index) {
        return -1;
    }
    int overflow = 0;
    long value = PyLong_AsLongAndOverflow(index, &overflow);
    Py_DECREF(index);
    if (overflow || value < 0 || value > max) {
        PyErr_Format(PyExc_ValueError, "%s must be between 0 and %d", what, max);
        return -1;
    }
    return (int)value;
}

static int
Font_set_metric(PyObject *self_obj, PyObject *value, void *closure)
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete a font property");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    int which = *(const int *)closure;
    int number;
    switch (which) {
    case FONT_LINE_SKIP:
        number = parse_bounded_int(value, INT_MAX / 1024, "line_skip");
        break;
    case FONT_OUTLINE:
        /* SDL_ttf computes outline * 64 in an int. */
        number = parse_bounded_int(value, 1024, "outline");
        break;
    case FONT_KERNING:
        number = PyObject_IsTrue(value);
        break;
    default:
        number = parse_bounded_int(value, TTF_HINTING_LIGHT_SUBPIXEL, "hinting");
        break;
    }
    if (number < 0) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    TTF_Font *font = font_ptr(st, self_obj, &errmsg);
    if (font) {
        SDL_ClearError();
        switch (which) {
        case FONT_LINE_SKIP:
            TTF_SetFontLineSkip(font, number);
            break;
        case FONT_OUTLINE:
            ok = TTF_SetFontOutline(font, number);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
            break;
        case FONT_KERNING:
            TTF_SetFontKerning(font, number != 0);
            break;
        default:
            TTF_SetFontHinting(font, (TTF_HintingFlags)number);
            break;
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
             "render_text(text: str, color=None, *, fg=None, bg=None, mode='blended', "
             "wrap_length=None) -> Surface\n\n"
             "Render text to a new Surface. color (alias: fg) is the text color, white by\n"
             "default. Colors are a Color, an FColor or 3 or 4 components from 0 to 255 as a\n"
             "sequence or dict.\n\n"
             "mode is 'blended' (32-bit with alpha), 'solid' (8-bit, transparent background),\n"
             "'shaded' (8-bit, on bg) or 'lcd' (32-bit subpixel, on bg). bg is accepted by\n"
             "'shaded' and 'lcd' only and defaults to black.\n\n"
             "wrap_length wraps at that width in pixels and at newlines; 0 wraps at newlines\n"
             "only. None renders a single line. Text of more than one line gives a surface\n"
             "wrap_length pixels wide, so it is limited to 16384.");

/* SDL_ttf makes multi-line surfaces as wide as the wrap width. */
#define MAX_WRAP_LENGTH 16384

enum { RENDER_SOLID, RENDER_SHADED, RENDER_BLENDED, RENDER_LCD };

/* SDL_ttf computes the height of wrapped text and the position of each line in an
   int, and draws outside of the surface if that overflows. A line takes at least one
   byte of text. Call with the lock held. */
static bool
wrapped_height_fits(TTF_Font *font, const char *text)
{
    Uint64 lines = (Uint64)SDL_strlen(text) + 2;
    int skip = SDL_max(TTF_GetFontLineSkip(font), 1);
    int height = SDL_max(TTF_GetFontHeight(font), 0);
    return lines <= (Uint64)(INT_MAX - height) / (Uint64)skip;
}

static SDL_Surface *
render_locked(TTF_Font *font, const char *text, int mode, SDL_Color fg, SDL_Color bg, int wrap)
{
    /* wrap < 0: single line */
    switch (mode) {
    case RENDER_SOLID:
        return wrap < 0 ? TTF_RenderText_Solid(font, text, 0, fg)
                        : TTF_RenderText_Solid_Wrapped(font, text, 0, fg, wrap);
    case RENDER_SHADED:
        return wrap < 0 ? TTF_RenderText_Shaded(font, text, 0, fg, bg)
                        : TTF_RenderText_Shaded_Wrapped(font, text, 0, fg, bg, wrap);
    case RENDER_LCD:
        return wrap < 0 ? TTF_RenderText_LCD(font, text, 0, fg, bg)
                        : TTF_RenderText_LCD_Wrapped(font, text, 0, fg, bg, wrap);
    default:
        return wrap < 0 ? TTF_RenderText_Blended(font, text, 0, fg)
                        : TTF_RenderText_Blended_Wrapped(font, text, 0, fg, wrap);
    }
}

static PyObject *
Font_render_text(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"text", "color", "fg", "bg", "mode", "wrap_length", NULL};
    const char *text;
    PyObject *color_obj = Py_None;
    PyObject *fg_obj = Py_None;
    PyObject *bg_obj = Py_None;
    PyObject *wrap_obj = Py_None;
    const char *mode_name = "blended";
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|O$OOsO:render_text", kwlist, &text, &color_obj,
                                     &fg_obj, &bg_obj, &mode_name, &wrap_obj)) {
        return NULL;
    }
    static const char *const modes[] = {"solid", "shaded", "blended", "lcd"};
    int mode = 0;
    while (mode < 4 && strcmp(mode_name, modes[mode]) != 0) {
        mode++;
    }
    if (mode == 4) {
        PyErr_Format(PyExc_ValueError,
                     "mode must be 'solid', 'shaded', 'blended' or 'lcd', not '%s'", mode_name);
        return NULL;
    }
    if (fg_obj != Py_None) {
        if (color_obj != Py_None) {
            PyErr_SetString(PyExc_TypeError, "pass either color or fg, not both");
            return NULL;
        }
        color_obj = fg_obj;
    }
    SDL_Color fg = {255, 255, 255, 255};
    if (color_obj != Py_None &&
        pysdl3_parse_color(color_obj, &fg, fg_obj != Py_None ? "fg" : "color") < 0) {
        return NULL;
    }
    SDL_Color bg = {0, 0, 0, 255};
    if (bg_obj != Py_None) {
        if (mode != RENDER_SHADED && mode != RENDER_LCD) {
            PyErr_SetString(PyExc_ValueError, "bg is only used by the 'shaded' and 'lcd' modes");
            return NULL;
        }
        if (pysdl3_parse_color(bg_obj, &bg, "bg") < 0) {
            return NULL;
        }
    }
    int wrap = -1;
    if (wrap_obj != Py_None) {
        wrap = parse_bounded_int(wrap_obj, MAX_WRAP_LENGTH, "wrap_length");
        if (wrap < 0) {
            return NULL;
        }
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
    if (font && wrap >= 0 && !wrapped_height_fits(font, text)) {
        errmsg = "text is too long for this line_skip";
    } else if (font) {
        SDL_ClearError();
        SDL_Surface *surface = render_locked(font, text, mode, fg, bg, wrap);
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
    void *data = font_close_locked((FontObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    SDL_free(data);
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

static PyMethodDef Font_methods[] = {{"from_bytes", (PyCFunction)(void (*)(void))Font_from_bytes,
                                      METH_VARARGS | METH_KEYWORDS | METH_CLASS,
                                      Font_from_bytes_doc},
                                     {"from_io", (PyCFunction)(void (*)(void))Font_from_io,
                                      METH_VARARGS | METH_KEYWORDS | METH_CLASS, Font_from_io_doc},
                                     {"measure", (PyCFunction)(void (*)(void))Font_measure,
                                      METH_VARARGS | METH_KEYWORDS, Font_measure_doc},
                                     {"render_text", (PyCFunction)(void (*)(void))Font_render_text,
                                      METH_VARARGS | METH_KEYWORDS, Font_render_text_doc},
                                     {"close", Font_close, METH_NOARGS, Font_close_doc},
                                     {"__enter__", Font_enter, METH_NOARGS, Font_enter_doc},
                                     {"__exit__", Font_exit, METH_VARARGS, Font_exit_doc},
                                     {NULL, NULL, 0, NULL}};

#define FONT_RO(name, id, doc) {name, Font_get_metric, NULL, PyDoc_STR(doc), &font_metric_ids[id]}
#define FONT_RW(name, id, doc)                                                                     \
    {name, Font_get_metric, Font_set_metric, PyDoc_STR(doc), &font_metric_ids[id]}

static PyGetSetDef Font_getset[] = {
    {"size", Font_get_size, Font_set_size, Font_size_doc, NULL},
    {"style", Font_get_style, Font_set_style, Font_style_doc, NULL},
    FONT_RO("ascent", FONT_ASCENT, "Pixels from the baseline to the top (read-only)."),
    FONT_RO("descent", FONT_DESCENT,
            "Pixels from the baseline to the bottom, usually negative (read-only)."),
    FONT_RO("height", FONT_HEIGHT, "Maximum glyph height in pixels (read-only)."),
    FONT_RW("line_skip", FONT_LINE_SKIP,
            "Pixels between lines of wrapped text (read/write). Changing size, style or\n"
            "outline resets it."),
    FONT_RW("outline", FONT_OUTLINE, "Outline width in pixels, 0 for none (read/write)."),
    FONT_RW("kerning", FONT_KERNING, "Whether kerning is applied (read/write)."),
    FONT_RW("hinting", FONT_HINTING,
            "One of the TTF_HINTING_* constants (read/write). SDL_ttf 3.2 treats\n"
            "TTF_HINTING_LIGHT_SUBPIXEL as TTF_HINTING_LIGHT."),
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
                        "An SDL3_ttf font. Supports the context manager protocol. See also\n"
                        "Font.from_bytes() and Font.from_io()."},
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
        add_const(m, "TTF_STYLE_STRIKETHROUGH", TTF_STYLE_STRIKETHROUGH) < 0 ||
        add_const(m, "TTF_HINTING_NORMAL", TTF_HINTING_NORMAL) < 0 ||
        add_const(m, "TTF_HINTING_LIGHT", TTF_HINTING_LIGHT) < 0 ||
        add_const(m, "TTF_HINTING_MONO", TTF_HINTING_MONO) < 0 ||
        add_const(m, "TTF_HINTING_NONE", TTF_HINTING_NONE) < 0 ||
        add_const(m, "TTF_HINTING_LIGHT_SUBPIXEL", TTF_HINTING_LIGHT_SUBPIXEL) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_ttf_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
