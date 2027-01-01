#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Sensor *sensor;
    unsigned long gen;
} SensorObject;

/* Must be called with st->lock held. */
static SDL_Sensor *
sensor_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    SensorObject *self = (SensorObject *)self_obj;
    if (self->gen != st->generation) {
        self->sensor = NULL;
        self->gen = 0;
    }
    if (!self->sensor) {
        *errmsg = "Sensor is closed";
        return NULL;
    }
    return self->sensor;
}

static PyObject *
sensor_get_ids(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_SensorID *ids;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ids = SDL_GetSensors(&count);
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

static PyObject *
sensor_update(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_UpdateSensors();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static int
sensor_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"instance_id", NULL};
    unsigned long instance_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "k:Sensor", kwlist, &instance_id)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    SensorObject *self = (SensorObject *)self_obj;
    SDL_Sensor *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenSensor((SDL_SensorID)instance_id);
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
    self->sensor = handle;
    self->gen = gen;
    return 0;
}

static void
sensor_close_impl(SensorObject *self, ModuleState *st)
{
    SDL_Sensor *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->sensor && self->gen == st->generation) {
        handle = self->sensor;
    }
    self->sensor = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_CloseSensor(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
sensor_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    sensor_close_impl((SensorObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
sensor_dealloc(PyObject *self_obj)
{
    SensorObject *self = (SensorObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->sensor) {
        sensor_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
sensor_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
sensor_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return sensor_close(self_obj, NULL);
}

static PyObject *
sensor_get_id(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_SensorID id = 0;
    PYSDL3_LOCK(st);
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        id = SDL_GetSensorID(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)id);
}

static PyObject *
sensor_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    const char *name = NULL;
    PYSDL3_LOCK(st);
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        name = SDL_GetSensorName(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(name ? name : "");
}

static PyObject *
sensor_get_type(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int type = SDL_SENSOR_INVALID;
    PYSDL3_LOCK(st);
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        type = (int)SDL_GetSensorType(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(type);
}

static PyObject *
sensor_get_non_portable_type(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int type = -1;
    PYSDL3_LOCK(st);
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        type = SDL_GetSensorNonPortableType(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(type);
}

static PyObject *
sensor_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (sensor_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
sensor_read_values(PyObject *self_obj, int num_values)
{
    if (num_values < 1 || num_values > 16) {
        PyErr_SetString(PyExc_ValueError, "num_values must be between 1 and 16");
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    float values[16] = {0};
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_GetSensorData(s, values, num_values);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *tuple = PyTuple_New((Py_ssize_t)num_values);
    if (!tuple) {
        return NULL;
    }
    for (int i = 0; i < num_values; i++) {
        PyObject *item = PyFloat_FromDouble((double)values[i]);
        if (!item) {
            Py_DECREF(tuple);
            return NULL;
        }
        PyTuple_SET_ITEM(tuple, (Py_ssize_t)i, item);
    }
    return tuple;
}

static PyObject *
sensor_get_data(PyObject *self_obj, void *Py_UNUSED(closure))
{
    return sensor_read_values(self_obj, 3);
}

static PyObject *
sensor_read(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"num_values", NULL};
    int num_values = 3;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:read", kwlist, &num_values)) {
        return NULL;
    }
    return sensor_read_values(self_obj, num_values);
}

static PyObject *
sensor_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_SensorID id = 0;
    const char *name = NULL;
    int type = SDL_SENSOR_INVALID;
    PYSDL3_LOCK(st);
    SDL_Sensor *s = sensor_state(self_obj, st, &errmsg);
    if (s) {
        id = SDL_GetSensorID(s);
        name = SDL_GetSensorName(s);
        type = (int)SDL_GetSensorType(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        return PyUnicode_FromString("<Sensor (closed)>");
    }
    return PyUnicode_FromFormat("<Sensor id=%lu name='%s' type=%d>", (unsigned long)id,
                                name ? name : "", type);
}

static PyGetSetDef sensor_getset[] = {
    {"id", sensor_get_id, NULL, "Sensor instance ID.", NULL},
    {"name", sensor_get_name, NULL, "Sensor human-readable name.", NULL},
    {"type", sensor_get_type, NULL, "Sensor type constant.", NULL},
    {"non_portable_type", sensor_get_non_portable_type, NULL, "Platform-specific sensor type.",
     NULL},
    {"is_closed", sensor_get_is_closed, NULL, "True if the sensor handle is closed.", NULL},
    {"data", sensor_get_data, NULL, "Latest 3-axis sample as a tuple of floats.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef sensor_methods[] = {
    {"read", (PyCFunction)(void (*)(void))sensor_read, METH_VARARGS | METH_KEYWORDS,
     "read(num_values=3) -> tuple[float, ...]\n\nRead up to 16 sensor values."},
    {"close", sensor_close, METH_NOARGS, "close() -> None\n\nClose the sensor handle."},
    {"__enter__", sensor_enter, METH_NOARGS, NULL},
    {"__exit__", sensor_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec Sensor_spec = {
    "sdl3.sensor.Sensor",
    sizeof(SensorObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Sensor(instance_id)\n\nOpen an SDL3 motion sensor by instance ID."},
        {Py_tp_init, sensor_init},
        {Py_tp_dealloc, sensor_dealloc},
        {Py_tp_repr, sensor_repr},
        {Py_tp_getset, sensor_getset},
        {Py_tp_methods, sensor_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

static PyMethodDef sensor_module_methods[] = {
    {"sensor_get_ids", sensor_get_ids, METH_NOARGS,
     "sensor_get_ids() -> list[int]\n\nReturn connected sensor instance IDs."},
    {"sensor_update", sensor_update, METH_NOARGS,
     "sensor_update() -> None\n\nUpdate the current state of open sensors."},
    {NULL, NULL, 0, NULL}};

int
sdl_sensor_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_sensor = pysdl3_type_from_module(m, &Sensor_spec);
    if (!st->t_sensor) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Sensor", st->t_sensor) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, sensor_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "SENSOR_INVALID", SDL_SENSOR_INVALID) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_UNKNOWN", SDL_SENSOR_UNKNOWN) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_ACCEL", SDL_SENSOR_ACCEL) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_GYRO", SDL_SENSOR_GYRO) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_ACCEL_L", SDL_SENSOR_ACCEL_L) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_GYRO_L", SDL_SENSOR_GYRO_L) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_ACCEL_R", SDL_SENSOR_ACCEL_R) < 0 ||
        PyModule_AddIntConstant(m, "SENSOR_GYRO_R", SDL_SENSOR_GYRO_R) < 0 ||
        PyModule_AddIntConstant(m, "_sensor_available", 1) < 0) {
        return -1;
    }
    PyObject *grav = PyFloat_FromDouble((double)SDL_STANDARD_GRAVITY);
    if (!grav) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, "STANDARD_GRAVITY", grav);
    Py_DECREF(grav);
    return rc;
}
