#include "common.h"
#include <stddef.h>

/*
 * Event hooks (set_event_filter / add_event_watch)
 *
 * SDL calls filters and watchers from whichever thread produces an event, with
 * its internal mutexes held and, for most of this extension, with PYSDL3_LOCK
 * held too. Running Python there would deadlock (lock order, GIL) and would let
 * a callback free a handle the interrupted SDL call is still using. So:
 *
 *  - event_hook() is the only callback SDL ever sees. It is pure C: it copies
 *    the event into a pending list and never touches Python or PYSDL3_LOCK.
 *  - events_dispatch() runs the Python callbacks from the event functions
 *    (pump, poll, wait, push, ...) once every lock has been released.
 *  - While a Python filter is installed, the hook stamps queued events with a
 *    nonzero sequence number in SDL_Event.common.reserved (unused by SDL) until
 *    the filter has accepted them. A rejected event is cut from the queue.
 *
 * Lock order: PYSDL3_LOCK -> SDL event locks -> EventHooks.mutex.
 */

/* Same limit as SDL's own queue. */
#define MAX_PENDING_EVENTS 65535
#define EVENT_TYPE_MAX     0xFFFF
/* SDL2_SYSWMEVENT: SDL dereferences a pointer stored in events of this type. */
#define EVENT_TYPE_SYSWM 0x201
/* Upper bound for one native wait, so signals and quit() are noticed. */
#define WAIT_SLICE_MS 50

typedef struct {
    PyObject_HEAD
    SDL_Event event;  /* never holds pointers: see event_from_owned() */
    PyObject *text;   /* str or NULL */
    PyObject *source; /* str or NULL */
} SdlEventObject;

/* Internal iterator type: drains the SDL event queue one event per __next__. */
typedef struct {
    PyObject_HEAD
} EventIteratorObject;

/* A native event copy that owns its strings. */
typedef struct EventNode {
    struct EventNode *next;
    SDL_Event ev;
    Uint32 seq;
    bool watch; /* report to watchers (false for events queued before the filter) */
} EventNode;

/* SDL neither copies nor frees the strings of events pushed by applications, so
   they live here until no queued event points at them. */
typedef struct PushedString {
    struct PushedString *next;
    char data[1];
} PushedString;

/* One per callback running on some thread's stack. */
typedef struct CallbackFrame {
    struct CallbackFrame *next;
    unsigned long thread;
    bool app; /* inside app_run's event callback rather than a filter/watcher */
} CallbackFrame;

struct EventHooks {
    SDL_Mutex *mutex; /* guards the group below */
    EventNode *head;
    EventNode *tail;
    int count;
    Uint32 seq;
    bool filtering; /* written with both locks held, readable with either */
    bool watching;

    SDL_AtomicInt waiters; /* threads inside SDL_WaitEventTimeout */

    /* Everything below is guarded by PYSDL3_LOCK. */
    bool installed;
    PyObject *filter;
    PyObject *watchers; /* immutable tuple, replaced on every change, or NULL */
    CallbackFrame *frames;
    PushedString *strings;
    int string_count;
    int string_limit;
    bool app_running; /* app_run pops events without PYSDL3_LOCK */
    bool app_stale;   /* quit() freed the batch app_run is iterating over */
};

/* ---- Native event copies ---- */

static bool
is_drop_event(Uint32 t)
{
    return t >= SDL_EVENT_DROP_FILE && t <= SDL_EVENT_DROP_POSITION;
}

static const char **
event_text_slot(SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_TEXT_INPUT) {
        return &ev->text.text;
    }
    if (ev->type == SDL_EVENT_TEXT_EDITING) {
        return &ev->edit.text;
    }
    return is_drop_event(ev->type) ? &ev->drop.data : NULL;
}

static const char **
event_source_slot(SDL_Event *ev)
{
    return is_drop_event(ev->type) ? &ev->drop.source : NULL;
}

/* Turn a shallow copy into one that owns its strings and holds no other
   pointer. The originals must still be alive: call it with the queue's lock or
   PYSDL3_LOCK held, or from the thread that popped the event. */
static void
event_own(SDL_Event *ev)
{
    const char **text = event_text_slot(ev);
    const char **source = event_source_slot(ev);
    if (text && *text) {
        *text = SDL_strdup(*text);
    }
    if (source && *source) {
        *source = SDL_strdup(*source);
    }
    if (ev->type == SDL_EVENT_TEXT_EDITING_CANDIDATES) {
        ev->edit_candidates.candidates = NULL;
        ev->edit_candidates.num_candidates = 0;
    } else if (ev->type == SDL_EVENT_CLIPBOARD_UPDATE) {
        ev->clipboard.mime_types = NULL;
        ev->clipboard.num_mime_types = 0;
    } else if (ev->type >= SDL_EVENT_USER) {
        ev->user.data1 = NULL;
        ev->user.data2 = NULL;
    }
}

static void
event_disown(SDL_Event *ev)
{
    const char **text = event_text_slot(ev);
    const char **source = event_source_slot(ev);
    if (text) {
        SDL_free((void *)*text);
        *text = NULL;
    }
    if (source) {
        SDL_free((void *)*source);
        *source = NULL;
    }
}

static EventNode *
event_node_new(const SDL_Event *ev)
{
    EventNode *node = (EventNode *)SDL_calloc(1, sizeof(*node));
    if (node) {
        node->ev = *ev;
        event_own(&node->ev);
    }
    return node;
}

static void
event_nodes_free(EventNode *node)
{
    while (node) {
        EventNode *next = node->next;
        event_disown(&node->ev);
        SDL_free(node);
        node = next;
    }
}

/* ---- Event type ---- */

enum {
    KIND_U8,
    KIND_U16,
    KIND_S16,
    KIND_U32,
    KIND_S32,
    KIND_U64,
    KIND_BOOL,
    KIND_FLOAT,
    KIND_FLOAT_AS_INT /* stored as float, exposed as a truncated int */
};

enum {
    F_WINDOW_ID,
    F_KEY,
    F_SCANCODE,
    F_MOD,
    F_X,
    F_Y,
    F_BUTTON,
    F_CLICKS,
    F_WHICH,
    F_AXIS,
    F_VALUE,
    F_STATE,
    F_DOWN,
    F_DATA1,
    F_DATA2,
    F_CODE,
    F_WHEEL_X,
    F_WHEEL_Y,
    F_DIRECTION,
    F_MOUSE_X,
    F_MOUSE_Y,
    F_START,
    F_LENGTH,
    F_DROP_X,
    F_DROP_Y,
    F_TOUCH_ID,
    F_FINGER_ID,
    F_TOUCH_X,
    F_TOUCH_Y,
    F_TOUCH_DX,
    F_TOUCH_DY,
    F_PRESSURE,
    F_SCALE,
    F_PEN_STATE,
    F_PEN_X,
    F_PEN_Y,
    F_PEN_VALUE,
    F_ERASER,
    F_XREL,
    F_YREL,
    F_REPEAT,
    F_COUNT
};

/* `kind` only selects the value returned for inapplicable event types. */
typedef struct {
    const char *name;
    int kind;
} EventField;

static const EventField event_fields[F_COUNT] = {
    [F_WINDOW_ID] = {"window_id", KIND_U32},
    [F_KEY] = {"key", KIND_U32},
    [F_SCANCODE] = {"scancode", KIND_S32},
    [F_MOD] = {"mod", KIND_U16},
    [F_X] = {"x", KIND_FLOAT_AS_INT},
    [F_Y] = {"y", KIND_FLOAT_AS_INT},
    [F_BUTTON] = {"button", KIND_U8},
    [F_CLICKS] = {"clicks", KIND_U8},
    [F_WHICH] = {"which", KIND_U32},
    [F_AXIS] = {"axis", KIND_U8},
    [F_VALUE] = {"value", KIND_S16},
    [F_STATE] = {"state", KIND_U32},
    [F_DOWN] = {"down", KIND_BOOL},
    [F_DATA1] = {"data1", KIND_S32},
    [F_DATA2] = {"data2", KIND_S32},
    [F_CODE] = {"code", KIND_S32},
    [F_WHEEL_X] = {"wheel_x", KIND_FLOAT},
    [F_WHEEL_Y] = {"wheel_y", KIND_FLOAT},
    [F_DIRECTION] = {"direction", KIND_U32},
    [F_MOUSE_X] = {"mouse_x", KIND_FLOAT},
    [F_MOUSE_Y] = {"mouse_y", KIND_FLOAT},
    [F_START] = {"start", KIND_S32},
    [F_LENGTH] = {"length", KIND_S32},
    [F_DROP_X] = {"drop_x", KIND_FLOAT},
    [F_DROP_Y] = {"drop_y", KIND_FLOAT},
    [F_TOUCH_ID] = {"touch_id", KIND_U64},
    [F_FINGER_ID] = {"finger_id", KIND_U64},
    [F_TOUCH_X] = {"touch_x", KIND_FLOAT},
    [F_TOUCH_Y] = {"touch_y", KIND_FLOAT},
    [F_TOUCH_DX] = {"touch_dx", KIND_FLOAT},
    [F_TOUCH_DY] = {"touch_dy", KIND_FLOAT},
    [F_PRESSURE] = {"pressure", KIND_FLOAT},
    [F_SCALE] = {"scale", KIND_FLOAT},
    [F_PEN_STATE] = {"pen_state", KIND_U32},
    [F_PEN_X] = {"pen_x", KIND_FLOAT},
    [F_PEN_Y] = {"pen_y", KIND_FLOAT},
    [F_PEN_VALUE] = {"pen_value", KIND_FLOAT},
    [F_ERASER] = {"eraser", KIND_BOOL},
    [F_XREL] = {"xrel", KIND_FLOAT},
    [F_YREL] = {"yrel", KIND_FLOAT},
    [F_REPEAT] = {"repeat", KIND_BOOL},
};

/* Where each field lives in the SDL_Event union, per range of event types. */
typedef struct {
    int field;
    Uint32 first;
    Uint32 last;
    int kind;
    size_t offset;
} EventFieldSlot;

/* clang-format off */
#define SLOT(FIELD, FIRST, LAST, KIND, MEMBER)                                                     \
    {F_##FIELD, SDL_EVENT_##FIRST, SDL_EVENT_##LAST, KIND_##KIND, offsetof(SDL_Event, MEMBER)}
/* clang-format on */

static const EventFieldSlot event_slots[] = {
    SLOT(WINDOW_ID, WINDOW_FIRST, WINDOW_LAST, U32, window.windowID),
    SLOT(WINDOW_ID, KEY_DOWN, KEY_UP, U32, key.windowID),
    SLOT(WINDOW_ID, TEXT_EDITING, TEXT_EDITING, U32, edit.windowID),
    SLOT(WINDOW_ID, TEXT_INPUT, TEXT_INPUT, U32, text.windowID),
    SLOT(WINDOW_ID, MOUSE_MOTION, MOUSE_MOTION, U32, motion.windowID),
    SLOT(WINDOW_ID, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, U32, button.windowID),
    SLOT(WINDOW_ID, MOUSE_WHEEL, MOUSE_WHEEL, U32, wheel.windowID),
    SLOT(WINDOW_ID, FINGER_DOWN, FINGER_CANCELED, U32, tfinger.windowID),
    SLOT(WINDOW_ID, PINCH_BEGIN, PINCH_END, U32, pinch.windowID),
    SLOT(WINDOW_ID, DROP_FILE, DROP_POSITION, U32, drop.windowID),
    SLOT(WINDOW_ID, PEN_PROXIMITY_IN, PEN_PROXIMITY_OUT, U32, pproximity.windowID),
    SLOT(WINDOW_ID, PEN_DOWN, PEN_UP, U32, ptouch.windowID),
    SLOT(WINDOW_ID, PEN_BUTTON_DOWN, PEN_BUTTON_UP, U32, pbutton.windowID),
    SLOT(WINDOW_ID, PEN_MOTION, PEN_MOTION, U32, pmotion.windowID),
    SLOT(WINDOW_ID, PEN_AXIS, PEN_AXIS, U32, paxis.windowID),
    SLOT(WINDOW_ID, USER, LAST, U32, user.windowID),
    SLOT(KEY, KEY_DOWN, KEY_UP, U32, key.key),
    SLOT(SCANCODE, KEY_DOWN, KEY_UP, S32, key.scancode),
    SLOT(MOD, KEY_DOWN, KEY_UP, U16, key.mod),
    SLOT(X, MOUSE_MOTION, MOUSE_MOTION, FLOAT_AS_INT, motion.x),
    SLOT(X, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, FLOAT_AS_INT, button.x),
    SLOT(Y, MOUSE_MOTION, MOUSE_MOTION, FLOAT_AS_INT, motion.y),
    SLOT(Y, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, FLOAT_AS_INT, button.y),
    SLOT(BUTTON, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, U8, button.button),
    SLOT(BUTTON, JOYSTICK_BUTTON_DOWN, JOYSTICK_BUTTON_UP, U8, jbutton.button),
    SLOT(BUTTON, PEN_BUTTON_DOWN, PEN_BUTTON_UP, U8, pbutton.button),
    SLOT(CLICKS, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, U8, button.clicks),
    SLOT(WHICH, MOUSE_MOTION, MOUSE_MOTION, U32, motion.which),
    SLOT(WHICH, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, U32, button.which),
    SLOT(WHICH, MOUSE_WHEEL, MOUSE_WHEEL, U32, wheel.which),
    SLOT(WHICH, JOYSTICK_AXIS_MOTION, JOYSTICK_AXIS_MOTION, U32, jaxis.which),
    SLOT(WHICH, JOYSTICK_BUTTON_DOWN, JOYSTICK_BUTTON_UP, U32, jbutton.which),
    SLOT(WHICH, JOYSTICK_ADDED, JOYSTICK_REMOVED, U32, jdevice.which),
    SLOT(WHICH, GAMEPAD_ADDED, GAMEPAD_REMOVED, U32, gdevice.which),
    SLOT(WHICH, SENSOR_UPDATE, SENSOR_UPDATE, U32, sensor.which),
    SLOT(WHICH, PEN_PROXIMITY_IN, PEN_PROXIMITY_OUT, U32, pproximity.which),
    SLOT(WHICH, PEN_DOWN, PEN_UP, U32, ptouch.which),
    SLOT(WHICH, PEN_BUTTON_DOWN, PEN_BUTTON_UP, U32, pbutton.which),
    SLOT(WHICH, PEN_MOTION, PEN_MOTION, U32, pmotion.which),
    SLOT(WHICH, PEN_AXIS, PEN_AXIS, U32, paxis.which),
    SLOT(AXIS, JOYSTICK_AXIS_MOTION, JOYSTICK_AXIS_MOTION, U8, jaxis.axis),
    SLOT(AXIS, PEN_AXIS, PEN_AXIS, U32, paxis.axis),
    SLOT(VALUE, JOYSTICK_AXIS_MOTION, JOYSTICK_AXIS_MOTION, S16, jaxis.value),
    SLOT(STATE, MOUSE_MOTION, MOUSE_MOTION, U32, motion.state),
    SLOT(DOWN, KEY_DOWN, KEY_UP, BOOL, key.down),
    SLOT(DOWN, MOUSE_BUTTON_DOWN, MOUSE_BUTTON_UP, BOOL, button.down),
    SLOT(DOWN, JOYSTICK_BUTTON_DOWN, JOYSTICK_BUTTON_UP, BOOL, jbutton.down),
    SLOT(DOWN, PEN_DOWN, PEN_UP, BOOL, ptouch.down),
    SLOT(DOWN, PEN_BUTTON_DOWN, PEN_BUTTON_UP, BOOL, pbutton.down),
    SLOT(DATA1, WINDOW_FIRST, WINDOW_LAST, S32, window.data1),
    SLOT(DATA2, WINDOW_FIRST, WINDOW_LAST, S32, window.data2),
    SLOT(CODE, USER, LAST, S32, user.code),
    SLOT(WHEEL_X, MOUSE_WHEEL, MOUSE_WHEEL, FLOAT, wheel.x),
    SLOT(WHEEL_Y, MOUSE_WHEEL, MOUSE_WHEEL, FLOAT, wheel.y),
    SLOT(DIRECTION, MOUSE_WHEEL, MOUSE_WHEEL, U32, wheel.direction),
    SLOT(MOUSE_X, MOUSE_WHEEL, MOUSE_WHEEL, FLOAT, wheel.mouse_x),
    SLOT(MOUSE_Y, MOUSE_WHEEL, MOUSE_WHEEL, FLOAT, wheel.mouse_y),
    SLOT(START, TEXT_EDITING, TEXT_EDITING, S32, edit.start),
    SLOT(LENGTH, TEXT_EDITING, TEXT_EDITING, S32, edit.length),
    SLOT(DROP_X, DROP_FILE, DROP_POSITION, FLOAT, drop.x),
    SLOT(DROP_Y, DROP_FILE, DROP_POSITION, FLOAT, drop.y),
    SLOT(TOUCH_ID, FINGER_DOWN, FINGER_CANCELED, U64, tfinger.touchID),
    SLOT(FINGER_ID, FINGER_DOWN, FINGER_CANCELED, U64, tfinger.fingerID),
    SLOT(TOUCH_X, FINGER_DOWN, FINGER_CANCELED, FLOAT, tfinger.x),
    SLOT(TOUCH_Y, FINGER_DOWN, FINGER_CANCELED, FLOAT, tfinger.y),
    SLOT(TOUCH_DX, FINGER_DOWN, FINGER_CANCELED, FLOAT, tfinger.dx),
    SLOT(TOUCH_DY, FINGER_DOWN, FINGER_CANCELED, FLOAT, tfinger.dy),
    SLOT(PRESSURE, FINGER_DOWN, FINGER_CANCELED, FLOAT, tfinger.pressure),
    SLOT(SCALE, PINCH_BEGIN, PINCH_END, FLOAT, pinch.scale),
    SLOT(PEN_STATE, PEN_PROXIMITY_IN, PEN_PROXIMITY_OUT, U32, pproximity.pen_state),
    SLOT(PEN_STATE, PEN_DOWN, PEN_UP, U32, ptouch.pen_state),
    SLOT(PEN_STATE, PEN_BUTTON_DOWN, PEN_BUTTON_UP, U32, pbutton.pen_state),
    SLOT(PEN_STATE, PEN_MOTION, PEN_MOTION, U32, pmotion.pen_state),
    SLOT(PEN_STATE, PEN_AXIS, PEN_AXIS, U32, paxis.pen_state),
    SLOT(PEN_X, PEN_DOWN, PEN_UP, FLOAT, ptouch.x),
    SLOT(PEN_X, PEN_BUTTON_DOWN, PEN_BUTTON_UP, FLOAT, pbutton.x),
    SLOT(PEN_X, PEN_MOTION, PEN_MOTION, FLOAT, pmotion.x),
    SLOT(PEN_X, PEN_AXIS, PEN_AXIS, FLOAT, paxis.x),
    SLOT(PEN_Y, PEN_DOWN, PEN_UP, FLOAT, ptouch.y),
    SLOT(PEN_Y, PEN_BUTTON_DOWN, PEN_BUTTON_UP, FLOAT, pbutton.y),
    SLOT(PEN_Y, PEN_MOTION, PEN_MOTION, FLOAT, pmotion.y),
    SLOT(PEN_Y, PEN_AXIS, PEN_AXIS, FLOAT, paxis.y),
    SLOT(PEN_VALUE, PEN_AXIS, PEN_AXIS, FLOAT, paxis.value),
    SLOT(ERASER, PEN_DOWN, PEN_UP, BOOL, ptouch.eraser),
    SLOT(XREL, MOUSE_MOTION, MOUSE_MOTION, FLOAT, motion.xrel),
    SLOT(YREL, MOUSE_MOTION, MOUSE_MOTION, FLOAT, motion.yrel),
    SLOT(REPEAT, KEY_DOWN, KEY_UP, BOOL, key.repeat),
};

#undef SLOT

static const EventFieldSlot *
event_find_slot(int field, Uint32 type)
{
    for (size_t i = 0; i < SDL_arraysize(event_slots); i++) {
        const EventFieldSlot *slot = &event_slots[i];
        if (slot->field == field && type >= slot->first && type <= slot->last) {
            return slot;
        }
    }
    return NULL;
}

#define LOAD(TYPE, PTR) (*(const TYPE *)(const void *)(PTR))

static PyObject *
event_get_field(PyObject *self, void *closure)
{
    const EventField *field = (const EventField *)closure;
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    const EventFieldSlot *slot = event_find_slot((int)(field - event_fields), ev->type);
    static const Uint64 zero = 0;
    const char *ptr = slot ? (const char *)ev + slot->offset : (const char *)&zero;
    switch (slot ? slot->kind : field->kind) {
    case KIND_U8:
        return PyLong_FromLong(LOAD(Uint8, ptr));
    case KIND_U16:
        return PyLong_FromLong(LOAD(Uint16, ptr));
    case KIND_S16:
        return PyLong_FromLong(LOAD(Sint16, ptr));
    case KIND_U32:
        return PyLong_FromUnsignedLong(LOAD(Uint32, ptr));
    case KIND_S32:
        return PyLong_FromLong(LOAD(Sint32, ptr));
    case KIND_U64:
        return PyLong_FromUnsignedLongLong(LOAD(Uint64, ptr));
    case KIND_BOOL:
        return PyBool_FromLong(LOAD(bool, ptr));
    case KIND_FLOAT:
        return PyFloat_FromDouble((double)LOAD(float, ptr));
    default: {
        double value = (double)LOAD(float, ptr);
        bool fits = value > -9.0e18 && value < 9.0e18;
        return PyLong_FromLongLong(fits ? (long long)value : 0);
    }
    }
}

#undef LOAD

static PyObject *
event_get_type(PyObject *self, void *Py_UNUSED(closure))
{
    return PyLong_FromUnsignedLong(((SdlEventObject *)self)->event.type);
}

static PyObject *
event_get_state(PyObject *self, void *Py_UNUSED(closure))
{
    /* For joystick buttons `state` has always been the press state. */
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    if (ev->type == SDL_EVENT_JOYSTICK_BUTTON_DOWN || ev->type == SDL_EVENT_JOYSTICK_BUTTON_UP) {
        return PyLong_FromLong(ev->jbutton.down);
    }
    return event_get_field(self, (void *)&event_fields[F_STATE]);
}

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
    if (ev->type != SDL_EVENT_SENSOR_UPDATE) {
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

static PyObject *
event_get_text(PyObject *self, void *Py_UNUSED(closure))
{
    PyObject *text = ((SdlEventObject *)self)->text;
    return text ? Py_NewRef(text) : PyUnicode_FromString("");
}

static PyObject *
event_get_source(PyObject *self, void *Py_UNUSED(closure))
{
    PyObject *source = ((SdlEventObject *)self)->source;
    return source ? Py_NewRef(source) : PyUnicode_FromString("");
}

/* clang-format off */
#define FIELD_GETSET(FIELD, NAME, DOC)                                                             \
    {NAME, event_get_field, NULL, DOC, (void *)&event_fields[F_##FIELD]}
/* clang-format on */

static PyGetSetDef event_getset[] = {
    {"type", event_get_type, NULL, "SDL event type.", NULL},
    {"timestamp", event_get_timestamp, NULL, "Event timestamp in nanoseconds.", NULL},
    FIELD_GETSET(WINDOW_ID, "window_id", "ID of the associated window, or 0."),
    FIELD_GETSET(KEY, "key", "Virtual key code for keyboard events, or 0."),
    FIELD_GETSET(SCANCODE, "scancode", "Physical scancode for keyboard events, or 0."),
    FIELD_GETSET(MOD, "mod", "Key modifiers for keyboard events, or 0."),
    FIELD_GETSET(X, "x", "Mouse X coordinate, or 0."),
    FIELD_GETSET(Y, "y", "Mouse Y coordinate, or 0."),
    FIELD_GETSET(BUTTON, "button", "Mouse, joystick or pen button index, or 0."),
    FIELD_GETSET(CLICKS, "clicks", "Mouse click count, or 0."),
    FIELD_GETSET(WHICH, "which", "Device instance ID, or 0."),
    FIELD_GETSET(AXIS, "axis", "Joystick or pen axis index, or 0."),
    FIELD_GETSET(VALUE, "value", "Joystick axis value, or 0."),
    {"state", event_get_state, NULL, "Mouse button state or joystick button press state, or 0.",
     NULL},
    {"data", event_get_data, NULL, "Sensor event float values (6-tuple), or empty tuple.", NULL},
    FIELD_GETSET(DOWN, "down", "True for a key, button or pen tip press, otherwise False."),
    FIELD_GETSET(DATA1, "data1", "First window event value (for example x or width), or 0."),
    FIELD_GETSET(DATA2, "data2", "Second window event value (for example y or height), or 0."),
    FIELD_GETSET(CODE, "code", "Application-defined code of a user event, or 0."),
    {"text", event_get_text, NULL,
     "Text of a text input, text editing or text drop event, or the path of a file drop; "
     "otherwise an empty string.",
     NULL},
    {"source", event_get_source, NULL,
     "Application a drop event came from, or an empty string if unknown.", NULL},
    FIELD_GETSET(START, "start",
                 "Start of the selection in a text editing event (-1 if not set), or 0."),
    FIELD_GETSET(LENGTH, "length",
                 "Length of the selection in a text editing event (-1 if not set), or 0."),
    FIELD_GETSET(WHEEL_X, "wheel_x", "Horizontal scroll amount, positive to the right, or 0.0."),
    FIELD_GETSET(WHEEL_Y, "wheel_y",
                 "Vertical scroll amount, positive away from the user, or 0.0."),
    FIELD_GETSET(DIRECTION, "direction", "Mouse wheel direction (MOUSEWHEEL_*), or 0."),
    FIELD_GETSET(MOUSE_X, "mouse_x", "Mouse X coordinate of a mouse wheel event, or 0.0."),
    FIELD_GETSET(MOUSE_Y, "mouse_y", "Mouse Y coordinate of a mouse wheel event, or 0.0."),
    FIELD_GETSET(DROP_X, "drop_x", "X coordinate of a drop event, or 0.0."),
    FIELD_GETSET(DROP_Y, "drop_y", "Y coordinate of a drop event, or 0.0."),
    FIELD_GETSET(TOUCH_ID, "touch_id", "Touch device ID of a finger event, or 0."),
    FIELD_GETSET(FINGER_ID, "finger_id", "Finger ID of a finger event, or 0."),
    FIELD_GETSET(TOUCH_X, "touch_x", "Normalized (0 to 1) finger X coordinate, or 0.0."),
    FIELD_GETSET(TOUCH_Y, "touch_y", "Normalized (0 to 1) finger Y coordinate, or 0.0."),
    FIELD_GETSET(TOUCH_DX, "touch_dx", "Normalized (-1 to 1) finger X motion, or 0.0."),
    FIELD_GETSET(TOUCH_DY, "touch_dy", "Normalized (-1 to 1) finger Y motion, or 0.0."),
    FIELD_GETSET(PRESSURE, "pressure", "Normalized (0 to 1) finger pressure, or 0.0."),
    FIELD_GETSET(SCALE, "scale", "Scale change of a pinch event, or 0.0."),
    FIELD_GETSET(PEN_STATE, "pen_state", "Pen input flags (touch.PenInputFlags), or 0."),
    FIELD_GETSET(PEN_X, "pen_x", "Pen X coordinate relative to the window, or 0.0."),
    FIELD_GETSET(PEN_Y, "pen_y", "Pen Y coordinate relative to the window, or 0.0."),
    FIELD_GETSET(PEN_VALUE, "pen_value", "New value of a pen axis, or 0.0."),
    FIELD_GETSET(ERASER, "eraser", "True if the eraser end of the pen was used."),
    FIELD_GETSET(XREL, "xrel", "Relative mouse motion along X, or 0.0."),
    FIELD_GETSET(YREL, "yrel", "Relative mouse motion along Y, or 0.0."),
    FIELD_GETSET(REPEAT, "repeat", "True for a key repeat, otherwise False."),
    {NULL, NULL, NULL, NULL, NULL}};

#undef FIELD_GETSET

static PyObject *
event_repr(PyObject *self)
{
    const SDL_Event *ev = &((SdlEventObject *)self)->event;
    return PyUnicode_FromFormat("<Event type=%u timestamp=%llu>", (unsigned int)ev->type,
                                (unsigned long long)ev->common.timestamp);
}

static void
event_dealloc(PyObject *self_obj)
{
    SdlEventObject *self = (SdlEventObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    Py_XDECREF(self->text);
    Py_XDECREF(self->source);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

/* Range-checked integer conversion; raises OverflowError. */
static int
event_parse_int(PyObject *value, const char *name, long long min, long long max, long long *out)
{
    PyObject *index = PyNumber_Index(value);
    if (!index) {
        return -1;
    }
    int overflow = 0;
    *out = PyLong_AsLongLongAndOverflow(index, &overflow);
    Py_DECREF(index);
    if (*out == -1 && PyErr_Occurred()) {
        return -1;
    }
    if (overflow || *out < min || *out > max) {
        PyErr_Format(PyExc_OverflowError, "Event field '%s' is out of range", name);
        return -1;
    }
    return 0;
}

static int
event_parse_u64(PyObject *value, Uint64 *out)
{
    PyObject *index = PyNumber_Index(value);
    if (!index) {
        return -1;
    }
    *out = (Uint64)PyLong_AsUnsignedLongLong(index);
    Py_DECREF(index);
    return PyErr_Occurred() ? -1 : 0;
}

static int
event_store_field(SDL_Event *ev, const EventFieldSlot *slot, PyObject *value)
{
    static const struct {
        long long min;
        long long max;
    } ranges[] = {
        [KIND_U8] = {0, 0xFF},
        [KIND_U16] = {0, 0xFFFF},
        [KIND_S16] = {-0x8000, 0x7FFF},
        [KIND_U32] = {0, 0xFFFFFFFFLL},
        [KIND_S32] = {-0x80000000LL, 0x7FFFFFFF},
    };
    void *ptr = (char *)ev + slot->offset;
    if (slot->kind == KIND_U64) {
        return event_parse_u64(value, (Uint64 *)ptr);
    }
    if (slot->kind == KIND_BOOL) {
        int truth = PyObject_IsTrue(value);
        if (truth < 0) {
            return -1;
        }
        *(bool *)ptr = truth != 0;
        return 0;
    }
    if (slot->kind == KIND_FLOAT || slot->kind == KIND_FLOAT_AS_INT) {
        double number = PyFloat_AsDouble(value);
        if (number == -1.0 && PyErr_Occurred()) {
            return -1;
        }
        *(float *)ptr = (float)number;
        return 0;
    }
    long long number;
    if (event_parse_int(value, event_fields[slot->field].name, ranges[slot->kind].min,
                        ranges[slot->kind].max, &number) < 0) {
        return -1;
    }
    switch (slot->kind) {
    case KIND_U8:
        *(Uint8 *)ptr = (Uint8)number;
        break;
    case KIND_U16:
        *(Uint16 *)ptr = (Uint16)number;
        break;
    case KIND_S16:
        *(Sint16 *)ptr = (Sint16)number;
        break;
    case KIND_U32:
        *(Uint32 *)ptr = (Uint32)number;
        break;
    default:
        *(Sint32 *)ptr = (Sint32)number;
        break;
    }
    return 0;
}

static int
event_store_string(PyObject **slot, const char *name, PyObject *value)
{
    if (!PyUnicode_Check(value)) {
        PyErr_Format(PyExc_TypeError, "Event field '%s' must be str", name);
        return -1;
    }
    Py_ssize_t nul = PyUnicode_FindChar(value, 0, 0, PyUnicode_GET_LENGTH(value), 1);
    if (nul == -2) {
        return -1;
    }
    if (nul >= 0) {
        PyErr_Format(PyExc_ValueError, "Event field '%s' contains a null character", name);
        return -1;
    }
    PyObject *old = *slot;
    *slot = Py_NewRef(value);
    Py_XDECREF(old);
    return 0;
}

static int
event_set_keyword(SdlEventObject *self, PyObject *key, PyObject *value)
{
    const char *name = PyUnicode_AsUTF8(key);
    if (!name) {
        return -1;
    }
    SDL_Event *ev = &self->event;
    if (SDL_strcmp(name, "timestamp") == 0) {
        return event_parse_u64(value, &ev->common.timestamp);
    }
    bool known = false;
    if (SDL_strcmp(name, "text") == 0) {
        known = true;
        if (event_text_slot(ev)) {
            return event_store_string(&self->text, name, value);
        }
    } else if (SDL_strcmp(name, "source") == 0) {
        known = true;
        if (event_source_slot(ev)) {
            return event_store_string(&self->source, name, value);
        }
    }
    for (int field = 0; field < F_COUNT && !known; field++) {
        if (SDL_strcmp(name, event_fields[field].name) == 0) {
            known = true;
            const EventFieldSlot *slot = event_find_slot(field, ev->type);
            if (slot) {
                return event_store_field(ev, slot, value);
            }
        }
    }
    if (known) {
        PyErr_Format(PyExc_TypeError, "Event field '%s' does not apply to event type 0x%x", name,
                     (unsigned int)ev->type);
    } else {
        PyErr_Format(PyExc_TypeError, "Event() got an unexpected keyword argument '%s'", name);
    }
    return -1;
}

/* Non-zero defaults of a synthetic event. */
static int
event_set_defaults(SdlEventObject *self)
{
    SDL_Event *ev = &self->event;
    switch (ev->type) {
    case SDL_EVENT_KEY_DOWN:
        ev->key.down = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        ev->button.down = true;
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        ev->jbutton.down = true;
        break;
    case SDL_EVENT_PEN_DOWN:
        ev->ptouch.down = true;
        break;
    case SDL_EVENT_PEN_BUTTON_DOWN:
        ev->pbutton.down = true;
        break;
    case SDL_EVENT_TEXT_EDITING:
        ev->edit.start = -1;
        ev->edit.length = -1;
        break;
    default:
        break;
    }
    /* SDL guarantees a non-NULL string for these types. */
    if (ev->type == SDL_EVENT_TEXT_INPUT || ev->type == SDL_EVENT_TEXT_EDITING ||
        ev->type == SDL_EVENT_DROP_FILE || ev->type == SDL_EVENT_DROP_TEXT) {
        self->text = PyUnicode_FromString("");
        return self->text ? 0 : -1;
    }
    return 0;
}

static PyObject *
event_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    Py_ssize_t nargs = PyTuple_GET_SIZE(args);
    if (nargs > 1) {
        PyErr_SetString(PyExc_TypeError, "Event() takes at most 1 positional argument (type)");
        return NULL;
    }
    PyObject *type_arg = nargs ? PyTuple_GET_ITEM(args, 0) : NULL;
    PyObject *type_kwd = kwds ? PyDict_GetItemString(kwds, "type") : NULL;
    if (type_arg && type_kwd) {
        PyErr_SetString(PyExc_TypeError, "Event() got multiple values for argument 'type'");
        return NULL;
    }
    long long event_type = 0;
    type_arg = type_arg ? type_arg : type_kwd;
    if (type_arg && event_parse_int(type_arg, "type", 0, EVENT_TYPE_MAX, &event_type) < 0) {
        return NULL;
    }
    SdlEventObject *self = (SdlEventObject *)type->tp_alloc(type, 0); /* zero-filled */
    if (!self) {
        return NULL;
    }
    self->event.type = (Uint32)event_type;
    if (event_set_defaults(self) < 0) {
        Py_DECREF(self);
        return NULL;
    }
    Py_ssize_t pos = 0;
    PyObject *key;
    PyObject *value;
    while (kwds && PyDict_Next(kwds, &pos, &key, &value)) {
        if (PyUnicode_CompareWithASCIIString(key, "type") != 0 &&
            event_set_keyword(self, key, value) < 0) {
            Py_DECREF(self);
            return NULL;
        }
    }
    return (PyObject *)self;
}

/* Build an Event from a copy prepared by event_own(), consuming its strings. */
static PyObject *
event_from_owned(ModuleState *st, SDL_Event *ev)
{
    const char **text = event_text_slot(ev);
    const char **source = event_source_slot(ev);
    bool ok = true;
    SdlEventObject *obj = PyObject_New(SdlEventObject, (PyTypeObject *)st->t_event);
    if (obj) {
        obj->text = NULL;
        obj->source = NULL;
        /* File names need not be valid UTF-8: keep them lossless, like os.fsdecode(). */
        if (text && *text) {
            obj->text =
                PyUnicode_DecodeUTF8(*text, (Py_ssize_t)SDL_strlen(*text), "surrogateescape");
            ok = obj->text != NULL;
        }
        if (ok && source && *source) {
            obj->source =
                PyUnicode_DecodeUTF8(*source, (Py_ssize_t)SDL_strlen(*source), "surrogateescape");
            ok = obj->source != NULL;
        }
    }
    event_disown(ev);
    if (!obj) {
        return NULL;
    }
    obj->event = *ev;
    obj->event.common.reserved = 0;
    if (!ok) {
        Py_DECREF(obj);
        return NULL;
    }
    return (PyObject *)obj;
}

PyObject *
pysdl3_event_from_sdl(ModuleState *st, const SDL_Event *ev)
{
    SDL_Event copy = *ev;
    event_own(&copy);
    return event_from_owned(st, &copy);
}

/* ---- Strings of pushed events (PYSDL3_LOCK held) ---- */

typedef struct {
    const char **items;
    size_t count;
    size_t capacity;
    bool overflow;
} StringRefs;

static void
string_refs_add(StringRefs *refs, const char **slot)
{
    if (!slot || !*slot) {
        return;
    }
    if (refs->count == refs->capacity) {
        refs->overflow = true;
        return;
    }
    refs->items[refs->count++] = *slot;
}

static bool SDLCALL
collect_strings_cb(void *userdata, SDL_Event *ev)
{
    StringRefs *refs = (StringRefs *)userdata;
    string_refs_add(refs, event_text_slot(ev));
    string_refs_add(refs, event_source_slot(ev));
    return true;
}

static int SDLCALL
compare_pointers(const void *a, const void *b)
{
    const char *left = *(const char *const *)a;
    const char *right = *(const char *const *)b;
    return (left > right) - (left < right);
}

static void
pushed_strings_free(PushedString *string)
{
    while (string) {
        PushedString *next = string->next;
        SDL_free(string);
        string = next;
    }
}

/* Free the strings no queued event refers to. Events are only popped with
   PYSDL3_LOCK held, except by app_run, which disables sweeping. */
static void
pushed_strings_sweep(struct EventHooks *h)
{
    if (!h->strings || h->app_running) {
        return;
    }
    int queued = SDL_PeepEvents(NULL, 0, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
    StringRefs refs = {NULL, 0, queued > 0 ? (size_t)queued * 2 : 0, false};
    if (refs.capacity) {
        refs.items = (const char **)SDL_malloc(refs.capacity * sizeof(*refs.items));
        if (!refs.items) {
            return;
        }
    }
    SDL_FilterEvents(collect_strings_cb, &refs);
    if (!refs.overflow) {
        if (refs.count) {
            SDL_qsort((void *)refs.items, refs.count, sizeof(*refs.items), compare_pointers);
        }
        PushedString **link = &h->strings;
        while (*link) {
            PushedString *string = *link;
            const char *data = string->data;
            if (refs.count && SDL_bsearch((const void *)&data, (const void *)refs.items, refs.count,
                                          sizeof(*refs.items), compare_pointers)) {
                link = &string->next;
            } else {
                *link = string->next;
                SDL_free(string);
                h->string_count--;
            }
        }
        h->string_limit = SDL_max(64, h->string_count * 2);
    }
    SDL_free((void *)refs.items);
}

/* ---- Hook and pending list ---- */

/* h->mutex held. */
static void
pending_append(struct EventHooks *h, const SDL_Event *ev, Uint32 seq, bool watch)
{
    EventNode *node = h->count < MAX_PENDING_EVENTS ? event_node_new(ev) : NULL;
    if (!node) {
        return;
    }
    node->seq = seq;
    node->watch = watch;
    if (h->tail) {
        h->tail->next = node;
    } else {
        h->head = node;
    }
    h->tail = node;
    h->count++;
}

/* h->mutex held. Zero means "accepted", so it is never handed out. */
static Uint32
next_seq(struct EventHooks *h)
{
    if (++h->seq == 0) {
        h->seq = 1;
    }
    return h->seq;
}

/* Runs on any thread, possibly without a Python thread state. */
static bool SDLCALL
event_hook(void *userdata, SDL_Event *ev)
{
    struct EventHooks *h = (struct EventHooks *)userdata;
    SDL_LockMutex(h->mutex);
    Uint32 seq = next_seq(h);
    ev->common.reserved = h->filtering ? seq : 0;
    if (h->filtering || h->watching) {
        pending_append(h, ev, seq, h->watching);
    }
    SDL_UnlockMutex(h->mutex);
    return true;
}

typedef struct {
    struct EventHooks *h;
    bool all;
} StampQuery;

/* Submit already queued events to a newly installed filter. */
static bool SDLCALL
stamp_queued_cb(void *userdata, SDL_Event *ev)
{
    StampQuery *query = (StampQuery *)userdata;
    if (ev->type != SDL_EVENT_POLL_SENTINEL && (query->all || ev->common.reserved == 0)) {
        SDL_LockMutex(query->h->mutex);
        ev->common.reserved = next_seq(query->h);
        pending_append(query->h, ev, ev->common.reserved, false);
        SDL_UnlockMutex(query->h->mutex);
    }
    return true;
}

typedef struct {
    Uint32 seq;
    bool keep;
} VerdictQuery;

static bool SDLCALL
apply_verdict_cb(void *userdata, SDL_Event *ev)
{
    const VerdictQuery *query = (const VerdictQuery *)userdata;
    if (ev->type == SDL_EVENT_POLL_SENTINEL || ev->common.reserved != query->seq) {
        return true;
    }
    ev->common.reserved = 0;
    return query->keep;
}

/* PYSDL3_LOCK held. Bring the SDL watch in line with the Python callbacks. */
static bool
hooks_update(struct EventHooks *h)
{
    bool wanted = h->filter || h->watchers;
    SDL_LockMutex(h->mutex);
    h->filtering = h->filter != NULL;
    h->watching = h->watchers != NULL;
    SDL_UnlockMutex(h->mutex);
    if (wanted && !h->installed) {
        h->installed = SDL_AddEventWatch(event_hook, h);
        return h->installed;
    }
    if (!wanted && h->installed) {
        SDL_RemoveEventWatch(event_hook, h);
        h->installed = false;
    }
    return true;
}

static void
pending_clear(struct EventHooks *h)
{
    SDL_LockMutex(h->mutex);
    EventNode *head = h->head;
    h->head = NULL;
    h->tail = NULL;
    h->count = 0;
    SDL_UnlockMutex(h->mutex);
    event_nodes_free(head);
}

/* PYSDL3_LOCK held. */
static bool
in_callback(const struct EventHooks *h, bool app)
{
    unsigned long thread = PyThread_get_thread_ident();
    for (const CallbackFrame *frame = h->frames; frame; frame = frame->next) {
        if (frame->thread == thread && frame->app == app) {
            return true;
        }
    }
    return false;
}

/* PYSDL3_LOCK held. */
static void
frame_push(struct EventHooks *h, CallbackFrame *frame, bool app)
{
    frame->thread = PyThread_get_thread_ident();
    frame->app = app;
    frame->next = h->frames;
    h->frames = frame;
}

/* PYSDL3_LOCK held. */
static void
frame_pop(struct EventHooks *h, const CallbackFrame *frame)
{
    CallbackFrame **link = &h->frames;
    while (*link && *link != frame) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = frame->next;
    }
}

/* ---- Running Python callbacks (no lock held) ---- */

/* True if the event is accepted; a failing filter accepts. */
static bool
run_filter(ModuleState *st, PyObject *event)
{
    PYSDL3_LOCK(st);
    PyObject *filter = st->events->filter;
    Py_XINCREF(filter);
    PYSDL3_UNLOCK(st);
    if (!filter) {
        return true;
    }
    PyObject *res = PyObject_CallFunctionObjArgs(filter, event, NULL);
    int truth = res ? PyObject_IsTrue(res) : -1;
    Py_XDECREF(res);
    if (truth < 0) {
        PyErr_WriteUnraisable(filter);
    }
    Py_DECREF(filter);
    return truth != 0;
}

static void
run_watchers(ModuleState *st, PyObject *event)
{
    struct EventHooks *h = st->events;
    PYSDL3_LOCK(st);
    PyObject *watchers = h->watchers;
    Py_XINCREF(watchers);
    PYSDL3_UNLOCK(st);
    if (!watchers) {
        return;
    }
    for (Py_ssize_t i = 0; i < PyTuple_GET_SIZE(watchers); i++) {
        PyObject *callback = PyTuple_GET_ITEM(watchers, i);
        /* An earlier callback may have removed this one. */
        bool registered = false;
        PYSDL3_LOCK(st);
        Py_ssize_t count = h->watchers ? PyTuple_GET_SIZE(h->watchers) : 0;
        for (Py_ssize_t j = 0; j < count && !registered; j++) {
            registered = PyTuple_GET_ITEM(h->watchers, j) == callback;
        }
        PYSDL3_UNLOCK(st);
        if (!registered) {
            continue;
        }
        PyObject *res = PyObject_CallFunctionObjArgs(callback, event, NULL);
        if (!res) {
            PyErr_WriteUnraisable(callback);
        }
        Py_XDECREF(res);
    }
    Py_DECREF(watchers);
}

enum { VERDICT_UNKNOWN = -1, VERDICT_REJECTED = 0, VERDICT_ACCEPTED = 1 };

/* Run the filter and the watchers on the pending events, in order. Returns the
   verdict on event `target`, or VERDICT_UNKNOWN if it was not pending. Does
   nothing inside a filter or watcher: those events wait for the next call, so
   callbacks neither nest nor loop on the events they push. */
static int
events_dispatch(ModuleState *st, Uint32 target)
{
    struct EventHooks *h = st->events;
    CallbackFrame frame;
    int verdict = VERDICT_UNKNOWN;

    SDL_LockMutex(h->mutex);
    bool empty = h->head == NULL;
    Uint32 last = h->seq;
    SDL_UnlockMutex(h->mutex);
    if (empty) {
        return verdict;
    }
    PYSDL3_LOCK(st);
    bool nested = in_callback(h, false);
    if (!nested) {
        frame_push(h, &frame, false);
    }
    PYSDL3_UNLOCK(st);
    if (nested) {
        return verdict;
    }

    for (bool done = false; !done;) {
        SDL_LockMutex(h->mutex);
        EventNode *node = h->head;
        if (node) {
            h->head = node->next;
            if (!h->head) {
                h->tail = NULL;
            }
            h->count--;
        }
        SDL_UnlockMutex(h->mutex);
        if (!node) {
            break;
        }
        const Uint32 seq = node->seq;
        const bool watch = node->watch;
        done = seq == last;
        PyObject *event = event_from_owned(st, &node->ev);
        SDL_free(node);
        if (!event) {
            PyErr_WriteUnraisable(NULL);
        }
        VerdictQuery query = {seq, event ? run_filter(st, event) : true};
        PYSDL3_LOCK(st);
        /* A filter that removed itself still gets its rejection applied. */
        if (h->filtering || !query.keep) {
            SDL_FilterEvents(apply_verdict_cb, &query);
        }
        PYSDL3_UNLOCK(st);
        if (seq == target) {
            verdict = query.keep ? VERDICT_ACCEPTED : VERDICT_REJECTED;
        }
        if (event && query.keep && watch) {
            run_watchers(st, event);
        }
        Py_XDECREF(event);
    }

    PYSDL3_LOCK(st);
    frame_pop(h, &frame);
    PYSDL3_UNLOCK(st);
    return verdict;
}

/* Decide on an event already removed from the queue. `seq` is its stamp, or 0
   if it needs no filtering. */
static bool
event_accept(ModuleState *st, PyObject *event, Uint32 seq)
{
    int verdict = events_dispatch(st, seq);
    if (seq != 0 && verdict == VERDICT_UNKNOWN) {
        /* Its pending record is gone (another thread has it, or the list
           overflowed): ask again rather than let the event bypass the filter. */
        return run_filter(st, event);
    }
    return verdict != VERDICT_REJECTED;
}

/* ---- Hooks for init.c, app.c and module.c ---- */

int
pysdl3_events_init(ModuleState *st)
{
    struct EventHooks *h = (struct EventHooks *)SDL_calloc(1, sizeof(*h));
    if (!h) {
        PyErr_NoMemory();
        return -1;
    }
    h->mutex = SDL_CreateMutex();
    if (!h->mutex) {
        SDL_free(h);
        PyErr_NoMemory();
        return -1;
    }
    h->string_limit = 64;
    st->events = h;
    return 0;
}

void
pysdl3_events_clear(ModuleState *st)
{
    if (st->events) {
        PyObject *filter = st->events->filter;
        PyObject *watchers = st->events->watchers;
        st->events->filter = NULL;
        st->events->watchers = NULL;
        hooks_update(st->events);
        Py_XDECREF(filter);
        Py_XDECREF(watchers);
    }
}

void
pysdl3_events_free(ModuleState *st)
{
    struct EventHooks *h = st->events;
    if (!h) {
        return;
    }
    if (h->installed) {
        SDL_RemoveEventWatch(event_hook, h);
    }
    /* A daemon thread may still be inside SDL_WaitEventTimeout at interpreter
       exit; leak the struct it will touch when it returns. */
    if (SDL_GetAtomicInt(&h->waiters) == 0) {
        pending_clear(h);
        pushed_strings_free(h->strings);
        SDL_DestroyMutex(h->mutex);
        SDL_free(h);
    }
    st->events = NULL;
}

void
pysdl3_events_before_quit(ModuleState *st)
{
    /* Holding PYSDL3_LOCK keeps new waiters out; current ones leave within one
       slice and need neither the lock nor the GIL to do so. */
    while (SDL_GetAtomicInt(&st->events->waiters) > 0) {
        SDL_Delay(1);
    }
}

void
pysdl3_events_after_quit(ModuleState *st, PyObject *released[2])
{
    struct EventHooks *h = st->events;
    released[0] = NULL;
    released[1] = NULL;
    if (SDL_WasInit(SDL_INIT_EVENTS)) {
        return;
    }
    /* SDL dropped its queue and watch list together with the subsystem. */
    released[0] = h->filter;
    released[1] = h->watchers;
    h->filter = NULL;
    h->watchers = NULL;
    hooks_update(h);
    pending_clear(h);
    if (h->app_running) {
        /* Only inside the event callback is SDL iterating over a batch. */
        for (const CallbackFrame *frame = h->frames; frame; frame = frame->next) {
            h->app_stale = h->app_stale || frame->app;
        }
        return;
    }
    pushed_strings_free(h->strings);
    h->strings = NULL;
    h->string_count = 0;
}

void
pysdl3_events_app_begin(ModuleState *st)
{
    PYSDL3_LOCK(st);
    st->events->app_running = true;
    st->events->app_stale = false;
    PYSDL3_UNLOCK(st);
}

void
pysdl3_events_app_end(ModuleState *st)
{
    /* SDL_EnterAppMainCallbacks() ends with SDL_Quit(). */
    PyObject *released[2];
    PYSDL3_LOCK(st);
    st->events->app_running = false;
    pysdl3_events_after_quit(st, released);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
}

/* Run the callbacks of file dialogs and tray entries (ui_system.c). Not inside a
   filter or watcher, whose exceptions are not reported to a caller. */
static int
events_dispatch_ui(ModuleState *st)
{
    PYSDL3_LOCK(st);
    bool nested = in_callback(st->events, false);
    PYSDL3_UNLOCK(st);
    return nested ? 0 : pysdl3_ui_dispatch(st);
}

int
pysdl3_events_app_iterate(ModuleState *st)
{
    /* The batch of events is over. */
    PYSDL3_LOCK(st);
    st->events->app_stale = false;
    PYSDL3_UNLOCK(st);
    events_dispatch(st, 0);
    return events_dispatch_ui(st);
}

PyObject *
pysdl3_events_app_call(ModuleState *st, PyObject *callback, const SDL_Event *ev)
{
    struct EventHooks *h = st->events;
    CallbackFrame frame;
    PYSDL3_LOCK(st);
    bool stale = h->app_stale;
    Uint32 seq = h->filtering ? ev->common.reserved : 0;
    if (!stale) {
        frame_push(h, &frame, true);
    }
    PYSDL3_UNLOCK(st);
    if (stale) {
        Py_RETURN_NONE;
    }
    PyObject *res = NULL;
    PyObject *event = pysdl3_event_from_sdl(st, ev);
    if (event) {
        if (event_accept(st, event, seq)) {
            res = PyObject_CallFunctionObjArgs(callback, event, NULL);
        } else {
            res = Py_NewRef(Py_None);
        }
        Py_DECREF(event);
    }
    PYSDL3_LOCK(st);
    frame_pop(h, &frame);
    PYSDL3_UNLOCK(st);
    return res;
}

/* ---- Queue access ---- */

typedef struct {
    bool filtering;
    Uint32 first;
    Uint32 last;
    int limit; /* negative: no limit */
    bool remove;
    int count;
    SDL_Event *out;   /* receives the last match, or NULL */
    EventNode **link; /* receives copies of every match, or NULL */
} QueueQuery;

/* Visit queued events, hiding those the Python filter has not accepted yet. */
static bool SDLCALL
queue_query_cb(void *userdata, SDL_Event *ev)
{
    QueueQuery *query = (QueueQuery *)userdata;
    if (ev->type == SDL_EVENT_POLL_SENTINEL || ev->type < query->first || ev->type > query->last ||
        (query->limit >= 0 && query->count >= query->limit) ||
        (query->filtering && ev->common.reserved != 0)) {
        return true;
    }
    query->count++;
    if (query->out) {
        *query->out = *ev;
    }
    if (query->link) {
        EventNode *node = event_node_new(ev);
        if (node) {
            *query->link = node;
            query->link = &node->next;
        }
    }
    return !query->remove;
}

/* Return the next event, a new reference to None if
   there is none, or NULL with an exception set. */
static PyObject *
events_poll(ModuleState *st)
{
    struct EventHooks *h = st->events;
    for (;;) {
        SDL_Event ev;
        bool got;
        Uint32 seq = 0;
        /* May raise, so not while an event is already out of the queue. */
        if (events_dispatch_ui(st) < 0) {
            return NULL;
        }
        PYSDL3_LOCK(st);
        bool nested = in_callback(h, false);
        bool in_app = in_callback(h, true);
        if (nested || in_app) {
            /* Pumping would free the strings of the event batch SDL is
               iterating over in app_run; SDL pumps by itself there. */
            if (!in_app) {
                SDL_PumpEvents();
            }
            QueueQuery query = {
                h->filtering && nested, SDL_EVENT_FIRST, SDL_EVENT_LAST, 1, true, 0, &ev, NULL};
            SDL_FilterEvents(queue_query_cb, &query);
            got = query.count > 0;
        } else {
            got = SDL_PollEvent(&ev);
        }
        if (got) {
            seq = h->filtering ? ev.common.reserved : 0;
            event_own(&ev);
        } else {
            pushed_strings_sweep(h);
        }
        PYSDL3_UNLOCK(st);
        if (!got) {
            events_dispatch(st, 0);
            if (events_dispatch_ui(st) < 0) { /* results that arrived while pumping */
                return NULL;
            }
            Py_RETURN_NONE;
        }
        PyObject *event = event_from_owned(st, &ev);
        if (!event || event_accept(st, event, seq)) {
            return event;
        }
        Py_DECREF(event);
    }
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
    PyObject *event = events_poll(st);
    if (event == Py_None) {
        Py_DECREF(event);
        return NULL; /* StopIteration: queue is empty */
    }
    return event;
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

void
pysdl3_events_pump(ModuleState *st)
{
    PYSDL3_LOCK(st);
    if (!in_callback(st->events, true)) { /* see events_poll() */
        SDL_PumpEvents();
    }
    PYSDL3_UNLOCK(st);
    events_dispatch(st, 0);
}

static PyObject *
sdl_py_pump_events(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    pysdl3_events_pump(st);
    if (events_dispatch_ui(st) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_poll_event(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    return st ? events_poll(st) : NULL;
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
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:wait_event", kwlist, &timeout_ms)) {
        return NULL;
    }
    struct EventHooks *h = st->events;
    const Uint64 start = SDL_GetTicks();
    for (;;) {
        PyObject *event = events_poll(st);
        if (event != Py_None) {
            return event;
        }
        Sint32 slice = WAIT_SLICE_MS;
        if (timeout_ms >= 0) {
            Uint64 elapsed = SDL_GetTicks() - start;
            if (elapsed >= (Uint64)timeout_ms) {
                return event;
            }
            slice = (Sint32)SDL_min((Uint64)slice, (Uint64)timeout_ms - elapsed);
        }
        if (PyErr_CheckSignals() < 0) {
            Py_DECREF(event);
            return NULL;
        }
        PYSDL3_LOCK(st);
        bool active = SDL_WasInit(SDL_INIT_EVENTS) != 0;
        /* Inside a callback the queue may hold events events_poll() hides, which
           would end a native wait at once. */
        bool native = active && !in_callback(h, false) && !in_callback(h, true);
        if (native) {
            SDL_AddAtomicInt(&h->waiters, 1);
        }
        PYSDL3_UNLOCK(st);
        if (!active) {
            return event;
        }
        Py_DECREF(event);
        /* A long wait must not block other threads, so it runs without the
           module lock and the GIL. It only waits: the event stays queued and is
           popped above with the lock held. */
        Py_BEGIN_ALLOW_THREADS;
        if (native) {
            SDL_WaitEventTimeout(NULL, slice);
            SDL_AddAtomicInt(&h->waiters, -1);
        } else {
            SDL_Delay(1);
        }
        Py_END_ALLOW_THREADS;
    }
}

/* Encode a str for a pushed event; *out stays NULL when `text` is NULL. */
static int
pushed_string_new(PyObject *text, PushedString **out)
{
    *out = NULL;
    if (!text) {
        return 0;
    }
    PyObject *bytes = PyUnicode_AsEncodedString(text, "utf-8", "surrogateescape");
    if (!bytes) {
        return -1;
    }
    size_t size = (size_t)PyBytes_GET_SIZE(bytes) + 1;
    PushedString *string = (PushedString *)SDL_malloc(offsetof(PushedString, data) + size);
    if (!string) {
        Py_DECREF(bytes);
        PyErr_NoMemory();
        return -1;
    }
    string->next = NULL;
    SDL_memcpy(string->data, PyBytes_AS_STRING(bytes), size);
    Py_DECREF(bytes);
    *out = string;
    return 0;
}

static void
pushed_string_link(struct EventHooks *h, PushedString *string)
{
    if (string) {
        string->next = h->strings;
        h->strings = string;
        h->string_count++;
    }
}

PyDoc_STRVAR(sdl_push_event_doc,
             "push_event(event) -> bool\n\n"
             "Add a copy of an Event to the queue, filling in its timestamp if it is 0.\n"
             "Return False if the event filter rejected it. Safe to call from any thread.");

static PyObject *
sdl_py_push_event(PyObject *self, PyObject *arg)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    if (Py_TYPE(arg) != (PyTypeObject *)st->t_event) {
        PyErr_Format(PyExc_TypeError, "push_event() argument must be sdl3.Event, not %.100s",
                     Py_TYPE(arg)->tp_name);
        return NULL;
    }
    const SdlEventObject *event = (const SdlEventObject *)arg;
    SDL_Event ev = event->event;
    /* SDL never queues the lifecycle events: app_run would run its event callback
       from inside SDL_PushEvent(), with PYSDL3_LOCK held. */
    if (ev.type == SDL_EVENT_FIRST || ev.type == SDL_EVENT_POLL_SENTINEL ||
        ev.type == EVENT_TYPE_SYSWM ||
        (ev.type >= SDL_EVENT_TERMINATING && ev.type <= SDL_EVENT_DID_ENTER_FOREGROUND)) {
        PyErr_Format(PyExc_ValueError, "events of type 0x%x cannot be pushed",
                     (unsigned int)ev.type);
        return NULL;
    }
    PushedString *text = NULL;
    PushedString *source = NULL;
    if (pushed_string_new(event->text, &text) < 0 ||
        pushed_string_new(event->source, &source) < 0) {
        SDL_free(text);
        return NULL;
    }
    if (text) {
        *event_text_slot(&ev) = text->data;
    }
    if (source) {
        *event_source_slot(&ev) = source->data;
    }

    struct EventHooks *h = st->events;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE] = "";
    bool ok = false;
    Uint32 seq = 0;
    PYSDL3_LOCK(st);
    if (!SDL_WasInit(SDL_INIT_EVENTS)) {
        SDL_snprintf(errbuf, sizeof errbuf, "The event subsystem is not initialized");
    } else {
        SDL_ClearError();
        ok = SDL_PushEvent(&ev);
        if (ok) {
            seq = h->filtering ? ev.common.reserved : 0;
            pushed_string_link(h, text);
            pushed_string_link(h, source);
            if (h->string_count > h->string_limit) {
                pushed_strings_sweep(h);
            }
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        SDL_free(text);
        SDL_free(source);
    }
    int verdict = events_dispatch(st, seq);
    if (!ok && errbuf[0]) {
        return pysdl3_raise(st, errbuf);
    }
    return PyBool_FromLong(ok && verdict != VERDICT_REJECTED);
}

/* "O&" converter for event types. */
static int
event_type_converter(PyObject *value, void *out)
{
    long long number;
    if (event_parse_int(value, "type", 0, EVENT_TYPE_MAX, &number) < 0) {
        return 0;
    }
    *(Uint32 *)out = (Uint32)number;
    return 1;
}

PyDoc_STRVAR(sdl_peek_events_doc,
             "peek_events(min_type=0, max_type=0xFFFF, max_events=-1) -> list[Event]\n\n"
             "Return queued events in a type range without removing them. Does not pump:\n"
             "call pump_events() first to see new events. A negative max_events means all.");

static PyObject *
sdl_py_peek_events(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"min_type", "max_type", "max_events", NULL};
    Uint32 first = SDL_EVENT_FIRST;
    Uint32 last = SDL_EVENT_LAST;
    int limit = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|O&O&i:peek_events", kwlist, event_type_converter,
                                     &first, event_type_converter, &last, &limit)) {
        return NULL;
    }
    events_dispatch(st, 0);
    EventNode *nodes = NULL;
    PYSDL3_LOCK(st);
    QueueQuery query = {st->events->filtering, first, last, limit, false, 0, NULL, &nodes};
    SDL_FilterEvents(queue_query_cb, &query);
    PYSDL3_UNLOCK(st);
    PyObject *list = PyList_New(0);
    for (EventNode *node = nodes; list && node; node = node->next) {
        PyObject *event = event_from_owned(st, &node->ev);
        if (!event || PyList_Append(list, event) < 0) {
            Py_CLEAR(list);
        }
        Py_XDECREF(event);
    }
    event_nodes_free(nodes);
    return list;
}

static PyObject *
sdl_py_has_event(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"type", NULL};
    Uint32 type;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:has_event", kwlist, event_type_converter,
                                     &type)) {
        return NULL;
    }
    events_dispatch(st, 0);
    PYSDL3_LOCK(st);
    QueueQuery query = {st->events->filtering, type, type, 1, false, 0, NULL, NULL};
    SDL_FilterEvents(queue_query_cb, &query);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(query.count > 0);
}

static PyObject *
flush_range(ModuleState *st, Uint32 first, Uint32 last)
{
    /* Watchers see events even if they are flushed. */
    events_dispatch(st, 0);
    PYSDL3_LOCK(st);
    SDL_FlushEvents(first, last);
    pushed_strings_sweep(st->events);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_flush_event(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"type", NULL};
    Uint32 type;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:flush_event", kwlist, event_type_converter,
                                     &type)) {
        return NULL;
    }
    return flush_range(st, type, type);
}

static PyObject *
sdl_py_flush_events(PyObject *self, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"min_type", "max_type", NULL};
    Uint32 first = SDL_EVENT_FIRST;
    Uint32 last = SDL_EVENT_LAST;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|O&O&:flush_events", kwlist, event_type_converter,
                                     &first, event_type_converter, &last)) {
        return NULL;
    }
    return flush_range(st, first, last);
}

/* ---- Filter and watchers ---- */

PyDoc_STRVAR(sdl_set_event_filter_doc,
             "set_event_filter(callback) -> None\n\n"
             "Install callback(event) -> bool as the event filter, or remove it with None.\n"
             "Events for which it returns a false value are dropped before they reach\n"
             "watchers or the queue; events already queued are filtered too.\n\n"
             "Callbacks run inside the sdl3 event functions (pump, poll, wait, push, peek,\n"
             "has, flush), in the calling thread, and may use sdl3 freely. An exception goes\n"
             "to sys.unraisablehook and the event is kept. quit() removes the filter.");

static PyObject *
sdl_py_set_event_filter(PyObject *self, PyObject *callback)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    if (callback != Py_None && !PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "event filter must be callable or None");
        return NULL;
    }
    struct EventHooks *h = st->events;
    PyObject *filter = callback == Py_None ? NULL : Py_NewRef(callback);
    PyObject *old = filter;
    const char *errmsg = NULL;
    /* Earlier events belong to the previous filter. */
    events_dispatch(st, 0);
    PYSDL3_LOCK(st);
    if (filter && !SDL_WasInit(SDL_INIT_EVENTS)) {
        errmsg = "The event subsystem is not initialized";
    } else {
        StampQuery query = {h, h->filter == NULL};
        old = h->filter;
        h->filter = filter;
        if (!hooks_update(h)) {
            h->filter = old;
            hooks_update(h);
            old = filter;
            errmsg = "Could not install the event filter";
        } else if (filter) {
            SDL_FilterEvents(stamp_queued_cb, &query);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(old);
    if (errmsg) {
        return pysdl3_raise(st, errmsg);
    }
    events_dispatch(st, 0);
    Py_RETURN_NONE;
}

/* Replace the watcher tuple if it is still `expected`. Returns 1 on success, 0
   if another thread changed it first, -1 with an exception set. Steals
   `watchers`. */
static int
watchers_replace(ModuleState *st, PyObject *expected, PyObject *watchers)
{
    struct EventHooks *h = st->events;
    PyObject *garbage = watchers;
    const char *errmsg = NULL;
    int replaced = 0;
    PYSDL3_LOCK(st);
    if (watchers && !SDL_WasInit(SDL_INIT_EVENTS)) {
        errmsg = "The event subsystem is not initialized";
    } else if (h->watchers == expected) {
        garbage = expected;
        h->watchers = watchers;
        replaced = 1;
        if (!hooks_update(h)) {
            h->watchers = expected;
            hooks_update(h);
            garbage = watchers;
            errmsg = "Could not install the event watcher";
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(garbage);
    if (errmsg) {
        pysdl3_raise(st, errmsg);
        return -1;
    }
    return replaced;
}

static PyObject *
watchers_get(ModuleState *st)
{
    PYSDL3_LOCK(st);
    PyObject *watchers = st->events->watchers;
    Py_XINCREF(watchers);
    PYSDL3_UNLOCK(st);
    return watchers;
}

PyDoc_STRVAR(sdl_add_event_watch_doc,
             "add_event_watch(callback) -> None\n\n"
             "Call callback(event) for every event added to the queue, in registration\n"
             "order; its result is ignored. Callbacks run under the same conditions as the\n"
             "event filter (see set_event_filter). quit() removes all watchers.");

static PyObject *
sdl_py_add_event_watch(PyObject *self, PyObject *callback)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "event watcher must be callable");
        return NULL;
    }
    /* A new watcher does not see earlier events. */
    events_dispatch(st, 0);
    int done = 0;
    while (!done) {
        PyObject *current = watchers_get(st);
        Py_ssize_t count = current ? PyTuple_GET_SIZE(current) : 0;
        PyObject *updated = PyTuple_New(count + 1);
        if (!updated) {
            Py_XDECREF(current);
            return NULL;
        }
        for (Py_ssize_t i = 0; i < count; i++) {
            PyTuple_SET_ITEM(updated, i, Py_NewRef(PyTuple_GET_ITEM(current, i)));
        }
        PyTuple_SET_ITEM(updated, count, Py_NewRef(callback));
        done = watchers_replace(st, current, updated);
        Py_XDECREF(current);
    }
    if (done < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(sdl_remove_event_watch_doc,
             "remove_event_watch(callback) -> bool\n\n"
             "Remove a watcher added with add_event_watch(). Return False if it was not\n"
             "registered. May be called from inside a callback.");

static PyObject *
sdl_py_remove_event_watch(PyObject *self, PyObject *callback)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int done = 0;
    while (!done) {
        PyObject *current = watchers_get(st);
        Py_ssize_t count = current ? PyTuple_GET_SIZE(current) : 0;
        Py_ssize_t found = -1;
        /* Compare by equality: every access to a bound method is a new object. */
        for (Py_ssize_t i = 0; i < count && found < 0; i++) {
            int equal = PyObject_RichCompareBool(PyTuple_GET_ITEM(current, i), callback, Py_EQ);
            if (equal < 0) {
                Py_DECREF(current);
                return NULL;
            }
            if (equal) {
                found = i;
            }
        }
        if (found < 0) {
            Py_XDECREF(current);
            Py_RETURN_FALSE;
        }
        PyObject *updated = NULL; /* no watchers left */
        if (count > 1) {
            updated = PyTuple_New(count - 1);
            if (!updated) {
                Py_DECREF(current);
                return NULL;
            }
            for (Py_ssize_t i = 0, j = 0; i < count; i++) {
                if (i != found) {
                    PyTuple_SET_ITEM(updated, j, Py_NewRef(PyTuple_GET_ITEM(current, i)));
                    j++;
                }
            }
        }
        done = watchers_replace(st, current, updated);
        Py_DECREF(current);
    }
    if (done < 0) {
        return NULL;
    }
    Py_RETURN_TRUE;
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
     "(negative waits forever). Other threads keep running meanwhile."},
    {"push_event", sdl_py_push_event, METH_O, sdl_push_event_doc},
    {"peek_events", (PyCFunction)(void (*)(void))sdl_py_peek_events, METH_VARARGS | METH_KEYWORDS,
     sdl_peek_events_doc},
    {"has_event", (PyCFunction)(void (*)(void))sdl_py_has_event, METH_VARARGS | METH_KEYWORDS,
     "has_event(type) -> bool\n\nReturn whether an event of this type is queued. Does not pump."},
    {"flush_event", (PyCFunction)(void (*)(void))sdl_py_flush_event, METH_VARARGS | METH_KEYWORDS,
     "flush_event(type) -> None\n\nDiscard all queued events of one type."},
    {"flush_events", (PyCFunction)(void (*)(void))sdl_py_flush_events, METH_VARARGS | METH_KEYWORDS,
     "flush_events(min_type=0, max_type=0xFFFF) -> None\n\nDiscard all queued events in a range of "
     "types."},
    {"set_event_filter", sdl_py_set_event_filter, METH_O, sdl_set_event_filter_doc},
    {"add_event_watch", sdl_py_add_event_watch, METH_O, sdl_add_event_watch_doc},
    {"remove_event_watch", sdl_py_remove_event_watch, METH_O, sdl_remove_event_watch_doc},
    {NULL, NULL, 0, NULL}};

PyDoc_STRVAR(event_doc,
             "Event(type=0, *, timestamp=0, **fields)\n\n"
             "An immutable snapshot of an SDL_Event. Construct one to pass to push_event();\n"
             "fields are the attributes that apply to the event type, for example\n"
             "Event(EVENT_MOUSE_WHEEL, wheel_y=1.0).");

/* clang-format off */
#define EVENT_CONSTANT(NAME) {"EVENT_" #NAME, SDL_EVENT_##NAME}
/* clang-format on */

static const struct {
    const char *name;
    long value;
} event_constants[] = {
    EVENT_CONSTANT(QUIT),
    EVENT_CONSTANT(WINDOW_SHOWN),
    EVENT_CONSTANT(WINDOW_HIDDEN),
    EVENT_CONSTANT(WINDOW_EXPOSED),
    EVENT_CONSTANT(WINDOW_MOVED),
    EVENT_CONSTANT(WINDOW_RESIZED),
    EVENT_CONSTANT(WINDOW_PIXEL_SIZE_CHANGED),
    EVENT_CONSTANT(WINDOW_METAL_VIEW_RESIZED),
    EVENT_CONSTANT(WINDOW_MINIMIZED),
    EVENT_CONSTANT(WINDOW_MAXIMIZED),
    EVENT_CONSTANT(WINDOW_RESTORED),
    EVENT_CONSTANT(WINDOW_MOUSE_ENTER),
    EVENT_CONSTANT(WINDOW_MOUSE_LEAVE),
    EVENT_CONSTANT(WINDOW_FOCUS_GAINED),
    EVENT_CONSTANT(WINDOW_FOCUS_LOST),
    EVENT_CONSTANT(WINDOW_CLOSE_REQUESTED),
    EVENT_CONSTANT(WINDOW_HIT_TEST),
    EVENT_CONSTANT(WINDOW_ICCPROF_CHANGED),
    EVENT_CONSTANT(WINDOW_DISPLAY_CHANGED),
    EVENT_CONSTANT(WINDOW_DISPLAY_SCALE_CHANGED),
    EVENT_CONSTANT(WINDOW_SAFE_AREA_CHANGED),
    EVENT_CONSTANT(WINDOW_OCCLUDED),
    EVENT_CONSTANT(WINDOW_ENTER_FULLSCREEN),
    EVENT_CONSTANT(WINDOW_LEAVE_FULLSCREEN),
    EVENT_CONSTANT(WINDOW_DESTROYED),
    EVENT_CONSTANT(WINDOW_HDR_STATE_CHANGED),
    EVENT_CONSTANT(KEY_DOWN),
    EVENT_CONSTANT(KEY_UP),
    EVENT_CONSTANT(TEXT_EDITING),
    EVENT_CONSTANT(TEXT_INPUT),
    EVENT_CONSTANT(MOUSE_MOTION),
    EVENT_CONSTANT(MOUSE_BUTTON_DOWN),
    EVENT_CONSTANT(MOUSE_BUTTON_UP),
    EVENT_CONSTANT(MOUSE_WHEEL),
    EVENT_CONSTANT(JOYSTICK_ADDED),
    EVENT_CONSTANT(JOYSTICK_REMOVED),
    EVENT_CONSTANT(GAMEPAD_ADDED),
    EVENT_CONSTANT(GAMEPAD_REMOVED),
    EVENT_CONSTANT(FINGER_DOWN),
    EVENT_CONSTANT(FINGER_UP),
    EVENT_CONSTANT(FINGER_MOTION),
    EVENT_CONSTANT(FINGER_CANCELED),
    EVENT_CONSTANT(PINCH_BEGIN),
    EVENT_CONSTANT(PINCH_UPDATE),
    EVENT_CONSTANT(PINCH_END),
    EVENT_CONSTANT(DROP_FILE),
    EVENT_CONSTANT(DROP_TEXT),
    EVENT_CONSTANT(DROP_BEGIN),
    EVENT_CONSTANT(DROP_COMPLETE),
    EVENT_CONSTANT(DROP_POSITION),
    EVENT_CONSTANT(SENSOR_UPDATE),
    EVENT_CONSTANT(PEN_PROXIMITY_IN),
    EVENT_CONSTANT(PEN_PROXIMITY_OUT),
    EVENT_CONSTANT(PEN_DOWN),
    EVENT_CONSTANT(PEN_UP),
    EVENT_CONSTANT(PEN_BUTTON_DOWN),
    EVENT_CONSTANT(PEN_BUTTON_UP),
    EVENT_CONSTANT(PEN_MOTION),
    EVENT_CONSTANT(PEN_AXIS),
    EVENT_CONSTANT(USER),
    {"MOUSEWHEEL_NORMAL", SDL_MOUSEWHEEL_NORMAL},
    {"MOUSEWHEEL_FLIPPED", SDL_MOUSEWHEEL_FLIPPED},
};

#undef EVENT_CONSTANT

int
sdl_events_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st || pysdl3_events_init(st) < 0) {
        return -1;
    }
    st->t_event = pysdl3_type_from_module(m, &(PyType_Spec){
                                                 "sdl3.Event",
                                                 sizeof(SdlEventObject),
                                                 0,
                                                 Py_TPFLAGS_DEFAULT,
                                                 (PyType_Slot[]){
                                                     {Py_tp_doc, (void *)event_doc},
                                                     {Py_tp_repr, event_repr},
                                                     {Py_tp_getset, event_getset},
                                                     {Py_tp_new, event_new},
                                                     {Py_tp_dealloc, event_dealloc},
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
    for (size_t i = 0; i < SDL_arraysize(event_constants); i++) {
        if (PyModule_AddIntConstant(m, event_constants[i].name, event_constants[i].value) < 0) {
            return -1;
        }
    }
    return 0;
}
