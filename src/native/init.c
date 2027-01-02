#include "common.h"

/* INIT_AUDIO is deliberately excluded: SDL_Init(VIDEO|AUDIO) blocks on hosts that
   advertise an audio server but have no usable device. Call init_subsystem(INIT_AUDIO). */
#define DEFAULT_INIT_FLAGS SDL_INIT_VIDEO

static PyObject *
sdl_py_init(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"flags", NULL};
    unsigned int flags = DEFAULT_INIT_FLAGS;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|I:init", kwlist, &flags)) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_Init((SDL_InitFlags)flags);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

void
pysdl3_quit_all(ModuleState *st)
{
    /* Invalidates every handle created before this call: SDL_Quit() frees them.
       The generation bump and the teardown happen under the lock so no other
       thread can be inside an SDL call on a handle while it is destroyed. */
    PyObject *released[2];
#if PYSDL3_HAS_SOUND
    /* Waits for the decode in progress; generation changes under both locks. */
    Py_BEGIN_ALLOW_THREADS;
    pysdl3_sound_lock(st);
    Py_END_ALLOW_THREADS;
#endif
    PYSDL3_LOCK(st);
    pysdl3_events_before_quit(st);
    st->generation++;
    struct TrayNode *tray_nodes = pysdl3_ui_quit(st);
    pysdl3_gpu_quit(st);
#if PYSDL3_HAS_TTF
    if (st->ttf_initialized) {
        pysdl3_ttf_quit(st);
        TTF_Quit();
        st->ttf_initialized = 0;
    }
#endif
#if PYSDL3_HAS_MIXER
    if (st->mixer_initialized) {
        MIX_Quit();
        st->mixer_initialized = 0;
    }
#endif
#if PYSDL3_HAS_NET
    if (st->net_initialized) {
        NET_Quit();
        st->net_initialized = 0;
    }
#endif
#if PYSDL3_HAS_SHADERCROSS
    if (st->shadercross_initialized) {
        SDL_ShaderCross_Quit();
        st->shadercross_initialized = 0;
    }
#endif
#if PYSDL3_HAS_SOUND
    if (st->sound_initialized) {
        Sound_Quit(); /* frees every Sound_Sample, before SDL goes away */
        st->sound_initialized = 0;
    }
#endif
    SDL_Quit();
    pysdl3_events_after_quit(st, released);
    PYSDL3_UNLOCK(st);
#if PYSDL3_HAS_SOUND
    pysdl3_sound_unlock(st);
#endif
    pysdl3_ui_release(tray_nodes);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
}

static PyObject *
sdl_py_quit(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    pysdl3_quit_all(st);
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_init_subsystem(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"flags", NULL};
    unsigned int flags;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "I:init_subsystem", kwlist, &flags)) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_InitSubSystem((SDL_InitFlags)flags);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
sdl_py_quit_subsystem(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"flags", NULL};
    unsigned int flags;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "I:quit_subsystem", kwlist, &flags)) {
        return NULL;
    }
    /* shortcut: quit_subsystem does not invalidate handles (a single generation counter
       cannot model granular SDL teardown); upgrade to per-subsystem generations if needed. */
    PyObject *released[2];
    PYSDL3_LOCK(st);
    pysdl3_events_before_quit(st);
    SDL_QuitSubSystem((SDL_InitFlags)flags);
    pysdl3_events_after_quit(st, released);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_was_init(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"flags", NULL};
    unsigned int flags = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|I:was_init", kwlist, &flags)) {
        return NULL;
    }
    unsigned long value;
    PYSDL3_LOCK(st);
    value = (unsigned long)SDL_WasInit((SDL_InitFlags)flags);
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLong(value);
}

static PyObject *
sdl_py_get_version(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    /* SDL_GetVersion reads a compile-time constant; no state or lock needed. */
    int version = SDL_GetVersion();
    return Py_BuildValue("(iii)", SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version),
                         SDL_VERSIONNUM_MICRO(version));
}

static PyObject *
sdl_py_get_platform(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    const char *platform = SDL_GetPlatform();
    return PyUnicode_FromString(platform ? platform : "");
}

static PyObject *
sdl_py_get_revision(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    /* SDL_GetRevision returns a static string baked into the SDL build. */
    const char *revision = SDL_GetRevision();
    return PyUnicode_FromString(revision ? revision : "");
}

static PyMethodDef init_methods[] = {
    {"init", (PyCFunction)(void (*)(void))sdl_py_init, METH_VARARGS | METH_KEYWORDS,
     "init(flags=INIT_VIDEO) -> None\n\nInitialize SDL subsystems. Add audio, joystick or "
     "gamepad support with init_subsystem()."},
    {"quit", sdl_py_quit, METH_NOARGS,
     "quit() -> None\n\nShut down all initialized SDL subsystems."},
    {"init_subsystem", (PyCFunction)(void (*)(void))sdl_py_init_subsystem,
     METH_VARARGS | METH_KEYWORDS,
     "init_subsystem(flags) -> None\n\nInitialize a specific set of SDL subsystems."},
    {"quit_subsystem", (PyCFunction)(void (*)(void))sdl_py_quit_subsystem,
     METH_VARARGS | METH_KEYWORDS,
     "quit_subsystem(flags) -> None\n\nShut down a specific set of SDL subsystems."},
    {"was_init", (PyCFunction)(void (*)(void))sdl_py_was_init, METH_VARARGS | METH_KEYWORDS,
     "was_init(flags=0) -> int\n\nReturn the flags of currently initialized subsystems."},
    {"get_version", sdl_py_get_version, METH_NOARGS,
     "get_version() -> tuple[int, int, int]\n\nReturn the linked SDL version as (major, minor, "
     "micro)."},
    {"get_platform", sdl_py_get_platform, METH_NOARGS,
     "get_platform() -> str\n\nReturn the name of the platform SDL is running on."},
    {"get_revision", sdl_py_get_revision, METH_NOARGS,
     "get_revision() -> str\n\nReturn the revision string of the linked SDL build."},
    {NULL, NULL, 0, NULL}};

#define ADD_INIT_CONSTANT(name, value)                                                             \
    do {                                                                                           \
        PyObject *obj = PyLong_FromUnsignedLong((unsigned long)(value));                           \
        if (obj == NULL) {                                                                         \
            return -1;                                                                             \
        }                                                                                          \
        if (PyModule_AddObject(m, name, obj) < 0) {                                                \
            Py_DECREF(obj);                                                                        \
            return -1;                                                                             \
        }                                                                                          \
    } while (0)

int
sdl_init_module(PyObject *m)
{
    if (PyModule_AddFunctions(m, init_methods) < 0) {
        return -1;
    }
    ADD_INIT_CONSTANT("INIT_AUDIO", SDL_INIT_AUDIO);
    ADD_INIT_CONSTANT("INIT_VIDEO", SDL_INIT_VIDEO);
    ADD_INIT_CONSTANT("INIT_JOYSTICK", SDL_INIT_JOYSTICK);
    ADD_INIT_CONSTANT("INIT_HAPTIC", SDL_INIT_HAPTIC);
    ADD_INIT_CONSTANT("INIT_GAMEPAD", SDL_INIT_GAMEPAD);
    ADD_INIT_CONSTANT("INIT_EVENTS", SDL_INIT_EVENTS);
    ADD_INIT_CONSTANT("INIT_SENSOR", SDL_INIT_SENSOR);
    ADD_INIT_CONSTANT("INIT_CAMERA", SDL_INIT_CAMERA);
    return 0;
}
