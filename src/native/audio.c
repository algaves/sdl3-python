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

/* Must be called with st->lock held. */
static AudioDeviceObject *
audio_state(AudioDeviceObject *self, ModuleState *st, const char **errmsg)
{
    if (self->gen != st->generation) {
        self->stream = NULL;
        self->dev = 0;
        self->gen = 0;
    }
    if (!self->stream) {
        *errmsg = "AudioDevice is closed";
        return NULL;
    }
    return self;
}

/* Must be called with st->lock held. */
static void
audio_close_locked(AudioDeviceObject *self, ModuleState *st)
{
    if (self->gen == st->generation) {
        if (self->stream) {
            SDL_UnbindAudioStream(self->stream);
            SDL_DestroyAudioStream(self->stream);
        }
        if (self->dev) {
            SDL_CloseAudioDevice(self->dev);
        }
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

static int
AudioDevice_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"freq", "format", "channels", NULL};
    int freq = 44100;
    int format = SDL_AUDIO_S16;
    int channels = 2;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iii:AudioDevice", kwlist, &freq, &format,
                                     &channels)) {
        return -1;
    }
    AudioDeviceObject *self = (AudioDeviceObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_AudioDeviceID dev = 0;
    SDL_AudioStream *stream = NULL;
    SDL_AudioSpec device_spec;
    SDL_zero(device_spec);

    PYSDL3_LOCK(st);
    audio_close_locked(self, st);
    SDL_AudioSpec desired = {(SDL_AudioFormat)format, channels, freq};
    dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired);
    // NOLINTNEXTLINE(bugprone-branch-clone) - idiomatic SDL error handling
    if (dev == 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else if (!SDL_GetAudioDeviceFormat(dev, &device_spec, NULL)) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else {
        stream = SDL_CreateAudioStream(&desired, &device_spec);
        // NOLINTNEXTLINE(bugprone-branch-clone) - idiomatic SDL error handling
        if (!stream) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else if (!SDL_BindAudioStream(dev, stream)) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else {
            self->dev = dev;
            self->stream = stream;
            self->spec = device_spec;
            self->gen = st->generation;
        }
    }
    if (result < 0) {
        if (stream && self->stream != stream) {
            SDL_DestroyAudioStream(stream);
        }
        if (dev && self->dev != dev) {
            SDL_CloseAudioDevice(dev);
        }
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        PyErr_SetString(st->SdlError, errbuf);
    }
    return result;
}

static void
AudioDevice_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        audio_close_locked((AudioDeviceObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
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
    PYSDL3_LOCK(st);
    AudioDeviceObject *self = audio_state((AudioDeviceObject *)self_obj, st, &errmsg);
    if (self) {
        ok = SDL_PutAudioStreamData(self->stream, view.buf, (int)view.len);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&view);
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
    PYSDL3_LOCK(st);
    audio_close_locked((AudioDeviceObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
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
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot AudioDevice_slots[] = {
    {Py_tp_doc, (void *)"AudioDevice(freq: int = 44100, format: int = AUDIO_S16SYS, "
                        "channels: int = 2)\n\n"
                        "An SDL3 audio playback device with an attached audio stream. "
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

static int
add_audio_constant(PyObject *m, const char *name, SDL_AudioFormat format)
{
    PyObject *val = PyLong_FromUnsignedLong((unsigned long)format);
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
        if (add_audio_constant(m, constants[i].name, constants[i].format) < 0) {
            return -1;
        }
    }
    return 0;
}
