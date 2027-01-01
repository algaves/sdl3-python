#define PY_SSIZE_T_CLEAN
#include "common.h"

#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Shared small dynamic string array helper (used to collect callback items
 * without holding Python API calls inside SDL callbacks or st->lock).
 * ------------------------------------------------------------------------- */

typedef struct {
    char **items;
    size_t count;
    size_t cap;
    int oom;
} StrList;

static void
strlist_push(StrList *sl, const char *s)
{
    if (sl->oom || !s) {
        return;
    }
    if (sl->count == sl->cap) {
        size_t new_cap = sl->cap ? sl->cap * 2 : 16;
        char **next = (char **)realloc((void *)sl->items, new_cap * sizeof(char *));
        if (!next) {
            sl->oom = 1;
            return;
        }
        sl->items = next;
        sl->cap = new_cap;
    }
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (!copy) {
        sl->oom = 1;
        return;
    }
    memcpy(copy, s, len + 1);
    sl->items[sl->count++] = copy;
}

static void
strlist_free(StrList *sl)
{
    for (size_t i = 0; i < sl->count; i++) {
        free(sl->items[i]);
    }
    free((void *)sl->items);
    sl->items = NULL;
    sl->count = 0;
    sl->cap = 0;
}

static PyObject *
strlist_to_pylist(StrList *sl)
{
    if (sl->oom) {
        strlist_free(sl);
        return PyErr_NoMemory();
    }
    PyObject *list = PyList_New((Py_ssize_t)sl->count);
    if (!list) {
        strlist_free(sl);
        return NULL;
    }
    for (size_t i = 0; i < sl->count; i++) {
        PyObject *item = PyUnicode_FromString(sl->items[i]);
        if (!item) {
            Py_DECREF(list);
            strlist_free(sl);
            return NULL;
        }
        PyList_SET_ITEM(list, (Py_ssize_t)i, item);
    }
    strlist_free(sl);
    return list;
}

/* =========================================================================
 * Properties (SDL_properties.h)
 * ========================================================================= */

typedef struct {
    PyObject_HEAD
    SDL_PropertiesID id;
    unsigned long gen;
} PropertiesObject;

/* Must be called with st->lock held. */
static SDL_PropertiesID
props_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    PropertiesObject *self = (PropertiesObject *)self_obj;
    if (self->id && self->gen != st->generation) {
        self->id = 0;
        self->gen = 0;
    }
    if (!self->id) {
        *errmsg = "Properties is closed";
        return 0;
    }
    return self->id;
}

static int
props_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, ":NativeProperties", kwlist)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    PropertiesObject *self = (PropertiesObject *)self_obj;
    SDL_PropertiesID id = 0;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    id = SDL_CreateProperties();
    if (id) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    self->id = id;
    self->gen = gen;
    return 0;
}

static void
props_close_impl(PropertiesObject *self, ModuleState *st)
{
    SDL_PropertiesID id = 0;
    PYSDL3_LOCK(st);
    if (self->id && self->gen == st->generation) {
        id = self->id;
    }
    self->id = 0;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (id) {
        PYSDL3_LOCK(st);
        SDL_DestroyProperties(id);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
props_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    props_close_impl((PropertiesObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
props_dealloc(PyObject *self_obj)
{
    PropertiesObject *self = (PropertiesObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->id) {
        props_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
props_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
props_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return props_close(self_obj, NULL);
}

static PyObject *
props_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (props_state(self_obj, st, &errmsg) == 0);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
props_set_string(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "value", NULL};
    const char *name = NULL;
    const char *value = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sz:set_string", kwlist, &name, &value)) {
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
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_SetStringProperty(id, name, value);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
props_get_string(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "default", NULL};
    const char *name = NULL;
    const char *default_value = "";
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|s:get_string", kwlist, &name, &default_value)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    char *copy = NULL;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        const char *val = SDL_GetStringProperty(id, name, default_value);
        if (val) {
            size_t len = strlen(val);
            copy = (char *)malloc(len + 1);
            if (copy) {
                memcpy(copy, val, len + 1);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!copy) {
        return PyErr_NoMemory();
    }
    PyObject *res = PyUnicode_FromString(copy);
    free(copy);
    return res;
}

static PyObject *
props_set_number(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "value", NULL};
    const char *name = NULL;
    long long value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sL:set_number", kwlist, &name, &value)) {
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
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_SetNumberProperty(id, name, (Sint64)value);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
props_get_number(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "default", NULL};
    const char *name = NULL;
    long long default_value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|L:get_number", kwlist, &name, &default_value)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    Sint64 val = 0;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        val = SDL_GetNumberProperty(id, name, (Sint64)default_value);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLongLong((long long)val);
}

static PyObject *
props_set_float(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "value", NULL};
    const char *name = NULL;
    float value = 0.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sf:set_float", kwlist, &name, &value)) {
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
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_SetFloatProperty(id, name, value);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
props_get_float(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "default", NULL};
    const char *name = NULL;
    float default_value = 0.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|f:get_float", kwlist, &name, &default_value)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    float val = 0.0f;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        val = SDL_GetFloatProperty(id, name, default_value);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyFloat_FromDouble((double)val);
}

static PyObject *
props_set_bool(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "value", NULL};
    const char *name = NULL;
    int value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sp:set_bool", kwlist, &name, &value)) {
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
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_SetBooleanProperty(id, name, value != 0);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
props_get_bool(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "default", NULL};
    const char *name = NULL;
    int default_value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|p:get_bool", kwlist, &name, &default_value)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool val = false;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        val = SDL_GetBooleanProperty(id, name, default_value != 0);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(val);
}

static PyObject *
props_has(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:has", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool found = false;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        found = SDL_HasProperty(id, name);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(found);
}

static PyObject *
props_clear_prop(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:clear_prop", kwlist, &name)) {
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
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_ClearProperty(id, name);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static void SDLCALL
props_enum_cb(void *userdata, SDL_PropertiesID Py_UNUSED(props), const char *name)
{
    strlist_push((StrList *)userdata, name);
}

static PyObject *
props_keys(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    StrList sl = {0};
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ok = SDL_EnumerateProperties(id, props_enum_cb, &sl);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        strlist_free(&sl);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        strlist_free(&sl);
        return pysdl3_raise(st, errbuf);
    }
    return strlist_to_pylist(&sl);
}

static PyObject *
props_prop_type(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:prop_type", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int ptype = SDL_PROPERTY_TYPE_INVALID;
    PYSDL3_LOCK(st);
    SDL_PropertiesID id = props_state(self_obj, st, &errmsg);
    if (id) {
        ptype = (int)SDL_GetPropertyType(id, name);
    }
    PYSDL3_UNLOCK(st);
    if (!id) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(ptype);
}

static PyObject *
props_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_PropertiesID id;
    PYSDL3_LOCK(st);
    id = props_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!id) {
        return PyUnicode_FromString("<NativeProperties (closed)>");
    }
    return PyUnicode_FromFormat("<NativeProperties id=%u>", (unsigned int)id);
}

static PyGetSetDef props_getset[] = {
    {"is_closed", props_get_is_closed, NULL, "True if the properties set is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef props_methods[] = {
    {"set_string", (PyCFunction)(void (*)(void))props_set_string, METH_VARARGS | METH_KEYWORDS,
     "set_string(name, value) -> None"},
    {"get_string", (PyCFunction)(void (*)(void))props_get_string, METH_VARARGS | METH_KEYWORDS,
     "get_string(name, default='') -> str"},
    {"set_number", (PyCFunction)(void (*)(void))props_set_number, METH_VARARGS | METH_KEYWORDS,
     "set_number(name, value) -> None"},
    {"get_number", (PyCFunction)(void (*)(void))props_get_number, METH_VARARGS | METH_KEYWORDS,
     "get_number(name, default=0) -> int"},
    {"set_float", (PyCFunction)(void (*)(void))props_set_float, METH_VARARGS | METH_KEYWORDS,
     "set_float(name, value) -> None"},
    {"get_float", (PyCFunction)(void (*)(void))props_get_float, METH_VARARGS | METH_KEYWORDS,
     "get_float(name, default=0.0) -> float"},
    {"set_bool", (PyCFunction)(void (*)(void))props_set_bool, METH_VARARGS | METH_KEYWORDS,
     "set_bool(name, value) -> None"},
    {"get_bool", (PyCFunction)(void (*)(void))props_get_bool, METH_VARARGS | METH_KEYWORDS,
     "get_bool(name, default=False) -> bool"},
    {"has", (PyCFunction)(void (*)(void))props_has, METH_VARARGS | METH_KEYWORDS,
     "has(name) -> bool"},
    {"clear_prop", (PyCFunction)(void (*)(void))props_clear_prop, METH_VARARGS | METH_KEYWORDS,
     "clear_prop(name) -> None"},
    {"keys", props_keys, METH_NOARGS, "keys() -> list[str]"},
    {"prop_type", (PyCFunction)(void (*)(void))props_prop_type, METH_VARARGS | METH_KEYWORDS,
     "prop_type(name) -> int"},
    {"close", props_close, METH_NOARGS, "close() -> None"},
    {"__enter__", props_enter, METH_NOARGS, NULL},
    {"__exit__", props_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeProperties_spec = {
    "sdl3.NativeProperties",
    sizeof(PropertiesObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"NativeProperties()\n\nWrap an SDL_PropertiesID group."},
        {Py_tp_init, props_init},
        {Py_tp_dealloc, props_dealloc},
        {Py_tp_repr, props_repr},
        {Py_tp_getset, props_getset},
        {Py_tp_methods, props_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* =========================================================================
 * Filesystem (SDL_filesystem.h)
 * ========================================================================= */

static PyObject *
fs_base_path(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    const char *path = SDL_GetBasePath();
    if (!path) {
        Py_RETURN_NONE;
    }
    return PyUnicode_FromString(path);
}

static PyObject *
fs_pref_path(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"org", "app", NULL};
    const char *org = NULL;
    const char *app = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ss:fs_pref_path", kwlist, &org, &app)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    char *path = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    path = SDL_GetPrefPath(org, app);
    if (!path) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!path) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *res = PyUnicode_FromString(path);
    SDL_free(path);
    return res;
}

static PyObject *
fs_user_folder(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"folder", NULL};
    int folder = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:fs_user_folder", kwlist, &folder)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    const char *path = SDL_GetUserFolder((SDL_Folder)folder);
    if (!path) {
        Py_RETURN_NONE;
    }
    return PyUnicode_FromString(path);
}

static PyObject *
fs_copy_file(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"src", "dst", NULL};
    const char *src = NULL;
    const char *dst = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ss:fs_copy_file", kwlist, &src, &dst)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    Py_BEGIN_ALLOW_THREADS SDL_ClearError();
    ok = SDL_CopyFile(src, dst);
    Py_END_ALLOW_THREADS if (!ok)
    {
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
fs_remove(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:fs_remove", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_ClearError();
    bool ok = SDL_RemovePath(path);
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    if (!ok) {
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
fs_rename(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"old", "new", NULL};
    const char *old_path = NULL;
    const char *new_path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ss:fs_rename", kwlist, &old_path, &new_path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_ClearError();
    bool ok = SDL_RenamePath(old_path, new_path);
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    if (!ok) {
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
fs_create_dir(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:fs_create_dir", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_ClearError();
    bool ok = SDL_CreateDirectory(path);
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    if (!ok) {
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static SDL_EnumerationResult SDLCALL
fs_enum_cb(void *userdata, const char *Py_UNUSED(dirname), const char *fname)
{
    StrList *sl = (StrList *)userdata;
    strlist_push(sl, fname);
    return sl->oom ? SDL_ENUM_FAILURE : SDL_ENUM_CONTINUE;
}

static PyObject *
fs_list_dir(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:fs_list_dir", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    StrList sl = {0};
    SDL_ClearError();
    bool ok = SDL_EnumerateDirectory(path, fs_enum_cb, &sl);
    if (!ok) {
        if (sl.oom) {
            strlist_free(&sl);
            return PyErr_NoMemory();
        }
        char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
        strlist_free(&sl);
        return pysdl3_raise(st, errbuf);
    }
    return strlist_to_pylist(&sl);
}

static PyObject *
fs_stat(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:fs_stat", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_PathInfo info;
    SDL_zero(info);
    SDL_ClearError();
    bool ok = SDL_GetPathInfo(path, &info);
    if (!ok) {
        char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
        return pysdl3_raise(st, errbuf);
    }
    return Py_BuildValue("(iKLLL)", (int)info.type, (unsigned long long)info.size,
                         (long long)info.create_time, (long long)info.modify_time,
                         (long long)info.access_time);
}

/* =========================================================================
 * Storage (SDL_storage.h)
 * ========================================================================= */

typedef struct {
    PyObject_HEAD
    SDL_Storage *storage;
    unsigned long gen;
} StorageObject;

/* Must be called with st->lock held. */
static SDL_Storage *
storage_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    StorageObject *self = (StorageObject *)self_obj;
    if (self->storage && self->gen != st->generation) {
        self->storage = NULL;
        self->gen = 0;
    }
    if (!self->storage) {
        *errmsg = "Storage is closed";
        return NULL;
    }
    return self->storage;
}

static PyObject *
storage_wrap(PyObject *m, ModuleState *st, SDL_Storage *handle, unsigned long gen)
{
    (void)m;
    if (!st->t_storage) {
        PYSDL3_LOCK(st);
        SDL_CloseStorage(handle);
        PYSDL3_UNLOCK(st);
        PyErr_SetString(PyExc_SystemError, "NativeStorage type is unavailable");
        return NULL;
    }
    PyObject *inst = PyType_GenericNew((PyTypeObject *)st->t_storage, NULL, NULL);
    if (!inst) {
        PYSDL3_LOCK(st);
        SDL_CloseStorage(handle);
        PYSDL3_UNLOCK(st);
        return NULL;
    }
    StorageObject *obj = (StorageObject *)inst;
    obj->storage = handle;
    obj->gen = gen;
    return inst;
}

static PyObject *
storage_open_title(PyObject *m, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"override", NULL};
    const char *override = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|z:storage_open_title", kwlist, &override)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return NULL;
    }
    SDL_Storage *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenTitleStorage(override, 0);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    return storage_wrap(m, st, handle, gen);
}

static PyObject *
storage_open_user(PyObject *m, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"org", "app", NULL};
    const char *org = NULL;
    const char *app = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ss:storage_open_user", kwlist, &org, &app)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return NULL;
    }
    SDL_Storage *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenUserStorage(org, app, 0);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    return storage_wrap(m, st, handle, gen);
}

static PyObject *
storage_open_file(PyObject *m, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:storage_open_file", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return NULL;
    }
    SDL_Storage *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenFileStorage(path);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    return storage_wrap(m, st, handle, gen);
}

static void
storage_close_impl(StorageObject *self, ModuleState *st)
{
    SDL_Storage *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->storage && self->gen == st->generation) {
        handle = self->storage;
    }
    self->storage = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_CloseStorage(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
storage_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    storage_close_impl((StorageObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
storage_dealloc(PyObject *self_obj)
{
    StorageObject *self = (StorageObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->storage) {
        storage_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
storage_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
storage_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return storage_close(self_obj, NULL);
}

static PyObject *
storage_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (storage_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
storage_get_ready(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool ready = false;
    PYSDL3_LOCK(st);
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ready = SDL_StorageReady(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyBool_FromLong(ready);
}

static PyObject *
storage_get_space_remaining(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    Uint64 rem = 0;
    PYSDL3_LOCK(st);
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        rem = SDL_GetStorageSpaceRemaining(s);
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLongLong((unsigned long long)rem);
}

static PyObject *
storage_file_size(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:file_size", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    Uint64 length = 0;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_GetStorageFileSize(s, path, &length);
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
    return PyLong_FromUnsignedLongLong((unsigned long long)length);
}

static PyObject *
storage_read_file(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:read_file", kwlist, &path)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    Uint64 length = 0;
    void *buf = NULL;
    bool ok = false;
    int alloc_failed = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_GetStorageFileSize(s, path, &length);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else if (length > 0) {
            buf = malloc((size_t)length);
            if (!buf) {
                alloc_failed = 1;
            } else {
                ok = SDL_ReadStorageFile(s, path, buf, length);
                if (!ok) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                }
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (alloc_failed) {
        return PyErr_NoMemory();
    }
    if (!ok) {
        free(buf);
        return pysdl3_raise(st, errbuf);
    }
    if (length == 0) {
        return PyBytes_FromStringAndSize("", 0);
    }
    PyObject *res = PyBytes_FromStringAndSize((const char *)buf, (Py_ssize_t)length);
    free(buf);
    return res;
}

static PyObject *
storage_write_file(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", "data", NULL};
    const char *path = NULL;
    Py_buffer data;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "sy*:write_file", kwlist, &path, &data)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        PyBuffer_Release(&data);
        return NULL;
    }
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_WriteStorageFile(s, path, data.buf, (Uint64)data.len);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&data);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
storage_remove(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:remove", kwlist, &path)) {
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
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_RemoveStoragePath(s, path);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
storage_mkdir(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:mkdir", kwlist, &path)) {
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
    SDL_Storage *s = storage_state(self_obj, st, &errmsg);
    if (s) {
        ok = SDL_CreateStorageDirectory(s, path);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!s) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
storage_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool open;
    PYSDL3_LOCK(st);
    open = (storage_state(self_obj, st, &errmsg) != NULL);
    PYSDL3_UNLOCK(st);
    if (!open) {
        return PyUnicode_FromString("<NativeStorage (closed)>");
    }
    return PyUnicode_FromString("<NativeStorage (open)>");
}

static PyGetSetDef storage_getset[] = {
    {"ready", storage_get_ready, NULL, "True if the storage container is ready.", NULL},
    {"space_remaining", storage_get_space_remaining, NULL, "Remaining space in bytes.", NULL},
    {"is_closed", storage_get_is_closed, NULL, "True if the storage handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef storage_methods[] = {
    {"read_file", (PyCFunction)(void (*)(void))storage_read_file, METH_VARARGS | METH_KEYWORDS,
     "read_file(path) -> bytes"},
    {"write_file", (PyCFunction)(void (*)(void))storage_write_file, METH_VARARGS | METH_KEYWORDS,
     "write_file(path, data) -> None"},
    {"file_size", (PyCFunction)(void (*)(void))storage_file_size, METH_VARARGS | METH_KEYWORDS,
     "file_size(path) -> int"},
    {"remove", (PyCFunction)(void (*)(void))storage_remove, METH_VARARGS | METH_KEYWORDS,
     "remove(path) -> None"},
    {"mkdir", (PyCFunction)(void (*)(void))storage_mkdir, METH_VARARGS | METH_KEYWORDS,
     "mkdir(path) -> None"},
    {"close", storage_close, METH_NOARGS, "close() -> None"},
    {"__enter__", storage_enter, METH_NOARGS, NULL},
    {"__exit__", storage_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeStorage_spec = {
    "sdl3.NativeStorage",
    sizeof(StorageObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"NativeStorage()\n\nWrap an SDL_Storage container handle."},
        {Py_tp_dealloc, storage_dealloc},
        {Py_tp_repr, storage_repr},
        {Py_tp_getset, storage_getset},
        {Py_tp_methods, storage_methods},
        {0, NULL},
    },
};

/* =========================================================================
 * Process (SDL_process.h)
 * ========================================================================= */

typedef struct {
    PyObject_HEAD
    SDL_Process *proc;
    unsigned long gen;
} ProcessObject;

#if defined(PYSDL3_OS_EMSCRIPTEN)

static PyObject *
process_create(PyObject *Py_UNUSED(m), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "SDL_Process is not supported on Emscripten");
    return NULL;
}

static void
process_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
process_close(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(ignored))
{
    Py_RETURN_NONE;
}

static PyObject *
process_get_is_closed(PyObject *Py_UNUSED(self_obj), void *Py_UNUSED(closure))
{
    Py_RETURN_TRUE;
}

static PyObject *
process_not_impl(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args),
                 PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "SDL_Process is not supported on Emscripten");
    return NULL;
}

static PyObject *
process_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
process_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return process_close(self_obj, NULL);
}

static PyGetSetDef process_getset[] = {
    {"is_closed", process_get_is_closed, NULL, "True if the process handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef process_methods[] = {
    {"wait", (PyCFunction)(void (*)(void))process_not_impl, METH_VARARGS | METH_KEYWORDS, NULL},
    {"read", (PyCFunction)(void (*)(void))process_not_impl, METH_VARARGS | METH_KEYWORDS, NULL},
    {"kill", (PyCFunction)(void (*)(void))process_not_impl, METH_VARARGS | METH_KEYWORDS, NULL},
    {"close", process_close, METH_NOARGS, NULL},
    {"__enter__", process_enter, METH_NOARGS, NULL},
    {"__exit__", process_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

#else /* !PYSDL3_OS_EMSCRIPTEN */

/* Must be called with st->lock held. */
static SDL_Process *
process_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    ProcessObject *self = (ProcessObject *)self_obj;
    if (self->proc && self->gen != st->generation) {
        self->proc = NULL;
        self->gen = 0;
    }
    if (!self->proc) {
        *errmsg = "Process is closed";
        return NULL;
    }
    return self->proc;
}

static PyObject *
process_create(PyObject *m, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"args", "pipe_stdio", NULL};
    PyObject *seq_obj = NULL;
    int pipe_stdio = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|p:process_create", kwlist, &seq_obj,
                                     &pipe_stdio)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return NULL;
    }
    PyObject *seq = PySequence_Fast(seq_obj, "args must be a sequence of strings");
    if (!seq) {
        return NULL;
    }
    Py_ssize_t n = PySequence_Fast_GET_SIZE(seq);
    if (n <= 0) {
        Py_DECREF(seq);
        PyErr_SetString(PyExc_ValueError, "args must not be empty");
        return NULL;
    }
    PyObject **utf8_objs = (PyObject **)calloc((size_t)n, sizeof(PyObject *));
    const char **argv = (const char **)calloc((size_t)n + 1, sizeof(const char *));
    if (!utf8_objs || !argv) {
        free((void *)utf8_objs);
        free((void *)argv);
        Py_DECREF(seq);
        return PyErr_NoMemory();
    }
    for (Py_ssize_t i = 0; i < n; i++) {
        PyObject *item = PySequence_Fast_GET_ITEM(seq, i);
        if (!PyUnicode_Check(item)) {
            for (Py_ssize_t j = 0; j < i; j++) {
                Py_XDECREF(utf8_objs[j]);
            }
            free((void *)utf8_objs);
            free((void *)argv);
            Py_DECREF(seq);
            PyErr_SetString(PyExc_TypeError, "args items must be str");
            return NULL;
        }
        PyObject *encoded = PyUnicode_AsUTF8String(item);
        if (!encoded) {
            for (Py_ssize_t j = 0; j < i; j++) {
                Py_XDECREF(utf8_objs[j]);
            }
            free((void *)utf8_objs);
            free((void *)argv);
            Py_DECREF(seq);
            return NULL;
        }
        utf8_objs[i] = encoded;
        argv[i] = PyBytes_AS_STRING(encoded);
    }
    argv[n] = NULL;

    SDL_Process *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_CreateProcess(argv, pipe_stdio != 0);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);

    for (Py_ssize_t i = 0; i < n; i++) {
        Py_XDECREF(utf8_objs[i]);
    }
    free((void *)utf8_objs);
    free((void *)argv);
    Py_DECREF(seq);

    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    if (!st->t_process) {
        PYSDL3_LOCK(st);
        SDL_DestroyProcess(handle);
        PYSDL3_UNLOCK(st);
        PyErr_SetString(PyExc_SystemError, "NativeProcess type is unavailable");
        return NULL;
    }
    PyObject *inst = PyType_GenericNew((PyTypeObject *)st->t_process, NULL, NULL);
    if (!inst) {
        PYSDL3_LOCK(st);
        SDL_DestroyProcess(handle);
        PYSDL3_UNLOCK(st);
        return NULL;
    }
    ProcessObject *obj = (ProcessObject *)inst;
    obj->proc = handle;
    obj->gen = gen;
    return inst;
}

static void
process_close_impl(ProcessObject *self, ModuleState *st)
{
    SDL_Process *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->proc && self->gen == st->generation) {
        handle = self->proc;
    }
    self->proc = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_DestroyProcess(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
process_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    process_close_impl((ProcessObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
process_dealloc(PyObject *self_obj)
{
    ProcessObject *self = (ProcessObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->proc) {
        process_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
process_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
process_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return process_close(self_obj, NULL);
}

static PyObject *
process_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (process_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
process_wait(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"block", NULL};
    int block = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|p:wait", kwlist, &block)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Process *p = process_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!p) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    int exitcode = 0;
    bool exited = false;
    Py_BEGIN_ALLOW_THREADS exited = SDL_WaitProcess(p, block != 0, &exitcode);
    Py_END_ALLOW_THREADS if (!exited)
    {
        Py_RETURN_NONE;
    }
    return PyLong_FromLong(exitcode);
}

static PyObject *
process_read(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Process *p = process_state(self_obj, st, &errmsg);
    PYSDL3_UNLOCK(st);
    if (!p) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    size_t datasize = 0;
    int exitcode = 0;
    void *data = NULL;
    Py_BEGIN_ALLOW_THREADS SDL_ClearError();
    data = SDL_ReadProcess(p, &datasize, &exitcode);
    Py_END_ALLOW_THREADS if (!data)
    {
        char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
        return pysdl3_raise(st, errbuf);
    }
    PyObject *res = PyBytes_FromStringAndSize((const char *)data, (Py_ssize_t)datasize);
    SDL_free(data);
    return res;
}

static PyObject *
process_kill(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"force", NULL};
    int force = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|p:kill", kwlist, &force)) {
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
    SDL_Process *p = process_state(self_obj, st, &errmsg);
    if (p) {
        ok = SDL_KillProcess(p, force != 0);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!p) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyGetSetDef process_getset[] = {
    {"is_closed", process_get_is_closed, NULL, "True if the process handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef process_methods[] = {{"wait", (PyCFunction)(void (*)(void))process_wait,
                                         METH_VARARGS | METH_KEYWORDS,
                                         "wait(block=True) -> int | None"},
                                        {"read", process_read, METH_NOARGS, "read() -> bytes"},
                                        {"kill", (PyCFunction)(void (*)(void))process_kill,
                                         METH_VARARGS | METH_KEYWORDS, "kill(force=False) -> None"},
                                        {"close", process_close, METH_NOARGS, "close() -> None"},
                                        {"__enter__", process_enter, METH_NOARGS, NULL},
                                        {"__exit__", process_exit, METH_VARARGS, NULL},
                                        {NULL, NULL, 0, NULL}};

#endif /* PYSDL3_OS_EMSCRIPTEN */

static PyObject *
process_repr(PyObject *self_obj)
{
#if defined(PYSDL3_OS_EMSCRIPTEN)
    return PyUnicode_FromString("<NativeProcess (unsupported)>");
#else
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool open;
    PYSDL3_LOCK(st);
    open = (process_state(self_obj, st, &errmsg) != NULL);
    PYSDL3_UNLOCK(st);
    if (!open) {
        return PyUnicode_FromString("<NativeProcess (closed)>");
    }
    return PyUnicode_FromString("<NativeProcess (open)>");
#endif
}

static PyType_Spec NativeProcess_spec = {
    "sdl3.NativeProcess",
    sizeof(ProcessObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"NativeProcess()\n\nWrap an SDL_Process handle."},
        {Py_tp_dealloc, process_dealloc},
        {Py_tp_repr, process_repr},
        {Py_tp_getset, process_getset},
        {Py_tp_methods, process_methods},
        {0, NULL},
    },
};

/* =========================================================================
 * Module registration
 * ========================================================================= */

static PyMethodDef io_extra_module_methods[] = {
    /* Filesystem */
    {"fs_base_path", fs_base_path, METH_NOARGS, "fs_base_path() -> str | None"},
    {"fs_pref_path", (PyCFunction)(void (*)(void))fs_pref_path, METH_VARARGS | METH_KEYWORDS,
     "fs_pref_path(org, app) -> str"},
    {"fs_user_folder", (PyCFunction)(void (*)(void))fs_user_folder, METH_VARARGS | METH_KEYWORDS,
     "fs_user_folder(folder) -> str | None"},
    {"fs_copy_file", (PyCFunction)(void (*)(void))fs_copy_file, METH_VARARGS | METH_KEYWORDS,
     "fs_copy_file(src, dst) -> None"},
    {"fs_remove", (PyCFunction)(void (*)(void))fs_remove, METH_VARARGS | METH_KEYWORDS,
     "fs_remove(path) -> None"},
    {"fs_rename", (PyCFunction)(void (*)(void))fs_rename, METH_VARARGS | METH_KEYWORDS,
     "fs_rename(old, new) -> None"},
    {"fs_create_dir", (PyCFunction)(void (*)(void))fs_create_dir, METH_VARARGS | METH_KEYWORDS,
     "fs_create_dir(path) -> None"},
    {"fs_list_dir", (PyCFunction)(void (*)(void))fs_list_dir, METH_VARARGS | METH_KEYWORDS,
     "fs_list_dir(path) -> list[str]"},
    {"fs_stat", (PyCFunction)(void (*)(void))fs_stat, METH_VARARGS | METH_KEYWORDS,
     "fs_stat(path) -> tuple[int, int, int, int, int]"},
    /* Storage */
    {"storage_open_title", (PyCFunction)(void (*)(void))storage_open_title,
     METH_VARARGS | METH_KEYWORDS, "storage_open_title(override=None) -> NativeStorage"},
    {"storage_open_user", (PyCFunction)(void (*)(void))storage_open_user,
     METH_VARARGS | METH_KEYWORDS, "storage_open_user(org, app) -> NativeStorage"},
    {"storage_open_file", (PyCFunction)(void (*)(void))storage_open_file,
     METH_VARARGS | METH_KEYWORDS, "storage_open_file(path) -> NativeStorage"},
    /* Process */
    {"process_create", (PyCFunction)(void (*)(void))process_create, METH_VARARGS | METH_KEYWORDS,
     "process_create(args, pipe_stdio=True) -> NativeProcess"},
    {NULL, NULL, 0, NULL}};

int
sdl_io_extra_module(PyObject *m)
{
    PyObject *t_props = pysdl3_type_from_module(m, &NativeProperties_spec);
    if (!t_props) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, "NativeProperties", t_props);
    Py_DECREF(t_props);
    if (rc < 0) {
        return -1;
    }

    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_storage = pysdl3_type_from_module(m, &NativeStorage_spec);
    if (!st->t_storage) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "NativeStorage", st->t_storage) < 0) {
        return -1;
    }

    st->t_process = pysdl3_type_from_module(m, &NativeProcess_spec);
    if (!st->t_process) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "NativeProcess", st->t_process) < 0) {
        return -1;
    }

    if (PyModule_AddFunctions(m, io_extra_module_methods) < 0) {
        return -1;
    }

    /* Property types */
    if (PyModule_AddIntConstant(m, "PROPERTY_TYPE_INVALID", SDL_PROPERTY_TYPE_INVALID) < 0 ||
        PyModule_AddIntConstant(m, "PROPERTY_TYPE_POINTER", SDL_PROPERTY_TYPE_POINTER) < 0 ||
        PyModule_AddIntConstant(m, "PROPERTY_TYPE_STRING", SDL_PROPERTY_TYPE_STRING) < 0 ||
        PyModule_AddIntConstant(m, "PROPERTY_TYPE_NUMBER", SDL_PROPERTY_TYPE_NUMBER) < 0 ||
        PyModule_AddIntConstant(m, "PROPERTY_TYPE_FLOAT", SDL_PROPERTY_TYPE_FLOAT) < 0 ||
        PyModule_AddIntConstant(m, "PROPERTY_TYPE_BOOLEAN", SDL_PROPERTY_TYPE_BOOLEAN) < 0) {
        return -1;
    }

    /* Filesystem folder constants */
    if (PyModule_AddIntConstant(m, "FOLDER_HOME", SDL_FOLDER_HOME) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_DESKTOP", SDL_FOLDER_DESKTOP) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_DOCUMENTS", SDL_FOLDER_DOCUMENTS) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_DOWNLOADS", SDL_FOLDER_DOWNLOADS) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_MUSIC", SDL_FOLDER_MUSIC) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_PICTURES", SDL_FOLDER_PICTURES) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_PUBLICSHARE", SDL_FOLDER_PUBLICSHARE) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_SAVEDGAMES", SDL_FOLDER_SAVEDGAMES) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_SCREENSHOTS", SDL_FOLDER_SCREENSHOTS) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_TEMPLATES", SDL_FOLDER_TEMPLATES) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_VIDEOS", SDL_FOLDER_VIDEOS) < 0 ||
        PyModule_AddIntConstant(m, "FOLDER_COUNT", SDL_FOLDER_COUNT) < 0) {
        return -1;
    }

    /* Filesystem path types */
    if (PyModule_AddIntConstant(m, "PATHTYPE_NONE", SDL_PATHTYPE_NONE) < 0 ||
        PyModule_AddIntConstant(m, "PATHTYPE_FILE", SDL_PATHTYPE_FILE) < 0 ||
        PyModule_AddIntConstant(m, "PATHTYPE_DIRECTORY", SDL_PATHTYPE_DIRECTORY) < 0 ||
        PyModule_AddIntConstant(m, "PATHTYPE_OTHER", SDL_PATHTYPE_OTHER) < 0) {
        return -1;
    }

    return 0;
}
