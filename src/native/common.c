#include "common.h"
#include <stdio.h>
#include <string.h>

/* Python 3.8 fallback: PyType_FromModuleAndSpec()/PyType_GetModuleState() do
   not exist before 3.9, so the ModuleState is attached to each heap type as a
   capsule attribute. The capsule holds a strong reference to the module, which
   reproduces the lifetime semantics of a module-bound heap type (the type keeps
   the module — and therefore its state — alive for as long as instances exist). */
#if PYSDL3_PY_BEFORE(3, 9)
typedef struct {
    ModuleState *state;
    PyObject *module; /* strong reference */
} PySdl3StateBox;

static const char PYSDL3_STATE_CAPSULE_NAME[] = "pysdl3.ModuleState";

static void
pysdl3_state_box_free(PyObject *capsule)
{
    PySdl3StateBox *box =
        (PySdl3StateBox *)PyCapsule_GetPointer(capsule, PYSDL3_STATE_CAPSULE_NAME);
    if (box) {
        Py_XDECREF(box->module);
        PyMem_Free(box);
    }
}
#endif

PyObject *
pysdl3_type_from_module(PyObject *module, PyType_Spec *spec)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    return PyType_FromModuleAndSpec(module, spec, NULL);
#else
    PyObject *type = PyType_FromSpec(spec);
    if (!type) {
        return NULL;
    }
    PySdl3StateBox *box = PyMem_Malloc(sizeof(PySdl3StateBox));
    if (!box) {
        Py_DECREF(type);
        PyErr_NoMemory();
        return NULL;
    }
    box->state = pysdl3_state_from_module(module);
    if (!box->state) {
        PyMem_Free(box);
        Py_DECREF(type);
        return NULL;
    }
    box->module = Py_NewRef(module);
    PyObject *capsule = PyCapsule_New(box, PYSDL3_STATE_CAPSULE_NAME, pysdl3_state_box_free);
    if (!capsule) {
        Py_DECREF(box->module);
        PyMem_Free(box);
        Py_DECREF(type);
        return NULL;
    }
    if (PyObject_SetAttrString(type, "__pysdl3_state__", capsule) < 0) {
        Py_DECREF(capsule);
        Py_DECREF(type);
        return NULL;
    }
    Py_DECREF(capsule);
    return type;
#endif
}

ModuleState *
pysdl3_state_from_module(PyObject *module)
{
    ModuleState *st = (ModuleState *)PyModule_GetState(module);
    if (!st) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
    }
    return st;
}

ModuleState *
pysdl3_state(PyObject *self)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    ModuleState *st = (ModuleState *)PyType_GetModuleState(Py_TYPE(self));
    if (!st) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
    }
    return st;
#else
    /* Read the capsule from the type's dict directly: PyObject_GetAttrString()
       must never run here — with a pending exception, type_getattro()'s
       metaclass lookup swallows it (PyErr_Clear on 3.8), silently losing the
       error a failed tp_init is about to propagate. A dict lookup touches no
       error state; the result is borrowed and the type keeps it alive. */
    PyTypeObject *type = Py_TYPE(self);
    PyObject *capsule =
        type->tp_dict ? PyDict_GetItemString(type->tp_dict, "__pysdl3_state__") : NULL;
    if (!capsule) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
        return NULL;
    }
    PySdl3StateBox *box =
        (PySdl3StateBox *)PyCapsule_GetPointer(capsule, PYSDL3_STATE_CAPSULE_NAME);
    if (!box) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
        return NULL;
    }
    return box->state;
#endif
}

void
pysdl3_capture_error(char *buf, size_t size)
{
    const char *msg = SDL_GetError();
    if (!msg) {
        msg = "";
    }
    snprintf(buf, size, "%s", msg);
}

PyObject *
pysdl3_error_string(const char *msg)
{
    return PyUnicode_DecodeUTF8(msg, (Py_ssize_t)strlen(msg), "replace");
}

PyObject *
pysdl3_raise(ModuleState *st, const char *msg)
{
    if (!msg) {
        msg = "";
    }
    PyObject *text = pysdl3_error_string(msg);
    if (text) {
        bool oom = strcmp(msg, PYSDL3_OOM_MESSAGE) == 0;
        PyErr_SetObject(oom ? st->SdlMemoryError : st->SdlError, text);
        Py_DECREF(text);
    }
    return NULL;
}

PyObject *
pysdl3_check_result(ModuleState *st, bool ok, const char *errbuf)
{
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}

/* Values by key. Works on a private copy, so that no other thread can change the
   dict between lookups. */
static PyObject *
fields_from_dict(PyObject *obj, const char *const *names, Py_ssize_t min, Py_ssize_t max,
                 const char *what)
{
    PyObject *dict = PyDict_Copy(obj);
    PyObject *values = dict ? PyList_New(0) : NULL;
    PyObject *result = NULL;
    if (!values) {
        goto done;
    }
    bool gap = false;
    for (Py_ssize_t i = 0; i < max; i++) {
        PyObject *key = PyUnicode_FromString(names[i]);
        if (!key) {
            goto done;
        }
        PyObject *value = PyDict_GetItemWithError(dict, key); /* borrowed */
        Py_DECREF(key);
        if (!value && PyErr_Occurred()) {
            goto done;
        }
        if (!value && i < min) {
            PyErr_Format(PyExc_ValueError, "%s is missing the key '%s'", what, names[i]);
            goto done;
        }
        if (!value) {
            gap = true;
        } else if (!gap && PyList_Append(values, value) < 0) {
            goto done;
        }
    }
    if (PyList_GET_SIZE(values) != PyDict_GET_SIZE(dict)) {
        PyErr_Format(PyExc_ValueError, "%s has unknown keys: %R", what, dict);
        goto done;
    }
    result = PyList_AsTuple(values);
done:
    Py_XDECREF(values);
    Py_XDECREF(dict);
    return result;
}

static PyObject *
fields_from_attributes(PyObject *obj, const char *const *names, Py_ssize_t min, Py_ssize_t max,
                       const char *what)
{
    PyObject *values = PyList_New(0);
    if (!values) {
        return NULL;
    }
    for (Py_ssize_t i = 0; i < max; i++) {
        PyObject *value = PyObject_GetAttrString(obj, names[i]);
        if (!value) {
            if (!PyErr_ExceptionMatches(PyExc_AttributeError)) {
                Py_DECREF(values);
                return NULL;
            }
            PyErr_Clear();
            if (i >= min) {
                break;
            }
            PyErr_Format(PyExc_TypeError,
                         "%s must be a sequence, a dict or an object with the attribute '%s', "
                         "not %.100s",
                         what, names[i], Py_TYPE(obj)->tp_name);
            Py_DECREF(values);
            return NULL;
        }
        int failed = PyList_Append(values, value);
        Py_DECREF(value);
        if (failed) {
            Py_DECREF(values);
            return NULL;
        }
    }
    PyObject *result = PyList_AsTuple(values);
    Py_DECREF(values);
    return result;
}

PyObject *
pysdl3_parse_fields(PyObject *obj, const char *const *names, Py_ssize_t min, Py_ssize_t max,
                    const char *what)
{
    if (PyDict_Check(obj)) {
        return fields_from_dict(obj, names, min, max, what);
    }
    if (!Py_TYPE(obj)->tp_iter && !PySequence_Check(obj)) {
        return fields_from_attributes(obj, names, min, max, what);
    }
    /* A tuple, so that later conversions cannot observe concurrent mutation. */
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return NULL;
    }
    if (PyTuple_GET_SIZE(tup) < min || PyTuple_GET_SIZE(tup) > max) {
        Py_DECREF(tup);
        if (min == max) {
            PyErr_Format(PyExc_ValueError, "%s must have exactly %zd values", what, min);
        } else {
            PyErr_Format(PyExc_ValueError, "%s must have %zd or %zd components", what, min, max);
        }
        return NULL;
    }
    return tup;
}

static const char *const rect_names[] = {"x", "y", "w", "h"};
static const char *const color_names[] = {"r", "g", "b", "a"};

static int
parse_ints(PyObject *obj, int *out, Py_ssize_t count, const char *what)
{
    PyObject *tup = pysdl3_parse_fields(obj, rect_names, count, count, what);
    if (!tup) {
        return -1;
    }
    for (Py_ssize_t i = 0; i < count; i++) {
        PyObject *item = PyTuple_GET_ITEM(tup, i);
        /* Before 3.10, PyLong_AsLong() truncates floats. */
        if (PyFloat_Check(item)) {
            PyErr_Format(PyExc_TypeError, "%s values must be integers, not float", what);
            break;
        }
        long value = PyLong_AsLong(item);
        if (value == -1 && PyErr_Occurred()) {
            break;
        }
        if (value < SDL_MIN_SINT32 || value > SDL_MAX_SINT32) {
            PyErr_Format(PyExc_OverflowError, "%s value out of range", what);
            break;
        }
        out[i] = (int)value;
    }
    Py_DECREF(tup);
    return PyErr_Occurred() ? -1 : 0;
}

/* Entries past the end of obj keep their value. */
static int
parse_floats(PyObject *obj, const char *const *names, float *out, Py_ssize_t min, Py_ssize_t max,
             const char *what)
{
    PyObject *tup = pysdl3_parse_fields(obj, names, min, max, what);
    if (!tup) {
        return -1;
    }
    for (Py_ssize_t i = 0; i < PyTuple_GET_SIZE(tup); i++) {
        double value = PyFloat_AsDouble(PyTuple_GET_ITEM(tup, i));
        if (value == -1.0 && PyErr_Occurred()) {
            Py_DECREF(tup);
            return -1;
        }
        out[i] = (float)value;
    }
    Py_DECREF(tup);
    return 0;
}

int
pysdl3_parse_point(PyObject *obj, SDL_Point *out, const char *what)
{
    int v[2] = {0, 0};
    int result = parse_ints(obj, v, 2, what);
    out->x = v[0];
    out->y = v[1];
    return result;
}

int
pysdl3_parse_fpoint(PyObject *obj, SDL_FPoint *out, const char *what)
{
    float v[2] = {0.0f, 0.0f};
    int result = parse_floats(obj, rect_names, v, 2, 2, what);
    out->x = v[0];
    out->y = v[1];
    return result;
}

int
pysdl3_parse_rect(PyObject *obj, SDL_Rect *out, const char *what)
{
    int v[4] = {0, 0, 0, 0};
    int result = parse_ints(obj, v, 4, what);
    out->x = v[0];
    out->y = v[1];
    out->w = v[2];
    out->h = v[3];
    return result;
}

int
pysdl3_parse_frect(PyObject *obj, SDL_FRect *out, const char *what)
{
    float v[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int result = parse_floats(obj, rect_names, v, 4, 4, what);
    out->x = v[0];
    out->y = v[1];
    out->w = v[2];
    out->h = v[3];
    return result;
}

/* Full-intensity value of a typed color (255 for Color, 1 for FColor), 0 for
   anything else, -1 with an exception set on failure. */
static long
color_max(PyObject *obj)
{
    if (PyTuple_CheckExact(obj) || PyList_CheckExact(obj) || PyDict_CheckExact(obj)) {
        return 0;
    }
    PyObject *value = PyObject_GetAttrString(obj, "__sdl3_color_max__");
    if (!value) {
        if (!PyErr_ExceptionMatches(PyExc_AttributeError)) {
            return -1;
        }
        PyErr_Clear();
        return 0;
    }
    long max = PyLong_Check(value) ? PyLong_AsLong(value) : 0;
    Py_DECREF(value);
    return max == -1 && !PyErr_Occurred() ? 0 : max;
}

static int
parse_color_bytes(PyObject *obj, SDL_Color *out, const char *what)
{
    PyObject *tup = pysdl3_parse_fields(obj, color_names, 3, 4, what);
    if (!tup) {
        return -1;
    }
    long v[4] = {0, 0, 0, 255};
    for (Py_ssize_t i = 0; i < PyTuple_GET_SIZE(tup); i++) {
        v[i] = PyLong_AsLong(PyTuple_GET_ITEM(tup, i));
        if (v[i] == -1 && PyErr_Occurred()) {
            Py_DECREF(tup);
            return -1;
        }
    }
    Py_DECREF(tup);
    for (int i = 0; i < 4; i++) {
        if (v[i] < 0 || v[i] > 255) {
            PyErr_SetString(PyExc_ValueError, "color components must be in range 0..255");
            return -1;
        }
    }
    out->r = (Uint8)v[0];
    out->g = (Uint8)v[1];
    out->b = (Uint8)v[2];
    out->a = (Uint8)v[3];
    return 0;
}

int
pysdl3_parse_color(PyObject *obj, SDL_Color *out, const char *what)
{
    long max = color_max(obj);
    if (max < 0) {
        return -1;
    }
    if (max != 1) {
        return parse_color_bytes(obj, out, what);
    }
    float v[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (parse_floats(obj, color_names, v, 3, 4, what) < 0) {
        return -1;
    }
    Uint8 bytes[4];
    for (int i = 0; i < 4; i++) {
        if (!(v[i] >= 0.0f && v[i] <= 1.0f)) { /* also rejects NaN */
            PyErr_Format(PyExc_ValueError, "%s: FColor components must be in range 0..1 here",
                         what);
            return -1;
        }
        bytes[i] = (Uint8)((v[i] * 255.0f) + 0.5f);
    }
    out->r = bytes[0];
    out->g = bytes[1];
    out->b = bytes[2];
    out->a = bytes[3];
    return 0;
}

int
pysdl3_parse_fcolor(PyObject *obj, SDL_FColor *out, const char *what)
{
    long max = color_max(obj);
    if (max < 0) {
        return -1;
    }
    float v[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (max == 255) {
        SDL_Color c = {0, 0, 0, 255};
        if (parse_color_bytes(obj, &c, what) < 0) {
            return -1;
        }
        v[0] = (float)c.r / 255.0f;
        v[1] = (float)c.g / 255.0f;
        v[2] = (float)c.b / 255.0f;
        v[3] = (float)c.a / 255.0f;
    } else if (parse_floats(obj, color_names, v, 3, 4, what) < 0) {
        return -1;
    }
    out->r = v[0];
    out->g = v[1];
    out->b = v[2];
    out->a = v[3];
    return 0;
}

bool
pysdl3_single_arg(PyObject *args, PyObject *kwds, const char *name, PyObject **out)
{
    Py_ssize_t nkwds = kwds ? PyDict_GET_SIZE(kwds) : 0;
    if (PyTuple_GET_SIZE(args) == 1 && nkwds == 0) {
        *out = PyTuple_GET_ITEM(args, 0);
        return true;
    }
    if (PyTuple_GET_SIZE(args) == 0 && nkwds == 1) {
        *out = PyDict_GetItemString(kwds, name);
        return *out != NULL;
    }
    return false;
}

/* Steals values, which may be NULL with an exception set. */
static PyObject *
build_tuple_type(const char *type_name, PyObject *values)
{
    if (!values) {
        return NULL;
    }
    PyObject *result = NULL;
    PyObject *module = PyImport_ImportModule("sdl3.rect");
    PyObject *type = module ? PyObject_GetAttrString(module, type_name) : NULL;
    if (type) {
        result = PyObject_CallObject(type, values);
    }
    Py_XDECREF(type);
    Py_XDECREF(module);
    Py_DECREF(values);
    return result;
}

PyObject *
pysdl3_build_point(int x, int y)
{
    return build_tuple_type("PointTuple", Py_BuildValue("(ii)", x, y));
}

PyObject *
pysdl3_build_fpoint(float x, float y)
{
    return build_tuple_type("FPointTuple", Py_BuildValue("(ff)", x, y));
}

PyObject *
pysdl3_build_rect(const SDL_Rect *rect)
{
    return build_tuple_type("RectTuple",
                            Py_BuildValue("(iiii)", rect->x, rect->y, rect->w, rect->h));
}

PyObject *
pysdl3_build_color(Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    return build_tuple_type("ColorTuple", Py_BuildValue("(BBBB)", r, g, b, a));
}
