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

/* Must be called with st->lock held. Joystick-level handle behind a Joystick or
   a Gamepad; returns NULL with *errmsg set when the object is closed. */
static SDL_Joystick *
device_joystick(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    if (Py_TYPE(self_obj) == (PyTypeObject *)st->t_gamepad) {
        SDL_Gamepad *pad = gamepad_state(self_obj, st, errmsg);
        SDL_Joystick *joy = pad ? SDL_GetGamepadJoystick(pad) : NULL;
        /* quit_subsystem() closes the SDL handle without bumping the generation. */
        if (pad && !joy) {
            *errmsg = "Gamepad is closed";
        }
        return joy;
    }
    return joystick_state(self_obj, st, errmsg);
}

/* Build sdl3.guid.GUID from 16 raw bytes. Call without the lock. */
static PyObject *
build_guid(const SDL_GUID *guid)
{
    PyObject *module = PyImport_ImportModule("sdl3.guid");
    if (!module) {
        return NULL;
    }
    PyObject *result = PyObject_CallMethod(module, "GUID", "y#", (const char *)guid->data,
                                           (Py_ssize_t)sizeof guid->data);
    Py_DECREF(module);
    return result;
}

PyDoc_STRVAR(Device_guid_doc, "Stable device GUID as an :class:`sdl3.guid.GUID` (read-only).");

static PyObject *
Device_get_guid(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_GUID guid = {{0}};
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        guid = SDL_GetJoystickGUID(joy);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return build_guid(&guid);
}

PyDoc_STRVAR(Device_vendor_doc, "USB vendor ID, or 0 if unavailable (read-only).");
PyDoc_STRVAR(Device_product_doc, "USB product ID, or 0 if unavailable (read-only).");

/* closure is NULL for the vendor ID and non-NULL for the product ID. */
static PyObject *
Device_get_usb_id(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    Uint16 value = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        value = closure ? SDL_GetJoystickProduct(joy) : SDL_GetJoystickVendor(joy);
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Device_power_info_doc,
             "Battery state as an :class:`sdl3.system.PowerInfo` (read-only).\n\n"
             "``seconds_left`` is always -1 (SDL does not report it for devices) and\n"
             "``percent`` is -1 when unknown.");

static PyObject *
Device_get_power_info(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_PowerState state = SDL_POWERSTATE_UNKNOWN;
    int percent = -1;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        state = SDL_GetJoystickPowerInfo(joy, &percent);
        if (state == SDL_POWERSTATE_ERROR) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (state == SDL_POWERSTATE_ERROR) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *module = PyImport_ImportModule("sdl3.system");
    if (!module) {
        return NULL;
    }
    PyObject *result = NULL;
    PyObject *power_state = PyObject_CallMethod(module, "PowerState", "i", (int)state);
    if (power_state) {
        result = PyObject_CallMethod(module, "PowerInfo", "Oii", power_state, -1, percent);
        Py_DECREF(power_state);
    }
    Py_DECREF(module);
    return result;
}

PyDoc_STRVAR(Device_connection_state_doc,
             "One of the ``JOYSTICK_CONNECTION_*`` constants (read-only).");

static PyObject *
Device_get_connection_state(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_JoystickConnectionState state = SDL_JOYSTICK_CONNECTION_UNKNOWN;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        state = SDL_GetJoystickConnectionState(joy);
        if (state == SDL_JOYSTICK_CONNECTION_INVALID) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (state == SDL_JOYSTICK_CONNECTION_INVALID) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(state);
}

/* Shared by rumble() and rumble_triggers(). */
static PyObject *
device_rumble(PyObject *self_obj, long long first, long long second, long long duration_ms,
              bool triggers)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    if (first < 0 || first > SDL_MAX_UINT16 || second < 0 || second > SDL_MAX_UINT16) {
        PyErr_SetString(PyExc_ValueError, "rumble intensity must be in 0..65535");
        return NULL;
    }
    if (duration_ms < 0 || duration_ms > (long long)SDL_MAX_UINT32) {
        PyErr_SetString(PyExc_ValueError, "duration_ms must be in 0..4294967295");
        return NULL;
    }
    bool ok = false;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        ok = triggers ? SDL_RumbleJoystickTriggers(joy, (Uint16)first, (Uint16)second,
                                                   (Uint32)duration_ms)
                      : SDL_RumbleJoystick(joy, (Uint16)first, (Uint16)second, (Uint32)duration_ms);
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

PyDoc_STRVAR(Device_rumble_doc,
             "rumble(low_frequency: int, high_frequency: int, duration_ms: int) -> None\n\n"
             "Run the rumble motors (intensities 0..65535). A new call replaces the previous\n"
             "effect; zero intensities stop it. Raises SdlError if rumble is unsupported.");

static PyObject *
Device_rumble(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"low_frequency", "high_frequency", "duration_ms", NULL};
    long long low;
    long long high;
    long long duration_ms;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "LLL:rumble", kwlist, &low, &high, &duration_ms)) {
        return NULL;
    }
    return device_rumble(self_obj, low, high, duration_ms, false);
}

PyDoc_STRVAR(Device_rumble_triggers_doc,
             "rumble_triggers(left: int, right: int, duration_ms: int) -> None\n\n"
             "Run the trigger motors (intensities 0..65535). Raises SdlError if unsupported.");

static PyObject *
Device_rumble_triggers(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"left", "right", "duration_ms", NULL};
    long long left;
    long long right;
    long long duration_ms;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "LLL:rumble_triggers", kwlist, &left, &right,
                                     &duration_ms)) {
        return NULL;
    }
    return device_rumble(self_obj, left, right, duration_ms, true);
}

PyDoc_STRVAR(Device_set_led_doc,
             "set_led(red: int, green: int, blue: int) -> None\n\n"
             "Set the LED color (components 0..255). Raises SdlError if there is no LED.");

static PyObject *
Device_set_led(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"red", "green", "blue", NULL};
    int red;
    int green;
    int blue;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "iii:set_led", kwlist, &red, &green, &blue)) {
        return NULL;
    }
    if (red < 0 || red > 255 || green < 0 || green > 255 || blue < 0 || blue > 255) {
        PyErr_SetString(PyExc_ValueError, "LED components must be in 0..255");
        return NULL;
    }
    bool ok = false;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = device_joystick(self_obj, st, &errmsg);
    if (joy) {
        ok = SDL_SetJoystickLED(joy, (Uint8)red, (Uint8)green, (Uint8)blue);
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    SDL_ClearError();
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
        pysdl3_raise(st, errbuf);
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    SDL_ClearError();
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
    SDL_ClearError();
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

PyDoc_STRVAR(Joystick_num_hats_doc, "Number of POV hats (read-only).");
PyDoc_STRVAR(Joystick_num_balls_doc, "Number of trackballs (read-only).");

/* closure is NULL for hats and non-NULL for balls. */
static PyObject *
Joystick_get_num_hats_or_balls(PyObject *self_obj, void *closure)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int value = 0;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        value = closure ? SDL_GetNumJoystickBalls(joy) : SDL_GetNumJoystickHats(joy);
        if (value < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (value < 0) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Joystick_get_hat_doc,
             "get_hat(hat: int) -> int\n\nReturn the position of a hat as a ``HAT_*`` value.");

static PyObject *
Joystick_get_hat(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"hat", NULL};
    int hat;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_hat", kwlist, &hat)) {
        return NULL;
    }
    Uint8 value = SDL_HAT_CENTERED;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        /* SDL only checks the upper bound, so a negative index would read out of bounds. */
        if (hat < 0 || hat >= SDL_GetNumJoystickHats(joy)) {
            errmsg = "hat out of range";
        } else {
            value = SDL_GetJoystickHat(joy, hat);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(value);
}

PyDoc_STRVAR(Joystick_get_ball_doc,
             "get_ball(ball: int) -> tuple[int, int]\n\n"
             "Return the (dx, dy) trackball motion since the previous call, and reset it.");

static PyObject *
Joystick_get_ball(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"ball", NULL};
    int ball;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_ball", kwlist, &ball)) {
        return NULL;
    }
    int dx = 0;
    int dy = 0;
    bool ok = false;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Joystick *joy = joystick_state(self_obj, st, &errmsg);
    if (joy) {
        if (ball < 0 || ball >= SDL_GetNumJoystickBalls(joy)) {
            errmsg = "ball out of range";
        } else {
            ok = SDL_GetJoystickBall(joy, ball, &dx, &dy);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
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
    return Py_BuildValue("(ii)", dx, dy);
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
    {"get_hat", (PyCFunction)(void (*)(void))Joystick_get_hat, METH_VARARGS | METH_KEYWORDS,
     Joystick_get_hat_doc},
    {"get_ball", (PyCFunction)(void (*)(void))Joystick_get_ball, METH_VARARGS | METH_KEYWORDS,
     Joystick_get_ball_doc},
    {"rumble", (PyCFunction)(void (*)(void))Device_rumble, METH_VARARGS | METH_KEYWORDS,
     Device_rumble_doc},
    {"rumble_triggers", (PyCFunction)(void (*)(void))Device_rumble_triggers,
     METH_VARARGS | METH_KEYWORDS, Device_rumble_triggers_doc},
    {"set_led", (PyCFunction)(void (*)(void))Device_set_led, METH_VARARGS | METH_KEYWORDS,
     Device_set_led_doc},
    {"close", Joystick_close, METH_NOARGS, Joystick_close_doc},
    {"__enter__", Joystick_enter, METH_NOARGS, Joystick_enter_doc},
    {"__exit__", Joystick_exit, METH_VARARGS, Joystick_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Joystick_getset[] = {
    {"name", Joystick_get_name, NULL, Joystick_name_doc, NULL},
    {"num_axes", Joystick_get_num_axes, NULL, Joystick_num_axes_doc, NULL},
    {"num_buttons", Joystick_get_num_buttons, NULL, Joystick_num_buttons_doc, NULL},
    {"num_hats", Joystick_get_num_hats_or_balls, NULL, Joystick_num_hats_doc, NULL},
    {"num_balls", Joystick_get_num_hats_or_balls, NULL, Joystick_num_balls_doc, (void *)1},
    {"guid", Device_get_guid, NULL, Device_guid_doc, NULL},
    {"vendor", Device_get_usb_id, NULL, Device_vendor_doc, NULL},
    {"product", Device_get_usb_id, NULL, Device_product_doc, (void *)1},
    {"power_info", Device_get_power_info, NULL, Device_power_info_doc, NULL},
    {"connection_state", Device_get_connection_state, NULL, Device_connection_state_doc, NULL},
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
    SDL_ClearError();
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
        pysdl3_raise(st, errbuf);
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

PyDoc_STRVAR(Gamepad_mapping_doc, "Mapping string in use by this gamepad (read-only).");

static PyObject *
Gamepad_get_mapping(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char *mapping = NULL;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Gamepad *pad = gamepad_state(self_obj, st, &errmsg);
    if (pad) {
        mapping = SDL_GetGamepadMapping(pad);
        if (!mapping) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!mapping) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyUnicode_FromString(mapping);
    SDL_free(mapping);
    return result;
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
    {"rumble", (PyCFunction)(void (*)(void))Device_rumble, METH_VARARGS | METH_KEYWORDS,
     Device_rumble_doc},
    {"rumble_triggers", (PyCFunction)(void (*)(void))Device_rumble_triggers,
     METH_VARARGS | METH_KEYWORDS, Device_rumble_triggers_doc},
    {"set_led", (PyCFunction)(void (*)(void))Device_set_led, METH_VARARGS | METH_KEYWORDS,
     Device_set_led_doc},
    {"close", Gamepad_close, METH_NOARGS, Gamepad_close_doc},
    {"__enter__", Gamepad_enter, METH_NOARGS, Gamepad_enter_doc},
    {"__exit__", Gamepad_exit, METH_VARARGS, Gamepad_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Gamepad_getset[] = {
    {"name", Gamepad_get_name, NULL, Gamepad_name_doc, NULL},
    {"guid", Device_get_guid, NULL, Device_guid_doc, NULL},
    {"vendor", Device_get_usb_id, NULL, Device_vendor_doc, NULL},
    {"product", Device_get_usb_id, NULL, Device_product_doc, (void *)1},
    {"power_info", Device_get_power_info, NULL, Device_power_info_doc, NULL},
    {"connection_state", Device_get_connection_state, NULL, Device_connection_state_doc, NULL},
    {"mapping", Gamepad_get_mapping, NULL, Gamepad_mapping_doc, NULL},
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

PyDoc_STRVAR(add_gamepad_mapping_doc,
             "add_gamepad_mapping(mapping: str) -> bool\n\n"
             "Add or update a gamepad mapping string. Return True if it was new and False if\n"
             "it updated an existing mapping.");

static PyObject *
add_gamepad_mapping(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"mapping", NULL};
    const char *mapping;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:add_gamepad_mapping", kwlist, &mapping)) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    int result = SDL_AddGamepadMapping(mapping);
    if (result < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        return pysdl3_raise(st, errbuf);
    }
    return PyBool_FromLong(result);
}

PyDoc_STRVAR(add_gamepad_mappings_from_file_doc,
             "add_gamepad_mappings_from_file(path) -> int\n\n"
             "Load mappings from a gamecontrollerdb.txt style file and return how many new\n"
             "ones were added. Lines without a matching ``platform:`` field are skipped.");

static PyObject *
add_gamepad_mappings_from_file(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"path", NULL};
    PyObject *path_bytes = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:add_gamepad_mappings_from_file", kwlist,
                                     PyUnicode_FSConverter, &path_bytes)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    int result = SDL_AddGamepadMappingsFromFile(path);
    if (result < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
    if (result < 0) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(result);
}

/* Copy the 16 bytes of an sdl3.guid.GUID into out; returns -1 with an exception set. */
static int
parse_guid(PyObject *obj, SDL_GUID *out)
{
    PyObject *module = PyImport_ImportModule("sdl3.guid");
    if (!module) {
        return -1;
    }
    PyObject *cls = PyObject_GetAttrString(module, "GUID");
    Py_DECREF(module);
    if (!cls) {
        return -1;
    }
    int is_guid = PyObject_IsInstance(obj, cls);
    Py_DECREF(cls);
    if (is_guid <= 0) {
        if (is_guid == 0) {
            PyErr_SetString(PyExc_TypeError, "guid must be an sdl3.guid.GUID");
        }
        return -1;
    }
    PyObject *data = PyObject_CallMethod(obj, "to_bytes", NULL);
    if (!data) {
        return -1;
    }
    char *buf;
    Py_ssize_t len;
    if (PyBytes_AsStringAndSize(data, &buf, &len) < 0 || len != (Py_ssize_t)sizeof out->data) {
        Py_DECREF(data);
        if (!PyErr_Occurred()) {
            PyErr_SetString(PyExc_ValueError, "GUID data must be exactly 16 bytes");
        }
        return -1;
    }
    SDL_memcpy(out->data, buf, sizeof out->data);
    Py_DECREF(data);
    return 0;
}

PyDoc_STRVAR(get_gamepad_mapping_doc,
             "get_gamepad_mapping(guid: sdl3.guid.GUID) -> str | None\n\n"
             "Return the mapping string registered for a GUID, or None if there is none.");

static PyObject *
get_gamepad_mapping(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"guid", NULL};
    PyObject *guid_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:get_gamepad_mapping", kwlist, &guid_obj)) {
        return NULL;
    }
    SDL_GUID guid;
    if (parse_guid(guid_obj, &guid) < 0) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    char *mapping = SDL_GetGamepadMappingForGUID(guid);
    PYSDL3_UNLOCK(st);
    if (!mapping) {
        Py_RETURN_NONE;
    }
    PyObject *result = PyUnicode_FromString(mapping);
    SDL_free(mapping);
    return result;
}

static PyMethodDef joystick_methods[] = {
    {"get_joysticks", get_joysticks, METH_NOARGS, get_joysticks_doc},
    {"get_gamepads", get_gamepads, METH_NOARGS, get_gamepads_doc},
    {"add_gamepad_mapping", (PyCFunction)(void (*)(void))add_gamepad_mapping,
     METH_VARARGS | METH_KEYWORDS, add_gamepad_mapping_doc},
    {"add_gamepad_mappings_from_file", (PyCFunction)(void (*)(void))add_gamepad_mappings_from_file,
     METH_VARARGS | METH_KEYWORDS, add_gamepad_mappings_from_file_doc},
    {"get_gamepad_mapping", (PyCFunction)(void (*)(void))get_gamepad_mapping,
     METH_VARARGS | METH_KEYWORDS, get_gamepad_mapping_doc},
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
    if (PyModule_AddIntConstant(m, "HAT_CENTERED", SDL_HAT_CENTERED) < 0 ||
        PyModule_AddIntConstant(m, "HAT_UP", SDL_HAT_UP) < 0 ||
        PyModule_AddIntConstant(m, "HAT_RIGHT", SDL_HAT_RIGHT) < 0 ||
        PyModule_AddIntConstant(m, "HAT_DOWN", SDL_HAT_DOWN) < 0 ||
        PyModule_AddIntConstant(m, "HAT_LEFT", SDL_HAT_LEFT) < 0 ||
        PyModule_AddIntConstant(m, "HAT_RIGHTUP", SDL_HAT_RIGHTUP) < 0 ||
        PyModule_AddIntConstant(m, "HAT_RIGHTDOWN", SDL_HAT_RIGHTDOWN) < 0 ||
        PyModule_AddIntConstant(m, "HAT_LEFTUP", SDL_HAT_LEFTUP) < 0 ||
        PyModule_AddIntConstant(m, "HAT_LEFTDOWN", SDL_HAT_LEFTDOWN) < 0 ||
        PyModule_AddIntConstant(m, "JOYSTICK_CONNECTION_UNKNOWN", SDL_JOYSTICK_CONNECTION_UNKNOWN) <
            0 ||
        PyModule_AddIntConstant(m, "JOYSTICK_CONNECTION_WIRED", SDL_JOYSTICK_CONNECTION_WIRED) <
            0 ||
        PyModule_AddIntConstant(m, "JOYSTICK_CONNECTION_WIRELESS",
                                SDL_JOYSTICK_CONNECTION_WIRELESS) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, joystick_methods) < 0) {
        return -1;
    }
    return 0;
}
