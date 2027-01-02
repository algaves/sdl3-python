#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>

typedef struct {
    PyObject_HEAD
    SDL_AudioDeviceID dev;
    SDL_AudioStream *stream;
    SDL_AudioSpec spec; /* actual device format, read via properties */
    unsigned long gen;
} AudioDeviceObject;

typedef struct {
    PyObject_HEAD
    SDL_AudioStream *stream; /* owned by this object, even across quit() */
    PyObject *device;        /* strong ref to the bound AudioDevice, or NULL */
    unsigned long gen;
} AudioStreamObject;

/* Lock order: functions that can block on SDL's audio locks release the GIL
   BEFORE taking st->lock and reacquire it AFTER unlocking. */

/* Must be called with st->lock held. SDL would free live streams on audio
   subsystem shutdown; opting out leaves the wrapper as the only owner. */
static SDL_AudioStream *
audio_stream_create(const SDL_AudioSpec *src, const SDL_AudioSpec *dst)
{
    SDL_AudioStream *stream = SDL_CreateAudioStream(src, dst);
    if (stream && !SDL_SetBooleanProperty(SDL_GetAudioStreamProperties(stream),
                                          SDL_PROP_AUDIOSTREAM_AUTO_CLEANUP_BOOLEAN, false)) {
        SDL_DestroyAudioStream(stream);
        return NULL;
    }
    return stream;
}

/* Must be called with st->lock held. */
static AudioDeviceObject *
audio_state(AudioDeviceObject *self, ModuleState *st, const char **errmsg)
{
    if (self->gen != st->generation || !self->dev) {
        *errmsg = "AudioDevice is closed";
        return NULL;
    }
    return self;
}

/* Must be called with st->lock held. */
static void
audio_close_locked(AudioDeviceObject *self, ModuleState *st)
{
    if (self->stream) {
        SDL_UnbindAudioStream(self->stream);
        SDL_DestroyAudioStream(self->stream);
    }
    if (self->dev && self->gen == st->generation) {
        SDL_CloseAudioDevice(self->dev);
    }
    self->stream = NULL;
    self->dev = 0;
    SDL_zero(self->spec);
    self->gen = 0;
}

static PyObject *
AudioDevice_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

/* "O&" converter for SDL_AudioDeviceID. */
static int
audio_device_id(PyObject *obj, void *out)
{
    unsigned long value = PyLong_AsUnsignedLong(obj);
    if (value == (unsigned long)-1 && PyErr_Occurred()) {
        return 0;
    }
    if (value > 0xFFFFFFFFUL) {
        PyErr_SetString(PyExc_OverflowError, "audio device id out of range");
        return 0;
    }
    *(SDL_AudioDeviceID *)out = (SDL_AudioDeviceID)value;
    return 1;
}

static int
AudioDevice_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"freq", "format", "channels", "device_id", NULL};
    int freq = 44100;
    int format = SDL_AUDIO_S16;
    int channels = 2;
    SDL_AudioDeviceID device_id = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iiiO&:AudioDevice", kwlist, &freq, &format,
                                     &channels, audio_device_id, &device_id)) {
        return -1;
    }
    AudioDeviceObject *self = (AudioDeviceObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_AudioDeviceID dev = 0;
    SDL_AudioStream *stream = NULL;
    SDL_AudioSpec device_spec;
    SDL_zero(device_spec);

    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    audio_close_locked(self, st);
    SDL_AudioSpec desired = {(SDL_AudioFormat)format, channels, freq};
    /* Recording devices get no internal stream: nothing would ever drain it. */
    bool playback = SDL_IsAudioDevicePlayback(device_id);
    dev = SDL_OpenAudioDevice(device_id, &desired);
    // NOLINTNEXTLINE(bugprone-branch-clone) - idiomatic SDL error handling
    if (dev == 0) {
        result = -1;
    } else if (!SDL_GetAudioDeviceFormat(dev, &device_spec, NULL)) {
        result = -1;
    } else if (playback) {
        stream = audio_stream_create(&desired, &device_spec);
        if (!stream || !SDL_BindAudioStream(dev, stream)) {
            result = -1;
        }
    }
    if (result < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        if (stream) {
            SDL_DestroyAudioStream(stream);
        }
        if (dev) {
            SDL_CloseAudioDevice(dev);
        }
    } else {
        self->dev = dev;
        self->stream = stream;
        self->spec = device_spec;
        self->gen = st->generation;
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (result < 0)
    {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
AudioDevice_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
        audio_close_locked((AudioDeviceObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
        Py_END_ALLOW_THREADS
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(AudioDevice_queue_doc,
             "queue(data: bytes-like) -> None\n\nQueue audio data for playback.");

static PyObject *
AudioDevice_queue(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"data", NULL};
    Py_buffer view;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*:queue", kwlist, &view)) {
        return NULL;
    }
    if (view.len > INT_MAX) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_OverflowError, "audio data too large");
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self && !self->stream) {
        errmsg = "cannot queue audio on a recording device";
    } else if (self) {
        ok = SDL_PutAudioStreamData(self->stream, view.buf, (int)view.len);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS PyBuffer_Release(&view);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(AudioDevice_close_doc, "close() -> None\n\nClose the audio device.");

static PyObject *
AudioDevice_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    audio_close_locked((AudioDeviceObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS Py_RETURN_NONE;
}

PyDoc_STRVAR(AudioDevice_enter_doc,
             "__enter__() -> AudioDevice\n\nReturn self for use as a context manager.");

static PyObject *
AudioDevice_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!self) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    AudioDevice_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the audio device on context exit.");

static PyObject *
AudioDevice_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return AudioDevice_close(self_obj, NULL);
}

PyDoc_STRVAR(AudioDevice_frequency_doc, "Sample frequency in Hz of the opened device (read-only).");

static PyObject *
AudioDevice_get_frequency(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self) {
        value = self->spec.freq;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(AudioDevice_format_doc, "SDL audio format of the opened device (read-only).");

static PyObject *
AudioDevice_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    unsigned long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self) {
        value = (unsigned long)self->spec.format;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLong(value);
}

PyDoc_STRVAR(AudioDevice_channels_doc, "Number of channels of the opened device (read-only).");

static PyObject *
AudioDevice_get_channels(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self) {
        value = self->spec.channels;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(AudioDevice_recording_doc, "True for a recording (capture) device (read-only).");

static PyObject *
AudioDevice_get_recording(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool recording = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self) {
        recording = !SDL_IsAudioDevicePlayback(self->dev);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(recording);
}

static PyMethodDef AudioDevice_methods[] = {
    {"queue", (PyCFunction)(void (*)(void))AudioDevice_queue, METH_VARARGS | METH_KEYWORDS,
     AudioDevice_queue_doc},
    {"close", AudioDevice_close, METH_NOARGS, AudioDevice_close_doc},
    {"__enter__", AudioDevice_enter, METH_NOARGS, AudioDevice_enter_doc},
    {"__exit__", AudioDevice_exit, METH_VARARGS, AudioDevice_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef AudioDevice_getset[] = {
    {"frequency", AudioDevice_get_frequency, NULL, AudioDevice_frequency_doc, NULL},
    {"format", AudioDevice_get_format, NULL, AudioDevice_format_doc, NULL},
    {"channels", AudioDevice_get_channels, NULL, AudioDevice_channels_doc, NULL},
    {"recording", AudioDevice_get_recording, NULL, AudioDevice_recording_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot AudioDevice_slots[] = {
    {Py_tp_doc, (void *)"AudioDevice(freq: int = 44100, format: int = AUDIO_S16SYS, "
                        "channels: int = 2, device_id: int = AUDIO_DEVICE_DEFAULT_PLAYBACK)\n\n"
                        "An opened SDL3 audio device. Playback devices have an internal stream "
                        "fed by queue(); capture from a recording device by binding an "
                        "AudioStream to it. "
                        "Supports the context manager protocol, which closes the device on exit."},
    {Py_tp_new, AudioDevice_new},
    {Py_tp_init, AudioDevice_init},
    {Py_tp_dealloc, AudioDevice_dealloc},
    {Py_tp_methods, AudioDevice_methods},
    {Py_tp_getset, AudioDevice_getset},
    {0, NULL},
};

static PyType_Spec AudioDevice_spec = {
    "sdl3.AudioDevice", sizeof(AudioDeviceObject), 0, Py_TPFLAGS_DEFAULT, AudioDevice_slots,
};

/* Must be called with st->lock held. Does not drop the pointer on a stale
   generation: close() and dealloc still have to free it. */
static SDL_AudioStream *
stream_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    AudioStreamObject *self = (AudioStreamObject *)self_obj;
    if (!self->stream || self->gen != st->generation) {
        *errmsg = "AudioStream is closed";
        return NULL;
    }
    return self->stream;
}

/* Destroys the stream and returns the device reference for the caller to drop
   once it holds the GIL and not the lock. Call with the GIL held. */
static PyObject *
stream_release(AudioStreamObject *self, ModuleState *st)
{
    PyObject *device;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    if (self->stream) {
        SDL_DestroyAudioStream(self->stream);
        self->stream = NULL;
    }
    device = self->device;
    self->device = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS return device;
}

static int
AudioStream_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"freq",          "format",          "channels", "output_freq",
                             "output_format", "output_channels", NULL};
    int freq = 44100;
    int format = SDL_AUDIO_S16;
    int channels = 2;
    PyObject *out[3] = {Py_None, Py_None, Py_None};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iiiOOO:AudioStream", kwlist, &freq, &format,
                                     &channels, &out[0], &out[1], &out[2])) {
        return -1;
    }
    int out_values[3] = {freq, format, channels};
    for (int i = 0; i < 3; i++) {
        if (out[i] == Py_None) {
            continue;
        }
        long value = PyLong_AsLong(out[i]);
        if (value == -1 && PyErr_Occurred()) {
            return -1;
        }
        if (value < 0 || value > INT_MAX) {
            PyErr_SetString(PyExc_ValueError, "output audio spec value out of range");
            return -1;
        }
        out_values[i] = (int)value;
    }
    Py_XDECREF(stream_release((AudioStreamObject *)self_obj, st));

    AudioStreamObject *self = (AudioStreamObject *)self_obj;
    SDL_AudioSpec src = {(SDL_AudioFormat)format, channels, freq};
    SDL_AudioSpec dst = {(SDL_AudioFormat)out_values[1], out_values[2], out_values[0]};
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = audio_stream_create(&src, &dst);
    if (stream) {
        if (self->stream) { /* a concurrent __init__ won the race */
            SDL_DestroyAudioStream(self->stream);
        }
        self->stream = stream;
        self->gen = st->generation;
        ok = true;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (!ok)
    {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return 0;
}

static void
AudioStream_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        Py_XDECREF(stream_release((AudioStreamObject *)self_obj, st));
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

PyDoc_STRVAR(AudioStream_close_doc,
             "close() -> None\n\nDestroy the stream, unbinding it first. Safe to call twice.");

static PyObject *
AudioStream_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Py_XDECREF(stream_release((AudioStreamObject *)self_obj, st));
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AudioStream_bind_doc,
             "bind(device: AudioDevice) -> None\n\n"
             "Bind the stream to an opened device. A playback device takes data from the "
             "stream; a recording device feeds it. SDL sets the device side of the format, "
             "which stays after unbinding.");

static PyObject *
AudioStream_bind(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"device", NULL};
    PyObject *device = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O!:bind", kwlist,
                                     (PyTypeObject *)st->t_audio_device, &device)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PyObject *unused = Py_NewRef(device); /* becomes the previous device on success */
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    AudioDeviceObject *dev = stream ? audio_state((AudioDeviceObject *)device, st, &errmsg) : NULL;
    if (dev) {
        ok = SDL_BindAudioStream(dev->dev, stream);
        if (ok) {
            AudioStreamObject *self = (AudioStreamObject *)self_obj;
            unused = self->device;
            self->device = device;
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS Py_XDECREF(unused);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(AudioStream_unbind_doc,
             "unbind() -> None\n\nDetach the stream from its device. No-op if not bound.");

static PyObject *
AudioStream_unbind(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PyObject *device = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        AudioStreamObject *self = (AudioStreamObject *)self_obj;
        SDL_UnbindAudioStream(stream);
        device = self->device;
        self->device = NULL;
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS Py_XDECREF(device);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AudioStream_put_data_doc,
             "put_data(data: bytes-like) -> None\n\nAdd audio in the input format to the stream.");

static PyObject *
AudioStream_put_data(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"data", NULL};
    Py_buffer view;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*:put_data", kwlist, &view)) {
        return NULL;
    }
    if (view.len > INT_MAX) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_OverflowError, "audio data too large");
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        ok = SDL_PutAudioStreamData(stream, view.buf, (int)view.len);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS PyBuffer_Release(&view);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

/* Bytes ready to be read, or -1 with an exception set. */
static int
stream_available(PyObject *self_obj, ModuleState *st)
{
    int available = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        available = SDL_GetAudioStreamAvailable(stream);
        if (available < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    if (available < 0) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return available;
}

PyDoc_STRVAR(AudioStream_get_data_doc,
             "get_data(size: int = -1) -> bytes\n\n"
             "Read up to size bytes of converted audio (all available if -1). Does not block "
             "waiting for more data.");

static PyObject *
AudioStream_get_data(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"size", NULL};
    Py_ssize_t size = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|n:get_data", kwlist, &size)) {
        return NULL;
    }
    if (size < -1) {
        PyErr_SetString(PyExc_ValueError, "size must be -1 or non-negative");
        return NULL;
    }
    int len = stream_available(self_obj, st);
    if (len < 0) {
        return NULL;
    }
    if (size >= 0 && size < len) {
        len = (int)size;
    }
    PyObject *data = PyBytes_FromStringAndSize(NULL, len);
    if (!data || len == 0) {
        return data;
    }
    char *buf = PyBytes_AS_STRING(data);
    int got = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        got = SDL_GetAudioStreamData(stream, buf, len);
        if (got < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg || got < 0)
    {
        Py_DECREF(data);
        if (errmsg) {
            PyErr_SetString(PyExc_ValueError, errmsg);
            return NULL;
        }
        return pysdl3_raise(st, errbuf);
    }
    if (got != len && _PyBytes_Resize(&data, got) < 0) {
        return NULL;
    }
    return data;
}

/* Shared body of flush/clear/pause/resume. */
static PyObject *
stream_call(PyObject *self_obj, bool(SDLCALL *fn)(SDL_AudioStream *), bool needs_device)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream && needs_device && !SDL_GetAudioStreamDevice(stream)) {
        errmsg = "AudioStream is not bound to a device";
    } else if (stream) {
        ok = fn(stream);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(AudioStream_flush_doc,
             "flush() -> None\n\nMake all buffered input available, without waiting for more.");

static PyObject *
AudioStream_flush(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return stream_call(self_obj, SDL_FlushAudioStream, false);
}

PyDoc_STRVAR(AudioStream_clear_doc, "clear() -> None\n\nDrop all queued audio.");

static PyObject *
AudioStream_clear_data(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return stream_call(self_obj, SDL_ClearAudioStream, false);
}

PyDoc_STRVAR(AudioStream_pause_doc,
             "pause() -> None\n\nPause the bound device, including every other stream on it.");

static PyObject *
AudioStream_pause(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return stream_call(self_obj, SDL_PauseAudioStreamDevice, true);
}

PyDoc_STRVAR(AudioStream_resume_doc, "resume() -> None\n\nResume the bound device.");

static PyObject *
AudioStream_resume(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return stream_call(self_obj, SDL_ResumeAudioStreamDevice, true);
}

static PyObject *
AudioStream_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    (void)stream_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

static PyObject *
AudioStream_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return AudioStream_close(self_obj, NULL);
}

static PyObject *
AudioStream_get_available(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int available = stream_available(self_obj, st);
    return available < 0 ? NULL : PyLong_FromLong(available);
}

static PyObject *
AudioStream_get_gain(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float gain = 0.0f;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        gain = SDL_GetAudioStreamGain(stream);
        if (gain < 0.0f) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (gain < 0.0f) {
        return pysdl3_raise(st, errbuf);
    }
    return PyFloat_FromDouble(gain);
}

static int
AudioStream_set_gain(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete gain");
        return -1;
    }
    double gain = PyFloat_AsDouble(value);
    if (gain == -1.0 && PyErr_Occurred()) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        ok = SDL_SetAudioStreamGain(stream, (float)gain);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return -1;
    }
    if (!ok) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    return 0;
}

static PyObject *
AudioStream_get_paused(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool paused = false;
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        paused = SDL_AudioStreamDevicePaused(stream);
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(paused);
}

static PyObject *
AudioStream_get_device(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *device = NULL;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    /* SDL reports 0 once the device has been closed or torn down. */
    if (stream && SDL_GetAudioStreamDevice(stream)) {
        device = ((AudioStreamObject *)self_obj)->device;
        Py_XINCREF(device);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!device) {
        Py_RETURN_NONE;
    }
    return device;
}

/* closure is NULL for the input spec, non-NULL for the output spec. */
static PyObject *
AudioStream_get_spec(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_AudioSpec src;
    SDL_AudioSpec dst;
    SDL_zero(src);
    SDL_zero(dst);
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AudioStream *stream = stream_state(self_obj, st, &errmsg);
    if (stream) {
        ok = SDL_GetAudioStreamFormat(stream, &src, &dst);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (errmsg)
    {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    const SDL_AudioSpec *spec = closure ? &dst : &src;
    return Py_BuildValue("(iIi)", spec->freq, (unsigned int)spec->format, spec->channels);
}

static PyMethodDef AudioStream_methods[] = {
    {"bind", (PyCFunction)(void (*)(void))AudioStream_bind, METH_VARARGS | METH_KEYWORDS,
     AudioStream_bind_doc},
    {"unbind", AudioStream_unbind, METH_NOARGS, AudioStream_unbind_doc},
    {"put_data", (PyCFunction)(void (*)(void))AudioStream_put_data, METH_VARARGS | METH_KEYWORDS,
     AudioStream_put_data_doc},
    {"get_data", (PyCFunction)(void (*)(void))AudioStream_get_data, METH_VARARGS | METH_KEYWORDS,
     AudioStream_get_data_doc},
    {"flush", AudioStream_flush, METH_NOARGS, AudioStream_flush_doc},
    {"clear", AudioStream_clear_data, METH_NOARGS, AudioStream_clear_doc},
    {"pause", AudioStream_pause, METH_NOARGS, AudioStream_pause_doc},
    {"resume", AudioStream_resume, METH_NOARGS, AudioStream_resume_doc},
    {"close", AudioStream_close, METH_NOARGS, AudioStream_close_doc},
    {"__enter__", AudioStream_enter, METH_NOARGS, "Return self for use as a context manager."},
    {"__exit__", AudioStream_exit, METH_VARARGS, "Close the stream on context exit."},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef AudioStream_getset[] = {
    {"available", AudioStream_get_available, NULL,
     "Bytes of converted audio ready for get_data() (read-only).", NULL},
    {"gain", AudioStream_get_gain, AudioStream_set_gain,
     "Volume multiplier; 1.0 leaves the audio unchanged.", NULL},
    {"paused", AudioStream_get_paused, NULL,
     "True if the bound device is paused; False when unbound (read-only).", NULL},
    {"device", AudioStream_get_device, NULL, "The bound AudioDevice, or None (read-only).", NULL},
    {"input_spec", AudioStream_get_spec, NULL,
     "(freq, format, channels) accepted by put_data() (read-only).", NULL},
    {"output_spec", AudioStream_get_spec, NULL,
     "(freq, format, channels) returned by get_data() (read-only).", (void *)1},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot AudioStream_slots[] = {
    {Py_tp_doc, (void *)"AudioStream(freq: int = 44100, format: int = AUDIO_S16SYS, "
                        "channels: int = 2, output_freq: int | None = None, "
                        "output_format: int | None = None, output_channels: int | None = None)"
                        "\n\n"
                        "Converts and buffers audio, optionally bound to an AudioDevice. "
                        "The output values default to the input ones."},
    {Py_tp_init, AudioStream_init},
    {Py_tp_new, PyType_GenericNew},
    {Py_tp_dealloc, AudioStream_dealloc},
    {Py_tp_methods, AudioStream_methods},
    {Py_tp_getset, AudioStream_getset},
    {0, NULL},
};

static PyType_Spec AudioStream_spec = {
    "sdl3.AudioStream", sizeof(AudioStreamObject), 0, Py_TPFLAGS_DEFAULT, AudioStream_slots,
};

static PyObject *
audio_device_ids(PyObject *module, SDL_AudioDeviceID *(SDLCALL *fn)(int *))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_AudioDeviceID *ids;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ids = fn(&count);
    if (!ids) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ids) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *list = PyList_New(count);
    for (int i = 0; list && i < count; i++) {
        PyObject *item = PyLong_FromUnsignedLong((unsigned long)ids[i]);
        if (!item) {
            Py_CLEAR(list);
        } else {
            PyList_SET_ITEM(list, i, item);
        }
    }
    SDL_free(ids);
    return list;
}

PyDoc_STRVAR(get_audio_playback_devices_doc,
             "get_audio_playback_devices() -> list[int]\n\nIDs of the playback devices.");

static PyObject *
get_audio_playback_devices(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    return audio_device_ids(module, SDL_GetAudioPlaybackDevices);
}

PyDoc_STRVAR(get_audio_recording_devices_doc,
             "get_audio_recording_devices() -> list[int]\n\nIDs of the recording devices.");

static PyObject *
get_audio_recording_devices(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    return audio_device_ids(module, SDL_GetAudioRecordingDevices);
}

PyDoc_STRVAR(get_audio_device_name_doc,
             "get_audio_device_name(device_id: int) -> str\n\nHuman-readable device name.");

static PyObject *
get_audio_device_name(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"device_id", NULL};
    SDL_AudioDeviceID device_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:get_audio_device_name", kwlist,
                                     audio_device_id, &device_id)) {
        return NULL;
    }
    char name[512];
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    const char *sdl_name = SDL_GetAudioDeviceName(device_id);
    if (sdl_name) {
        SDL_utf8strlcpy(name, sdl_name, sizeof name);
        ok = true;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return ok ? PyUnicode_FromString(name) : pysdl3_raise(st, errbuf);
}

PyDoc_STRVAR(get_audio_device_format_doc,
             "get_audio_device_format(device_id: int) -> tuple[int, int, int, int]\n\n"
             "(freq, format, channels, sample_frames) of a device.");

static PyObject *
get_audio_device_format(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"device_id", NULL};
    SDL_AudioDeviceID device_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:get_audio_device_format", kwlist,
                                     audio_device_id, &device_id)) {
        return NULL;
    }
    SDL_AudioSpec spec;
    SDL_zero(spec);
    int sample_frames = 0;
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    Py_BEGIN_ALLOW_THREADS PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_GetAudioDeviceFormat(device_id, &spec, &sample_frames);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS if (!ok)
    {
        return pysdl3_raise(st, errbuf);
    }
    return Py_BuildValue("(iIii)", spec.freq, (unsigned int)spec.format, spec.channels,
                         sample_frames);
}

static PyMethodDef audio_functions[] = {
    {"get_audio_playback_devices", get_audio_playback_devices, METH_NOARGS,
     get_audio_playback_devices_doc},
    {"get_audio_recording_devices", get_audio_recording_devices, METH_NOARGS,
     get_audio_recording_devices_doc},
    {"get_audio_device_name", (PyCFunction)(void (*)(void))get_audio_device_name,
     METH_VARARGS | METH_KEYWORDS, get_audio_device_name_doc},
    {"get_audio_device_format", (PyCFunction)(void (*)(void))get_audio_device_format,
     METH_VARARGS | METH_KEYWORDS, get_audio_device_format_doc},
    {NULL, NULL, 0, NULL}};

static int
add_audio_uint(PyObject *m, const char *name, unsigned long value)
{
    PyObject *val = PyLong_FromUnsignedLong(value);
    if (!val) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, val);
    Py_DECREF(val);
    return rc;
}

int
sdl_audio_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_audio_device = pysdl3_type_from_module(m, &AudioDevice_spec);
    if (!st->t_audio_device) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "AudioDevice", st->t_audio_device) < 0) {
        return -1;
    }
    st->t_audio_stream = pysdl3_type_from_module(m, &AudioStream_spec);
    if (!st->t_audio_stream || PyModule_AddObjectRef(m, "AudioStream", st->t_audio_stream) < 0 ||
        PyModule_AddFunctions(m, audio_functions) < 0) {
        return -1;
    }
    /* Added unsigned: the IDs do not fit a signed 32-bit long. */
    if (add_audio_uint(m, "AUDIO_DEVICE_DEFAULT_PLAYBACK", SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) < 0 ||
        add_audio_uint(m, "AUDIO_DEVICE_DEFAULT_RECORDING", SDL_AUDIO_DEVICE_DEFAULT_RECORDING) <
            0) {
        return -1;
    }
    struct {
        const char *name;
        SDL_AudioFormat format;
    } constants[] = {
        {"SDL_AUDIO_UNKNOWN", SDL_AUDIO_UNKNOWN},
        {"SDL_AUDIO_U8", SDL_AUDIO_U8},
        {"SDL_AUDIO_S8", SDL_AUDIO_S8},
        {"SDL_AUDIO_S16LE", SDL_AUDIO_S16LE},
        {"SDL_AUDIO_S16BE", SDL_AUDIO_S16BE},
        {"SDL_AUDIO_S16", SDL_AUDIO_S16},
        {"SDL_AUDIO_S32LE", SDL_AUDIO_S32LE},
        {"SDL_AUDIO_S32BE", SDL_AUDIO_S32BE},
        {"SDL_AUDIO_S32", SDL_AUDIO_S32},
        {"SDL_AUDIO_F32LE", SDL_AUDIO_F32LE},
        {"SDL_AUDIO_F32BE", SDL_AUDIO_F32BE},
        {"SDL_AUDIO_F32", SDL_AUDIO_F32},
        {"AUDIO_U8", SDL_AUDIO_U8},
        {"AUDIO_S8", SDL_AUDIO_S8},
        {"AUDIO_S16LSB", SDL_AUDIO_S16LE},
        {"AUDIO_S16MSB", SDL_AUDIO_S16BE},
        {"AUDIO_S16SYS", SDL_AUDIO_S16},
        {"AUDIO_S32SYS", SDL_AUDIO_S32},
        {"AUDIO_F32SYS", SDL_AUDIO_F32},
    };
    for (size_t i = 0; i < sizeof(constants) / sizeof(constants[0]); i++) {
        if (add_audio_uint(m, constants[i].name, constants[i].format) < 0) {
            return -1;
        }
    }
    return 0;
}
