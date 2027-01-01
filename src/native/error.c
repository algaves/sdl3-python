/* SDL_error.h: thread-local error helpers, SdlError.from_sdl and error_scope().

   Nothing here takes the module lock: the SDL error is per thread, and these are
   meant to be callable from SDL callbacks. */
#include "common.h"
#include <string.h>

/* Python str of the calling thread's SDL error, optionally clearing it. The
   message is copied first because creating objects can run finalizers that call
   SDL and overwrite SDL's buffer. *oom reports SDL_OutOfMemory(). */
static PyObject *
take_error(bool clear, bool *oom)
{
    const char *msg = SDL_GetError();
    size_t size = strlen(msg) + 1;
    char *copy = PyMem_Malloc(size);
    if (!copy) {
        return PyErr_NoMemory();
    }
    memcpy(copy, msg, size);
    if (clear) {
        SDL_ClearError();
    }
    if (oom) {
        *oom = strcmp(copy, PYSDL3_OOM_MESSAGE) == 0;
    }
    PyObject *text = pysdl3_error_string(copy);
    PyMem_Free(copy);
    return text;
}

/* SDL_SetError() from a str or an exception. Returns -1 with an exception set. */
static int
set_from_object(PyObject *error)
{
    PyObject *text;
    if (PyUnicode_Check(error)) {
        text = Py_NewRef(error);
    } else if (PyExceptionInstance_Check(error)) {
        text = PyObject_Str(error);
        if (!text) {
            return -1;
        }
    } else {
        PyErr_Format(PyExc_TypeError, "error must be a str or an exception, not %.200s",
                     Py_TYPE(error)->tp_name);
        return -1;
    }
    PyObject *bytes = PyUnicode_AsEncodedString(text, "utf-8", "replace");
    Py_DECREF(text);
    if (!bytes) {
        return -1;
    }
    char *msg;
    /* A NULL length makes embedded NULs a ValueError instead of truncating. */
    if (PyBytes_AsStringAndSize(bytes, &msg, NULL) < 0) {
        Py_DECREF(bytes);
        return -1;
    }
    SDL_SetError("%s", msg);
    Py_DECREF(bytes);
    return 0;
}

static PyObject *
sdl_py_get_error(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return take_error(false, NULL);
}

static PyObject *
sdl_py_set_error(PyObject *Py_UNUSED(self), PyObject *error)
{
    if (set_from_object(error) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_clear_error(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    SDL_ClearError();
    Py_RETURN_NONE;
}

static PyObject *
sdl_py_check_error(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    if (!*SDL_GetError()) {
        Py_RETURN_NONE;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool oom = false;
    PyObject *text = take_error(true, &oom);
    if (text) {
        PyErr_SetObject(oom ? st->SdlMemoryError : st->SdlError, text);
        Py_DECREF(text);
    }
    return NULL;
}

/* classmethod SdlError.from_sdl: `self` is the sdl3 module, args[0] the class. */
static PyObject *
sdl_py_from_sdl(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"", "fallback", "clear", NULL};
    PyObject *cls;
    PyObject *fallback = NULL;
    int clear = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|U$p:from_sdl", kwlist, &cls, &fallback,
                                     &clear)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool oom = false;
    PyObject *text = take_error(clear != 0, &oom);
    if (!text) {
        return NULL;
    }
    if (PyUnicode_GetLength(text) == 0 && fallback) {
        Py_DECREF(text);
        text = Py_NewRef(fallback);
    }
    if (oom && cls == st->SdlError) {
        cls = st->SdlMemoryError;
    }
    PyObject *exc = PyObject_CallFunctionObjArgs(cls, text, NULL);
    Py_DECREF(text);
    return exc;
}

static PyMethodDef from_sdl_def = {
    "from_sdl", (PyCFunction)(void (*)(void))sdl_py_from_sdl, METH_VARARGS | METH_KEYWORDS,
    "from_sdl(fallback='', *, clear=True) -> SdlError\n\nBuild (without raising) an exception "
    "from the SDL error of this thread, using fallback when there is none."};

/* ---- error_scope ---- */

typedef struct {
    PyObject_HEAD
    int bridge;
} ErrorScopeObject;

static PyObject *
error_scope_enter(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    SDL_ClearError();
    return Py_NewRef(self);
}

static PyObject *
error_scope_exit(PyObject *self, PyObject *args)
{
    PyObject *type;
    PyObject *value;
    PyObject *traceback;
    if (!PyArg_ParseTuple(args, "OOO:__exit__", &type, &value, &traceback)) {
        return NULL;
    }
    SDL_ClearError();
    if (((ErrorScopeObject *)self)->bridge && PyExceptionInstance_Check(value) &&
        PyErr_GivenExceptionMatches(value, PyExc_Exception) && set_from_object(value) < 0) {
        /* The block's exception must not be replaced by a failing __str__. */
        PyErr_Clear();
        SDL_SetError("%s", Py_TYPE(value)->tp_name);
    }
    Py_RETURN_FALSE;
}

static void
error_scope_dealloc(PyObject *self)
{
    PyTypeObject *type = Py_TYPE(self);
    ((freefunc)PyType_GetSlot(type, Py_tp_free))(self);
    Py_DECREF(type);
}

static PyMethodDef error_scope_methods[] = {
    {"__enter__", error_scope_enter, METH_NOARGS, "Clear the SDL error of this thread."},
    {"__exit__", error_scope_exit, METH_VARARGS,
     "Clear the SDL error, or bridge the exception into it."},
    {NULL, NULL, 0, NULL}};

static PyType_Slot error_scope_slots[] = {
    {Py_tp_dealloc, error_scope_dealloc}, {Py_tp_methods, error_scope_methods}, {0, NULL}};

static PyType_Spec error_scope_spec = {"sdl3._ErrorScope", sizeof(ErrorScopeObject), 0,
                                       Py_TPFLAGS_DEFAULT, error_scope_slots};

static PyObject *
sdl_py_error_scope(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"bridge", NULL};
    int bridge = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|$p:error_scope", kwlist, &bridge)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PyTypeObject *type = (PyTypeObject *)st->t_error_scope;
    ErrorScopeObject *scope = (ErrorScopeObject *)PyType_GenericAlloc(type, 0);
    if (scope) {
        scope->bridge = bridge;
    }
    return (PyObject *)scope;
}

static PyMethodDef error_methods[] = {
    {"get_error", sdl_py_get_error, METH_NOARGS,
     "get_error() -> str\n\nReturn the SDL error message of this thread ('' if none)."},
    {"set_error", sdl_py_set_error, METH_O,
     "set_error(error) -> None\n\nSet the SDL error of this thread from a str or an exception. "
     "The text is taken literally; no format directives are interpreted."},
    {"clear_error", sdl_py_clear_error, METH_NOARGS,
     "clear_error() -> None\n\nClear the SDL error of this thread."},
    {"check_error", sdl_py_check_error, METH_NOARGS,
     "check_error() -> None\n\nIf an SDL error is set, clear it and raise SdlError "
     "(SdlMemoryError when out of memory)."},
    {"error_scope", (PyCFunction)(void (*)(void))sdl_py_error_scope, METH_VARARGS | METH_KEYWORDS,
     "error_scope(*, bridge=False) -> context manager\n\nClear the SDL error on entry and exit. "
     "With bridge=True, an Exception leaving the block is stored with set_error() instead. "
     "Exceptions are never suppressed."},
    {NULL, NULL, 0, NULL}};

int
sdl_error_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st || PyModule_AddFunctions(m, error_methods) < 0) {
        return -1;
    }
    st->t_error_scope = pysdl3_type_from_module(m, &error_scope_spec);
    if (!st->t_error_scope) {
        return -1;
    }
    PyObject *func = PyCFunction_NewEx(&from_sdl_def, m, NULL);
    if (!func) {
        return -1;
    }
    PyObject *method = PyClassMethod_New(func);
    Py_DECREF(func);
    if (!method) {
        return -1;
    }
    int result = PyObject_SetAttrString(st->SdlError, "from_sdl", method);
    Py_DECREF(method);
    return result;
}
