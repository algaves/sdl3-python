#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_SOUND

/*
 * sdl3.sound on SDL_sound.
 *
 * Every Sound_* call is made under st->sound_lock, waited for and held without
 * the GIL, so decoding runs in parallel with Python and with the rest of SDL.
 * quit() takes the same lock before Sound_Quit() frees all samples, so under it
 * st->generation is stable and a sample cannot disappear. Nothing here calls
 * into Python while holding it. The lock is module-wide (libmodplug keeps
 * global state), so decodes of different samples take turns.
 *
 * Output is always the source's own format: SDL_sound's conversion keeps stale
 * audio across seek() and rewind(). Use sdl3.AudioStream to convert.
 */

#define SOUND_MAX_BUFFER (1 << 30)
#define SOUND_ERROR_SIZE 160
#define SOUND_MAX_STALLS 64 /* empty reads without EOF or an error */
#define SOUND_CLOSED     "Sample is closed"

typedef struct {
    PyObject_HEAD
    Sound_Sample *sample; /* owned by SDL_sound until quit() (see gen) */
    void *data;           /* source bytes of from_bytes()/IOStream; freed after the sample */
    unsigned long gen;
    SDL_AudioSpec spec;
    Uint32 buffer_size; /* whole frames; constant after creation */
    Sint32 duration;
    const char *decoder; /* static string of the decoder */
    char error[SOUND_ERROR_SIZE];
} SampleObject;

#define SOUND_FAILED "audio decoding failed"

/* Call with sound_lock held. */
static void
capture_sound_error(char *buf, size_t size, const char *fallback)
{
    const char *msg = Sound_GetError();
    if (!msg || !*msg) {
        msg = SDL_GetError();
    }
    SDL_strlcpy(buf, msg && *msg ? msg : fallback, size);
}

/* Call with sound_lock held. Sound_Init() starts the SDL audio subsystem. */
static bool
ensure_sound_init(ModuleState *st, char *errbuf, size_t errbuf_size)
{
    if (st->sound_initialized) {
        return true;
    }
    PYSDL3_LOCK(st);
    SDL_ClearError();
    bool ok = Sound_Init() != 0;
    if (ok) {
        st->sound_initialized = 1;
    } else {
        capture_sound_error(errbuf, errbuf_size, SOUND_FAILED);
    }
    PYSDL3_UNLOCK(st);
    return ok;
}

/* Call with sound_lock held. */
static bool
sample_alive(ModuleState *st, SampleObject *self)
{
    if (self->gen != st->generation) {
        self->sample = NULL; /* Sound_Quit() freed it */
    }
    return self->sample != NULL;
}

/* Call with sound_lock held. */
static void
sample_release(ModuleState *st, SampleObject *self)
{
    if (sample_alive(st, self)) {
        Sound_FreeSample(self->sample); /* closes its SDL_IOStream */
        self->sample = NULL;
    }
    SDL_free(self->data);
    self->data = NULL;
}

static ModuleState *
sound_state_from_class(PyTypeObject *cls)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    return (ModuleState *)PyType_GetModuleState(cls);
#else
    /* pysdl3_state() wants an instance; dealloc accepts this empty one */
    PyObject *dummy = cls->tp_alloc(cls, 0);
    if (!dummy) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(dummy);
    Py_DECREF(dummy);
    return st;
#endif
}

/* Take ownership of `data` (NULL for files), also on failure. */
static PyObject *
sample_new(ModuleState *st, PyTypeObject *type, const char *path, void *data, size_t size,
           const char *ext, Py_ssize_t buffer_size)
{
    SampleObject *self = (SampleObject *)type->tp_alloc(type, 0);
    if (!self) {
        SDL_free(data);
        return NULL;
    }
    self->data = data;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    self->gen = st->generation;
    if (ensure_sound_init(st, errbuf, sizeof errbuf)) {
        SDL_ClearError();
        SDL_IOStream *io = path ? SDL_IOFromFile(path, "rb") : SDL_IOFromConstMem(data, size);
        if (!io) {
            SDL_strlcpy(errbuf, SDL_GetError(), sizeof errbuf);
        } else {
            Sound_ClearError();
            /* owns io from here on, and closes it if no decoder accepts it */
            Sound_Sample *s = Sound_NewSample(io, ext, NULL, (Uint32)buffer_size);
            if (!s) {
                capture_sound_error(errbuf, sizeof errbuf, SOUND_FAILED);
            } else {
                /* whole frames only: partial ones are rejected by AudioStream */
                Uint32 frame = (Uint32)SDL_AUDIO_FRAMESIZE(s->actual);
                Uint32 rounded =
                    frame ? ((Uint32)buffer_size + frame - 1) / frame * frame : s->buffer_size;
                if (rounded != s->buffer_size && !Sound_SetBufferSize(s, rounded)) {
                    capture_sound_error(errbuf, sizeof errbuf, SOUND_FAILED);
                    Sound_FreeSample(s);
                } else {
                    self->sample = s;
                    self->spec = s->actual;
                    self->buffer_size = s->buffer_size;
                    self->duration = Sound_GetDuration(s);
                    self->decoder = s->decoder->description;
                    ok = true;
                }
            }
        }
    }
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    if (!ok) {
        Py_DECREF(self);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)self;
}

static PyObject *
Sample_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    PyObject *source = NULL;
    static char *kwlist[] = {"source", "ext", "buffer_size", NULL};
    const char *ext = NULL;
    Py_ssize_t buffer_size = 65536;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|zn:Sample", kwlist, &source, &ext,
                                     &buffer_size)) {
        return NULL;
    }
    ModuleState *st = sound_state_from_class(type);
    if (!st) {
        return NULL;
    }
    if (buffer_size <= 0 || buffer_size > SOUND_MAX_BUFFER) {
        PyErr_SetString(PyExc_ValueError, "buffer_size must be between 1 and 2**30");
        return NULL;
    }
    if (PyObject_TypeCheck(source, (PyTypeObject *)st->t_iostream)) {
        /* copy the rest of the stream: SDL_sound would keep and close it */
        const char *errmsg = NULL;
        char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
        void *data = NULL;
        size_t size = 0;
        PYSDL3_LOCK(st);
        SDL_IOStream *io = pysdl3_iostream_ptr(st, source, &errmsg);
        if (io) {
            SDL_ClearError();
            data = SDL_LoadFile_IO(io, &size, false);
            if (!data) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
        PYSDL3_UNLOCK(st);
        if (errmsg) {
            PyErr_SetString(PyExc_ValueError, errmsg);
            return NULL;
        }
        if (!data) {
            return pysdl3_raise(st, errbuf);
        }
        if (size == 0) {
            SDL_free(data);
            PyErr_SetString(PyExc_ValueError, "no audio data in stream");
            return NULL;
        }
        return sample_new(st, type, NULL, data, size, ext, buffer_size);
    }
    PyObject *path_bytes = NULL;
    if (!PyUnicode_FSConverter(source, (void *)&path_bytes)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    if (!ext) {
        const char *dot = SDL_strrchr(path, '.');
        if (dot && !SDL_strchr(dot, '/') && !SDL_strchr(dot, '\\')) {
            ext = dot + 1;
        }
    }
    PyObject *result = sample_new(st, type, path, NULL, 0, ext, buffer_size);
    Py_DECREF(path_bytes);
    return result;
}

PyDoc_STRVAR(Sample_from_bytes_doc,
             "from_bytes(data: bytes-like, ext: str | None = None, buffer_size: int = 65536)"
             " -> Sample\n\n"
             "Decode audio held in memory. The data is copied.");

static PyObject *
Sample_from_bytes(PyObject *type, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", "ext", "buffer_size", NULL};
    Py_buffer view;
    const char *ext = NULL;
    Py_ssize_t buffer_size = 65536;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|zn:from_bytes", kwlist, &view, &ext,
                                     &buffer_size)) {
        return NULL;
    }
    ModuleState *st = sound_state_from_class((PyTypeObject *)type);
    void *data = NULL;
    size_t size = (size_t)view.len;
    if (!st) {
        /* exception already set */
    } else if (buffer_size <= 0 || buffer_size > SOUND_MAX_BUFFER) {
        PyErr_SetString(PyExc_ValueError, "buffer_size must be between 1 and 2**30");
    } else if (size == 0) {
        PyErr_SetString(PyExc_ValueError, "data is empty");
    } else {
        data = SDL_malloc(size);
        if (data) {
            SDL_memcpy(data, view.buf, size);
        } else {
            PyErr_NoMemory();
        }
    }
    PyBuffer_Release(&view);
    if (!data) {
        return NULL;
    }
    return sample_new(st, (PyTypeObject *)type, NULL, data, size, ext, buffer_size);
}

typedef enum { DECODE_DATA, DECODE_EOF, DECODE_CLOSED, DECODE_ERROR } DecodeResult;

/* Decode the next chunk into sample->buffer. Call with sound_lock held; the
   `*size` bytes are only valid until it is released. An error that comes with
   data is reported by the next call. */
static DecodeResult
decode_chunk(ModuleState *st, SampleObject *self, Uint32 *size)
{
    *size = 0;
    if (!sample_alive(st, self)) {
        return DECODE_CLOSED;
    }
    Sound_Sample *s = self->sample;
    for (int i = 0; i < SOUND_MAX_STALLS; i++) {
        if (s->flags & SOUND_SAMPLEFLAG_EOF) {
            return DECODE_EOF;
        }
        if (s->flags & SOUND_SAMPLEFLAG_ERROR) {
            return DECODE_ERROR;
        }
        Sound_ClearError();
        SDL_ClearError();
        Uint32 n = Sound_Decode(s);
        if (s->flags & SOUND_SAMPLEFLAG_ERROR) {
            capture_sound_error(self->error, sizeof self->error, SOUND_FAILED);
        }
        if (n > 0) {
            *size = n < self->buffer_size ? n : self->buffer_size;
            return DECODE_DATA;
        }
    }
    SDL_strlcpy(self->error, "decoder made no progress", sizeof self->error);
    return DECODE_ERROR;
}

static PyObject *
decode_failed(ModuleState *st, DecodeResult result, const char *errbuf)
{
    if (result == DECODE_CLOSED) {
        PyErr_SetString(PyExc_ValueError, SOUND_CLOSED);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
}

PyDoc_STRVAR(Sample_read_doc,
             "read() -> bytes\n\n"
             "Decode the next chunk of at most buffer_size bytes; b\"\" at the end.");

static PyObject *
Sample_read(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SampleObject *self = (SampleObject *)self_obj;
    PyObject *bytes = PyBytes_FromStringAndSize(NULL, (Py_ssize_t)self->buffer_size);
    if (!bytes) {
        return NULL;
    }
    char *out = PyBytes_AS_STRING(bytes);
    char errbuf[SOUND_ERROR_SIZE];
    DecodeResult result;
    Uint32 size = 0;
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    result = decode_chunk(st, self, &size);
    if (result == DECODE_DATA) {
        SDL_memcpy(out, self->sample->buffer, size);
    } else if (result == DECODE_ERROR) {
        SDL_strlcpy(errbuf, self->error, sizeof errbuf);
    }
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    if (result == DECODE_CLOSED || result == DECODE_ERROR) {
        Py_DECREF(bytes);
        return decode_failed(st, result, errbuf);
    }
    if (_PyBytes_Resize(&bytes, (Py_ssize_t)size) < 0) {
        return NULL;
    }
    return bytes;
}

PyDoc_STRVAR(Sample_decode_all_doc, "decode_all() -> bytes\n\n"
                                    "Decode everything from the current position to the end.");

static PyObject *
Sample_decode_all(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SampleObject *self = (SampleObject *)self_obj;
    char errbuf[SOUND_ERROR_SIZE];
    DecodeResult result;
    Uint8 *all = NULL;
    size_t used = 0;
    size_t capacity = 0;
    bool oom = false;
    Py_BEGIN_ALLOW_THREADS;
    do {
        /* the lock is not fair: let close(), quit() and other samples in */
        if (SDL_GetAtomicInt(&st->sound_waiters) > 0) {
            SDL_Delay(1);
        }
        Uint32 size = 0;
        pysdl3_sound_lock(st);
        result = decode_chunk(st, self, &size);
        if (result == DECODE_DATA) {
            if (size > (size_t)PY_SSIZE_T_MAX - used) {
                oom = true;
            } else if (!all || used + size > capacity) {
                size_t grown =
                    capacity > (size_t)PY_SSIZE_T_MAX / 2 ? (size_t)PY_SSIZE_T_MAX : capacity * 2;
                grown = grown > used + size ? grown : used + size;
                Uint8 *bigger = (Uint8 *)SDL_realloc(all, grown);
                if (bigger) {
                    all = bigger;
                    capacity = grown;
                } else {
                    oom = true;
                }
            }
            if (!oom) {
                SDL_memcpy(all + used, self->sample->buffer, size);
                used += size;
            }
        } else if (result == DECODE_ERROR) {
            SDL_strlcpy(errbuf, self->error, sizeof errbuf);
        }
        pysdl3_sound_unlock(st);
    } while (result == DECODE_DATA && !oom);
    Py_END_ALLOW_THREADS;
    PyObject *bytes = NULL;
    if (oom) {
        PyErr_NoMemory();
    } else if (result != DECODE_EOF) {
        decode_failed(st, result, errbuf);
    } else {
        bytes = PyBytes_FromStringAndSize(all ? (const char *)all : "", (Py_ssize_t)used);
    }
    SDL_free(all);
    return bytes;
}

/* seek(ms) when seek is true, else rewind(). */
static PyObject *
sample_reposition(PyObject *self_obj, bool seek, Uint32 ms)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SampleObject *self = (SampleObject *)self_obj;
    char errbuf[SOUND_ERROR_SIZE];
    bool alive;
    bool ok = false;
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    alive = sample_alive(st, self);
    if (alive) {
        Sound_ClearError();
        SDL_ClearError();
        if (seek && !(self->sample->flags & SOUND_SAMPLEFLAG_CANSEEK)) {
            SDL_strlcpy(errbuf, "Sample is not seekable", sizeof errbuf);
        } else {
            ok = (seek ? Sound_Seek(self->sample, ms) : Sound_Rewind(self->sample)) != 0;
            if (!ok) {
                capture_sound_error(errbuf, sizeof errbuf, seek ? "seek failed" : "rewind failed");
                if (!seek) { /* a failed rewind poisons the sample */
                    SDL_strlcpy(self->error, errbuf, sizeof self->error);
                }
            }
        }
    }
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    if (!alive) {
        PyErr_SetString(PyExc_ValueError, SOUND_CLOSED);
        return NULL;
    }
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Sample_seek_doc, "seek(ms: int) -> None\n\nMove to `ms` milliseconds from the start.");

static PyObject *
Sample_seek(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ms", NULL};
    long long ms;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "L:seek", kwlist, &ms)) {
        return NULL;
    }
    if (ms < 0 || ms > (long long)SDL_MAX_UINT32) {
        PyErr_SetString(PyExc_ValueError, "ms must be between 0 and 2**32 - 1");
        return NULL;
    }
    return sample_reposition(self_obj, true, (Uint32)ms);
}

PyDoc_STRVAR(Sample_rewind_doc, "rewind() -> None\n\nGo back to the start.");

static PyObject *
Sample_rewind(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return sample_reposition(self_obj, false, 0);
}

PyDoc_STRVAR(Sample_close_doc, "close() -> None\n\nFree the decoder. Safe to call twice.");

static PyObject *
Sample_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    sample_release(st, (SampleObject *)self_obj);
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    Py_RETURN_NONE;
}

static PyObject *
Sample_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
Sample_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    PyObject *result = Sample_close(self_obj, NULL);
    if (!result) {
        return NULL;
    }
    Py_DECREF(result);
    Py_RETURN_FALSE;
}

static PyObject *
Sample_iternext(PyObject *self_obj)
{
    PyObject *chunk = Sample_read(self_obj, NULL);
    if (chunk && PyBytes_GET_SIZE(chunk) == 0) {
        Py_DECREF(chunk);
        return NULL; /* StopIteration */
    }
    return chunk;
}

typedef enum {
    SAMPLE_FORMAT,
    SAMPLE_CHANNELS,
    SAMPLE_FREQ,
    SAMPLE_DURATION,
    SAMPLE_BUFFER_SIZE,
    SAMPLE_DECODER,
    SAMPLE_CAN_SEEK,
    SAMPLE_EOF,
    SAMPLE_CLOSED
} SampleField;

/* getset closures point here */
static SampleField sample_fields[] = {SAMPLE_FORMAT,   SAMPLE_CHANNELS,    SAMPLE_FREQ,
                                      SAMPLE_DURATION, SAMPLE_BUFFER_SIZE, SAMPLE_DECODER,
                                      SAMPLE_CAN_SEEK, SAMPLE_EOF,         SAMPLE_CLOSED};

static PyObject *
Sample_get(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SampleObject *self = (SampleObject *)self_obj;
    SampleField field = *(const SampleField *)closure;
    bool alive;
    Uint32 flags = 0;
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    alive = sample_alive(st, self);
    if (alive) {
        flags = (Uint32)self->sample->flags;
    }
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    if (field == SAMPLE_CLOSED) {
        return PyBool_FromLong(!alive);
    }
    if (!alive) {
        PyErr_SetString(PyExc_ValueError, SOUND_CLOSED);
        return NULL;
    }
    switch (field) {
    case SAMPLE_FORMAT:
        return PyLong_FromLong((long)self->spec.format);
    case SAMPLE_CHANNELS:
        return PyLong_FromLong(self->spec.channels);
    case SAMPLE_FREQ:
        return PyLong_FromLong(self->spec.freq);
    case SAMPLE_DURATION:
        if (self->duration < 0) {
            Py_RETURN_NONE;
        }
        return PyLong_FromLong((long)self->duration);
    case SAMPLE_BUFFER_SIZE:
        return PyLong_FromUnsignedLong(self->buffer_size);
    case SAMPLE_DECODER:
        return PyUnicode_FromString(self->decoder);
    case SAMPLE_CAN_SEEK:
        return PyBool_FromLong((flags & SOUND_SAMPLEFLAG_CANSEEK) != 0);
    default:
        return PyBool_FromLong((flags & SOUND_SAMPLEFLAG_EOF) != 0);
    }
}

static PyObject *
Sample_repr(PyObject *self_obj)
{
    SampleObject *self = (SampleObject *)self_obj;
    PyObject *closed = Sample_get(self_obj, &sample_fields[SAMPLE_CLOSED]);
    if (!closed) {
        return NULL;
    }
    int is_closed = closed == Py_True;
    Py_DECREF(closed);
    if (is_closed) {
        return PyUnicode_FromString("<Sample closed>");
    }
    return PyUnicode_FromFormat("<Sample format=%d channels=%d freq=%d>", (int)self->spec.format,
                                self->spec.channels, self->spec.freq);
}

static void
Sample_dealloc(PyObject *self_obj)
{
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        Py_BEGIN_ALLOW_THREADS;
        pysdl3_sound_lock(st);
        sample_release(st, (SampleObject *)self_obj);
        pysdl3_sound_unlock(st);
        Py_END_ALLOW_THREADS;
    }
    type->tp_free(self_obj);
    Py_DECREF(type);
}

#define SAMPLE_PROPERTY(name, field, doc) {name, Sample_get, NULL, doc, &sample_fields[field]}

static PyGetSetDef Sample_getset[] = {
    SAMPLE_PROPERTY("format", SAMPLE_FORMAT, "Audio format of the decoded data."),
    SAMPLE_PROPERTY("channels", SAMPLE_CHANNELS, "Channel count of the decoded data."),
    SAMPLE_PROPERTY("freq", SAMPLE_FREQ, "Sample rate of the decoded data, in Hz."),
    SAMPLE_PROPERTY("duration", SAMPLE_DURATION, "Length in milliseconds, or None if unknown."),
    SAMPLE_PROPERTY("buffer_size", SAMPLE_BUFFER_SIZE, "Largest chunk read() returns, in bytes."),
    SAMPLE_PROPERTY("decoder", SAMPLE_DECODER, "Description of the decoder in use."),
    SAMPLE_PROPERTY("can_seek", SAMPLE_CAN_SEEK, "Whether seek() is supported."),
    SAMPLE_PROPERTY("eof", SAMPLE_EOF, "Whether the end has been reached."),
    SAMPLE_PROPERTY("closed", SAMPLE_CLOSED, "Whether close() or quit() freed the sample."),
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef Sample_methods[] = {
    {"from_bytes", (PyCFunction)(void (*)(void))Sample_from_bytes,
     METH_VARARGS | METH_KEYWORDS | METH_CLASS, Sample_from_bytes_doc},
    {"read", Sample_read, METH_NOARGS, Sample_read_doc},
    {"decode_all", Sample_decode_all, METH_NOARGS, Sample_decode_all_doc},
    {"seek", (PyCFunction)(void (*)(void))Sample_seek, METH_VARARGS | METH_KEYWORDS,
     Sample_seek_doc},
    {"rewind", Sample_rewind, METH_NOARGS, Sample_rewind_doc},
    {"close", Sample_close, METH_NOARGS, Sample_close_doc},
    {"__enter__", Sample_enter, METH_NOARGS, NULL},
    {"__exit__", Sample_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Slot Sample_slots[] = {
    {Py_tp_doc, (void *)"Sample(source, ext: str | None = None, buffer_size: int = 65536)\n\n"
                        "Audio decoder over a path or the rest of an sdl3.IOStream. Iterating\n"
                        "yields decoded chunks in the source's own format."},
    {Py_tp_new, Sample_new},
    {Py_tp_dealloc, Sample_dealloc},
    {Py_tp_repr, Sample_repr},
    {Py_tp_iter, PyObject_SelfIter},
    {Py_tp_iternext, Sample_iternext},
    {Py_tp_methods, Sample_methods},
    {Py_tp_getset, Sample_getset},
    {0, NULL}};

static PyType_Spec Sample_spec = {"sdl3.sound.Sample", sizeof(SampleObject), 0, Py_TPFLAGS_DEFAULT,
                                  Sample_slots};

PyDoc_STRVAR(sound_get_decoders_doc, "get_decoders() -> list[tuple[str, tuple[str, ...]]]\n\n"
                                     "(description, file extensions) of every available decoder.");

static PyObject *
sound_get_decoders(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const Sound_DecoderInfo *found[32];
    int count = 0;
    bool ok;
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    ok = ensure_sound_init(st, errbuf, sizeof errbuf);
    if (ok) {
        /* the array is freed by Sound_Quit(); its entries are static */
        const Sound_DecoderInfo **list = Sound_AvailableDecoders();
        while (list && count < 32 && list[count]) {
            found[count] = list[count];
            count++;
        }
    }
    pysdl3_sound_unlock(st);
    Py_END_ALLOW_THREADS;
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyList_New(count);
    if (!result) {
        return NULL;
    }
    for (int i = 0; i < count; i++) {
        Py_ssize_t n = 0;
        while (found[i]->extensions[n]) {
            n++;
        }
        PyObject *exts = PyTuple_New(n);
        for (Py_ssize_t j = 0; exts && j < n; j++) {
            PyObject *ext = PyUnicode_FromString(found[i]->extensions[j]);
            if (!ext) {
                Py_CLEAR(exts);
                break;
            }
            PyTuple_SET_ITEM(exts, j, ext);
        }
        /* ModPlug's author has a non-ASCII name; descriptions are UTF-8 */
        PyObject *item = exts ? Py_BuildValue("(sN)", found[i]->description, exts) : NULL;
        if (!item) {
            Py_DECREF(result);
            return NULL;
        }
        PyList_SET_ITEM(result, i, item);
    }
    return result;
}

static PyMethodDef sound_methods[] = {
    {"sound_get_decoders", sound_get_decoders, METH_NOARGS, sound_get_decoders_doc},
    {NULL, NULL, 0, NULL}};

#endif /* PYSDL3_HAS_SOUND */

int
sdl_sound_module(PyObject *m)
{
#if PYSDL3_HAS_SOUND
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_sound_sample = pysdl3_type_from_module(m, &Sample_spec);
    if (!st->t_sound_sample || PyModule_AddObjectRef(m, "SoundSample", st->t_sound_sample) < 0 ||
        PyModule_AddFunctions(m, sound_methods) < 0) {
        return -1;
    }
#else
    (void)m;
#endif
    return 0;
}
