#define PY_SSIZE_T_CLEAN
#include "common.h"

static PyObject *
touch_get_devices(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_TouchID *ids = NULL;
    PYSDL3_LOCK(st);
    ids = SDL_GetTouchDevices(&count);
    PYSDL3_UNLOCK(st);
    PyObject *list = PyList_New(0);
    if (!list) {
        if (ids) {
            SDL_free(ids);
        }
        return NULL;
    }
    if (!ids) {
        return list;
    }
    for (int i = 0; i < count; i++) {
        SDL_TouchID tid = ids[i];
        const char *name = NULL;
        SDL_TouchDeviceType dtype = SDL_TOUCH_DEVICE_INVALID;
        PYSDL3_LOCK(st);
        name = SDL_GetTouchDeviceName(tid);
        dtype = SDL_GetTouchDeviceType(tid);
        PYSDL3_UNLOCK(st);
        PyObject *item =
            Py_BuildValue("(Ksi)", (unsigned long long)tid, name ? name : "", (int)dtype);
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

static PyObject *
touch_get_fingers(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"touch_id", NULL};
    unsigned long long touch_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "K:touch_get_fingers", kwlist, &touch_id)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_Finger **fingers = NULL;
    PYSDL3_LOCK(st);
    fingers = SDL_GetTouchFingers((SDL_TouchID)touch_id, &count);
    PYSDL3_UNLOCK(st);
    PyObject *list = PyList_New(0);
    if (!list) {
        if (fingers) {
            SDL_free((void *)fingers);
        }
        return NULL;
    }
    if (!fingers) {
        return list;
    }
    for (int i = 0; i < count; i++) {
        SDL_Finger *f = fingers[i];
        if (!f) {
            continue;
        }
        PyObject *item = Py_BuildValue("(Kddd)", (unsigned long long)f->id, (double)f->x,
                                       (double)f->y, (double)f->pressure);
        if (!item || PyList_Append(list, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(list);
            SDL_free((void *)fingers);
            return NULL;
        }
        Py_DECREF(item);
    }
    SDL_free((void *)fingers);
    return list;
}

static PyMethodDef touch_module_methods[] = {
    {"touch_get_devices", touch_get_devices, METH_NOARGS,
     "touch_get_devices() -> list[tuple[int, str, int]]\n\nReturn (id, name, type) for connected "
     "touch devices."},
    {"touch_get_fingers", (PyCFunction)(void (*)(void))touch_get_fingers,
     METH_VARARGS | METH_KEYWORDS,
     "touch_get_fingers(touch_id) -> list[tuple[int, float, float, float]]\n\nReturn active (id, "
     "x, y, pressure) fingers."},
    {NULL, NULL, 0, NULL}};

int
sdl_touch_module(PyObject *m)
{
    if (PyModule_AddFunctions(m, touch_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "TOUCH_DEVICE_INVALID", SDL_TOUCH_DEVICE_INVALID) < 0 ||
        PyModule_AddIntConstant(m, "TOUCH_DEVICE_DIRECT", SDL_TOUCH_DEVICE_DIRECT) < 0 ||
        PyModule_AddIntConstant(m, "TOUCH_DEVICE_INDIRECT_ABSOLUTE",
                                SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE) < 0 ||
        PyModule_AddIntConstant(m, "TOUCH_DEVICE_INDIRECT_RELATIVE",
                                SDL_TOUCH_DEVICE_INDIRECT_RELATIVE) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_DOWN", (long)SDL_PEN_INPUT_DOWN) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_BUTTON_1", (long)SDL_PEN_INPUT_BUTTON_1) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_BUTTON_2", (long)SDL_PEN_INPUT_BUTTON_2) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_BUTTON_3", (long)SDL_PEN_INPUT_BUTTON_3) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_BUTTON_4", (long)SDL_PEN_INPUT_BUTTON_4) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_BUTTON_5", (long)SDL_PEN_INPUT_BUTTON_5) < 0 ||
        PyModule_AddIntConstant(m, "PEN_INPUT_ERASER_TIP", (long)SDL_PEN_INPUT_ERASER_TIP) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_PRESSURE", SDL_PEN_AXIS_PRESSURE) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_XTILT", SDL_PEN_AXIS_XTILT) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_YTILT", SDL_PEN_AXIS_YTILT) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_DISTANCE", SDL_PEN_AXIS_DISTANCE) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_ROTATION", SDL_PEN_AXIS_ROTATION) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_SLIDER", SDL_PEN_AXIS_SLIDER) < 0 ||
        PyModule_AddIntConstant(m, "PEN_AXIS_TANGENTIAL_PRESSURE",
                                SDL_PEN_AXIS_TANGENTIAL_PRESSURE) < 0) {
        return -1;
    }
    return 0;
}
