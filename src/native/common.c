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
