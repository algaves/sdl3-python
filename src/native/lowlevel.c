#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <stdint.h>

/* -------------------------------------------------------------------------
 * GUID (SDL_guid.h)
 * ---------------------------------------------------------------------- */

static PyObject *
ll_guid_to_string(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", NULL};
    const char *data = NULL;
    Py_ssize_t len = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y#:guid_to_string", kwlist, &data, &len)) {
        return NULL;
    }
    if (len != 16) {
        PyErr_SetString(PyExc_ValueError, "GUID data must be exactly 16 bytes");
        return NULL;
    }
    SDL_GUID guid;
    memcpy(guid.data, data, 16);
    char buf[33];
    SDL_GUIDToString(guid, buf, (int)sizeof buf);
    return PyUnicode_FromString(buf);
}

static PyObject *
ll_guid_from_string(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"hex_str", NULL};
    const char *hex_str = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:guid_from_string", kwlist, &hex_str)) {
        return NULL;
    }
    SDL_GUID guid = SDL_StringToGUID(hex_str);
    return PyBytes_FromStringAndSize((const char *)guid.data, 16);
}

/* -------------------------------------------------------------------------
 * HIDAPI (SDL_hidapi.h)
 * ---------------------------------------------------------------------- */

typedef struct {
    PyObject_HEAD
#if !defined(PYSDL3_OS_EMSCRIPTEN)
    SDL_hid_device *dev;
#else
    int unused;
#endif
} HidDeviceObject;

#if defined(PYSDL3_OS_EMSCRIPTEN)

static PyObject *
ll_hid_init(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static PyObject *
ll_hid_exit(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static PyObject *
ll_hid_enumerate(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static PyObject *
hid_open(PyObject *Py_UNUSED(cls), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static int
hid_init_type(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return -1;
}

static PyObject *
hid_read(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static PyObject *
hid_write(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError, "HIDAPI is not supported on Emscripten");
    return NULL;
}

static PyObject *
hid_close(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(ignored))
{
    Py_RETURN_NONE;
}

static PyObject *
hid_get_is_closed(PyObject *Py_UNUSED(self_obj), void *Py_UNUSED(closure))
{
    Py_RETURN_TRUE;
}

static void
hid_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

#else

static PyObject *
wchar_to_py_or_none(const wchar_t *s)
{
    if (!s) {
        Py_RETURN_NONE;
    }
    return PyUnicode_FromWideChar(s, -1);
}

static PyObject *
ll_hid_init(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    int rc;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    rc = SDL_hid_init();
    if (rc < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (rc < 0) {
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}

static PyObject *
ll_hid_exit(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    int rc;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    rc = SDL_hid_exit();
    if (rc < 0) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (rc < 0) {
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}

static PyObject *
ll_hid_enumerate(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"vendor_id", "product_id", NULL};
    unsigned short vendor_id = 0;
    unsigned short product_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|HH:hid_enumerate", kwlist, &vendor_id,
                                     &product_id)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_hid_device_info *devs = NULL;
    PYSDL3_LOCK(st);
    devs = SDL_hid_enumerate(vendor_id, product_id);
    PYSDL3_UNLOCK(st);

    PyObject *list = PyList_New(0);
    if (!list) {
        if (devs) {
            PYSDL3_LOCK(st);
            SDL_hid_free_enumeration(devs);
            PYSDL3_UNLOCK(st);
        }
        return NULL;
    }

    for (SDL_hid_device_info *cur = devs; cur != NULL; cur = cur->next) {
        PyObject *d = PyDict_New();
        if (!d) {
            goto fail;
        }
        PyObject *v;

        v = PyUnicode_FromString(cur->path ? cur->path : "");
        if (!v || PyDict_SetItemString(d, "path", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromUnsignedLong((unsigned long)cur->vendor_id);
        if (!v || PyDict_SetItemString(d, "vendor_id", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromUnsignedLong((unsigned long)cur->product_id);
        if (!v || PyDict_SetItemString(d, "product_id", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = wchar_to_py_or_none(cur->serial_number);
        if (!v || PyDict_SetItemString(d, "serial_number", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromUnsignedLong((unsigned long)cur->release_number);
        if (!v || PyDict_SetItemString(d, "release_number", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = wchar_to_py_or_none(cur->manufacturer_string);
        if (!v || PyDict_SetItemString(d, "manufacturer_string", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = wchar_to_py_or_none(cur->product_string);
        if (!v || PyDict_SetItemString(d, "product_string", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromUnsignedLong((unsigned long)cur->usage_page);
        if (!v || PyDict_SetItemString(d, "usage_page", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromUnsignedLong((unsigned long)cur->usage);
        if (!v || PyDict_SetItemString(d, "usage", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromLong(cur->interface_number);
        if (!v || PyDict_SetItemString(d, "interface_number", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        v = PyLong_FromLong((long)cur->bus_type);
        if (!v || PyDict_SetItemString(d, "bus_type", v) < 0) {
            Py_XDECREF(v);
            Py_DECREF(d);
            goto fail;
        }
        Py_DECREF(v);

        int append_rc = PyList_Append(list, d);
        Py_DECREF(d);
        if (append_rc < 0) {
            goto fail;
        }
    }

    if (devs) {
        PYSDL3_LOCK(st);
        SDL_hid_free_enumeration(devs);
        PYSDL3_UNLOCK(st);
    }
    return list;

fail:
    Py_DECREF(list);
    if (devs) {
        PYSDL3_LOCK(st);
        SDL_hid_free_enumeration(devs);
        PYSDL3_UNLOCK(st);
    }
    return NULL;
}

static int
hid_open_into(HidDeviceObject *self, ModuleState *st, unsigned short vendor_id,
              unsigned short product_id, PyObject *serial_obj)
{
    wchar_t *wserial = NULL;
    if (serial_obj && serial_obj != Py_None) {
        if (!PyUnicode_Check(serial_obj)) {
            PyErr_SetString(PyExc_TypeError, "serial must be str or None");
            return -1;
        }
        wserial = PyUnicode_AsWideCharString(serial_obj, NULL);
        if (!wserial) {
            return -1;
        }
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_hid_device *dev = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    dev = SDL_hid_open(vendor_id, product_id, wserial);
    if (!dev) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (wserial) {
        PyMem_Free(wserial);
    }
    if (!dev) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    self->dev = dev;
    return 0;
}

static int
hid_init_type(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"vendor_id", "product_id", "serial", NULL};
    unsigned short vendor_id = 0;
    unsigned short product_id = 0;
    PyObject *serial_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "HH|O:NativeHidDevice", kwlist, &vendor_id,
                                     &product_id, &serial_obj)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    return hid_open_into((HidDeviceObject *)self_obj, st, vendor_id, product_id, serial_obj);
}

static PyObject *
hid_open(PyObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"vendor_id", "product_id", "serial", NULL};
    unsigned short vendor_id = 0;
    unsigned short product_id = 0;
    PyObject *serial_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "HH|O:open", kwlist, &vendor_id, &product_id,
                                     &serial_obj)) {
        return NULL;
    }
    PyTypeObject *tp = (PyTypeObject *)cls;
    PyObject *obj = tp->tp_alloc(tp, 0);
    if (!obj) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(obj);
    if (!st) {
        Py_DECREF(obj);
        return NULL;
    }
    if (hid_open_into((HidDeviceObject *)obj, st, vendor_id, product_id, serial_obj) < 0) {
        Py_DECREF(obj);
        return NULL;
    }
    return obj;
}

static void
hid_close_impl(HidDeviceObject *self, ModuleState *st)
{
    SDL_hid_device *dev = NULL;
    PYSDL3_LOCK(st);
    dev = self->dev;
    self->dev = NULL;
    PYSDL3_UNLOCK(st);
    if (dev) {
        PYSDL3_LOCK(st);
        SDL_hid_close(dev);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
hid_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    hid_close_impl((HidDeviceObject *)self_obj, st);
    Py_RETURN_NONE;
}

static PyObject *
hid_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool closed;
    PYSDL3_LOCK(st);
    closed = (((HidDeviceObject *)self_obj)->dev == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
hid_read(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"length", "timeout_ms", NULL};
    Py_ssize_t length = 0;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "n|i:read", kwlist, &length, &timeout_ms)) {
        return NULL;
    }
    if (length < 0) {
        PyErr_SetString(PyExc_ValueError, "length must be non-negative");
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_hid_device *dev = NULL;
    PYSDL3_LOCK(st);
    dev = ((HidDeviceObject *)self_obj)->dev;
    PYSDL3_UNLOCK(st);
    if (!dev) {
        PyErr_SetString(PyExc_ValueError, "HID device is closed");
        return NULL;
    }
    if (length == 0) {
        return PyBytes_FromStringAndSize("", 0);
    }
    unsigned char *buf = (unsigned char *)PyMem_Malloc((size_t)length);
    if (!buf) {
        return PyErr_NoMemory();
    }
    int n = 0;
    Py_BEGIN_ALLOW_THREADS SDL_ClearError();
    n = SDL_hid_read_timeout(dev, buf, (size_t)length, timeout_ms);
    Py_END_ALLOW_THREADS if (n < 0)
    {
        char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
        PyMem_Free(buf);
        return pysdl3_raise(st, errbuf);
    }
    PyObject *res = PyBytes_FromStringAndSize((const char *)buf, (Py_ssize_t)n);
    PyMem_Free(buf);
    return res;
}

static PyObject *
hid_write(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"data", NULL};
    const char *data = NULL;
    Py_ssize_t len = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y#:write", kwlist, &data, &len)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_hid_device *dev = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    int n = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    dev = ((HidDeviceObject *)self_obj)->dev;
    if (dev) {
        n = SDL_hid_write(dev, (const unsigned char *)data, (size_t)len);
        if (n < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!dev) {
        PyErr_SetString(PyExc_ValueError, "HID device is closed");
        return NULL;
    }
    if (n < 0) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(n);
}

static void
hid_dealloc(PyObject *self_obj)
{
    HidDeviceObject *self = (HidDeviceObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->dev) {
        hid_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

#endif /* PYSDL3_OS_EMSCRIPTEN */

static PyObject *
hid_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
hid_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return hid_close(self_obj, NULL);
}

static PyGetSetDef hid_getset[] = {
    {"is_closed", hid_get_is_closed, NULL, "True if the HID device handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef hid_methods[] = {
    {"open", (PyCFunction)(void (*)(void))hid_open, METH_CLASS | METH_VARARGS | METH_KEYWORDS,
     "open(vendor_id, product_id, serial=None) -> NativeHidDevice\n\nOpen a HID device."},
    {"read", (PyCFunction)(void (*)(void))hid_read, METH_VARARGS | METH_KEYWORDS,
     "read(length, timeout_ms=-1) -> bytes\n\nRead an input report from the HID device."},
    {"write", (PyCFunction)(void (*)(void))hid_write, METH_VARARGS | METH_KEYWORDS,
     "write(data) -> int\n\nWrite an output report to the HID device."},
    {"close", hid_close, METH_NOARGS, "close() -> None\n\nClose the HID device handle."},
    {"__enter__", hid_enter, METH_NOARGS, NULL},
    {"__exit__", hid_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeHidDevice_spec = {
    "sdl3.hidapi.NativeHidDevice",
    sizeof(HidDeviceObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Native SDL3 HIDAPI device handle."},
        {Py_tp_init, hid_init_type},
        {Py_tp_dealloc, hid_dealloc},
        {Py_tp_getset, hid_getset},
        {Py_tp_methods, hid_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* -------------------------------------------------------------------------
 * LoadSO (SDL_loadso.h)
 * ---------------------------------------------------------------------- */

typedef struct {
    PyObject_HEAD
#if !defined(PYSDL3_OS_EMSCRIPTEN)
    SDL_SharedObject *handle;
#else
    int unused;
#endif
} SharedObject;

#if defined(PYSDL3_OS_EMSCRIPTEN)

static int
so_init_type(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError,
                    "Dynamic library loading is not supported on Emscripten");
    return -1;
}

static PyObject *
so_load_function(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(args),
                 PyObject *Py_UNUSED(kwds))
{
    PyErr_SetString(PyExc_NotImplementedError,
                    "Dynamic library loading is not supported on Emscripten");
    return NULL;
}

static PyObject *
so_close(PyObject *Py_UNUSED(self_obj), PyObject *Py_UNUSED(ignored))
{
    Py_RETURN_NONE;
}

static PyObject *
so_get_is_closed(PyObject *Py_UNUSED(self_obj), void *Py_UNUSED(closure))
{
    Py_RETURN_TRUE;
}

static void
so_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

#else

static int
so_init_type(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:NativeSharedObject", kwlist, &path)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_SharedObject *handle = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_LoadObject(path);
    if (!handle) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    ((SharedObject *)self_obj)->handle = handle;
    return 0;
}

static PyObject *
so_load_function(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:load_function", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    SDL_SharedObject *handle = NULL;
    SDL_FunctionPointer fn = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = ((SharedObject *)self_obj)->handle;
    if (handle) {
        fn = SDL_LoadFunction(handle, name);
        if (!fn) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        PyErr_SetString(PyExc_ValueError, "SharedObject is closed");
        return NULL;
    }
    if (!fn) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromUnsignedLongLong((unsigned long long)(uintptr_t)fn);
}

static void
so_close_impl(SharedObject *self, ModuleState *st)
{
    SDL_SharedObject *handle = NULL;
    PYSDL3_LOCK(st);
    handle = self->handle;
    self->handle = NULL;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_UnloadObject(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
so_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    so_close_impl((SharedObject *)self_obj, st);
    Py_RETURN_NONE;
}

static PyObject *
so_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool closed;
    PYSDL3_LOCK(st);
    closed = (((SharedObject *)self_obj)->handle == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static void
so_dealloc(PyObject *self_obj)
{
    SharedObject *self = (SharedObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->handle) {
        so_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

#endif /* PYSDL3_OS_EMSCRIPTEN */

static PyObject *
so_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
so_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return so_close(self_obj, NULL);
}

static PyGetSetDef so_getset[] = {
    {"is_closed", so_get_is_closed, NULL, "True if the shared object has been unloaded.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef so_methods[] = {
    {"load_function", (PyCFunction)(void (*)(void))so_load_function, METH_VARARGS | METH_KEYWORDS,
     "load_function(name) -> int\n\nReturn the address of an exported function symbol."},
    {"close", so_close, METH_NOARGS, "close() -> None\n\nUnload the shared object."},
    {"__enter__", so_enter, METH_NOARGS, NULL},
    {"__exit__", so_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeSharedObject_spec = {
    "sdl3.loadso.NativeSharedObject",
    sizeof(SharedObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Native SDL3 shared object loader."},
        {Py_tp_init, so_init_type},
        {Py_tp_dealloc, so_dealloc},
        {Py_tp_getset, so_getset},
        {Py_tp_methods, so_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* -------------------------------------------------------------------------
 * Thread / Mutex / Atomic (SDL_thread.h, SDL_mutex.h, SDL_atomic.h)
 * ---------------------------------------------------------------------- */

static PyObject *
ll_thread_current_id(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    SDL_ThreadID tid = SDL_GetCurrentThreadID();
    return PyLong_FromUnsignedLongLong((unsigned long long)tid);
}

static PyObject *
ll_thread_set_priority(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"priority", NULL};
    int priority = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:thread_set_priority", kwlist, &priority)) {
        return NULL;
    }
    bool ok = SDL_SetCurrentThreadPriority((SDL_ThreadPriority)priority);
    return PyBool_FromLong(ok);
}

typedef struct {
    PyObject_HEAD
    SDL_Mutex *mutex;
} MutexObject;

static int
mutex_init_type(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, ":NativeMutex", kwlist)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_ClearError();
    SDL_Mutex *mtx = SDL_CreateMutex();
    if (!mtx) {
        PYSDL3_LOCK(st);
        pysdl3_capture_error(errbuf, sizeof errbuf);
        PYSDL3_UNLOCK(st);
        pysdl3_raise(st, errbuf);
        return -1;
    }
    ((MutexObject *)self_obj)->mutex = mtx;
    return 0;
}

static void
mutex_dealloc(PyObject *self_obj)
{
    MutexObject *self = (MutexObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    if (self->mutex) {
        SDL_DestroyMutex(self->mutex);
        self->mutex = NULL;
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
mutex_lock(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    MutexObject *self = (MutexObject *)self_obj;
    if (!self->mutex) {
        PyErr_SetString(PyExc_ValueError, "Mutex is not initialized");
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS SDL_LockMutex(self->mutex);
    Py_END_ALLOW_THREADS Py_RETURN_NONE;
}

static PyObject *
mutex_try_lock(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    MutexObject *self = (MutexObject *)self_obj;
    if (!self->mutex) {
        PyErr_SetString(PyExc_ValueError, "Mutex is not initialized");
        return NULL;
    }
    bool locked = SDL_TryLockMutex(self->mutex);
    return PyBool_FromLong(locked);
}

static PyObject *
mutex_unlock(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    MutexObject *self = (MutexObject *)self_obj;
    if (!self->mutex) {
        PyErr_SetString(PyExc_ValueError, "Mutex is not initialized");
        return NULL;
    }
    SDL_UnlockMutex(self->mutex);
    Py_RETURN_NONE;
}

static PyObject *
mutex_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    PyObject *res = mutex_lock(self_obj, NULL);
    if (!res) {
        return NULL;
    }
    Py_DECREF(res);
    return Py_NewRef(self_obj);
}

static PyObject *
mutex_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return mutex_unlock(self_obj, NULL);
}

static PyMethodDef mutex_methods[] = {
    {"lock", mutex_lock, METH_NOARGS, "lock() -> None\n\nLock the mutex, blocking if needed."},
    {"try_lock", mutex_try_lock, METH_NOARGS,
     "try_lock() -> bool\n\nTry to lock the mutex without blocking."},
    {"unlock", mutex_unlock, METH_NOARGS, "unlock() -> None\n\nUnlock the mutex."},
    {"__enter__", mutex_enter, METH_NOARGS, NULL},
    {"__exit__", mutex_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeMutex_spec = {
    "sdl3.thread.NativeMutex",
    sizeof(MutexObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Native SDL3 recursive mutex."},
        {Py_tp_init, mutex_init_type},
        {Py_tp_dealloc, mutex_dealloc},
        {Py_tp_methods, mutex_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

typedef struct {
    PyObject_HEAD
    SDL_AtomicInt atomic;
} AtomicIntObject;

static int
atomic_init_type(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"value", NULL};
    int value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:NativeAtomicInt", kwlist, &value)) {
        return -1;
    }
    SDL_SetAtomicInt(&((AtomicIntObject *)self_obj)->atomic, value);
    return 0;
}

static PyObject *
atomic_get(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    int val = SDL_GetAtomicInt(&((AtomicIntObject *)self_obj)->atomic);
    return PyLong_FromLong(val);
}

static PyObject *
atomic_set(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"value", NULL};
    int value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:set", kwlist, &value)) {
        return NULL;
    }
    int old = SDL_SetAtomicInt(&((AtomicIntObject *)self_obj)->atomic, value);
    return PyLong_FromLong(old);
}

static PyObject *
atomic_add(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"value", NULL};
    int value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:add", kwlist, &value)) {
        return NULL;
    }
    int old = SDL_AddAtomicInt(&((AtomicIntObject *)self_obj)->atomic, value);
    return PyLong_FromLong(old);
}

static PyObject *
atomic_cas(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"oldval", "newval", NULL};
    int oldval = 0;
    int newval = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii:compare_and_swap", kwlist, &oldval, &newval)) {
        return NULL;
    }
    bool ok = SDL_CompareAndSwapAtomicInt(&((AtomicIntObject *)self_obj)->atomic, oldval, newval);
    return PyBool_FromLong(ok);
}

static void
atomic_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyMethodDef atomic_methods[] = {
    {"get", atomic_get, METH_NOARGS, "get() -> int\n\nAtomically read the integer value."},
    {"set", (PyCFunction)(void (*)(void))atomic_set, METH_VARARGS | METH_KEYWORDS,
     "set(value) -> int\n\nAtomically set the value and return the previous value."},
    {"add", (PyCFunction)(void (*)(void))atomic_add, METH_VARARGS | METH_KEYWORDS,
     "add(value) -> int\n\nAtomically add value and return the previous value."},
    {"compare_and_swap", (PyCFunction)(void (*)(void))atomic_cas, METH_VARARGS | METH_KEYWORDS,
     "compare_and_swap(oldval, newval) -> bool\n\nAtomically swap if equal to oldval."},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeAtomicInt_spec = {
    "sdl3.thread.NativeAtomicInt",
    sizeof(AtomicIntObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"Native SDL3 atomic integer."},
        {Py_tp_init, atomic_init_type},
        {Py_tp_dealloc, atomic_dealloc},
        {Py_tp_methods, atomic_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* -------------------------------------------------------------------------
 * Module registration
 * ---------------------------------------------------------------------- */

static PyMethodDef lowlevel_module_methods[] = {
    {"guid_to_string", (PyCFunction)(void (*)(void))ll_guid_to_string, METH_VARARGS | METH_KEYWORDS,
     "guid_to_string(data) -> str\n\nConvert a 16-byte GUID to a hex string."},
    {"guid_from_string", (PyCFunction)(void (*)(void))ll_guid_from_string,
     METH_VARARGS | METH_KEYWORDS,
     "guid_from_string(hex_str) -> bytes\n\nConvert a hex GUID string to 16 bytes."},
    {"hid_init", ll_hid_init, METH_NOARGS, "hid_init() -> None\n\nInitialize HIDAPI."},
    {"hid_exit", ll_hid_exit, METH_NOARGS, "hid_exit() -> None\n\nFinalize HIDAPI."},
    {"hid_enumerate", (PyCFunction)(void (*)(void))ll_hid_enumerate, METH_VARARGS | METH_KEYWORDS,
     "hid_enumerate(vendor_id=0, product_id=0) -> list[dict[str, object]]\n\nEnumerate HID "
     "devices."},
    {"thread_current_id", ll_thread_current_id, METH_NOARGS,
     "thread_current_id() -> int\n\nReturn the current thread ID."},
    {"thread_set_priority", (PyCFunction)(void (*)(void))ll_thread_set_priority,
     METH_VARARGS | METH_KEYWORDS,
     "thread_set_priority(priority) -> bool\n\nSet the priority of the current thread."},
    {NULL, NULL, 0, NULL}};

static int
register_type(PyObject *m, const char *name, PyType_Spec *spec)
{
    PyObject *tp = pysdl3_type_from_module(m, spec);
    if (!tp) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, tp);
    Py_DECREF(tp);
    return rc;
}

int
sdl_lowlevel_module(PyObject *m)
{
    if (register_type(m, "NativeHidDevice", &NativeHidDevice_spec) < 0 ||
        register_type(m, "NativeSharedObject", &NativeSharedObject_spec) < 0 ||
        register_type(m, "NativeMutex", &NativeMutex_spec) < 0 ||
        register_type(m, "NativeAtomicInt", &NativeAtomicInt_spec) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, lowlevel_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "THREAD_PRIORITY_LOW", SDL_THREAD_PRIORITY_LOW) < 0 ||
        PyModule_AddIntConstant(m, "THREAD_PRIORITY_NORMAL", SDL_THREAD_PRIORITY_NORMAL) < 0 ||
        PyModule_AddIntConstant(m, "THREAD_PRIORITY_HIGH", SDL_THREAD_PRIORITY_HIGH) < 0 ||
        PyModule_AddIntConstant(m, "THREAD_PRIORITY_TIME_CRITICAL",
                                SDL_THREAD_PRIORITY_TIME_CRITICAL) < 0) {
        return -1;
    }
    return 0;
}
