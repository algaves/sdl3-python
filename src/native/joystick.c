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

static PyTypeObject JoystickType;
static PyTypeObject GamepadType;

static PyObject *
id_list_to_pylist(SDL_JoystickID *ids)
{
    if (!ids) {
        return sdl_raise_error();
    }
    PyObject *list = PyList_New(0);
    if (!list) {
        SDL_free(ids);
        return NULL;
    }
    for (Py_ssize_t i = 0; ids[i] != 0; i++) {
        PyObject *item = PyLong_FromUnsignedLong((unsigned long)ids[i]);
        if (!item) {
            Py_DECREF(list);
            SDL_free(ids);
            return NULL;
        }
        if (PyList_Append(list, item) < 0) {
            Py_DECREF(item);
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
get_joysticks(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return id_list_to_pylist(SDL_GetJoysticks(NULL));
}

PyDoc_STRVAR(get_gamepads_doc,
    "get_gamepads() -> list[int]\n\nReturn the instance IDs of connected gamepads.");

static PyObject *
get_gamepads(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return id_list_to_pylist(SDL_GetGamepads(NULL));
}

static SDL_Joystick *
joystick_get(PyObject *self_obj)
{
    JoystickObject *self = (JoystickObject *)self_obj;
    if (self->gen != sdl_generation) {
        self->joy = NULL;
    }
    if (!self->joy) {
        PyErr_SetString(PyExc_ValueError, "Joystick is closed");
        return NULL;
    }
    return self->joy;
}

static SDL_Gamepad *
gamepad_get(PyObject *self_obj)
{
    GamepadObject *self = (GamepadObject *)self_obj;
    if (self->gen != sdl_generation) {
        self->pad = NULL;
    }
    if (!self->pad) {
        PyErr_SetString(PyExc_ValueError, "Gamepad is closed");
        return NULL;
    }
    return self->pad;
}

static PyObject *
Joystick_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

static int
Joystick_init(PyObject *self_obj, PyObject *args, PyObject *Py_UNUSED(kwds))
{
    unsigned int instance_id;
    if (!PyArg_ParseTuple(args, "I:Joystick", &instance_id)) {
        return -1;
    }
    JoystickObject *self = (JoystickObject *)self_obj;
    if (self->joy && self->gen == sdl_generation) {
        SDL_CloseJoystick(self->joy);
    }
    self->joy = SDL_OpenJoystick((SDL_JoystickID)instance_id);
    if (!self->joy) {
        self->gen = 0;
        sdl_raise_error();
        return -1;
    }
    self->gen = sdl_generation;
    return 0;
}

static void
Joystick_close_impl(JoystickObject *self)
{
    if (self->joy && self->gen == sdl_generation) {
        SDL_CloseJoystick(self->joy);
    }
    self->joy = NULL;
    self->gen = 0;
}

static void
Joystick_dealloc(PyObject *self_obj)
{
    Joystick_close_impl((JoystickObject *)self_obj);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Joystick_name_doc, "Joystick name (read-only).");

static PyObject *
Joystick_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Joystick *joy = joystick_get(self_obj);
    if (!joy) {
        return NULL;
    }
    const char *name = SDL_GetJoystickName(joy);
    if (!name) {
        return sdl_raise_error();
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Joystick_num_axes_doc, "Number of axes (read-only).");

static PyObject *
Joystick_get_num_axes(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Joystick *joy = joystick_get(self_obj);
    if (!joy) {
        return NULL;
    }
    int n = SDL_GetNumJoystickAxes(joy);
    if (n < 0) {
        return sdl_raise_error();
    }
    return PyLong_FromLong(n);
}

PyDoc_STRVAR(Joystick_num_buttons_doc, "Number of buttons (read-only).");

static PyObject *
Joystick_get_num_buttons(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Joystick *joy = joystick_get(self_obj);
    if (!joy) {
        return NULL;
    }
    int n = SDL_GetNumJoystickButtons(joy);
    if (n < 0) {
        return sdl_raise_error();
    }
    return PyLong_FromLong(n);
}

PyDoc_STRVAR(Joystick_get_axis_doc,
    "get_axis(axis: int) -> int\n\nReturn the current value of an axis.");

static PyObject *
Joystick_get_axis(PyObject *self_obj, PyObject *args)
{
    SDL_Joystick *joy = joystick_get(self_obj);
    if (!joy) {
        return NULL;
    }
    int axis;
    if (!PyArg_ParseTuple(args, "i:get_axis", &axis)) {
        return NULL;
    }
    /* SDL only checks the upper bound, so a negative index would read out of bounds. */
    if (axis < 0 || axis >= SDL_GetNumJoystickAxes(joy)) {
        PyErr_SetString(PyExc_ValueError, "axis out of range");
        return NULL;
    }
    return PyLong_FromLong(SDL_GetJoystickAxis(joy, axis));
}

PyDoc_STRVAR(Joystick_get_button_doc,
    "get_button(button: int) -> bool\n\nReturn whether a button is pressed.");

static PyObject *
Joystick_get_button(PyObject *self_obj, PyObject *args)
{
    SDL_Joystick *joy = joystick_get(self_obj);
    if (!joy) {
        return NULL;
    }
    int button;
    if (!PyArg_ParseTuple(args, "i:get_button", &button)) {
        return NULL;
    }
    if (button < 0 || button >= SDL_GetNumJoystickButtons(joy)) {
        PyErr_SetString(PyExc_ValueError, "button out of range");
        return NULL;
    }
    return PyBool_FromLong(SDL_GetJoystickButton(joy, button));
}

PyDoc_STRVAR(Joystick_close_doc, "close() -> None\n\nClose the joystick.");

static PyObject *
Joystick_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    Joystick_close_impl((JoystickObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Joystick_enter_doc,
    "__enter__() -> Joystick\n\nReturn self for use as a context manager.");

static PyObject *
Joystick_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (!joystick_get(self_obj)) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Joystick_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the joystick on context exit.");

static PyObject *
Joystick_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    Joystick_close_impl((JoystickObject *)self_obj);
    Py_RETURN_NONE;
}

static PyMethodDef Joystick_methods[] = {
    {"get_axis", Joystick_get_axis, METH_VARARGS, Joystick_get_axis_doc},
    {"get_button", Joystick_get_button, METH_VARARGS, Joystick_get_button_doc},
    {"close", Joystick_close, METH_NOARGS, Joystick_close_doc},
    {"__enter__", Joystick_enter, METH_NOARGS, Joystick_enter_doc},
    {"__exit__", Joystick_exit, METH_VARARGS, Joystick_exit_doc},
    {NULL, NULL, 0, NULL}
};

static PyGetSetDef Joystick_getset[] = {
    {"name", Joystick_get_name, NULL, Joystick_name_doc, NULL},
    {"num_axes", Joystick_get_num_axes, NULL, Joystick_num_axes_doc, NULL},
    {"num_buttons", Joystick_get_num_buttons, NULL, Joystick_num_buttons_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}
};

PyDoc_STRVAR(Joystick_doc,
    "Joystick(instance_id: int)\n\n"
    "An SDL3 joystick. Supports the context manager protocol, which closes the "
    "joystick on exit.");

static PyTypeObject JoystickType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.Joystick",
    .tp_doc = Joystick_doc,
    .tp_basicsize = sizeof(JoystickObject),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = Joystick_new,
    .tp_init = (initproc)Joystick_init,
    .tp_dealloc = Joystick_dealloc,
    .tp_methods = Joystick_methods,
    .tp_getset = Joystick_getset,
};

static PyObject *
Gamepad_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

static int
Gamepad_init(PyObject *self_obj, PyObject *args, PyObject *Py_UNUSED(kwds))
{
    unsigned int instance_id;
    if (!PyArg_ParseTuple(args, "I:Gamepad", &instance_id)) {
        return -1;
    }
    GamepadObject *self = (GamepadObject *)self_obj;
    if (self->pad && self->gen == sdl_generation) {
        SDL_CloseGamepad(self->pad);
    }
    self->pad = SDL_OpenGamepad((SDL_JoystickID)instance_id);
    if (!self->pad) {
        self->gen = 0;
        sdl_raise_error();
        return -1;
    }
    self->gen = sdl_generation;
    return 0;
}

static void
Gamepad_close_impl(GamepadObject *self)
{
    if (self->pad && self->gen == sdl_generation) {
        SDL_CloseGamepad(self->pad);
    }
    self->pad = NULL;
    self->gen = 0;
}

static void
Gamepad_dealloc(PyObject *self_obj)
{
    Gamepad_close_impl((GamepadObject *)self_obj);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Gamepad_name_doc, "Gamepad name (read-only).");

static PyObject *
Gamepad_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    SDL_Gamepad *pad = gamepad_get(self_obj);
    if (!pad) {
        return NULL;
    }
    const char *name = SDL_GetGamepadName(pad);
    if (!name) {
        return sdl_raise_error();
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Gamepad_get_axis_doc,
    "get_axis(axis: int) -> int\n\nReturn the current value of a gamepad axis.");

static PyObject *
Gamepad_get_axis(PyObject *self_obj, PyObject *args)
{
    SDL_Gamepad *pad = gamepad_get(self_obj);
    if (!pad) {
        return NULL;
    }
    int axis;
    if (!PyArg_ParseTuple(args, "i:get_axis", &axis)) {
        return NULL;
    }
    if (axis < 0 || axis >= SDL_GAMEPAD_AXIS_COUNT) {
        PyErr_SetString(PyExc_ValueError, "axis out of range");
        return NULL;
    }
    return PyLong_FromLong(SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)axis));
}

PyDoc_STRVAR(Gamepad_get_button_doc,
    "get_button(button: int) -> bool\n\nReturn whether a gamepad button is pressed.");

static PyObject *
Gamepad_get_button(PyObject *self_obj, PyObject *args)
{
    SDL_Gamepad *pad = gamepad_get(self_obj);
    if (!pad) {
        return NULL;
    }
    int button;
    if (!PyArg_ParseTuple(args, "i:get_button", &button)) {
        return NULL;
    }
    if (button < 0 || button >= SDL_GAMEPAD_BUTTON_COUNT) {
        PyErr_SetString(PyExc_ValueError, "button out of range");
        return NULL;
    }
    return PyBool_FromLong(SDL_GetGamepadButton(pad, (SDL_GamepadButton)button));
}

PyDoc_STRVAR(Gamepad_close_doc, "close() -> None\n\nClose the gamepad.");

static PyObject *
Gamepad_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    Gamepad_close_impl((GamepadObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Gamepad_enter_doc,
    "__enter__() -> Gamepad\n\nReturn self for use as a context manager.");

static PyObject *
Gamepad_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    if (!gamepad_get(self_obj)) {
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Gamepad_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the gamepad on context exit.");

static PyObject *
Gamepad_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    Gamepad_close_impl((GamepadObject *)self_obj);
    Py_RETURN_NONE;
}

static PyMethodDef Gamepad_methods[] = {
    {"get_axis", Gamepad_get_axis, METH_VARARGS, Gamepad_get_axis_doc},
    {"get_button", Gamepad_get_button, METH_VARARGS, Gamepad_get_button_doc},
    {"close", Gamepad_close, METH_NOARGS, Gamepad_close_doc},
    {"__enter__", Gamepad_enter, METH_NOARGS, Gamepad_enter_doc},
    {"__exit__", Gamepad_exit, METH_VARARGS, Gamepad_exit_doc},
    {NULL, NULL, 0, NULL}
};

static PyGetSetDef Gamepad_getset[] = {
    {"name", Gamepad_get_name, NULL, Gamepad_name_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}
};

PyDoc_STRVAR(Gamepad_doc,
    "Gamepad(instance_id: int)\n\n"
    "An SDL3 gamepad. Supports the context manager protocol, which closes the "
    "gamepad on exit.");

static PyTypeObject GamepadType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "sdl3.Gamepad",
    .tp_doc = Gamepad_doc,
    .tp_basicsize = sizeof(GamepadObject),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = Gamepad_new,
    .tp_init = (initproc)Gamepad_init,
    .tp_dealloc = Gamepad_dealloc,
    .tp_methods = Gamepad_methods,
    .tp_getset = Gamepad_getset,
};

static PyMethodDef joystick_methods[] = {
    {"get_joysticks", get_joysticks, METH_NOARGS, get_joysticks_doc},
    {"get_gamepads", get_gamepads, METH_NOARGS, get_gamepads_doc},
    {NULL, NULL, 0, NULL}
};

int
sdl_joystick_module(PyObject *m)
{
    if (PyType_Ready(&JoystickType) < 0 || PyType_Ready(&GamepadType) < 0) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Joystick", (PyObject *)&JoystickType) < 0) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Gamepad", (PyObject *)&GamepadType) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, joystick_methods) < 0) {
        return -1;
    }
    return 0;
}
