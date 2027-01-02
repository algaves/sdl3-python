#define PY_SSIZE_T_CLEAN
#include "common.h"

#include <string.h>

typedef struct {
    PyObject_HEAD
    SDL_IOStream *io;
    PyObject *backing; /* strong ref to buffer owner (from_bytes), or NULL */
    Py_buffer view;    /* valid iff has_buf is true */
    bool has_buf;
    bool readable;
    bool writable;
    bool seekable;
} IOStreamObject;

static void
iostream_parse_mode(const char *mode, bool *readable, bool *writable)
{
    bool r = false;
    bool w = false;
    bool plus = false;

    for (const char *p = mode; *p; p++) {
        if (*p == 'r') {
            r = true;
        } else if (*p == 'w' || *p == 'a' || *p == 'x') {
            w = true;
        } else if (*p == '+') {
            plus = true;
        }
    }
    if (plus) {
        r = true;
        w = true;
    }
    *readable = r;
    *writable = w;
}

static void
iostream_detach_locked(IOStreamObject *self, SDL_IOStream **out_io, PyObject **out_backing,
                       Py_buffer *out_view, bool *out_has_buf)
{
    *out_io = self->io;
    *out_backing = self->backing;
    *out_has_buf = self->has_buf;
    if (self->has_buf) {
        *out_view = self->view;
        memset(&self->view, 0, sizeof(self->view));
    }
    self->io = NULL;
    self->backing = NULL;
    self->has_buf = false;
}

static void
iostream_release_detached(SDL_IOStream *io, PyObject *backing, Py_buffer *view, bool has_buf,
                          char *errbuf, size_t errbuf_size, bool *close_ok)
{
    bool ok = true;
    if (io) {
        Py_BEGIN_ALLOW_THREADS ok = SDL_CloseIO(io);
        if (!ok && errbuf && errbuf_size > 0) {
            pysdl3_capture_error(errbuf, errbuf_size);
        }
        Py_END_ALLOW_THREADS
    }
    if (has_buf) {
        PyBuffer_Release(view);
    }
    Py_XDECREF(backing);
    if (close_ok) {
        *close_ok = ok;
    }
}

static SDL_IOStream *
iostream_get_open_locked(IOStreamObject *self)
{
    return self->io;
}

SDL_IOStream *
pysdl3_iostream_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_iostream)) {
        *errmsg = "expected an IOStream";
        return NULL;
    }
    SDL_IOStream *io = iostream_get_open_locked((IOStreamObject *)obj);
    if (!io) {
        *errmsg = "I/O operation on closed stream";
    }
    return io;
}

static PyObject *
IOStream_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    IOStreamObject *self = (IOStreamObject *)type->tp_alloc(type, 0);
    if (self) {
        self->io = NULL;
        self->backing = NULL;
        memset(&self->view, 0, sizeof(self->view));
        self->has_buf = false;
        self->readable = false;
        self->writable = false;
        self->seekable = false;
    }
    return (PyObject *)self;
}

static void
IOStream_dealloc(PyObject *self_obj)
{
    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;
    PyObject *backing = NULL;
    Py_buffer view;
    bool has_buf = false;
    memset(&view, 0, sizeof(view));

    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        iostream_detach_locked(self, &io, &backing, &view, &has_buf);
        PYSDL3_UNLOCK(st);
    } else {
        PyErr_Clear();
        iostream_detach_locked(self, &io, &backing, &view, &has_buf);
    }

    iostream_release_detached(io, backing, &view, has_buf, NULL, 0, NULL);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

static ModuleState *
iostream_state_from_class(PyTypeObject *cls)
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
    PyObject *dummy = cls->tp_alloc(cls, 0);
    if (!dummy) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(dummy);
    Py_DECREF(dummy);
    return st;
#endif
}

PyDoc_STRVAR(IOStream_from_file_doc, "from_file(path, mode='rb') -> IOStream\n\n"
                                     "Open a file as a synchronous SDL3 IOStream.");

static PyObject *
IOStream_from_file(PyTypeObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", "mode", NULL};
    PyObject *path_bytes = NULL;
    const char *mode = "rb";

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|s:from_file", kwlist, PyUnicode_FSConverter,
                                     &path_bytes, &mode)) {
        return NULL;
    }

    ModuleState *st = iostream_state_from_class(cls);
    if (!st) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    const char *path = PyBytes_AsString(path_bytes);
    if (!path) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    SDL_IOStream *io = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS SDL_ClearError();
    io = SDL_IOFromFile(path, mode);
    if (!io) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        Py_DECREF(path_bytes);

    if (!io) {
        return pysdl3_raise(st, errbuf);
    }

    IOStreamObject *self = (IOStreamObject *)cls->tp_alloc(cls, 0);
    if (!self) {
        Py_BEGIN_ALLOW_THREADS SDL_CloseIO(io);
        Py_END_ALLOW_THREADS return NULL;
    }

    self->io = io;
    self->backing = NULL;
    memset(&self->view, 0, sizeof(self->view));
    self->has_buf = false;
    iostream_parse_mode(mode, &self->readable, &self->writable);
    self->seekable = true;
    return (PyObject *)self;
}

PyDoc_STRVAR(IOStream_from_bytes_doc,
             "from_bytes(buf) -> IOStream\n\n"
             "Wrap a bytes, bytearray, or memoryview object as a synchronous SDL3 IOStream.");

static PyObject *
IOStream_from_bytes(PyTypeObject *cls, PyObject *arg)
{
    ModuleState *st = iostream_state_from_class(cls);
    if (!st) {
        return NULL;
    }

    Py_buffer view;
    memset(&view, 0, sizeof(view));
    bool writable = false;

    if (PyObject_GetBuffer(arg, &view, PyBUF_WRITABLE) == 0) {
        writable = true;
    } else {
        PyErr_Clear();
        if (PyObject_GetBuffer(arg, &view, PyBUF_SIMPLE) < 0) {
            return NULL;
        }
        writable = false;
    }

    if (view.len < 0) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_ValueError, "buffer length must be non-negative");
        return NULL;
    }

    SDL_IOStream *io = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    SDL_ClearError();
    if (writable) {
        io = SDL_IOFromMem(view.buf, (size_t)view.len);
    } else {
        io = SDL_IOFromConstMem(view.buf, (size_t)view.len);
    }
    if (!io) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PyBuffer_Release(&view);
        return pysdl3_raise(st, errbuf);
    }

    IOStreamObject *self = (IOStreamObject *)cls->tp_alloc(cls, 0);
    if (!self) {
        SDL_CloseIO(io);
        PyBuffer_Release(&view);
        return NULL;
    }

    self->io = io;
    self->backing = Py_NewRef(arg);
    self->view = view;
    self->has_buf = true;
    self->readable = true;
    self->writable = writable;
    self->seekable = true;
    return (PyObject *)self;
}

PyDoc_STRVAR(IOStream_read_doc,
             "read(size=-1) -> bytes\n\n"
             "Read up to size bytes from the stream. If size < 0, read until EOF.");

static PyObject *
IOStream_read(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"size", NULL};
    Py_ssize_t size = -1;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|n:read", kwlist, &size)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;
    bool readable = false;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    readable = self->readable;
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }
    if (!readable) {
        PyErr_SetString(PyExc_OSError, "stream is not readable");
        return NULL;
    }
    if (size == 0) {
        return PyBytes_FromStringAndSize("", 0);
    }

    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    if (size > 0) {
        PyObject *result = PyBytes_FromStringAndSize(NULL, size);
        if (!result) {
            return NULL;
        }
        char *buf = PyBytes_AS_STRING(result);
        size_t nread = 0;
        SDL_IOStatus status = SDL_IO_STATUS_READY;

        Py_BEGIN_ALLOW_THREADS nread = SDL_ReadIO(io, buf, (size_t)size);
        status = SDL_GetIOStatus(io);
        if (nread == 0 && status == SDL_IO_STATUS_ERROR) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
        Py_END_ALLOW_THREADS

            if (nread == 0 && status == SDL_IO_STATUS_ERROR)
        {
            Py_DECREF(result);
            return pysdl3_raise(st, errbuf);
        }
        if ((Py_ssize_t)nread != size) {
            if (_PyBytes_Resize(&result, (Py_ssize_t)nread) < 0) {
                return NULL;
            }
        }
        return result;
    }

    /* size < 0: read until EOF */
    Sint64 total = -1;
    Sint64 pos = -1;
    Py_BEGIN_ALLOW_THREADS total = SDL_GetIOSize(io);
    pos = SDL_TellIO(io);
    Py_END_ALLOW_THREADS

        if (total >= 0 && pos >= 0)
    {
        Sint64 remaining = total > pos ? (total - pos) : 0;
        if (remaining == 0) {
            return PyBytes_FromStringAndSize("", 0);
        }
        if (remaining > PY_SSIZE_T_MAX) {
            PyErr_SetString(PyExc_OverflowError, "remaining stream data exceeds memory limit");
            return NULL;
        }
        PyObject *result = PyBytes_FromStringAndSize(NULL, (Py_ssize_t)remaining);
        if (!result) {
            return NULL;
        }
        char *buf = PyBytes_AS_STRING(result);
        size_t total_read = 0;
        SDL_IOStatus status = SDL_IO_STATUS_READY;

        Py_BEGIN_ALLOW_THREADS while (total_read < (size_t)remaining)
        {
            size_t chunk = SDL_ReadIO(io, buf + total_read, (size_t)remaining - total_read);
            if (chunk == 0) {
                status = SDL_GetIOStatus(io);
                if (status == SDL_IO_STATUS_ERROR) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                }
                break;
            }
            total_read += chunk;
        }
        Py_END_ALLOW_THREADS

            if (status == SDL_IO_STATUS_ERROR)
        {
            Py_DECREF(result);
            return pysdl3_raise(st, errbuf);
        }
        if ((Py_ssize_t)total_read != (Py_ssize_t)remaining) {
            if (_PyBytes_Resize(&result, (Py_ssize_t)total_read) < 0) {
                return NULL;
            }
        }
        return result;
    }

    /* Unknown size: grow buffer in chunks. */
    size_t cap = 8192;
    size_t len = 0;
    PyObject *result = PyBytes_FromStringAndSize(NULL, (Py_ssize_t)cap);
    if (!result) {
        return NULL;
    }
    SDL_IOStatus status = SDL_IO_STATUS_READY;

    for (;;) {
        if (len == cap) {
            if (cap > (size_t)PY_SSIZE_T_MAX / 2) {
                Py_DECREF(result);
                PyErr_SetString(PyExc_OverflowError, "stream data exceeds memory limit");
                return NULL;
            }
            cap *= 2;
            if (_PyBytes_Resize(&result, (Py_ssize_t)cap) < 0) {
                return NULL;
            }
        }
        char *buf = PyBytes_AS_STRING(result) + len;
        size_t want = cap - len;
        size_t nread = 0;

        Py_BEGIN_ALLOW_THREADS nread = SDL_ReadIO(io, buf, want);
        if (nread == 0) {
            status = SDL_GetIOStatus(io);
            if (status == SDL_IO_STATUS_ERROR) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
        Py_END_ALLOW_THREADS

            if (nread == 0)
        {
            break;
        }
        len += nread;
    }

    if (status == SDL_IO_STATUS_ERROR) {
        Py_DECREF(result);
        return pysdl3_raise(st, errbuf);
    }
    if ((Py_ssize_t)len != (Py_ssize_t)cap) {
        if (_PyBytes_Resize(&result, (Py_ssize_t)len) < 0) {
            return NULL;
        }
    }
    return result;
}

PyDoc_STRVAR(IOStream_readinto_doc,
             "readinto(buffer) -> int\n\n"
             "Read bytes into a writable buffer object and return the number of bytes read.");

static PyObject *
IOStream_readinto(PyObject *self_obj, PyObject *arg)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    Py_buffer buf;
    memset(&buf, 0, sizeof(buf));
    if (PyObject_GetBuffer(arg, &buf, PyBUF_WRITABLE) < 0) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;
    bool readable = false;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    readable = self->readable;
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }
    if (!readable) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_OSError, "stream is not readable");
        return NULL;
    }

    size_t nread = 0;
    SDL_IOStatus status = SDL_IO_STATUS_READY;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS nread = SDL_ReadIO(io, buf.buf, (size_t)buf.len);
    status = SDL_GetIOStatus(io);
    if (nread == 0 && status == SDL_IO_STATUS_ERROR) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        PyBuffer_Release(&buf);

    if (nread == 0 && status == SDL_IO_STATUS_ERROR) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromSize_t(nread);
}

PyDoc_STRVAR(IOStream_write_doc,
             "write(data) -> int\n\n"
             "Write bytes-like data to the stream and return the number of bytes written.");

static PyObject *
IOStream_write(PyObject *self_obj, PyObject *arg)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    Py_buffer buf;
    memset(&buf, 0, sizeof(buf));
    if (PyObject_GetBuffer(arg, &buf, PyBUF_SIMPLE) < 0) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;
    bool writable = false;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    writable = self->writable;
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }
    if (!writable) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_OSError, "stream is not writable");
        return NULL;
    }

    size_t nwritten = 0;
    SDL_IOStatus status = SDL_IO_STATUS_READY;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS nwritten = SDL_WriteIO(io, buf.buf, (size_t)buf.len);
    status = SDL_GetIOStatus(io);
    if (nwritten < (size_t)buf.len && status == SDL_IO_STATUS_ERROR) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        PyBuffer_Release(&buf);

    if (nwritten < (size_t)buf.len && status == SDL_IO_STATUS_ERROR) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromSize_t(nwritten);
}

PyDoc_STRVAR(IOStream_seek_doc,
             "seek(offset, whence=0) -> int\n\n"
             "Seek to offset relative to whence (0=SET, 1=CUR, 2=END) and return new position.");

static PyObject *
IOStream_seek(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"offset", "whence", NULL};
    long long offset = 0;
    int whence = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L|i:seek", kwlist, &offset, &whence)) {
        return NULL;
    }

    SDL_IOWhence sdl_whence;
    switch (whence) {
    case 0:
        sdl_whence = SDL_IO_SEEK_SET;
        break;
    case 1:
        sdl_whence = SDL_IO_SEEK_CUR;
        break;
    case 2:
        sdl_whence = SDL_IO_SEEK_END;
        break;
    default:
        PyErr_Format(PyExc_ValueError, "invalid whence (%d, should be 0, 1 or 2)", whence);
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }

    Sint64 pos = -1;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS pos = SDL_SeekIO(io, (Sint64)offset, sdl_whence);
    if (pos < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        if (pos < 0)
    {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLongLong((long long)pos);
}

PyDoc_STRVAR(IOStream_tell_doc, "tell() -> int\n\n"
                                "Return the current byte offset within the stream.");

static PyObject *
IOStream_tell(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }

    Sint64 pos = -1;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS pos = SDL_TellIO(io);
    if (pos < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        if (pos < 0)
    {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLongLong((long long)pos);
}

PyDoc_STRVAR(IOStream_flush_doc, "flush() -> None\n\n"
                                 "Flush any buffered data to the underlying storage.");

static PyObject *
IOStream_flush(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = iostream_get_open_locked(self);
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }

    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS ok = SDL_FlushIO(io);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(IOStream_close_doc, "close() -> None\n\n"
                                 "Close the stream. Safe to call multiple times.");

static PyObject *
IOStream_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    IOStreamObject *self = (IOStreamObject *)self_obj;
    SDL_IOStream *io = NULL;
    PyObject *backing = NULL;
    Py_buffer view;
    bool has_buf = false;
    memset(&view, 0, sizeof(view));

    PYSDL3_LOCK(st);
    iostream_detach_locked(self, &io, &backing, &view, &has_buf);
    PYSDL3_UNLOCK(st);

    if (!io && !has_buf && !backing) {
        Py_RETURN_NONE;
    }

    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';
    SDL_ClearError();
    iostream_release_detached(io, backing, &view, has_buf, errbuf, sizeof errbuf, &ok);
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(IOStream_readable_doc,
             "readable() -> bool\n\nReturn True if the stream supports reading.");

static PyObject *
IOStream_readable(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    IOStreamObject *self = (IOStreamObject *)self_obj;
    return PyBool_FromLong(self->readable);
}

PyDoc_STRVAR(IOStream_writable_doc,
             "writable() -> bool\n\nReturn True if the stream supports writing.");

static PyObject *
IOStream_writable(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    IOStreamObject *self = (IOStreamObject *)self_obj;
    return PyBool_FromLong(self->writable);
}

PyDoc_STRVAR(IOStream_seekable_doc,
             "seekable() -> bool\n\nReturn True if the stream supports seeking.");

static PyObject *
IOStream_seekable(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    IOStreamObject *self = (IOStreamObject *)self_obj;
    return PyBool_FromLong(self->seekable);
}

PyDoc_STRVAR(IOStream_closed_doc, "True if the stream is closed (read-only).");

static PyObject *
IOStream_get_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    IOStreamObject *self = (IOStreamObject *)self_obj;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (self->io == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

PyDoc_STRVAR(IOStream_enter_doc,
             "__enter__() -> IOStream\n\nReturn self for use as a context manager.");

static PyObject *
IOStream_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    IOStreamObject *self = (IOStreamObject *)self_obj;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (self->io == NULL);
    PYSDL3_UNLOCK(st);
    if (closed) {
        PyErr_SetString(PyExc_ValueError, "I/O operation on closed stream");
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(IOStream_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the stream on exit.");

static PyObject *
IOStream_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return IOStream_close(self_obj, NULL);
}

static PyObject *
IOStream_repr(PyObject *self_obj)
{
    IOStreamObject *self = (IOStreamObject *)self_obj;
    if (!self->io) {
        return PyUnicode_FromString("<sdl3.IOStream closed>");
    }
    return PyUnicode_FromFormat("<sdl3.IOStream open readable=%s writable=%s seekable=%s>",
                                self->readable ? "True" : "False",
                                self->writable ? "True" : "False",
                                self->seekable ? "True" : "False");
}

static PyMethodDef IOStream_methods[] = {
    {"from_file", (PyCFunction)(void (*)(void))IOStream_from_file,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS, IOStream_from_file_doc},
    {"from_bytes", (PyCFunction)(void (*)(void))IOStream_from_bytes, METH_CLASS | METH_O,
     IOStream_from_bytes_doc},
    {"read", (PyCFunction)(void (*)(void))IOStream_read, METH_VARARGS | METH_KEYWORDS,
     IOStream_read_doc},
    {"readinto", IOStream_readinto, METH_O, IOStream_readinto_doc},
    {"write", IOStream_write, METH_O, IOStream_write_doc},
    {"seek", (PyCFunction)(void (*)(void))IOStream_seek, METH_VARARGS | METH_KEYWORDS,
     IOStream_seek_doc},
    {"tell", IOStream_tell, METH_NOARGS, IOStream_tell_doc},
    {"flush", IOStream_flush, METH_NOARGS, IOStream_flush_doc},
    {"close", IOStream_close, METH_NOARGS, IOStream_close_doc},
    {"readable", IOStream_readable, METH_NOARGS, IOStream_readable_doc},
    {"writable", IOStream_writable, METH_NOARGS, IOStream_writable_doc},
    {"seekable", IOStream_seekable, METH_NOARGS, IOStream_seekable_doc},
    {"__enter__", IOStream_enter, METH_NOARGS, IOStream_enter_doc},
    {"__exit__", IOStream_exit, METH_VARARGS, IOStream_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef IOStream_getset[] = {
    {"closed", IOStream_get_closed, NULL, IOStream_closed_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot IOStream_slots[] = {
    {Py_tp_doc, (void *)"A synchronous SDL3 IOStream wrapper supporting file-like operations."},
    {Py_tp_new, IOStream_new},
    {Py_tp_dealloc, IOStream_dealloc},
    {Py_tp_repr, IOStream_repr},
    {Py_tp_methods, IOStream_methods},
    {Py_tp_getset, IOStream_getset},
    {0, NULL},
};

static PyType_Spec IOStream_spec = {
    "sdl3.IOStream", sizeof(IOStreamObject), 0, Py_TPFLAGS_DEFAULT, IOStream_slots,
};

int
sdl_iostream_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_iostream = pysdl3_type_from_module(m, &IOStream_spec);
    if (!st->t_iostream) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "IOStream", st->t_iostream);
}
