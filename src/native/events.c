#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Event event;
} SdlEventObject;

/* Internal iterator type: drains the SDL event queue one event per __next__. */
typedef struct {
    PyObject_HEAD
} EventIteratorObject;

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
    return t == SDL_EVENT_JOYSTICK_BUTTON_DOWN || t == SDL_EVENT_JOYSTICK_BUTTON_UP;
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

static int
is_sensor_event(Uint32 t)
{
    return t == SDL_EVENT_SENSOR_UPDATE;
}

static long long
event_window_id(const SDL_Event *ev)
{
    Uint32 t = ev->type;
    if (is_window_event(t))
        return ev->window.windowID;
    if (is_key_event(t))
        return ev->key.windowID;
    if (is_motion_event(t))
        return ev->motion.windowID;
    if (is_button_event(t))
        return ev->button.windowID;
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
    if (is_motion_event(ev->type))
        return (long long)ev->motion.x;
    if (is_button_event(ev->type))
        return (long long)ev->button.x;
    return 0;
}

static long long
event_y(const SDL_Event *ev)
{
    if (is_motion_event(ev->type))
        return (long long)ev->motion.y;
    if (is_button_event(ev->type))
        return (long long)ev->button.y;
    return 0;
}

static long long
event_button(const SDL_Event *ev)
{
    if (is_button_event(ev->type))
        return ev->button.button;
    if (is_jbutton_event(ev->type))
        return ev->jbutton.button;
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
    if (is_motion_event(t))
        return ev->motion.which;
    if (is_button_event(t))
        return ev->button.which;
    if (is_jaxis_event(t))
        return ev->jaxis.which;
    if (is_jbutton_event(t))
        return ev->jbutton.which;
    if (is_jdevice_event(t))
        return ev->jdevice.which;
    if (is_gdevice_event(t))
        return ev->gdevice.which;
    if (is_sensor_event(t))
        return ev->sensor.which;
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
    if (is_motion_event(ev->type))
        return ev->motion.state;
    if (is_jbutton_event(ev->type))
        return ev->jbutton.down;
    return 0;
}

#define EVENT_GETTER(NAME, EXPR)                                                                   \
    static PyObject *event_get_##NAME(PyObject *self, void *Py_UNUSED(closure))                    \
    {                                                                                              \
        const SDL_Event *ev = &((SdlEventObject *)self)->event;                                    \
        return PyLong_FromLongLong((long long)(EXPR));                                             \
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

#undef EVENT_GETTER

static PyObject *
event_get_timestamp(PyObject *self, void *Py_UNUSED(closure))
{
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    return PyLong_FromUnsignedLongLong((unsigned long long)ev->common.timestamp);
}

static PyObject *
event_get_data(PyObject *self, void *Py_UNUSED(closure))
{
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    if (!is_sensor_event(ev->type)) {
        return PyTuple_New(0);
    }
    PyObject *tuple = PyTuple_New(6);
    if (!tuple) {
        return NULL;
    }
    for (Py_ssize_t i = 0; i < 6; i++) {
        PyObject *item = PyFloat_FromDouble((double)ev->sensor.data[i]);
        if (!item) {
            Py_DECREF(tuple);
            return NULL;
        }
        PyTuple_SET_ITEM(tuple, i, item);
    }
    return tuple;
}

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
    {"state", event_get_state, NULL, "Mouse button state or joystick button press state, or 0.",
     NULL},
    {"data", event_get_data, NULL, "Sensor event float values (6-tuple), or empty tuple.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
event_repr(PyObject *self)
{
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    return PyUnicode_FromFormat("<Event type=%u timestamp=%llu>", (unsigned int)ev->type,
                                (unsigned long long)ev->common.timestamp);
}

static PyObject *
event_from_sdl(ModuleState *st, const SDL_Event *ev)
{
    SdlEventObject *obj = PyObject_New(SdlEventObject, (PyTypeObject *)st->t_event);
    if (obj == NULL) {
        return NULL;
    }
    obj->event = *ev;
    return (PyObject *)obj;
}

PyObject *
pysdl3_event_from_sdl(ModuleState *st, const SDL_Event *ev)
{
    return event_from_sdl(st, ev);
}

static PyObject *
event_iterator_iter(PyObject *self_obj)
{
    return Py_NewRef(self_obj);
}

static PyObject *
event_iterator_next(PyObject *self_obj)
{
    /* Event queue operations are serialized by the module lock; the iterator
       itself holds no SDL state. */
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_Event ev;
    int got;
    PYSDL3_LOCK(st);
    got = SDL_PollEvent(&ev);
    PYSDL3_UNLOCK(st);
    if (!got) {
        return NULL; /* StopIteration: queue is empty */
    }
    return event_from_sdl(st, &ev);
}

static PyType_Slot EventIterator_slots[] = {
    {Py_tp_doc, (void *)"Iterator over the pending SDL events (internal)."},
    {Py_tp_iter, event_iterator_iter},
    {Py_tp_iternext, event_iterator_next},
    {0, NULL},
};

static PyType_Spec EventIterator_spec = {
    "sdl3._EventIterator", sizeof(EventIteratorObject), 0, Py_TPFLAGS_DEFAULT, EventIterator_slots,
};

static PyObject *
sdl_py_pump_events(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_PumpEvents();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_poll_event(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_Event ev;
    int got;
    PYSDL3_LOCK(st);
    got = SDL_PollEvent(&ev);
    PYSDL3_UNLOCK(st);
    if (!got) {
        Py_RETURN_NONE;
    }
    return event_from_sdl(st, &ev);
}

PyDoc_STRVAR(sdl_poll_events_doc,
             "poll_events() -> Iterator[Event]\n\n"
             "Return an iterator that drains the event queue, yielding one Event per\n"
             "iteration until no events are pending. Each iteration calls SDL_PollEvent,\n"
             "so events pumped while iterating are picked up too.");

static PyObject *
sdl_py_poll_events(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    EventIteratorObject *it =
        PyObject_New(EventIteratorObject, (PyTypeObject *)st->t_event_iterator);
    if (it == NULL) {
        return NULL;
    }
    return (PyObject *)it;
}

static PyObject *
sdl_py_wait_event(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"timeout_ms", NULL};
    Sint32 timeout_ms = -1;
    SDL_Event ev;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:wait_event", kwlist, &timeout_ms)) {
        return NULL;
    }
    /* wait_event does not touch any handle, so it runs without the module
       lock: a long (or infinite) wait must not block other threads. */
    if (!SDL_WaitEventTimeout(&ev, timeout_ms)) {
        Py_RETURN_NONE;
    }
    return event_from_sdl(st, &ev);
}

static PyMethodDef events_methods[] = {
    {"pump_events", sdl_py_pump_events, METH_NOARGS,
     "pump_events() -> None\n\nPoll the OS for pending events and place them on the SDL event "
     "queue."},
    {"poll_event", sdl_py_poll_event, METH_NOARGS,
     "poll_event() -> Event | None\n\nReturn the next event from the queue, or None if none is "
     "pending."},
    {"poll_events", sdl_py_poll_events, METH_NOARGS, sdl_poll_events_doc},
    {"wait_event", (PyCFunction)(void (*)(void))sdl_py_wait_event, METH_VARARGS | METH_KEYWORDS,
     "wait_event(timeout_ms=-1) -> Event | None\n\nWait up to timeout_ms milliseconds for an event "
     "(negative waits forever)."},
    {NULL, NULL, 0, NULL}};

int
sdl_events_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_event = pysdl3_type_from_module(
        m, &(PyType_Spec){
               "sdl3.Event",
               sizeof(SdlEventObject),
               0,
               Py_TPFLAGS_DEFAULT,
               (PyType_Slot[]){
                   {Py_tp_doc, (void *)"Event()\n\nAn immutable snapshot of an SDL_Event."},
                   {Py_tp_repr, event_repr},
                   {Py_tp_getset, event_getset},
                   {Py_tp_new, PyType_GenericNew},
                   {0, NULL},
               },
           });
    if (!st->t_event) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Event", st->t_event) < 0) {
        return -1;
    }
    st->t_event_iterator = pysdl3_type_from_module(m, &EventIterator_spec);
    if (!st->t_event_iterator) {
        return -1;
    }
    if (PyModule_AddFunctions(m, events_methods) < 0) {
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
        PyModule_AddIntConstant(m, "EVENT_GAMEPAD_REMOVED", SDL_EVENT_GAMEPAD_REMOVED) < 0 ||
        PyModule_AddIntConstant(m, "EVENT_SENSOR_UPDATE", SDL_EVENT_SENSOR_UPDATE) < 0) {
        return -1;
    }
    return 0;
}
