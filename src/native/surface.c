#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>
#include <string.h>

static void
surface_unlock_pixels(SurfaceObject *self)
{
    if (self->locked) {
        SDL_UnlockSurface(self->surface);
        self->locked = false;
    }
}

/* Destroy now, or when the last buffer view is released. */
static void
surface_close_locked(SurfaceObject *self)
{
    self->closed = true;
    if (self->exports > 0) {
        return;
    }
    if (self->surface) {
        surface_unlock_pixels(self);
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
    /* Keep the pointer: views may still use it, and dealloc frees it. */
    if (s->closed || s->gen != st->generation || !s->surface) {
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

/* Pixels are only addressable as bytes for packed formats of 8+ bits. */
static bool
surface_format_is_packed(SDL_PixelFormat format)
{
    return !SDL_ISPIXELFORMAT_FOURCC(format) && SDL_BITSPERPIXEL(format) >= 8 &&
           SDL_BYTESPERPIXEL(format) > 0;
}

static ModuleState *
surface_state_from_class(PyTypeObject *cls)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    return (ModuleState *)PyType_GetModuleState(cls);
#else
    PyObject *capsule =
        cls->tp_dict ? PyDict_GetItemString(cls->tp_dict, "__pysdl3_state__") : NULL;
    if (!capsule) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
        return NULL;
    }
    typedef struct {
        ModuleState *state;
        PyObject *module;
    } PySdl3StateBox;
    PySdl3StateBox *box = (PySdl3StateBox *)PyCapsule_GetPointer(capsule, "pysdl3.ModuleState");
    return box ? box->state : NULL;
#endif
}

/* A new, zeroed surface owned by a new wrapper of `type`. */
static SurfaceObject *
surface_create(PyTypeObject *type, ModuleState *st, int width, int height, SDL_PixelFormat format)
{
    if (width < 0 || height < 0) {
        PyErr_SetString(PyExc_ValueError, "width and height must not be negative");
        return NULL;
    }
    SurfaceObject *self = (SurfaceObject *)type->tp_alloc(type, 0);
    if (!self) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    self->surface = SDL_CreateSurface(width, height, format);
    if (self->surface) {
        self->gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!self->surface) {
        Py_DECREF(self);
        pysdl3_raise(st, errbuf);
        return NULL;
    }
    return self;
}

static PyObject *
Surface_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"width", "height", "format", NULL};
    int width = 0;
    int height = 0;
    unsigned int format = SDL_PIXELFORMAT_RGBA32;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii|I:Surface", kwlist, &width, &height,
                                     &format)) {
        return NULL;
    }
    ModuleState *st = surface_state_from_class(type);
    if (!st) {
        return NULL;
    }
    return (PyObject *)surface_create(type, st, width, height, (SDL_PixelFormat)format);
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

/* ---- Buffer protocol ---------------------------------------------------- */

#define HAS_FLAGS(flags, mask) (((flags) & (mask)) == (mask))

/* Fill `view` for the locked surface, or return a static error message. */
static const char *
surface_fill_view(SurfaceObject *self, SDL_Surface *s, Py_buffer *view, int flags)
{
    static char empty[1];
    Py_ssize_t bpp = SDL_BYTESPERPIXEL(s->format);
    view->buf = s->pixels ? s->pixels : (void *)empty;
    view->len = (Py_ssize_t)s->h * s->w * bpp;
    view->itemsize = 1;
    view->readonly = 0;
    view->ndim = bpp == 1 ? 2 : 3;
    view->suboffsets = NULL;
    view->internal = NULL;
    if (!s->pixels && view->len) {
        return "Surface has no accessible pixels";
    }
    /* Rewriting these while views exist is safe: the values never change. */
    self->shape[0] = s->h;
    self->shape[1] = s->w;
    self->shape[2] = bpp;
    self->strides[0] = s->pitch;
    self->strides[1] = bpp;
    self->strides[2] = 1;
    view->shape = self->shape;
    view->strides = self->strides;

    bool c_contig = PyBuffer_IsContiguous(view, 'C');
    if ((!HAS_FLAGS(flags, PyBUF_STRIDES) && !c_contig) ||
        (HAS_FLAGS(flags, PyBUF_C_CONTIGUOUS) && !c_contig) ||
        (HAS_FLAGS(flags, PyBUF_F_CONTIGUOUS) && !PyBuffer_IsContiguous(view, 'F')) ||
        (HAS_FLAGS(flags, PyBUF_ANY_CONTIGUOUS) && !PyBuffer_IsContiguous(view, 'A'))) {
        return "Surface rows are padded (pitch != width * bytes per pixel) or the requested "
               "memory order is not available";
    }
    view->format = HAS_FLAGS(flags, PyBUF_FORMAT) ? "B" : NULL;
    if (!HAS_FLAGS(flags, PyBUF_STRIDES)) {
        view->strides = NULL;
    }
    if (!HAS_FLAGS(flags, PyBUF_ND)) {
        view->shape = NULL;
        view->ndim = 1;
    }
    return NULL;
}

static int
Surface_getbuffer(PyObject *self_obj, Py_buffer *view, int flags)
{
    view->obj = NULL;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    SurfaceObject *self = (SurfaceObject *)self_obj;
    const char *closed = NULL;
    const char *unsupported = NULL;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &closed);
    if (s && !surface_format_is_packed(s->format)) {
        unsupported = "this pixel format cannot be viewed as bytes";
    } else if (s) {
        if (self->exports == 0 && SDL_MUSTLOCK(s)) {
            SDL_ClearError();
            ok = SDL_LockSurface(s);
            self->locked = ok;
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
        if (ok) {
            unsupported = surface_fill_view(self, s, view, flags);
            if (!unsupported) {
                self->exports++;
            } else if (self->exports == 0) {
                surface_unlock_pixels(self);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (closed) {
        PyErr_SetString(PyExc_ValueError, closed);
    } else if (unsupported) {
        PyErr_SetString(PyExc_BufferError, unsupported);
    } else if (!ok) {
        pysdl3_raise(st, errbuf);
    } else {
        view->obj = Py_NewRef(self_obj);
        return 0;
    }
    return -1;
}

static void
Surface_releasebuffer(PyObject *self_obj, Py_buffer *Py_UNUSED(view))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return;
    }
    SurfaceObject *self = (SurfaceObject *)self_obj;
    PYSDL3_LOCK(st);
    if (--self->exports == 0) {
        surface_unlock_pixels(self);
        if (self->closed) {
            surface_close_locked(self);
        }
    }
    PYSDL3_UNLOCK(st);
}

/* ---- __array_interface__ ------------------------------------------------ */

/* The flat bytes behind a surface, padding included. NumPy only keeps a
   reference to the "data" object, so that object itself must hold the export:
   a raw address or a releasable memoryview would dangle after close(). */
typedef struct {
    PyObject_HEAD
    Py_buffer pixels; /* strided view of the Surface */
    Py_ssize_t len;
} SurfaceBytesObject;

static int
SurfaceBytes_getbuffer(PyObject *self_obj, Py_buffer *view, int flags)
{
    SurfaceBytesObject *self = (SurfaceBytesObject *)self_obj;
    return PyBuffer_FillInfo(view, self_obj, self->pixels.buf, self->len, 0, flags);
}

static void
SurfaceBytes_dealloc(PyObject *self_obj)
{
    PyTypeObject *type = Py_TYPE(self_obj);
    PyBuffer_Release(&((SurfaceBytesObject *)self_obj)->pixels);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

static PyType_Slot SurfaceBytes_slots[] = {
    {Py_tp_dealloc, SurfaceBytes_dealloc},
#if PYSDL3_PY_AT_LEAST(3, 9)
    {Py_bf_getbuffer, SurfaceBytes_getbuffer},
#endif
    {0, NULL},
};

static PyType_Spec SurfaceBytes_spec = {
    "sdl3._SurfaceBytes", sizeof(SurfaceBytesObject), 0, Py_TPFLAGS_DEFAULT, SurfaceBytes_slots,
};

static PyObject *
Surface_get_array_interface(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyTypeObject *type = (PyTypeObject *)st->t_surface_bytes;
    SurfaceBytesObject *data = (SurfaceBytesObject *)type->tp_alloc(type, 0);
    if (!data) {
        return NULL;
    }
    Py_buffer *v = &data->pixels;
    if (PyObject_GetBuffer(self_obj, v, PyBUF_STRIDES) < 0) {
        Py_DECREF(data);
        /* NumPy silently skips BufferError here and would wrap the object. */
        if (PyErr_ExceptionMatches(PyExc_BufferError)) {
            PyErr_SetString(PyExc_ValueError, "this pixel format cannot be viewed as bytes");
        }
        return NULL;
    }
    data->len = v->len ? ((v->shape[0] - 1) * v->strides[0]) + (v->shape[1] * v->strides[1]) : 0;
    PyObject *shape;
    PyObject *strides;
    if (v->ndim == 2) {
        shape = Py_BuildValue("(nn)", v->shape[0], v->shape[1]);
        strides = Py_BuildValue("(nn)", v->strides[0], v->strides[1]);
    } else {
        shape = Py_BuildValue("(nnn)", v->shape[0], v->shape[1], v->shape[2]);
        strides = Py_BuildValue("(nnn)", v->strides[0], v->strides[1], v->strides[2]);
    }
    if (strides && PyBuffer_IsContiguous(v, 'C')) {
        Py_DECREF(strides);
        strides = Py_NewRef(Py_None);
    }
    PyObject *result = NULL;
    if (shape && strides) {
        result = Py_BuildValue("{s:i,s:s,s:O,s:O,s:O}", "version", 3, "typestr", "|u1", "shape",
                               shape, "strides", strides, "data", (PyObject *)data);
    }
    Py_XDECREF(shape);
    Py_XDECREF(strides);
    Py_DECREF(data);
    return result;
}

/* ---- Copying from arrays and buffers ------------------------------------ */

/* Copy `height` rows of `row` bytes into an open surface. */
static int
surface_write_rows(ModuleState *st, PyObject *self_obj, const char *src, Py_ssize_t src_pitch)
{
    const char *errmsg = NULL;
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        bool lock = SDL_MUSTLOCK(s) && !((SurfaceObject *)self_obj)->locked;
        SDL_ClearError();
        ok = !lock || SDL_LockSurface(s);
        if (ok) {
            size_t row = (size_t)s->w * SDL_BYTESPERPIXEL(s->format);
            for (int y = 0; row && y < s->h; y++) {
                memmove((Uint8 *)s->pixels + ((size_t)y * (size_t)s->pitch), src + (y * src_pitch),
                        row);
            }
            if (lock) {
                SDL_UnlockSurface(s);
            }
        } else {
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

/* A strided uint8 view of `array`, shape (h, w) or (h, w, channels). */
static int
get_pixel_array(PyObject *array, Py_buffer *view)
{
    /* Ask for the format: without it int8 and bool arrays pass as uint8. */
    if (PyObject_GetBuffer(array, view, PyBUF_RECORDS_RO) < 0) {
        return -1;
    }
    if (view->itemsize != 1 || (view->format && strcmp(view->format, "B") != 0)) {
        PyErr_SetString(PyExc_TypeError, "pixel array must have dtype uint8");
    } else if (view->ndim != 2 && view->ndim != 3) {
        PyErr_SetString(PyExc_ValueError,
                        "pixel array must have shape (height, width[, channels])");
    } else if (view->shape[0] > INT_MAX || view->shape[1] > INT_MAX) {
        PyErr_SetString(PyExc_OverflowError, "pixel array too large");
    } else {
        return 0;
    }
    PyBuffer_Release(view);
    return -1;
}

/* Copy a pixel array of the surface's exact shape into it. */
static int
surface_copy_array(ModuleState *st, PyObject *self_obj, Py_buffer *src)
{
    const char *errmsg = NULL;
    int w = 0, h = 0, bpp = 0;
    bool packed = false;
    PYSDL3_LOCK(st);
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        w = s->w;
        h = s->h;
        packed = surface_format_is_packed(s->format);
        bpp = SDL_BYTESPERPIXEL(s->format);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    Py_ssize_t channels = src->ndim == 3 ? src->shape[2] : 1;
    if (!packed || src->shape[0] != h || src->shape[1] != w || channels != bpp) {
        PyErr_Format(PyExc_ValueError, "pixel array does not match the surface shape (%d, %d, %d)",
                     h, w, bpp);
        return -1;
    }
    /* Flatten outside the lock; this also handles a view of the surface itself. */
    char *flat = PyMem_Malloc(src->len ? (size_t)src->len : 1);
    if (!flat) {
        PyErr_NoMemory();
        return -1;
    }
    int result = PyBuffer_ToContiguous(flat, src, src->len, 'C');
    if (result == 0) {
        result = surface_write_rows(st, self_obj, flat, (Py_ssize_t)w * bpp);
    }
    PyMem_Free(flat);
    return result;
}

PyDoc_STRVAR(Surface_update_doc,
             "update(array) -> None\n\n"
             "Copy a uint8 array of shape (height, width, bytes per pixel) into the surface.\n"
             "Two dimensions are accepted for 1 byte per pixel. Any strides are allowed.");

static PyObject *
Surface_update(PyObject *self_obj, PyObject *array)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Py_buffer src;
    if (get_pixel_array(array, &src) < 0) {
        return NULL;
    }
    int result = surface_copy_array(st, self_obj, &src);
    PyBuffer_Release(&src);
    if (result < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Surface_from_array_doc,
             "from_array(array, format=None) -> Surface\n\n"
             "Create a surface holding a copy of a uint8 array of shape (height, width,\n"
             "channels). format defaults to PIXELFORMAT_RGB24 or PIXELFORMAT_RGBA32.");

static PyObject *
Surface_from_array(PyObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"array", "format", NULL};
    PyObject *array = NULL;
    PyObject *format_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|O:from_array", kwlist, &array, &format_obj)) {
        return NULL;
    }
    unsigned long format = 0;
    if (format_obj != Py_None) {
        format = PyLong_AsUnsignedLong(format_obj);
        if (PyErr_Occurred()) {
            return NULL;
        }
    }
    ModuleState *st = surface_state_from_class((PyTypeObject *)cls);
    if (!st) {
        return NULL;
    }
    Py_buffer src;
    if (get_pixel_array(array, &src) < 0) {
        return NULL;
    }
    Py_ssize_t channels = src.ndim == 3 ? src.shape[2] : 1;
    if (format_obj == Py_None) {
        format = channels == 3 ? SDL_PIXELFORMAT_RGB24 : SDL_PIXELFORMAT_RGBA32;
    }
    SurfaceObject *self = NULL;
    if (format_obj == Py_None && channels != 3 && channels != 4) {
        PyErr_SetString(PyExc_ValueError,
                        "format is required unless the array has 3 or 4 channels");
    } else {
        self = surface_create((PyTypeObject *)cls, st, (int)src.shape[1], (int)src.shape[0],
                              (SDL_PixelFormat)format);
    }
    if (self && surface_copy_array(st, (PyObject *)self, &src) < 0) {
        Py_CLEAR(self);
    }
    PyBuffer_Release(&src);
    return (PyObject *)self;
}

PyDoc_STRVAR(Surface_from_buffer_doc,
             "from_buffer(data, width, height, format, pitch=None) -> Surface\n\n"
             "Create a surface holding a copy of raw pixel bytes. pitch is the length of a row\n"
             "of data in bytes and defaults to width * bytes per pixel.");

static PyObject *
Surface_from_buffer(PyObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", "width", "height", "format", "pitch", NULL};
    Py_buffer data;
    int width = 0;
    int height = 0;
    unsigned int format = 0;
    PyObject *pitch_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*iiI|O:from_buffer", kwlist, &data, &width,
                                     &height, &format, &pitch_obj)) {
        return NULL;
    }
    SurfaceObject *self = NULL;
    ModuleState *st = surface_state_from_class((PyTypeObject *)cls);
    if (!st) {
        goto done;
    }
    if (width < 0 || height < 0 || !surface_format_is_packed((SDL_PixelFormat)format)) {
        PyErr_SetString(PyExc_ValueError,
                        "width and height must not be negative and format must be packed, 8+ bits");
        goto done;
    }
    long long row = (long long)width * SDL_BYTESPERPIXEL((SDL_PixelFormat)format);
    long long pitch = row;
    if (pitch_obj != Py_None) {
        pitch = PyLong_AsLongLong(pitch_obj);
        if (PyErr_Occurred()) {
            goto done;
        }
    }
    /* Written as a division so a huge pitch cannot overflow. */
    if (pitch < row ||
        (row && height &&
         (row > data.len || (height > 1 && pitch > (data.len - row) / (height - 1))))) {
        PyErr_SetString(PyExc_ValueError, "pitch or data is too small for width and height");
        goto done;
    }
    self = surface_create((PyTypeObject *)cls, st, width, height, (SDL_PixelFormat)format);
    if (self && surface_write_rows(st, (PyObject *)self, data.buf, (Py_ssize_t)pitch) < 0) {
        Py_CLEAR(self);
    }
done:
    PyBuffer_Release(&data);
    return (PyObject *)self;
}

PyDoc_STRVAR(Surface_convert_doc,
             "convert(format) -> Surface\n\n"
             "Return an independent copy of the surface in another pixel format. Converting to\n"
             "PIXELFORMAT_INDEX8 maps the colors onto a new 3-3-2 palette.");

/* SDL_ConvertSurface(), except that SDL reads past the end of a palette with fewer
   colors than the pixels can index when the result has more than 8 bits per channel.
   Its conversions to 32-bit formats are safe and lose nothing. Call with the lock held. */
static SDL_Surface *
convert_locked(SDL_Surface *source, SDL_PixelFormat format)
{
    const SDL_Palette *palette = SDL_GetSurfacePalette(source);
    bool wide = SDL_BITSPERPIXEL(format) > 32 || SDL_ISPIXELFORMAT_10BIT(format);
    if (!palette || !wide || palette->ncolors >= (1 << SDL_BITSPERPIXEL(source->format))) {
        return SDL_ConvertSurface(source, format);
    }
    SDL_Surface *rgba = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
    SDL_Surface *result = rgba ? SDL_ConvertSurface(rgba, format) : NULL;
    SDL_DestroySurface(rgba);
    return result;
}

static PyObject *
Surface_convert(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"format", NULL};
    unsigned int format = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "I:convert", kwlist, &format)) {
        return NULL;
    }
    /* SDL only fills a new palette for 8 bits; the smaller ones stay all white. */
    if (SDL_ISPIXELFORMAT_INDEXED(format) && SDL_BITSPERPIXEL(format) < 8) {
        PyErr_SetString(PyExc_ValueError,
                        "converting to an indexed format below 8 bits is not supported");
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SurfaceObject *result = pysdl3_surface_alloc(st);
    if (!result) {
        return NULL;
    }
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    /* Held throughout: SDL changes the source while it converts. */
    SDL_Surface *s = pysdl3_surface_ptr(st, self_obj, &errmsg);
    if (s) {
        SDL_ClearError();
        result->surface = convert_locked(s, (SDL_PixelFormat)format);
        if (result->surface) {
            result->gen = st->generation;
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (result->surface) {
        return (PyObject *)result;
    }
    Py_DECREF(result);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
}

static PyMethodDef Surface_methods[] = {
    {"convert", (PyCFunction)(void (*)(void))Surface_convert, METH_VARARGS | METH_KEYWORDS,
     Surface_convert_doc},
    {"update", Surface_update, METH_O, Surface_update_doc},
    {"from_array", (PyCFunction)(void (*)(void))Surface_from_array,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS, Surface_from_array_doc},
    {"from_buffer", (PyCFunction)(void (*)(void))Surface_from_buffer,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS, Surface_from_buffer_doc},
    {"close", Surface_close, METH_NOARGS, Surface_close_doc},
    {"__enter__", Surface_enter, METH_NOARGS, Surface_enter_doc},
    {"__exit__", Surface_exit, METH_VARARGS, Surface_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Surface_getset[] = {
    {"width", Surface_get_width, NULL, Surface_width_doc, NULL},
    {"height", Surface_get_height, NULL, Surface_height_doc, NULL},
    {"pitch", Surface_get_pitch, NULL, Surface_pitch_doc, NULL},
    {"format", Surface_get_format, NULL, Surface_format_doc, NULL},
    {"palette", pysdl3_surface_get_palette, pysdl3_surface_set_palette,
     "Palette of an indexed surface, or None. Reading returns a new handle to the same\n"
     "palette, so changing its colors changes the surface.",
     NULL},
    {"__array_interface__", Surface_get_array_interface, NULL,
     "NumPy array interface (version 3), zero copy.", NULL},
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
    {Py_tp_doc,
     (void *)"Surface(width, height, format=PIXELFORMAT_RGBA32)\n\n"
             "An SDL3 pixel surface (owned). Supports the context manager and buffer protocols."},
    {Py_tp_new, Surface_new},
    {Py_tp_dealloc, Surface_dealloc},
    {Py_tp_repr, Surface_repr},
    {Py_tp_methods, Surface_methods},
    {Py_tp_getset, Surface_getset},
#if PYSDL3_PY_AT_LEAST(3, 9)
    {Py_bf_getbuffer, Surface_getbuffer},
    {Py_bf_releasebuffer, Surface_releasebuffer},
#endif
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

/* Returns the texture with st->lock HELD, or NULL (unlocked) with an exception
   set. Arguments must be converted before calling. */
static SDL_Texture *
texture_begin(PyObject *self_obj, ModuleState **st_out)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Texture *t = pysdl3_texture_ptr(st, self_obj, &errmsg);
    if (!t) {
        PYSDL3_UNLOCK(st);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    SDL_ClearError(); /* the caller reports through texture_end() */
    *st_out = st;
    return t;
}

/* Releases the lock taken by texture_begin; 0 if ok, else raise SdlError. */
static int
texture_end(ModuleState *st, bool ok)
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

static int
texture_require_value(PyObject *value, const char *name)
{
    if (!value) {
        PyErr_Format(PyExc_AttributeError, "cannot delete %s", name);
        return -1;
    }
    return 0;
}

static PyObject *
Texture_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    SDL_PixelFormat format = t->format;
    (void)texture_end(st, true);
    return PyLong_FromUnsignedLong((unsigned long)format);
}

/* Must be called with st->lock held; -1 if SDL reports no access. */
static int
texture_access(SDL_Texture *t)
{
    return (int)SDL_GetNumberProperty(SDL_GetTextureProperties(t), SDL_PROP_TEXTURE_ACCESS_NUMBER,
                                      -1);
}

static PyObject *
Texture_get_access(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    int access = texture_access(t);
    if (texture_end(st, access >= 0) < 0) {
        return NULL;
    }
    return PyLong_FromLong(access);
}

static PyObject *
Texture_get_blend_mode(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    SDL_BlendMode mode = SDL_BLENDMODE_NONE;
    if (texture_end(st, SDL_GetTextureBlendMode(t, &mode)) < 0) {
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)mode);
}

static int
Texture_set_blend_mode(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (texture_require_value(value, "blend_mode") < 0) {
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
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    return texture_end(st, SDL_SetTextureBlendMode(t, (SDL_BlendMode)mode));
}

static PyObject *
Texture_get_scale_mode(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    SDL_ScaleMode mode = SDL_SCALEMODE_LINEAR;
    if (texture_end(st, SDL_GetTextureScaleMode(t, &mode)) < 0) {
        return NULL;
    }
    return PyLong_FromLong((long)mode);
}

static int
Texture_set_scale_mode(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (texture_require_value(value, "scale_mode") < 0) {
        return -1;
    }
    long mode = PyLong_AsLong(value);
    if (mode == -1 && PyErr_Occurred()) {
        return -1;
    }
    if (mode < SDL_SCALEMODE_NEAREST || mode > SDL_SCALEMODE_PIXELART) {
        PyErr_SetString(PyExc_ValueError, "unknown scale mode");
        return -1;
    }
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    return texture_end(st, SDL_SetTextureScaleMode(t, (SDL_ScaleMode)mode));
}

static PyObject *
Texture_get_color_mod(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    Uint8 r = 0, g = 0, b = 0;
    if (texture_end(st, SDL_GetTextureColorMod(t, &r, &g, &b)) < 0) {
        return NULL;
    }
    return Py_BuildValue("(BBB)", r, g, b);
}

static int
Texture_set_color_mod(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    SDL_Color color;
    if (texture_require_value(value, "color_mod") < 0 ||
        pysdl3_parse_color(value, &color, "color_mod") < 0) {
        return -1;
    }
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    return texture_end(st, SDL_SetTextureColorMod(t, color.r, color.g, color.b));
}

static PyObject *
Texture_get_alpha_mod(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return NULL;
    }
    Uint8 alpha = 0;
    if (texture_end(st, SDL_GetTextureAlphaMod(t, &alpha)) < 0) {
        return NULL;
    }
    return PyLong_FromLong(alpha);
}

static int
Texture_set_alpha_mod(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (texture_require_value(value, "alpha_mod") < 0) {
        return -1;
    }
    long alpha = PyLong_AsLong(value);
    if (alpha == -1 && PyErr_Occurred()) {
        return -1;
    }
    if (alpha < 0 || alpha > 255) {
        PyErr_SetString(PyExc_ValueError, "alpha_mod must be in range 0..255");
        return -1;
    }
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    return texture_end(st, SDL_SetTextureAlphaMod(t, (Uint8)alpha));
}

/* ---- Writing pixels ------------------------------------------------------ */

/* Resolve rect_obj (None: everything) to a non-empty area inside the texture.
   Returns the bytes per pixel, or -1 with an exception set. The size and format
   of a texture never change, so the result stays valid after unlocking. */
static int
texture_region(PyObject *self_obj, PyObject *rect_obj, bool streaming, SDL_Rect *rect)
{
    bool whole = rect_obj == Py_None;
    if (!whole && pysdl3_parse_rect(rect_obj, rect, "rect") < 0) {
        return -1;
    }
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    int w = t->w, h = t->h;
    SDL_PixelFormat format = t->format;
    int access = texture_access(t);
    if (texture_end(st, access >= 0) < 0) {
        return -1;
    }
    if (streaming && access != SDL_TEXTUREACCESS_STREAMING) {
        PyErr_SetString(PyExc_ValueError, "lock() needs a TEXTUREACCESS_STREAMING texture");
        return -1;
    }
    if (!surface_format_is_packed(format)) {
        PyErr_SetString(PyExc_ValueError, "YUV and other FOURCC pixel formats are not supported");
        return -1;
    }
    if (whole) {
        *rect = (SDL_Rect){0, 0, w, h};
    } else if (rect->x < 0 || rect->y < 0 || rect->w <= 0 || rect->h <= 0 || rect->w > w ||
               rect->h > h || rect->x > w - rect->w || rect->y > h - rect->h) {
        /* SDL would clip the rect but still read the data from its first byte. */
        PyErr_Format(PyExc_ValueError, "rect must be a non-empty area inside the %dx%d texture", w,
                     h);
        return -1;
    }
    int bpp = SDL_BYTESPERPIXEL(format);
    if ((long long)rect->w * bpp > INT_MAX || (long long)rect->w * bpp > PY_SSIZE_T_MAX / rect->h) {
        PyErr_SetString(PyExc_OverflowError, "texture area too large");
        return -1;
    }
    return bpp;
}

/* `pixels` holds rect->h rows of `pitch` == rect->w * bytes per pixel bytes. Rows
   are never padded: the OpenGL renderers only support pitches of whole pixels. */
static int
texture_upload(PyObject *self_obj, const SDL_Rect *rect, const void *pixels, int pitch)
{
    ModuleState *st;
    SDL_Texture *t = texture_begin(self_obj, &st);
    if (!t) {
        return -1;
    }
    return texture_end(st, SDL_UpdateTexture(t, rect, pixels, pitch));
}

/* Checks that `data` holds exactly the rows of the area; *tight is false when
   they must be copied together first. */
static int
texture_check_data(const Py_buffer *data, const SDL_Rect *rect, int row, PyObject *pitch_obj,
                   Py_ssize_t *pitch, bool *tight)
{
    *pitch = row;
    *tight = PyBuffer_IsContiguous(data, 'C');
    if (pitch_obj == Py_None) {
        if ((data->ndim > 1 && data->shape[0] != rect->h) ||
            (data->ndim > 2 && data->shape[1] != rect->w) ||
            data->len != (Py_ssize_t)row * rect->h) {
            PyErr_Format(PyExc_ValueError,
                         "data must hold %d rows of %d bytes for a %dx%d area (got %zd bytes in "
                         "all)",
                         rect->h, row, rect->w, rect->h, data->len);
            return -1;
        }
        return 0;
    }
    *pitch = PyLong_AsSsize_t(pitch_obj);
    if (*pitch == -1 && PyErr_Occurred()) {
        return -1;
    }
    if (!*tight) {
        PyErr_SetString(PyExc_ValueError, "pitch needs contiguous data");
        return -1;
    }
    /* The padding of the last row is optional. Divisions, so a huge pitch cannot
       overflow. */
    if (*pitch < row || data->len < row ||
        (rect->h > 1 && *pitch > (data->len - row) / (rect->h - 1)) ||
        data->len / rect->h > *pitch ||
        (data->len / rect->h == *pitch && data->len % rect->h != 0)) {
        PyErr_Format(PyExc_ValueError, "data of %zd bytes does not hold %d rows with pitch %zd",
                     data->len, rect->h, *pitch);
        return -1;
    }
    *tight = *pitch == row;
    return 0;
}

PyDoc_STRVAR(Texture_update_doc,
             "update(data, rect=None, pitch=None) -> None\n\n"
             "Copy pixels in the texture's format into the texture or into rect (x, y, w, h).\n"
             "data is any buffer: bytes, a memoryview, a Surface or an array with any strides,\n"
             "holding exactly h rows of w pixels. pitch is the length of a row in bytes when\n"
             "the rows of contiguous data are padded.");

static PyObject *
Texture_update(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", "rect", "pitch", NULL};
    PyObject *data_obj;
    PyObject *rect_obj = Py_None;
    PyObject *pitch_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|OO:update", kwlist, &data_obj, &rect_obj,
                                     &pitch_obj)) {
        return NULL;
    }
    SDL_Rect rect;
    int bpp = texture_region(self_obj, rect_obj, false, &rect);
    if (bpp < 0) {
        return NULL;
    }
    Py_buffer data;
    if (PyObject_GetBuffer(data_obj, &data, PyBUF_FULL_RO) < 0) {
        return NULL;
    }
    int row = rect.w * bpp;
    Py_ssize_t pitch = 0;
    bool tight = false;
    int result = texture_check_data(&data, &rect, row, pitch_obj, &pitch, &tight);
    if (result == 0 && tight) {
        result = texture_upload(self_obj, &rect, data.buf, row);
    } else if (result == 0) {
        size_t size = (size_t)row * (size_t)rect.h;
        char *flat = PyMem_Malloc(size);
        if (!flat) {
            PyErr_NoMemory();
            result = -1;
        } else if (pitch_obj == Py_None) {
            result = PyBuffer_ToContiguous(flat, &data, data.len, 'C');
        } else {
            for (Py_ssize_t y = 0; y < rect.h; y++) {
                memcpy(flat + (y * row), (const char *)data.buf + (y * pitch), (size_t)row);
            }
        }
        if (result == 0) {
            result = texture_upload(self_obj, &rect, flat, row);
        }
        PyMem_Free(flat);
    }
    PyBuffer_Release(&data); /* without the lock: releasing a Surface takes it */
    if (result < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

/* Result of Texture.lock(). The view is over a bytearray of our own and is copied
   to the texture on exit. SDL's pointer is never exposed: it dies with the unlock,
   the texture, the renderer, the window or quit(), and NumPy arrays made from the
   view can outlive all of them. */
typedef enum {
    TEXTURE_LOCK_INVALID, /* not created by lock() */
    TEXTURE_LOCK_NEW,
    TEXTURE_LOCK_ENTERED,
    TEXTURE_LOCK_DONE
} TextureLockState;

typedef struct {
    PyObject_HEAD
    PyObject *texture;
    PyObject *view;   /* what __enter__ returns */
    Py_buffer pixels; /* keeps the bytearray from being resized or freed */
    SDL_Rect rect;
    int pitch;
    TextureLockState state; /* guarded by st->lock */
} TextureLockObject;

static void
TextureLock_dealloc(PyObject *self_obj)
{
    TextureLockObject *self = (TextureLockObject *)self_obj;
    PyTypeObject *type = Py_TYPE(self_obj);
    Py_XDECREF(self->view);
    PyBuffer_Release(&self->pixels);
    Py_XDECREF(self->texture);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

/* Returns 0 after moving from one state to the other, else -1 with an exception. */
static int
texture_lock_advance(TextureLockObject *self, TextureLockState from, TextureLockState to,
                     const char *errmsg)
{
    ModuleState *st = pysdl3_state((PyObject *)self);
    if (!st) {
        return -1;
    }
    PYSDL3_LOCK(st);
    bool ok = self->state == from;
    if (ok) {
        self->state = to;
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        PyErr_SetString(PyExc_RuntimeError, errmsg);
        return -1;
    }
    return 0;
}

static PyObject *
TextureLock_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    TextureLockObject *self = (TextureLockObject *)self_obj;
    if (texture_lock_advance(self, TEXTURE_LOCK_NEW, TEXTURE_LOCK_ENTERED,
                             "a texture lock can only be entered once") < 0) {
        return NULL;
    }
    return Py_NewRef(self->view);
}

static PyObject *
TextureLock_exit(PyObject *self_obj, PyObject *args)
{
    TextureLockObject *self = (TextureLockObject *)self_obj;
    PyObject *exc_type = Py_None, *exc_value = NULL, *traceback = NULL;
    if (!PyArg_UnpackTuple(args, "__exit__", 0, 3, &exc_type, &exc_value, &traceback) ||
        texture_lock_advance(self, TEXTURE_LOCK_ENTERED, TEXTURE_LOCK_DONE,
                             "the texture is not locked") < 0) {
        return NULL;
    }
    /* Later writes would be lost, so make them fail where possible: NumPy arrays and
       slices keep the memory. self->pixels is still valid. */
    PyObject *released = PyObject_CallMethod(self->view, "release", NULL);
    if (released) {
        Py_DECREF(released);
    } else if (PyErr_ExceptionMatches(PyExc_BufferError)) {
        PyErr_Clear();
    } else {
        return NULL;
    }
    if (exc_type == Py_None &&
        texture_upload(self->texture, &self->rect, self->pixels.buf, self->pitch) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyMethodDef TextureLock_methods[] = {
    {"__enter__", TextureLock_enter, METH_NOARGS, "Return the writable memoryview."},
    {"__exit__", TextureLock_exit, METH_VARARGS,
     "Copy the pixels to the texture unless the block raised."},
    {NULL, NULL, 0, NULL}};

static PyType_Slot TextureLock_slots[] = {
    {Py_tp_dealloc, TextureLock_dealloc},
    {Py_tp_methods, TextureLock_methods},
    {0, NULL},
};

static PyType_Spec TextureLock_spec = {
    "sdl3._TextureLock", sizeof(TextureLockObject), 0, Py_TPFLAGS_DEFAULT, TextureLock_slots,
};

PyDoc_STRVAR(Texture_lock_doc,
             "lock(rect=None) -> context manager\n\n"
             "Write the pixels of a TEXTUREACCESS_STREAMING texture, or of rect (x, y, w, h).\n"
             "The block gets a writable memoryview of shape (h, w, bytes per pixel), or (h, w)\n"
             "for 1 byte per pixel. It starts zeroed, not with the texture's pixels, and is\n"
             "copied to the texture when the block ends without an exception.");

static PyObject *
Texture_lock(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"rect", NULL};
    PyObject *rect_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|O:lock", kwlist, &rect_obj)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_Rect rect;
    int bpp = texture_region(self_obj, rect_obj, true, &rect);
    if (bpp < 0) {
        return NULL;
    }
    PyTypeObject *type = (PyTypeObject *)st->t_texture_lock;
    TextureLockObject *self = (TextureLockObject *)type->tp_alloc(type, 0);
    if (!self) {
        return NULL;
    }
    self->texture = Py_NewRef(self_obj);
    self->rect = rect;
    self->pitch = rect.w * bpp;
    Py_ssize_t size = (Py_ssize_t)self->pitch * rect.h;
    PyObject *bytes = PyByteArray_FromStringAndSize(NULL, size);
    PyObject *flat = NULL;
    if (bytes) {
        memset(PyByteArray_AS_STRING(bytes), 0, (size_t)size);
        if (PyObject_GetBuffer(bytes, &self->pixels, PyBUF_WRITABLE) == 0) {
            flat = PyMemoryView_FromObject(bytes);
        }
    }
    if (flat) {
        self->view = bpp == 1
                         ? PyObject_CallMethod(flat, "cast", "s(ii)", "B", rect.h, rect.w)
                         : PyObject_CallMethod(flat, "cast", "s(iii)", "B", rect.h, rect.w, bpp);
    }
    Py_XDECREF(flat);
    Py_XDECREF(bytes);
    if (!self->view) {
        Py_DECREF(self);
        return NULL;
    }
    self->state = TEXTURE_LOCK_NEW;
    return (PyObject *)self;
}

static PyMethodDef Texture_methods[] = {
    {"update", (PyCFunction)(void (*)(void))Texture_update, METH_VARARGS | METH_KEYWORDS,
     Texture_update_doc},
    {"lock", (PyCFunction)(void (*)(void))Texture_lock, METH_VARARGS | METH_KEYWORDS,
     Texture_lock_doc},
    {"close", Texture_close, METH_NOARGS, Texture_close_doc},
    {"__enter__", Texture_enter, METH_NOARGS, Texture_enter_doc},
    {"__exit__", Texture_exit, METH_VARARGS, Texture_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Texture_getset[] = {
    {"width", Texture_get_width, NULL, Texture_width_doc, NULL},
    {"height", Texture_get_height, NULL, Texture_height_doc, NULL},
    {"size", Texture_get_size, NULL, Texture_size_doc, NULL},
    {"format", Texture_get_format, NULL, "PIXELFORMAT_* value of the texture (read-only).", NULL},
    {"access", Texture_get_access, NULL, "TEXTUREACCESS_* value of the texture (read-only).", NULL},
    {"blend_mode", Texture_get_blend_mode, Texture_set_blend_mode,
     "Blend mode used when the texture is drawn (see sdl3.blendmode).", NULL},
    {"scale_mode", Texture_get_scale_mode, Texture_set_scale_mode,
     "SCALEMODE_* value used when the texture is drawn scaled.", NULL},
    {"color_mod", Texture_get_color_mod, Texture_set_color_mod,
     "(r, g, b) from 0 to 255 multiplied into the texture when drawn. Assignment accepts\n"
     "any color; its alpha is ignored, see alpha_mod.",
     NULL},
    {"alpha_mod", Texture_get_alpha_mod, Texture_set_alpha_mod,
     "Alpha from 0 to 255 multiplied into the texture when drawn.", NULL},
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
    st->t_surface_bytes = pysdl3_type_from_module(m, &SurfaceBytes_spec);
    if (!st->t_surface_bytes) {
        return -1;
    }
#if PYSDL3_PY_BEFORE(3, 9)
    /* Python 3.8 has no buffer slot IDs for PyType_FromSpec. */
    PyBufferProcs *procs = ((PyTypeObject *)st->t_surface)->tp_as_buffer;
    procs->bf_getbuffer = Surface_getbuffer;
    procs->bf_releasebuffer = Surface_releasebuffer;
    ((PyTypeObject *)st->t_surface_bytes)->tp_as_buffer->bf_getbuffer = SurfaceBytes_getbuffer;
#endif
    if (PyModule_AddObjectRef(m, "Surface", st->t_surface) < 0) {
        return -1;
    }
    st->t_texture = pysdl3_type_from_module(m, &Texture_spec);
    if (!st->t_texture) {
        return -1;
    }
    st->t_texture_lock = pysdl3_type_from_module(m, &TextureLock_spec);
    if (!st->t_texture_lock) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "Texture", st->t_texture);
}
