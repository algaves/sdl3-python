#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Joystick *joy;
    unsigned long gen;
} JoystickObject;

typedef struct {
    PyObject_HEAD
    SDL_Gamepad *pad;
    unsigned long gen;
} GamepadObject;

/* Live read-only sequence views over a Joystick/Gamepad's axes or buttons.
   Values are fetched from SDL on every len() and item access. */
typedef enum {
    VIEW_JOY_AXES,
    VIEW_JOY_BUTTONS,
    VIEW_PAD_AXES,
    VIEW_PAD_BUTTONS,
} ViewKind;

typedef struct {
    PyObject_HEAD
    PyObject *owner; /* strong reference to a Joystick or Gamepad object */
    ViewKind kind;
} DeviceSeqObject;

/* Must be called with st->lock held. */
static SDL_Joystick *
joystick_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    JoystickObject *self = (JoystickObject *)self_obj;
    if (self->gen != st->generation) {
        self->joy = NULL;
        self->gen = 0;
    }
    if (!self->joy) {
        *errmsg = "Joystick is closed";
        return NULL;
    }
    return self->joy;
}

/* Must be called with st->lock held. */
static SDL_Gamepad *
gamepad_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    GamepadObject *self = (GamepadObject *)self_obj;
    if (self->gen != st->generation) {
        self->pad = NULL;
        self->gen = 0;
    }
    if (!self->pad) {
        *errmsg = "Gamepad is closed";
        return NULL;
    }
    return self->pad;
}

/* The returned array is 0-terminated and owned by the caller (SDL_free). */
static PyObject *
build_id_list(SDL_JoystickID *ids)
{
    PyObject *list = PyList_New(0);
    if (!list) {
        SDL_free(ids);
        return NULL;
    }
    for (Py_ssize_t i = 0; ids[i] != 0; i++) {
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

PyDoc_STRVAR(get_joysticks_doc,
             "get_joysticks() -> list[int]\n\nReturn the instance IDs of connected joysticks.");

static PyObject *
get_joysticks(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_JoystickID *ids;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    ids = SDL_GetJoysticks(NULL);
    if (!ids) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ids) {
        return pysdl3_raise(st, errbuf);
    }
    return build_id_list(ids); /* array is ours; safe to read after unlocking */
}

PyDoc_STRVAR(get_gamepads_doc,
             "get_gamepads() -> list[int]\n\nReturn the instance IDs of connected gamepads.");

static PyObject *
get_gamepads(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_JoystickID *ids;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    ids = SDL_GetGamepads(NULL);
    if (!ids) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ids) {
        return pysdl3_raise(st, errbuf);
    }
    return build_id_list(ids);
}

static PyObject *
DeviceSeq_new_view(ModuleState *st, PyObject *owner, ViewKind kind)
{
    DeviceSeqObject *view = PyObject_New(DeviceSeqObject, (PyTypeObject *)st->t_device_sequence);
    if (!view) {
        return NULL;
    }
    view->owner = Py_NewRef(owner);
    view->kind = kind;
    return (PyObject *)view;
}

/* Must be called with st->lock held. Returns -1 with *errmsg (ValueError) or
   *sdl_failed (SdlError, captured into errbuf) on failure. */
static Py_ssize_t
device_seq_count(DeviceSeqObject *self, ModuleState *st, const char **errmsg, bool *sdl_failed,
                 char *errbuf, size_t errbuf_size)
{
    switch (self->kind) {
    case VIEW_JOY_AXES: {
        SDL_Joystick *joy = joystick_state(self->owner, st, errmsg);
        if (!joy) {
            return -1;
        }
        int n = SDL_GetNumJoystickAxes(joy);
        if (n < 0) {
            *sdl_failed = true;
            pysdl3_capture_error(errbuf, errbuf_size);
            return -1;
        }
        return n;
    }
    case VIEW_JOY_BUTTONS: {
        SDL_Joystick *joy = joystick_state(self->owner, st, errmsg);
        if (!joy) {
            return -1;
        }
        int n = SDL_GetNumJoystickButtons(joy);
        if (n < 0) {
            *sdl_failed = true;
            pysdl3_capture_error(errbuf, errbuf_size);
            return -1;
        }
        return n;
    }
    case VIEW_PAD_AXES:
        if (!gamepad_state(self->owner, st, errmsg)) {
            return -1;
        }
        return SDL_GAMEPAD_AXIS_COUNT;
    case VIEW_PAD_BUTTONS:
        if (!gamepad_state(self->owner, st, errmsg)) {
            return -1;
        }
        return SDL_GAMEPAD_BUTTON_COUNT;
    }
    *errmsg = "invalid device sequence kind";
    return -1;
}

static void
device_seq_raise(ModuleState *st, const char *errmsg, bool sdl_failed, const char *errbuf)
{
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
    } else if (sdl_failed) {
        pysdl3_raise(st, errbuf);
    }
}

static Py_ssize_t
DeviceSeq_length(PyObject *self_obj)
{
    DeviceSeqObject *self = (DeviceSeqObject *)self_obj;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    Py_ssize_t count = 0;
    PYSDL3_LOCK(st);
    count = device_seq_count(self, st, &errmsg, &sdl_failed, errbuf, sizeof errbuf);
    PYSDL3_UNLOCK(st);
    if (errmsg || sdl_failed) {
        device_seq_raise(st, errmsg, sdl_failed, errbuf);
        return -1;
    }
    return count;
}

static PyObject *
DeviceSeq_item(PyObject *self_obj, Py_ssize_t index)
{
    DeviceSeqObject *self = (DeviceSeqObject *)self_obj;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    long long value = 0;
    int is_bool = 0;
    bool ok = true;
    PYSDL3_LOCK(st);
    Py_ssize_t count = device_seq_count(self, st, &errmsg, &sdl_failed, errbuf, sizeof errbuf);
    if (count < 0) {
        ok = false;
    } else {
        if (index < 0) {
            index += count;
        }
        if (index < 0 || index >= count) {
            errmsg = "index out of range";
            ok = false;
        } else {
            switch (self->kind) {
            case VIEW_JOY_AXES:
                value = SDL_GetJoystickAxis(joystick_state(self->owner, st, &errmsg), (int)index);
                break;
            case VIEW_JOY_BUTTONS:
                value = SDL_GetJoystickButton(joystick_state(self->owner, st, &errmsg), (int)index);
                is_bool = 1;
                break;
            case VIEW_PAD_AXES:
                value = SDL_GetGamepadAxis(gamepad_state(self->owner, st, &errmsg),
                                           (SDL_GamepadAxis)index);
                break;
            case VIEW_PAD_BUTTONS:
                value = SDL_GetGamepadButton(gamepad_state(self->owner, st, &errmsg),
                                             (SDL_GamepadButton)index);
                is_bool = 1;
                break;
            }
            if (errmsg) {
                ok = false;
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        device_seq_raise(st, errmsg, sdl_failed, errbuf);
        return NULL;
    }
    if (is_bool) {
        return PyBool_FromLong(value);
    }
    return PyLong_FromLongLong(value);
}

static void
DeviceSeq_dealloc(PyObject *self_obj)
{
    Py_CLEAR(((DeviceSeqObject *)self_obj)->owner);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

static PyType_Slot DeviceSeq_slots[] = {
    {Py_tp_doc, (void *)"Read-only live view over a device's axis or button values (internal)."},
    {Py_tp_dealloc, DeviceSeq_dealloc},
    {Py_sq_length, DeviceSeq_length},
    {Py_sq_item, DeviceSeq_item},
    {0, NULL},
};

static PyType_Spec DeviceSeq_spec = {
    "sdl3._DeviceSequence", sizeof(DeviceSeqObject), 0, Py_TPFLAGS_DEFAULT, DeviceSeq_slots,
};

static PyObject *
Joystick_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

static int
Joystick_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"instance_id", NULL};
    unsigned int instance_id;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "I:Joystick", kwlist, &instance_id)) {
        return -1;
    }
    JoystickObject *self = (JoystickObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    if (self->joy && self->gen == st->generation) {
        SDL_CloseJoystick(self->joy);
    }
    self->joy = SDL_OpenJoystick((SDL_JoystickID)instance_id);
    if (!self->joy) {
        self->gen = 0;
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else {
        self->gen = st->generation;
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        PyErr_SetString(st->SdlError, errbuf);
    }
    return result;
}

static void
Joystick_close_locked(JoystickObject *self, ModuleState *st)
{
    if (self->joy && self->gen == st->generation) {
        SDL_CloseJoystick(self->joy);
    }
    self->joy = NULL;
    self->gen = 0;
}

static void
Joystick_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        Joystick_close_locked((JoystickObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Joystick_name_doc, "Joystick name (read-only).");

static PyObject *
Joystick_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[512];
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        const char *raw = SDL_GetJoystickName(joy);
        snprintf(name, sizeof name, "%s", raw ? raw : "");
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (sdl_failed) {
        return pysdl3_raise(st, errbuf);
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Joystick_num_axes_doc, "Number of axes (read-only).");

static PyObject *
Joystick_get_num_axes(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        int n = SDL_GetNumJoystickAxes(joy);
        if (n < 0) {
            sdl_failed = true;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            value = n;
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (sdl_failed) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Joystick_num_buttons_doc, "Number of buttons (read-only).");

static PyObject *
Joystick_get_num_buttons(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        int n = SDL_GetNumJoystickButtons(joy);
        if (n < 0) {
            sdl_failed = true;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            value = n;
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (sdl_failed) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Joystick_get_axis_doc,
             "get_axis(axis: int) -> int\n\nReturn the current value of an axis.");

static PyObject *
Joystick_get_axis(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"axis", NULL};
    int axis;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_axis", kwlist, &axis)) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        int count = SDL_GetNumJoystickAxes(joy);
        /* SDL only checks the upper bound, so a negative index would read out of bounds. */
        if (count < 0) {
            sdl_failed = true;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else if (axis < 0 || axis >= count) {
            errmsg = "axis out of range";
        } else {
            value = SDL_GetJoystickAxis(joy, axis);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (sdl_failed) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Joystick_get_button_doc,
             "get_button(button: int) -> bool\n\nReturn whether a button is pressed.");

static PyObject *
Joystick_get_button(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"button", NULL};
    int button;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_button", kwlist, &button)) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    bool sdl_failed = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        int count = SDL_GetNumJoystickButtons(joy);
        if (count < 0) {
            sdl_failed = true;
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else if (button < 0 || button >= count) {
            errmsg = "button out of range";
        } else {
            value = SDL_GetJoystickButton(joy, button);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (sdl_failed) {
        return pysdl3_raise(st, errbuf);
    }
    return PyBool_FromLong(value);
}

PyDoc_STRVAR(Joystick_close_doc, "close() -> None\n\nClose the joystick.");

static PyObject *
Joystick_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    Joystick_close_locked((JoystickObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Joystick_enter_doc,
             "__enter__() -> Joystick\n\nReturn self for use as a context manager.");

static PyObject *
Joystick_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!joy) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Joystick_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the joystick on context exit.");

static PyObject *
Joystick_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Joystick_close(self_obj, NULL);
}

PyDoc_STRVAR(Joystick_axes_doc, "Live read-only sequence of current axis values.");

static PyObject *
Joystick_get_axes(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!joy) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return DeviceSeq_new_view(st, self_obj, VIEW_JOY_AXES);
}

PyDoc_STRVAR(Joystick_buttons_doc, "Live read-only sequence of button press states.");

static PyObject *
Joystick_get_buttons(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!joy) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return DeviceSeq_new_view(st, self_obj, VIEW_JOY_BUTTONS);
}

static PyMethodDef Joystick_methods[] = {
    {"get_axis", (PyCFunction)(void (*)(void))Joystick_get_axis, METH_VARARGS | METH_KEYWORDS,
     Joystick_get_axis_doc},
    {"get_button", (PyCFunction)(void (*)(void))Joystick_get_button, METH_VARARGS | METH_KEYWORDS,
     Joystick_get_button_doc},
    {"close", Joystick_close, METH_NOARGS, Joystick_close_doc},
    {"__enter__", Joystick_enter, METH_NOARGS, Joystick_enter_doc},
    {"__exit__", Joystick_exit, METH_VARARGS, Joystick_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Joystick_getset[] = {
    {"name", Joystick_get_name, NULL, Joystick_name_doc, NULL},
    {"num_axes", Joystick_get_num_axes, NULL, Joystick_num_axes_doc, NULL},
    {"num_buttons", Joystick_get_num_buttons, NULL, Joystick_num_buttons_doc, NULL},
    {"axes", Joystick_get_axes, NULL, Joystick_axes_doc, NULL},
    {"buttons", Joystick_get_buttons, NULL, Joystick_buttons_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot Joystick_slots[] = {
    {Py_tp_doc, (void *)"Joystick(instance_id: int)\n\n"
                        "An SDL3 joystick. Supports the context manager protocol, which closes the "
                        "joystick on exit."},
    {Py_tp_new, Joystick_new},
    {Py_tp_init, Joystick_init},
    {Py_tp_dealloc, Joystick_dealloc},
    {Py_tp_methods, Joystick_methods},
    {Py_tp_getset, Joystick_getset},
    {0, NULL},
};

static PyType_Spec Joystick_spec = {
    "sdl3.Joystick", sizeof(JoystickObject), 0, Py_TPFLAGS_DEFAULT, Joystick_slots,
};

static PyObject *
Gamepad_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

static int
Gamepad_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"instance_id", NULL};
    unsigned int instance_id;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "I:Gamepad", kwlist, &instance_id)) {
        return -1;
    }
    GamepadObject *self = (GamepadObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    if (self->pad && self->gen == st->generation) {
        SDL_CloseGamepad(self->pad);
    }
    self->pad = SDL_OpenGamepad((SDL_JoystickID)instance_id);
    if (!self->pad) {
        self->gen = 0;
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else {
        self->gen = st->generation;
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        PyErr_SetString(st->SdlError, errbuf);
    }
    return result;
}

static void
Gamepad_close_locked(GamepadObject *self, ModuleState *st)
{
    if (self->pad && self->gen == st->generation) {
        SDL_CloseGamepad(self->pad);
    }
    self->pad = NULL;
    self->gen = 0;
}

static void
Gamepad_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        Gamepad_close_locked((GamepadObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Gamepad_name_doc, "Gamepad name (read-only).");

static PyObject *
Gamepad_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[512];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    if (pad) {
        const char *raw = SDL_GetGamepadName(pad);
        snprintf(name, sizeof name, "%s", raw ? raw : "");
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Gamepad_get_axis_doc,
             "get_axis(axis: int) -> int\n\nReturn the current value of a gamepad axis.");

static PyObject *
Gamepad_get_axis(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"axis", NULL};
    int axis;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_axis", kwlist, &axis)) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    if (pad) {
        if (axis < 0 || axis >= SDL_GAMEPAD_AXIS_COUNT) {
            errmsg = "axis out of range";
        } else {
            value = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)axis);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Gamepad_get_button_doc,
             "get_button(button: int) -> bool\n\nReturn whether a gamepad button is pressed.");

static PyObject *
Gamepad_get_button(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"button", NULL};
    int button;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_button", kwlist, &button)) {
        return NULL;
    }
    long value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    if (pad) {
        if (button < 0 || button >= SDL_GAMEPAD_BUTTON_COUNT) {
            errmsg = "button out of range";
        } else {
            value = SDL_GetGamepadButton(pad, (SDL_GamepadButton)button);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(value);
}

PyDoc_STRVAR(Gamepad_close_doc, "close() -> None\n\nClose the gamepad.");

static PyObject *
Gamepad_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    Gamepad_close_locked((GamepadObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Gamepad_enter_doc,
             "__enter__() -> Gamepad\n\nReturn self for use as a context manager.");

static PyObject *
Gamepad_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!pad) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Gamepad_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the gamepad on context exit.");

static PyObject *
Gamepad_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Gamepad_close(self_obj, NULL);
}

PyDoc_STRVAR(Gamepad_axes_doc, "Live read-only sequence of current axis values.");

static PyObject *
Gamepad_get_axes(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!pad) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return DeviceSeq_new_view(st, self_obj, VIEW_PAD_AXES);
}

PyDoc_STRVAR(Gamepad_buttons_doc, "Live read-only sequence of button press states.");

static PyObject *
Gamepad_get_buttons(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!pad) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return DeviceSeq_new_view(st, self_obj, VIEW_PAD_BUTTONS);
}

static PyMethodDef Gamepad_methods[] = {
    {"get_axis", (PyCFunction)(void (*)(void))Gamepad_get_axis, METH_VARARGS | METH_KEYWORDS,
     Gamepad_get_axis_doc},
    {"get_button", (PyCFunction)(void (*)(void))Gamepad_get_button, METH_VARARGS | METH_KEYWORDS,
     Gamepad_get_button_doc},
    {"close", Gamepad_close, METH_NOARGS, Gamepad_close_doc},
    {"__enter__", Gamepad_enter, METH_NOARGS, Gamepad_enter_doc},
    {"__exit__", Gamepad_exit, METH_VARARGS, Gamepad_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Gamepad_getset[] = {
    {"name", Gamepad_get_name, NULL, Gamepad_name_doc, NULL},
    {"axes", Gamepad_get_axes, NULL, Gamepad_axes_doc, NULL},
    {"buttons", Gamepad_get_buttons, NULL, Gamepad_buttons_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot Gamepad_slots[] = {
    {Py_tp_doc, (void *)"Gamepad(instance_id: int)\n\n"
                        "An SDL3 gamepad. Supports the context manager protocol, which closes the "
                        "gamepad on exit."},
    {Py_tp_new, Gamepad_new},
    {Py_tp_init, Gamepad_init},
    {Py_tp_dealloc, Gamepad_dealloc},
    {Py_tp_methods, Gamepad_methods},
    {Py_tp_getset, Gamepad_getset},
    {0, NULL},
};

static PyType_Spec Gamepad_spec = {
    "sdl3.Gamepad", sizeof(GamepadObject), 0, Py_TPFLAGS_DEFAULT, Gamepad_slots,
};

static PyMethodDef joystick_methods[] = {
    {"get_joysticks", get_joysticks, METH_NOARGS, get_joysticks_doc},
    {"get_gamepads", get_gamepads, METH_NOARGS, get_gamepads_doc},
    {NULL, NULL, 0, NULL}};

int
sdl_joystick_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_device_sequence = pysdl3_type_from_module(m, &DeviceSeq_spec);
    if (!st->t_device_sequence) {
        return -1;
    }
    st->t_joystick = pysdl3_type_from_module(m, &Joystick_spec);
    if (!st->t_joystick) {
        return -1;
    }
    st->t_gamepad = pysdl3_type_from_module(m, &Gamepad_spec);
    if (!st->t_gamepad) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Joystick", st->t_joystick) < 0) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Gamepad", st->t_gamepad) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, joystick_methods) < 0) {
        return -1;
    }
    return 0;
}
