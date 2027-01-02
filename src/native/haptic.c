#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Haptic *haptic;
    unsigned long gen;
} HapticObject;

/* Must be called with st->lock held. */
static SDL_Haptic *
haptic_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    HapticObject *self = (HapticObject *)self_obj;
    if (self->gen != st->generation) {
        self->haptic = NULL;
        self->gen = 0;
    }
    if (!self->haptic) {
        *errmsg = "Haptic device is closed";
        return NULL;
    }
    return self->haptic;
}

static PyObject *
haptic_get_ids(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_HapticID *ids = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ids = SDL_GetHaptics(&count);
    if (!ids) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ids) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *list = PyList_New(0);
    if (!list) {
        SDL_free(ids);
        return NULL;
    }
    for (int i = 0; i < count; i++) {
        PyObject *item = PyLong_FromUnsignedLong((unsigned long)ids[i]);
        if (!item || PyList_Append(list, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(list);
            SDL_free(ids);
            return NULL;
        }
        Py_DECREF(item);
    }
    SDL_free(ids);
    return list;
}

static int
haptic_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"instance_id", NULL};
    unsigned long instance_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "k:Haptic", kwlist, &instance_id)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    HapticObject *self = (HapticObject *)self_obj;
    SDL_Haptic *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenHaptic((SDL_HapticID)instance_id);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    self->haptic = handle;
    self->gen = gen;
    return 0;
}

static void
haptic_close_impl(HapticObject *self, ModuleState *st)
{
    SDL_Haptic *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->haptic && self->gen == st->generation) {
        handle = self->haptic;
    }
    self->haptic = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_CloseHaptic(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
haptic_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    haptic_close_impl((HapticObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
haptic_dealloc(PyObject *self_obj)
{
    HapticObject *self = (HapticObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->haptic) {
        haptic_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
haptic_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
haptic_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return haptic_close(self_obj, NULL);
}

static PyObject *
haptic_get_id(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_HapticID id = 0;
    PYSDL3_LOCK(st);
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        id = SDL_GetHapticID(h);
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)id);
}

static PyObject *
haptic_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    const char *name = NULL;
    PYSDL3_LOCK(st);
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        name = SDL_GetHapticName(h);
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(name ? name : "");
}

static PyObject *
haptic_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (haptic_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
haptic_rumble_init(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        ok = SDL_InitHapticRumble(h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
haptic_rumble_play(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"strength", "length_ms", NULL};
    float strength = 0.0f;
    unsigned long length_ms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "fk:rumble_play", kwlist, &strength, &length_ms)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        ok = SDL_PlayHapticRumble(h, strength, (Uint32)length_ms);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
haptic_rumble_stop(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        ok = SDL_StopHapticRumble(h);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
haptic_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_HapticID id = 0;
    const char *name = NULL;
    PYSDL3_LOCK(st);
    SDL_Haptic *h = haptic_state(self_obj, st, &errmsg);
    if (h) {
        id = SDL_GetHapticID(h);
        name = SDL_GetHapticName(h);
    }
    PYSDL3_UNLOCK(st);
    if (!h) {
        return PyUnicode_FromString("<Haptic (closed)>");
    }
    return PyUnicode_FromFormat("<Haptic id=%lu name='%s'>", (unsigned long)id, name ? name : "");
}

static PyGetSetDef haptic_getset[] = {
    {"id", haptic_get_id, NULL, "Haptic device instance ID.", NULL},
    {"name", haptic_get_name, NULL, "Haptic device human-readable name.", NULL},
    {"is_closed", haptic_get_is_closed, NULL, "True if the haptic handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef haptic_methods[] = {
    {"rumble_init", haptic_rumble_init, METH_NOARGS,
     "rumble_init() -> None\n\nInitialize the haptic device for simple rumble playback."},
    {"rumble_play", (PyCFunction)(void (*)(void))haptic_rumble_play, METH_VARARGS | METH_KEYWORDS,
     "rumble_play(strength, length_ms) -> None\n\nPlay a rumble effect."},
    {"rumble_stop", haptic_rumble_stop, METH_NOARGS,
     "rumble_stop() -> None\n\nStop the currently playing rumble effect."},
    {"close", haptic_close, METH_NOARGS, "close() -> None\n\nClose the haptic device handle."},
    {"__enter__", haptic_enter, METH_NOARGS, NULL},
    {"__exit__", haptic_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec Haptic_spec = {
    "sdl3.haptic.Haptic",
    sizeof(HapticObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Haptic(instance_id)\n\nOpen an SDL3 haptic device by instance ID."},
        {Py_tp_init, haptic_init},
        {Py_tp_dealloc, haptic_dealloc},
        {Py_tp_repr, haptic_repr},
        {Py_tp_getset, haptic_getset},
        {Py_tp_methods, haptic_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

static PyMethodDef haptic_module_methods[] = {
    {"haptic_get_ids", haptic_get_ids, METH_NOARGS,
     "haptic_get_ids() -> list[int]\n\nReturn connected haptic device instance IDs."},
    {NULL, NULL, 0, NULL}};

int
sdl_haptic_module(PyObject *m)
{
    PyObject *haptic_type = pysdl3_type_from_module(m, &Haptic_spec);
    if (!haptic_type) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, "Haptic", haptic_type);
    Py_DECREF(haptic_type);
    if (rc < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, haptic_module_methods) < 0) {
        return -1;
    }
    return 0;
}
