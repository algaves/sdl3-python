#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Event event;
} SdlEventObject;

static int
is_window_event(Uint32 t)
{
    return t >= SDL_EVENT_WINDOW_FIRST && t <= SDL_EVENT_WINDOW_LAST;
}

static int
is_key_event(Uint32 t)
{
    return t == SDL_EVENT_KEY_DOWN || t == SDL_EVENT_KEY_UP;
}

static int
is_motion_event(Uint32 t)
{
    return t == SDL_EVENT_MOUSE_MOTION;
}

static int
is_button_event(Uint32 t)
{
    return t == SDL_EVENT_MOUSE_BUTTON_DOWN || t == SDL_EVENT_MOUSE_BUTTON_UP;
}

static int
is_jaxis_event(Uint32 t)
{
    return t == SDL_EVENT_JOYSTICK_AXIS_MOTION;
}

static int
is_jbutton_event(Uint32 t)
{
    return t == SDL_EVENT_JOYSTICK_BUTTON_DOWN ||
           t == SDL_EVENT_JOYSTICK_BUTTON_UP;
}

static int
is_jdevice_event(Uint32 t)
{
    return t == SDL_EVENT_JOYSTICK_ADDED || t == SDL_EVENT_JOYSTICK_REMOVED;
}

static int
is_gdevice_event(Uint32 t)
{
    return t == SDL_EVENT_GAMEPAD_ADDED || t == SDL_EVENT_GAMEPAD_REMOVED;
}

static long long
event_window_id(const SDL_Event *ev)
{
    Uint32 t = ev->type;
    if (is_window_event(t)) return ev->window.windowID;
    if (is_key_event(t)) return ev->key.windowID;
    if (is_motion_event(t)) return ev->motion.windowID;
    if (is_button_event(t)) return ev->button.windowID;
    return 0;
}

static long long
event_key(const SDL_Event *ev)
{
    return is_key_event(ev->type) ? ev->key.key : 0;
}

static long long
event_scancode(const SDL_Event *ev)
{
    return is_key_event(ev->type) ? ev->key.scancode : 0;
}

static long long
event_mod(const SDL_Event *ev)
{
    return is_key_event(ev->type) ? ev->key.mod : 0;
}

static long long
event_x(const SDL_Event *ev)
{
    if (is_motion_event(ev->type)) return (long long)ev->motion.x;
    if (is_button_event(ev->type)) return (long long)ev->button.x;
    return 0;
}

static long long
event_y(const SDL_Event *ev)
{
    if (is_motion_event(ev->type)) return (long long)ev->motion.y;
    if (is_button_event(ev->type)) return (long long)ev->button.y;
    return 0;
}

static long long
event_button(const SDL_Event *ev)
{
    if (is_button_event(ev->type)) return ev->button.button;
    if (is_jbutton_event(ev->type)) return ev->jbutton.button;
    return 0;
}

static long long
event_clicks(const SDL_Event *ev)
{
    return is_button_event(ev->type) ? ev->button.clicks : 0;
}

static long long
event_which(const SDL_Event *ev)
{
    Uint32 t = ev->type;
    if (is_motion_event(t)) return ev->motion.which;
    if (is_button_event(t)) return ev->button.which;
    if (is_jaxis_event(t)) return ev->jaxis.which;
    if (is_jbutton_event(t)) return ev->jbutton.which;
    if (is_jdevice_event(t)) return ev->jdevice.which;
    if (is_gdevice_event(t)) return ev->gdevice.which;
    return 0;
}

static long long
event_axis(const SDL_Event *ev)
{
    return is_jaxis_event(ev->type) ? ev->jaxis.axis : 0;
}

static long long
event_value(const SDL_Event *ev)
{
    return is_jaxis_event(ev->type) ? ev->jaxis.value : 0;
}

static long long
event_state(const SDL_Event *ev)
{
    if (is_motion_event(ev->type)) return ev->motion.state;
    if (is_jbutton_event(ev->type)) return ev->jbutton.down;
    return 0;
}

#define EVENT_GETTER(NAME, EXPR)                                             \
    static PyObject *                                                        \
    event_get_##NAME(PyObject *self, void *Py_UNUSED(closure))                          \
    {                                                                        \
        const SDL_Event *ev = &((SdlEventObject *)self)->event;              \
        return PyLong_FromLongLong((long long)(EXPR));                       \
    }

EVENT_GETTER(type, ev->type)
EVENT_GETTER(window_id, event_window_id(ev))
EVENT_GETTER(key, event_key(ev))
EVENT_GETTER(scancode, event_scancode(ev))
EVENT_GETTER(mod, event_mod(ev))
EVENT_GETTER(x, event_x(ev))
EVENT_GETTER(y, event_y(ev))
EVENT_GETTER(button, event_button(ev))
EVENT_GETTER(clicks, event_clicks(ev))
EVENT_GETTER(which, event_which(ev))
EVENT_GETTER(axis, event_axis(ev))
EVENT_GETTER(value, event_value(ev))
EVENT_GETTER(state, event_state(ev))

static PyObject *
event_get_timestamp(PyObject *self, void *Py_UNUSED(closure))
{
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    return PyLong_FromUnsignedLongLong((unsigned long long)ev->common.timestamp);
}

#undef EVENT_GETTER

static PyGetSetDef event_getset[] = {
    {"type", event_get_type, NULL, "SDL event type.", NULL},
    {"timestamp", event_get_timestamp, NULL, "Event timestamp in nanoseconds.", NULL},
    {"window_id", event_get_window_id, NULL, "ID of the associated window, or 0.", NULL},
    {"key", event_get_key, NULL, "Virtual key code for keyboard events, or 0.", NULL},
    {"scancode", event_get_scancode, NULL, "Physical scancode for keyboard events, or 0.", NULL},
    {"mod", event_get_mod, NULL, "Key modifiers for keyboard events, or 0.", NULL},
    {"x", event_get_x, NULL, "Mouse X coordinate, or 0.", NULL},
    {"y", event_get_y, NULL, "Mouse Y coordinate, or 0.", NULL},
    {"button", event_get_button, NULL, "Mouse or joystick button index, or 0.", NULL},
    {"clicks", event_get_clicks, NULL, "Mouse click count, or 0.", NULL},
    {"which", event_get_which, NULL, "Device instance ID, or 0.", NULL},
    {"axis", event_get_axis, NULL, "Joystick axis index, or 0.", NULL},
    {"value", event_get_value, NULL, "Joystick axis value, or 0.", NULL},
    {"state", event_get_state, NULL, "Mouse button state or joystick button press state, or 0.", NULL},
    {NULL, NULL, NULL, NULL, NULL}
};

static PyTypeObject EventType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.Event",
    .tp_basicsize = sizeof(SdlEventObject),
    .tp_doc = "Event()\n\nAn immutable snapshot of an SDL_Event.",
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_getset = event_getset,
    .tp_new = PyType_GenericNew,
};

static PyObject *
event_from_sdl(const SDL_Event *ev)
{
    SdlEventObject *obj = PyObject_New(SdlEventObject, &EventType);
    if (obj == NULL) {
        return NULL;
    }
    obj->event = *ev;
    return (PyObject *)obj;
}

static PyObject *
sdl_py_pump_events(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    SDL_PumpEvents();
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_poll_event(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    SDL_Event ev;
    if (!SDL_PollEvent(&ev)) {
        Py_RETURN_NONE;
    }
    return event_from_sdl(&ev);
}

static PyObject *
sdl_py_wait_event(PyObject *Py_UNUSED(self), PyObject *args)
{
    Sint32 timeout_ms;
    SDL_Event ev;
    if (!PyArg_ParseTuple(args, "i:wait_event", &timeout_ms)) {
        return NULL;
    }
    if (!SDL_WaitEventTimeout(&ev, timeout_ms)) {
        Py_RETURN_NONE;
    }
    return event_from_sdl(&ev);
}

static PyMethodDef events_methods[] = {
    {"pump_events", sdl_py_pump_events, METH_NOARGS,
     "pump_events() -> None\n\nPoll the OS for pending events and place them on the SDL event queue."},
    {"poll_event", sdl_py_poll_event, METH_NOARGS,
     "poll_event() -> Event | None\n\nReturn the next event from the queue, or None if none is pending."},
    {"wait_event", sdl_py_wait_event, METH_VARARGS,
     "wait_event(timeout_ms) -> Event | None\n\nWait up to timeout_ms milliseconds for an event (negative waits forever)."},
    {NULL, NULL, 0, NULL}
};

int
sdl_events_module(PyObject *m)
{
    if (PyType_Ready(&EventType) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, events_methods) < 0) {
        return -1;
    }
    Py_INCREF(&EventType);
    if (PyModule_AddObject(m, "Event", (PyObject *)&EventType) < 0) {
        Py_DECREF(&EventType);
        return -1;
    }

    if (PyModule_AddIntConstant(m, "EVENT_QUIT", SDL_EVENT_QUIT) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_KEY_DOWN", SDL_EVENT_KEY_DOWN) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_KEY_UP", SDL_EVENT_KEY_UP) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_MOUSE_MOTION", SDL_EVENT_MOUSE_MOTION) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_MOUSE_BUTTON_DOWN", SDL_EVENT_MOUSE_BUTTON_DOWN) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_MOUSE_BUTTON_UP", SDL_EVENT_MOUSE_BUTTON_UP) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_JOYSTICK_ADDED", SDL_EVENT_JOYSTICK_ADDED) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_JOYSTICK_REMOVED", SDL_EVENT_JOYSTICK_REMOVED) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_GAMEPAD_ADDED", SDL_EVENT_GAMEPAD_ADDED) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_GAMEPAD_REMOVED", SDL_EVENT_GAMEPAD_REMOVED) < 0) {
        return -1;
    }
    return 0;
}
