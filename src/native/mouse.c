#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_Cursor *cursor;
    unsigned long gen;
} CursorObject;

/* Must be called with st->lock held. */
static SDL_Cursor *
cursor_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    CursorObject *self = (CursorObject *)self_obj;
    if (self->gen != st->generation) {
        self->cursor = NULL;
        self->gen = 0;
    }
    if (!self->cursor) {
        *errmsg = "Cursor is closed";
        return NULL;
    }
    return self->cursor;
}

static void
cursor_close_impl(CursorObject *self, ModuleState *st)
{
    SDL_Cursor *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->cursor && self->gen == st->generation) {
        handle = self->cursor;
    }
    self->cursor = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_DestroyCursor(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
cursor_wrap(PyTypeObject *tp, SDL_Cursor *handle, unsigned long gen)
{
    CursorObject *obj = (CursorObject *)tp->tp_alloc(tp, 0);
    if (!obj) {
        return NULL;
    }
    obj->cursor = handle;
    obj->gen = gen;
    return (PyObject *)obj;
}

static PyObject *
mouse_get_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    float x = 0.0f;
    float y = 0.0f;
    SDL_MouseButtonFlags buttons;
    PYSDL3_LOCK(st);
    buttons = SDL_GetMouseState(&x, &y);
    PYSDL3_UNLOCK(st);
    return Py_BuildValue("(kdd)", (unsigned long)buttons, (double)x, (double)y);
}

static PyObject *
mouse_get_global_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    float x = 0.0f;
    float y = 0.0f;
    SDL_MouseButtonFlags buttons;
    PYSDL3_LOCK(st);
    buttons = SDL_GetGlobalMouseState(&x, &y);
    PYSDL3_UNLOCK(st);
    return Py_BuildValue("(kdd)", (unsigned long)buttons, (double)x, (double)y);
}

static PyObject *
mouse_get_relative_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    float x = 0.0f;
    float y = 0.0f;
    SDL_MouseButtonFlags buttons;
    PYSDL3_LOCK(st);
    buttons = SDL_GetRelativeMouseState(&x, &y);
    PYSDL3_UNLOCK(st);
    return Py_BuildValue("(kdd)", (unsigned long)buttons, (double)x, (double)y);
}

static PyObject *
mouse_warp(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", "x", "y", NULL};
    PyObject *win_obj = NULL;
    float x = 0.0f;
    float y = 0.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "Off:mouse_warp", kwlist, &win_obj, &x, &y)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    SDL_Window *win = NULL;
    PYSDL3_LOCK(st);
    win = pysdl3_window_ptr(st, win_obj, &errmsg, &errkind);
    if (win) {
        SDL_WarpMouseInWindow(win, x, y);
    }
    PYSDL3_UNLOCK(st);
    if (!win) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return NULL;
    }
    Py_RETURN_NONE;
}

static PyObject *
mouse_warp_global(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"x", "y", NULL};
    float x = 0.0f;
    float y = 0.0f;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ff:mouse_warp_global", kwlist, &x, &y)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_WarpMouseGlobal(x, y);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
mouse_show(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_ShowCursor();
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
mouse_hide(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_HideCursor();
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
mouse_is_visible(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool visible;
    PYSDL3_LOCK(st);
    visible = SDL_CursorVisible();
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(visible);
}

static PyObject *
cursor_create_system_impl(PyTypeObject *tp, ModuleState *st, int cursor_id)
{
    SDL_Cursor *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_CreateSystemCursor((SDL_SystemCursor)cursor_id);
    if (handle) {
        gen = st->generation;
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *obj = cursor_wrap(tp, handle, gen);
    if (!obj) {
        PYSDL3_LOCK(st);
        SDL_DestroyCursor(handle);
        PYSDL3_UNLOCK(st);
        return NULL;
    }
    return obj;
}

static PyObject *
cursor_create_color_impl(PyTypeObject *tp, ModuleState *st, PyObject *surface_obj, int hot_x,
                         int hot_y)
{
    SDL_Cursor *handle = NULL;
    SDL_Surface *surf = NULL;
    unsigned long gen = 0;
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    surf = pysdl3_surface_ptr(st, surface_obj, &errmsg);
    if (surf) {
        handle = SDL_CreateColorCursor(surf, hot_x, hot_y);
        if (handle) {
            gen = st->generation;
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!surf) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!handle) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *obj = cursor_wrap(tp, handle, gen);
    if (!obj) {
        PYSDL3_LOCK(st);
        SDL_DestroyCursor(handle);
        PYSDL3_UNLOCK(st);
        return NULL;
    }
    return obj;
}

static ModuleState *
cursor_state_from_type(PyTypeObject *tp)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    ModuleState *st = (ModuleState *)PyType_GetModuleState(tp);
    if (!st) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
    }
    return st;
#else
    CursorObject *tmp = (CursorObject *)tp->tp_alloc(tp, 0);
    if (!tmp) {
        return NULL;
    }
    ModuleState *st = pysdl3_state((PyObject *)tmp);
    Py_DECREF(tmp);
    return st;
#endif
}

static PyObject *
cursor_from_system(PyObject *cls_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"cursor_id", NULL};
    int cursor_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:from_system", kwlist, &cursor_id)) {
        return NULL;
    }
    ModuleState *st = cursor_state_from_type((PyTypeObject *)cls_obj);
    if (!st) {
        return NULL;
    }
    return cursor_create_system_impl((PyTypeObject *)cls_obj, st, cursor_id);
}

static PyObject *
cursor_from_color(PyObject *cls_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"surface", "hot_x", "hot_y", NULL};
    PyObject *surface_obj = NULL;
    int hot_x = 0;
    int hot_y = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|ii:from_color", kwlist, &surface_obj, &hot_x,
                                     &hot_y)) {
        return NULL;
    }
    ModuleState *st = cursor_state_from_type((PyTypeObject *)cls_obj);
    if (!st) {
        return NULL;
    }
    return cursor_create_color_impl((PyTypeObject *)cls_obj, st, surface_obj, hot_x, hot_y);
}

static PyObject *
mouse_create_system_cursor(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"cursor_id", NULL};
    int cursor_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:mouse_create_system_cursor", kwlist,
                                     &cursor_id)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    if (!st->t_cursor) {
        PyErr_SetString(PyExc_SystemError, "Cursor type is unavailable");
        return NULL;
    }
    return cursor_create_system_impl((PyTypeObject *)st->t_cursor, st, cursor_id);
}

static PyObject *
mouse_create_color_cursor(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"surface", "hot_x", "hot_y", NULL};
    PyObject *surface_obj = NULL;
    int hot_x = 0;
    int hot_y = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|ii:mouse_create_color_cursor", kwlist,
                                     &surface_obj, &hot_x, &hot_y)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    if (!st->t_cursor) {
        PyErr_SetString(PyExc_SystemError, "Cursor type is unavailable");
        return NULL;
    }
    return cursor_create_color_impl((PyTypeObject *)st->t_cursor, st, surface_obj, hot_x, hot_y);
}

static PyObject *
cursor_set(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Cursor *cur = cursor_state(self_obj, st, &errmsg);
    if (cur) {
        ok = SDL_SetCursor(cur);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!cur) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
cursor_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    cursor_close_impl((CursorObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
cursor_dealloc(PyObject *self_obj)
{
    CursorObject *self = (CursorObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->cursor) {
        cursor_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
cursor_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
cursor_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return cursor_close(self_obj, NULL);
}

static PyObject *
cursor_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (cursor_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
cursor_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool open;
    PYSDL3_LOCK(st);
    open = (cursor_state(self_obj, st, &errmsg) != NULL);
    PYSDL3_UNLOCK(st);
    if (!open) {
        return PyUnicode_FromString("<Cursor (closed)>");
    }
    return PyUnicode_FromString("<Cursor (open)>");
}

static PyGetSetDef cursor_getset[] = {
    {"is_closed", cursor_get_is_closed, NULL, "True if the cursor handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef cursor_methods[] = {
    {"from_system", (PyCFunction)(void (*)(void))cursor_from_system,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS,
     "from_system(cursor_id) -> Cursor\n\nCreate a system cursor."},
    {"from_color", (PyCFunction)(void (*)(void))cursor_from_color,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS,
     "from_color(surface, hot_x=0, hot_y=0) -> Cursor\n\nCreate a color cursor from a Surface."},
    {"set", cursor_set, METH_NOARGS, "set() -> None\n\nSet this cursor as the active cursor."},
    {"close", cursor_close, METH_NOARGS, "close() -> None\n\nDestroy the cursor handle."},
    {"__enter__", cursor_enter, METH_NOARGS, NULL},
    {"__exit__", cursor_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec Cursor_spec = {
    "sdl3.mouse.Cursor",
    sizeof(CursorObject),
    0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"SDL3 mouse cursor handle."},
        {Py_tp_dealloc, cursor_dealloc},
        {Py_tp_repr, cursor_repr},
        {Py_tp_getset, cursor_getset},
        {Py_tp_methods, cursor_methods},
        {0, NULL},
    },
};

static PyMethodDef mouse_module_methods[] = {
    {"mouse_get_state", mouse_get_state, METH_NOARGS,
     "mouse_get_state() -> tuple[int, float, float]\n\nReturn (buttons, x, y) relative to focus "
     "window."},
    {"mouse_get_global_state", mouse_get_global_state, METH_NOARGS,
     "mouse_get_global_state() -> tuple[int, float, float]\n\nReturn (buttons, x, y) relative to "
     "desktop."},
    {"mouse_get_relative_state", mouse_get_relative_state, METH_NOARGS,
     "mouse_get_relative_state() -> tuple[int, float, float]\n\nReturn (buttons, dx, dy) since "
     "last call."},
    {"mouse_warp", (PyCFunction)(void (*)(void))mouse_warp, METH_VARARGS | METH_KEYWORDS,
     "mouse_warp(window, x, y) -> None\n\nMove the mouse cursor to (x, y) within window."},
    {"mouse_warp_global", (PyCFunction)(void (*)(void))mouse_warp_global,
     METH_VARARGS | METH_KEYWORDS,
     "mouse_warp_global(x, y) -> None\n\nMove the mouse cursor to global (x, y)."},
    {"mouse_show", mouse_show, METH_NOARGS, "mouse_show() -> None\n\nShow the cursor."},
    {"mouse_hide", mouse_hide, METH_NOARGS, "mouse_hide() -> None\n\nHide the cursor."},
    {"mouse_is_visible", mouse_is_visible, METH_NOARGS,
     "mouse_is_visible() -> bool\n\nReturn True if the cursor is currently visible."},
    {"mouse_create_system_cursor", (PyCFunction)(void (*)(void))mouse_create_system_cursor,
     METH_VARARGS | METH_KEYWORDS,
     "mouse_create_system_cursor(cursor_id) -> Cursor\n\nCreate a system cursor."},
    {"mouse_create_color_cursor", (PyCFunction)(void (*)(void))mouse_create_color_cursor,
     METH_VARARGS | METH_KEYWORDS,
     "mouse_create_color_cursor(surface, hot_x=0, hot_y=0) -> Cursor\n\nCreate a color cursor."},
    {NULL, NULL, 0, NULL}};

int
sdl_mouse_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_cursor = pysdl3_type_from_module(m, &Cursor_spec);
    if (!st->t_cursor) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Cursor", st->t_cursor) < 0) {
        return -1;
    }
    if (PyModule_AddFunctions(m, mouse_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "MOUSE_BUTTON_LEFT", SDL_BUTTON_LEFT) < 0 ||
        PyModule_AddIntConstant(m, "MOUSE_BUTTON_MIDDLE", SDL_BUTTON_MIDDLE) < 0 ||
        PyModule_AddIntConstant(m, "MOUSE_BUTTON_RIGHT", SDL_BUTTON_RIGHT) < 0 ||
        PyModule_AddIntConstant(m, "MOUSE_BUTTON_X1", SDL_BUTTON_X1) < 0 ||
        PyModule_AddIntConstant(m, "MOUSE_BUTTON_X2", SDL_BUTTON_X2) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_DEFAULT", SDL_SYSTEM_CURSOR_DEFAULT) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_TEXT", SDL_SYSTEM_CURSOR_TEXT) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_WAIT", SDL_SYSTEM_CURSOR_WAIT) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_CROSSHAIR", SDL_SYSTEM_CURSOR_CROSSHAIR) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_PROGRESS", SDL_SYSTEM_CURSOR_PROGRESS) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_NWSE_RESIZE", SDL_SYSTEM_CURSOR_NWSE_RESIZE) <
            0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_NESW_RESIZE", SDL_SYSTEM_CURSOR_NESW_RESIZE) <
            0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_EW_RESIZE", SDL_SYSTEM_CURSOR_EW_RESIZE) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_NS_RESIZE", SDL_SYSTEM_CURSOR_NS_RESIZE) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_MOVE", SDL_SYSTEM_CURSOR_MOVE) < 0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_NOT_ALLOWED", SDL_SYSTEM_CURSOR_NOT_ALLOWED) <
            0 ||
        PyModule_AddIntConstant(m, "SYSTEM_CURSOR_POINTER", SDL_SYSTEM_CURSOR_POINTER) < 0) {
        return -1;
    }
    return 0;
}
