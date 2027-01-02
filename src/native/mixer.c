#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_MIXER

typedef struct {
    PyObject_HEAD
    MIX_Mixer *mixer;
    unsigned long gen;
} MixerObject;

typedef struct {
    PyObject_HEAD
    MIX_Audio *audio;
    unsigned long gen;
} MixAudioObject;

typedef struct {
    PyObject_HEAD
    MIX_Track *track;
    PyObject *mixer;
    unsigned long gen;
} MixTrackObject;

static int
ensure_mix_init_locked(ModuleState *st, char *errbuf, size_t errbuf_size)
{
    if (st->mixer_initialized) {
        return 0;
    }
    SDL_ClearError();
    if (!MIX_Init()) {
        pysdl3_capture_error(errbuf, errbuf_size);
        return -1;
    }
    st->mixer_initialized = 1;
    return 0;
}

static MIX_Mixer *
mixer_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_mixer)) {
        *errmsg = "expected a Mixer";
        return NULL;
    }
    MixerObject *m = (MixerObject *)obj;
    if (m->gen != st->generation) {
        m->mixer = NULL;
    }
    if (!m->mixer) {
        *errmsg = "Mixer is closed";
        return NULL;
    }
    return m->mixer;
}

static MIX_Audio *
mix_audio_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_mix_audio)) {
        *errmsg = "expected an Audio";
        return NULL;
    }
    MixAudioObject *a = (MixAudioObject *)obj;
    if (a->gen != st->generation) {
        a->audio = NULL;
    }
    if (!a->audio) {
        *errmsg = "Audio is closed";
        return NULL;
    }
    return a->audio;
}

static MIX_Track *
mix_track_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_mix_track)) {
        *errmsg = "expected a Track";
        return NULL;
    }
    MixTrackObject *t = (MixTrackObject *)obj;
    if (t->gen != st->generation || !t->mixer || !mixer_ptr(st, t->mixer, errmsg)) {
        t->track = NULL;
    }
    if (!t->track) {
        *errmsg = "Track is closed";
        return NULL;
    }
    return t->track;
}

/* ---- Mixer ----------------------------------------------------------- */

/* The mixer holds its own audio reference, so destroying it may shut down the
   event subsystem. Release the two references (possibly NULL) after unlocking. */
static void
mixer_close_locked(MixerObject *self, ModuleState *st, PyObject *released[2])
{
    released[0] = NULL;
    released[1] = NULL;
    if (self->mixer && self->gen == st->generation) {
        pysdl3_events_before_quit(st);
        MIX_DestroyMixer(self->mixer);
        pysdl3_events_after_quit(st, released);
    }
    self->mixer = NULL;
    self->gen = 0;
}

static PyObject *
Mixer_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    MixerObject *self = (MixerObject *)type->tp_alloc(type, 0);
    if (self) {
        self->mixer = NULL;
    }
    return (PyObject *)self;
}

static int
Mixer_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"freq", "format", "channels", NULL};
    int freq = 0;
    int format = 0;
    int channels = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iii:Mixer", kwlist, &freq, &format, &channels)) {
        return -1;
    }
    MixerObject *self = (MixerObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_AudioSpec desired;
    SDL_zero(desired);
    bool custom_spec = freq != 0 || format != 0 || channels != 0;
    if (custom_spec) {
        desired.freq = freq != 0 ? freq : 44100;
        desired.format = (SDL_AudioFormat)(format != 0 ? format : SDL_AUDIO_S16);
        desired.channels = channels != 0 ? channels : 2;
    }
    PyObject *released[2] = {NULL, NULL};
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_mix_init_locked(st, errbuf, sizeof errbuf) < 0) {
        result = -1;
    } else {
        mixer_close_locked(self, st, released);
        SDL_ClearError();
        self->mixer =
            MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, custom_spec ? &desired : NULL);
        if (!self->mixer) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else {
            self->gen = st->generation;
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
Mixer_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PyObject *released[2];
        PYSDL3_LOCK(st);
        mixer_close_locked((MixerObject *)self_obj, st, released);
        PYSDL3_UNLOCK(st);
        Py_XDECREF(released[0]);
        Py_XDECREF(released[1]);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Mixer_load_doc,
             "load(path: str | os.PathLike[str], predecode: bool = False) -> Audio\n\n"
             "Load an audio file (WAVE) into a reusable Audio object.");

static PyObject *
Mixer_load(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"path", "predecode", NULL};
    PyObject *path_bytes = NULL;
    int predecode = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|p:load", kwlist, PyUnicode_FSConverter,
                                     &path_bytes, &predecode)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    MixAudioObject *wrapped = (MixAudioObject *)((PyTypeObject *)st->t_mix_audio)
                                  ->tp_alloc((PyTypeObject *)st->t_mix_audio, 0);
    if (!wrapped) {
        Py_DECREF(path_bytes);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Mixer *mixer = mixer_ptr(st, self_obj, &errmsg);
    if (mixer) {
        SDL_ClearError();
        MIX_Audio *audio = MIX_LoadAudio(mixer, path, predecode != 0);
        if (!audio) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            wrapped->audio = audio;
            wrapped->gen = st->generation;
            ok = true;
        }
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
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

PyDoc_STRVAR(Mixer_format_doc, "Mixer output (frequency, format, channels) (read-only).");

static PyObject *
Mixer_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_AudioSpec spec;
    SDL_zero(spec);
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Mixer *mixer = mixer_ptr(st, self_obj, &errmsg);
    if (mixer) {
        SDL_ClearError();
        ok = MIX_GetMixerFormat(mixer, &spec);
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
    return Py_BuildValue("(iiI)", spec.freq, (int)spec.format, (unsigned)spec.channels);
}

PyDoc_STRVAR(Mixer_create_track_doc,
             "create_track() -> Track\n\nCreate a new playback track bound to this mixer.");

static PyObject *
Mixer_create_track(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    MixTrackObject *wrapped = (MixTrackObject *)((PyTypeObject *)st->t_mix_track)
                                  ->tp_alloc((PyTypeObject *)st->t_mix_track, 0);
    if (!wrapped) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Mixer *mixer = mixer_ptr(st, self_obj, &errmsg);
    if (mixer) {
        SDL_ClearError();
        MIX_Track *track = MIX_CreateTrack(mixer);
        if (!track) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            wrapped->track = track;
            wrapped->mixer = Py_NewRef(self_obj);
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

PyDoc_STRVAR(
    Mixer_play_doc,
    "play(audio: Audio, loops: int = 0, gain: float = 1.0, fade_in_ms: int = 0) -> Track\n\n"
    "Convenience method: create a track, assign audio, set gain and start it.");

static PyObject *
Mixer_play(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"audio", "loops", "gain", "fade_in_ms", NULL};
    PyObject *audio_obj;
    int loops = 0;
    float gain = 1.0f;
    int fade_in_ms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|ifi:play", kwlist, &audio_obj, &loops, &gain,
                                     &fade_in_ms)) {
        return NULL;
    }
    MixTrackObject *wrapped = (MixTrackObject *)((PyTypeObject *)st->t_mix_track)
                                  ->tp_alloc((PyTypeObject *)st->t_mix_track, 0);
    if (!wrapped) {
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    const char *audiomsg = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    MIX_Mixer *mixer = mixer_ptr(st, self_obj, &errmsg);
    if (mixer) {
        MIX_Audio *audio = mix_audio_ptr(st, audio_obj, &audiomsg);
        if (audio) {
            MIX_Track *track = MIX_CreateTrack(mixer);
            if (!track) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            } else if (!MIX_SetTrackAudio(track, audio) || !MIX_SetTrackGain(track, gain)) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                MIX_DestroyTrack(track);
            } else {
                SDL_PropertiesID props = SDL_CreateProperties();
                if (props == 0) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                    MIX_DestroyTrack(track);
                } else {
                    if (loops != 0) {
                        SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
                    }
                    if (fade_in_ms > 0) {
                        SDL_SetNumberProperty(props, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER,
                                              fade_in_ms);
                    }
                    ok = MIX_PlayTrack(track, props);
                    SDL_DestroyProperties(props);
                    if (!ok) {
                        pysdl3_capture_error(errbuf, sizeof errbuf);
                        MIX_DestroyTrack(track);
                    } else {
                        wrapped->track = track;
                        wrapped->mixer = Py_NewRef(self_obj);
                        wrapped->gen = st->generation;
                    }
                }
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (audiomsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_TypeError, audiomsg);
        return NULL;
    }
    if (!ok) {
        Py_DECREF(wrapped);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(Mixer_close_doc, "close() -> None\n\nDestroy the mixer and all its tracks.");

static PyObject *
Mixer_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *released[2];
    PYSDL3_LOCK(st);
    mixer_close_locked((MixerObject *)self_obj, st, released);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Mixer_enter_doc, "__enter__() -> Mixer\n\nReturn self for use as a context manager.");

static PyObject *
Mixer_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    mixer_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Mixer_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the mixer on context exit.");

static PyObject *
Mixer_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Mixer_close(self_obj, NULL);
}

static PyMethodDef Mixer_methods[] = {
    {"load", (PyCFunction)(void (*)(void))Mixer_load, METH_VARARGS | METH_KEYWORDS, Mixer_load_doc},
    {"create_track", Mixer_create_track, METH_NOARGS, Mixer_create_track_doc},
    {"play", (PyCFunction)(void (*)(void))Mixer_play, METH_VARARGS | METH_KEYWORDS, Mixer_play_doc},
    {"close", Mixer_close, METH_NOARGS, Mixer_close_doc},
    {"__enter__", Mixer_enter, METH_NOARGS, Mixer_enter_doc},
    {"__exit__", Mixer_exit, METH_VARARGS, Mixer_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Mixer_getset[] = {{"format", Mixer_get_format, NULL, Mixer_format_doc, NULL},
                                     {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Mixer_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_AudioSpec spec;
    SDL_zero(spec);
    bool has_spec = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Mixer *mixer = mixer_ptr(st, self_obj, &errmsg);
    if (mixer) {
        has_spec = MIX_GetMixerFormat(mixer, &spec);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Mixer closed>");
    }
    if (!has_spec) {
        return PyUnicode_FromString("<Mixer open>");
    }
    return PyUnicode_FromFormat("<Mixer freq=%d channels=%d>", spec.freq, spec.channels);
}

static PyType_Slot Mixer_slots[] = {
    {Py_tp_doc,
     (void *)"Mixer(freq=0, format=0, channels=0)\n\nAn SDL3_mixer mixer on the default playback "
             "device. Zero values use the device format. Supports the context "
             "manager protocol."},
    {Py_tp_new, Mixer_new},
    {Py_tp_init, Mixer_init},
    {Py_tp_dealloc, Mixer_dealloc},
    {Py_tp_repr, Mixer_repr},
    {Py_tp_methods, Mixer_methods},
    {Py_tp_getset, Mixer_getset},
    {0, NULL},
};

static PyType_Spec Mixer_spec = {
    "sdl3.mixer.Mixer", sizeof(MixerObject), 0, Py_TPFLAGS_DEFAULT, Mixer_slots,
};

/* ---- Audio ----------------------------------------------------------- */

static void
mix_audio_close_locked(MixAudioObject *self, ModuleState *st)
{
    if (self->audio && self->gen == st->generation) {
        MIX_DestroyAudio(self->audio);
    }
    self->audio = NULL;
    self->gen = 0;
}

static PyObject *
MixAudio_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    MixAudioObject *self = (MixAudioObject *)type->tp_alloc(type, 0);
    if (self) {
        self->audio = NULL;
    }
    return (PyObject *)self;
}

static void
MixAudio_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        mix_audio_close_locked((MixAudioObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Audio_duration_doc, "Audio duration in sample frames (read-only).");

static PyObject *
Audio_get_duration(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Sint64 duration = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Audio *audio = mix_audio_ptr(st, self_obj, &errmsg);
    if (audio) {
        duration = MIX_GetAudioDuration(audio);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLongLong((long long)duration);
}

PyDoc_STRVAR(Audio_format_doc, "Audio (frequency, format, channels) (read-only).");

static PyObject *
Audio_get_format(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_AudioSpec spec;
    SDL_zero(spec);
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Audio *audio = mix_audio_ptr(st, self_obj, &errmsg);
    if (audio) {
        SDL_ClearError();
        ok = MIX_GetAudioFormat(audio, &spec);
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
    return Py_BuildValue("(iiI)", spec.freq, (int)spec.format, (unsigned)spec.channels);
}

PyDoc_STRVAR(Audio_close_doc, "close() -> None\n\nDestroy the audio object.");

static PyObject *
Audio_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    mix_audio_close_locked((MixAudioObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Audio_enter_doc, "__enter__() -> Audio\n\nReturn self for use as a context manager.");

static PyObject *
Audio_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    mix_audio_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Audio_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the audio on context exit.");

static PyObject *
Audio_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Audio_close(self_obj, NULL);
}

static PyMethodDef MixAudio_methods[] = {{"close", Audio_close, METH_NOARGS, Audio_close_doc},
                                         {"__enter__", Audio_enter, METH_NOARGS, Audio_enter_doc},
                                         {"__exit__", Audio_exit, METH_VARARGS, Audio_exit_doc},
                                         {NULL, NULL, 0, NULL}};

static PyGetSetDef MixAudio_getset[] = {
    {"duration", Audio_get_duration, NULL, Audio_duration_doc, NULL},
    {"format", Audio_get_format, NULL, Audio_format_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
MixAudio_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Sint64 duration = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Audio *audio = mix_audio_ptr(st, self_obj, &errmsg);
    if (audio) {
        duration = MIX_GetAudioDuration(audio);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Audio closed>");
    }
    return PyUnicode_FromFormat("<Audio duration=%lld>", (long long)duration);
}

static PyType_Slot MixAudio_slots[] = {
    {Py_tp_doc, (void *)"Audio loaded by a Mixer. Supports the context manager protocol."},
    {Py_tp_new, MixAudio_new},
    {Py_tp_dealloc, MixAudio_dealloc},
    {Py_tp_repr, MixAudio_repr},
    {Py_tp_methods, MixAudio_methods},
    {Py_tp_getset, MixAudio_getset},
    {0, NULL},
};

static PyType_Spec MixAudio_spec = {
    "sdl3.mixer.Audio", sizeof(MixAudioObject), 0, Py_TPFLAGS_DEFAULT, MixAudio_slots,
};

/* ---- Track ----------------------------------------------------------- */

static void
mix_track_close_locked(MixTrackObject *self, ModuleState *st, PyObject **to_unref)
{
    if (self->track && self->gen == st->generation && self->mixer) {
        const char *ignored = NULL;
        if (mixer_ptr(st, self->mixer, &ignored)) {
            MIX_DestroyTrack(self->track);
        }
    }
    self->track = NULL;
    self->gen = 0;
    if (self->mixer) {
        *to_unref = self->mixer;
        self->mixer = NULL;
    }
}

static PyObject *
MixTrack_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    MixTrackObject *self = (MixTrackObject *)type->tp_alloc(type, 0);
    if (self) {
        self->track = NULL;
        self->mixer = NULL;
    }
    return (PyObject *)self;
}

static void
MixTrack_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    PyObject *to_unref = NULL;
    if (st) {
        PYSDL3_LOCK(st);
        mix_track_close_locked((MixTrackObject *)self_obj, st, &to_unref);
        PYSDL3_UNLOCK(st);
    }
    Py_XDECREF(to_unref);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Track_play_doc,
             "play(audio: Audio | None = None, loops: int = 0, fade_in_ms: int = 0) -> None\n\n"
             "Assign optional audio and start playing the track.");

static PyObject *
Track_play(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"audio", "loops", "fade_in_ms", NULL};
    PyObject *audio_obj = Py_None;
    int loops = 0;
    int fade_in_ms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|Oii:play", kwlist, &audio_obj, &loops,
                                     &fade_in_ms)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    const char *audiomsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        if (audio_obj != Py_None) {
            MIX_Audio *audio = mix_audio_ptr(st, audio_obj, &audiomsg);
            if (audio) {
                SDL_ClearError();
                if (!MIX_SetTrackAudio(track, audio)) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                    ok = false;
                }
            }
        }
        if (ok) {
            SDL_PropertiesID props = SDL_CreateProperties();
            if (props == 0) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                ok = false;
            } else {
                if (loops != 0) {
                    SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
                }
                if (fade_in_ms > 0) {
                    SDL_SetNumberProperty(props, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER,
                                          fade_in_ms);
                }
                SDL_ClearError();
                ok = MIX_PlayTrack(track, props);
                if (!ok) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                }
                SDL_DestroyProperties(props);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (audiomsg) {
        PyErr_SetString(PyExc_TypeError, audiomsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Track_pause_doc, "pause() -> None\n\nPause playback.");

static PyObject *
Track_pause(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        SDL_ClearError();
        ok = MIX_PauseTrack(track);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Track_resume_doc, "resume() -> None\n\nResume a paused track.");

static PyObject *
Track_resume(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        SDL_ClearError();
        ok = MIX_ResumeTrack(track);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Track_stop_doc,
             "stop(fade_out_ms: int = 0) -> None\n\nStop playback, optionally fading out.");

static PyObject *
Track_stop(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"fade_out_ms", NULL};
    int fade_out_ms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:stop", kwlist, &fade_out_ms)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        Sint64 frames = 0;
        if (fade_out_ms > 0) {
            frames = MIX_TrackMSToFrames(track, fade_out_ms);
        }
        SDL_ClearError();
        ok = MIX_StopTrack(track, frames);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Track_gain_doc, "Track gain (read/write).");

static PyObject *
Track_get_gain(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float gain = 0.0f;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        gain = MIX_GetTrackGain(track);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyFloat_FromDouble((double)gain);
}

static int
Track_set_gain(PyObject *self_obj, PyObject *value, void *Py_UNUSED(closure))
{
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "cannot delete gain");
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    float gain = (float)PyFloat_AsDouble(value);
    if (PyErr_Occurred()) {
        return -1;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        SDL_ClearError();
        ok = MIX_SetTrackGain(track, gain);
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

PyDoc_STRVAR(Track_playing_doc, "True while the track is playing (read-only).");

static PyObject *
Track_get_playing(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool playing = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        playing = MIX_TrackPlaying(track);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(playing);
}

PyDoc_STRVAR(Track_paused_doc, "True while the track is paused (read-only).");

static PyObject *
Track_get_paused(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool paused = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        paused = MIX_TrackPaused(track);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(paused);
}

PyDoc_STRVAR(Track_close_doc, "close() -> None\n\nDestroy the track.");

static PyObject *
Track_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    mix_track_close_locked((MixTrackObject *)self_obj, st, &to_unref);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Track_enter_doc, "__enter__() -> Track\n\nReturn self for use as a context manager.");

static PyObject *
Track_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    mix_track_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Track_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the track on context exit.");

static PyObject *
Track_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Track_close(self_obj, NULL);
}

static PyMethodDef MixTrack_methods[] = {
    {"play", (PyCFunction)(void (*)(void))Track_play, METH_VARARGS | METH_KEYWORDS, Track_play_doc},
    {"pause", Track_pause, METH_NOARGS, Track_pause_doc},
    {"resume", Track_resume, METH_NOARGS, Track_resume_doc},
    {"stop", (PyCFunction)(void (*)(void))Track_stop, METH_VARARGS | METH_KEYWORDS, Track_stop_doc},
    {"close", Track_close, METH_NOARGS, Track_close_doc},
    {"__enter__", Track_enter, METH_NOARGS, Track_enter_doc},
    {"__exit__", Track_exit, METH_VARARGS, Track_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef MixTrack_getset[] = {
    {"gain", Track_get_gain, Track_set_gain, Track_gain_doc, NULL},
    {"playing", Track_get_playing, NULL, Track_playing_doc, NULL},
    {"paused", Track_get_paused, NULL, Track_paused_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
MixTrack_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool playing = false;
    bool paused = false;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    MIX_Track *track = mix_track_ptr(st, self_obj, &errmsg);
    if (track) {
        playing = MIX_TrackPlaying(track);
        paused = MIX_TrackPaused(track);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Track closed>");
    }
    return PyUnicode_FromFormat("<Track playing=%s paused=%s>", playing ? "True" : "False",
                                paused ? "True" : "False");
}

static PyType_Slot MixTrack_slots[] = {
    {Py_tp_doc,
     (void *)"A playback track owned by a Mixer. Supports the context manager protocol."},
    {Py_tp_new, MixTrack_new},
    {Py_tp_dealloc, MixTrack_dealloc},
    {Py_tp_repr, MixTrack_repr},
    {Py_tp_methods, MixTrack_methods},
    {Py_tp_getset, MixTrack_getset},
    {0, NULL},
};

static PyType_Spec MixTrack_spec = {
    "sdl3.mixer.Track", sizeof(MixTrackObject), 0, Py_TPFLAGS_DEFAULT, MixTrack_slots,
};

#endif /* PYSDL3_HAS_MIXER */

int
sdl_mixer_module(PyObject *m)
{
#if PYSDL3_HAS_MIXER
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_mixer = pysdl3_type_from_module(m, &Mixer_spec);
    if (!st->t_mixer) {
        return -1;
    }
    st->t_mix_audio = pysdl3_type_from_module(m, &MixAudio_spec);
    if (!st->t_mix_audio) {
        return -1;
    }
    st->t_mix_track = pysdl3_type_from_module(m, &MixTrack_spec);
    if (!st->t_mix_track) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Mixer", st->t_mixer) < 0 ||
        PyModule_AddObjectRef(m, "Audio", st->t_mix_audio) < 0 ||
        PyModule_AddObjectRef(m, "Track", st->t_mix_track) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_mixer_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
