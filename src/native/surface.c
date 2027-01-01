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

static PyMethodDef Surface_methods[] = {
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
    return PyModule_AddObjectRef(m, "Texture", st->t_texture);
}
