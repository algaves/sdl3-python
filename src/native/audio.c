#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>

typedef struct {
    PyObject_HEAD
    SDL_AudioDeviceID dev;
    SDL_AudioStream *stream;
    unsigned long gen;
} AudioDeviceObject;

static PyTypeObject AudioDeviceType;

static AudioDeviceObject *
audio_device_get(PyObject *self_obj)
{
    AudioDeviceObject *self = (AudioDeviceObject *)self_obj;
    if (self->gen != sdl_generation) {
        self->stream = NULL;
        self->dev = 0;
    }
    if (!self->stream) {
        PyErr_SetString(PyExc_ValueError, "AudioDevice is closed");
        return NULL;
    }
    return self;
}

static PyObject *
AudioDevice_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

static int
AudioDevice_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"freq", "format", "channels", NULL};
    int freq = 44100;
    int format = SDL_AUDIO_S16;
    int channels = 2;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iii:AudioDevice", kwlist,
                                     &freq, &format, &channels)) {
        return -1;
    }
    AudioDeviceObject *self = (AudioDeviceObject *)self_obj;
    if (self->stream && self->gen == sdl_generation) {
        SDL_UnbindAudioStream(self->stream);
        SDL_DestroyAudioStream(self->stream);
    }
    if (self->dev && self->gen == sdl_generation) {
        SDL_CloseAudioDevice(self->dev);
    }
    self->stream = NULL;
    self->dev = 0;
    SDL_AudioSpec desired = { (SDL_AudioFormat)format, channels, freq };
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired);
    if (dev == 0) {
        sdl_raise_error();
        return -1;
    }
    SDL_AudioSpec device_spec;
    if (!SDL_GetAudioDeviceFormat(dev, &device_spec, NULL)) {
        SDL_CloseAudioDevice(dev);
        sdl_raise_error();
        return -1;
    }
    SDL_AudioStream *stream = SDL_CreateAudioStream(&desired, &device_spec);
    if (!stream) {
        SDL_CloseAudioDevice(dev);
        sdl_raise_error();
        return -1;
    }
    if (!SDL_BindAudioStream(dev, stream)) {
        SDL_DestroyAudioStream(stream);
        SDL_CloseAudioDevice(dev);
        sdl_raise_error();
        return -1;
    }
    self->dev = dev;
    self->stream = stream;
    self->gen = sdl_generation;
    return 0;
}

static void
AudioDevice_close_impl(AudioDeviceObject *self)
{
    if (self->gen == sdl_generation) {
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
    self->gen = 0;
}

static void
AudioDevice_dealloc(PyObject *self_obj)
{
    AudioDevice_close_impl((AudioDeviceObject *)self_obj);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(AudioDevice_queue_doc,
    "queue(data: bytes-like) -> None\n\nQueue audio data for playback.");

static PyObject *
AudioDevice_queue(PyObject *self_obj, PyObject *args)
{
    if (!audio_device_get(self_obj)) {
        return NULL;
    }
    Py_buffer view;
    if (!PyArg_ParseTuple(args, "y*:queue", &view)) {
        return NULL;
    }
    if (view.len > INT_MAX) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_OverflowError, "audio data too large");
        return NULL;
    }
    bool ok = SDL_PutAudioStreamData(((AudioDeviceObject *)self_obj)->stream,
                                     view.buf, (int)view.len);
    PyBuffer_Release(&view);
    return sdl_check(ok);
}

PyDoc_STRVAR(AudioDevice_close_doc, "close() -> None\n\nClose the audio device.");

static PyObject *
AudioDevice_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    AudioDevice_close_impl((AudioDeviceObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AudioDevice_enter_doc,
    "__enter__() -> AudioDevice\n\nReturn self for use as a context manager.");

static PyObject *
AudioDevice_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (!audio_device_get(self_obj)) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(AudioDevice_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the audio device on context exit.");

static PyObject *
AudioDevice_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    AudioDevice_close_impl((AudioDeviceObject *)self_obj);
    Py_RETURN_NONE;
}

static PyMethodDef AudioDevice_methods[] = {
    {"queue", AudioDevice_queue, METH_VARARGS, AudioDevice_queue_doc},
    {"close", AudioDevice_close, METH_NOARGS, AudioDevice_close_doc},
    {"__enter__", AudioDevice_enter, METH_NOARGS, AudioDevice_enter_doc},
    {"__exit__", AudioDevice_exit, METH_VARARGS, AudioDevice_exit_doc},
    {NULL, NULL, 0, NULL}
};

PyDoc_STRVAR(AudioDevice_doc,
    "AudioDevice(freq: int = 44100, format: int = AUDIO_S16SYS, "
    "channels: int = 2)\n\n"
    "An SDL3 audio playback device with an attached audio stream. "
    "Supports the context manager protocol, which closes the device on exit.");

static PyTypeObject AudioDeviceType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.AudioDevice",
    .tp_doc = AudioDevice_doc,
    .tp_basicsize = sizeof(AudioDeviceObject),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = AudioDevice_new,
    .tp_init = (initproc)AudioDevice_init,
    .tp_dealloc = AudioDevice_dealloc,
    .tp_methods = AudioDevice_methods,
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
    if (PyType_Ready(&AudioDeviceType) < 0) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "AudioDevice", (PyObject *)&AudioDeviceType) < 0) {
        return -1;
    }
    struct { const char *name; SDL_AudioFormat format; } constants[] = {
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
