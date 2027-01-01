#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <SDL3/SDL_vulkan.h>
#include <stdint.h>

#if defined(PYSDL3_OS_MACOS)
#include <SDL3/SDL_metal.h>
#endif

/* Function pointer types matching Vulkan's vkGetInstanceProcAddr signature
   without requiring vulkan/vulkan.h at build time. */
typedef void (*pysdl3_vk_void_fn)(void);
typedef pysdl3_vk_void_fn (*pysdl3_vk_get_instance_proc_addr_fn)(VkInstance, const char *);

/* =========================================================================
 * BlendMode (SDL_blendmode.h)
 * ========================================================================= */

static PyObject *
media_blend_compose(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"src_color", "dst_color", "color_op", "src_alpha",
                             "dst_alpha", "alpha_op",  NULL};
    int src_color = 0;
    int dst_color = 0;
    int color_op = 0;
    int src_alpha = 0;
    int dst_alpha = 0;
    int alpha_op = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "iiiiii:blend_compose", kwlist, &src_color,
                                     &dst_color, &color_op, &src_alpha, &dst_alpha, &alpha_op)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_BlendMode mode;
    PYSDL3_LOCK(st);
    mode = SDL_ComposeCustomBlendMode((SDL_BlendFactor)src_color, (SDL_BlendFactor)dst_color,
                                      (SDL_BlendOperation)color_op, (SDL_BlendFactor)src_alpha,
                                      (SDL_BlendFactor)dst_alpha, (SDL_BlendOperation)alpha_op);
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLong((unsigned long)mode);
}

/* =========================================================================
 * Camera (SDL_camera.h)
 * ========================================================================= */

typedef struct {
    PyObject_HEAD
    SDL_Camera *camera;
    unsigned long gen;
} NativeCameraObject;

/* Must be called with st->lock held. */
static SDL_Camera *
camera_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    NativeCameraObject *self = (NativeCameraObject *)self_obj;
    if (self->gen != st->generation) {
        self->camera = NULL;
        self->gen = 0;
    }
    if (!self->camera) {
        *errmsg = "Camera is closed";
        return NULL;
    }
    return self->camera;
}

static PyObject *
media_camera_get_ids(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_CameraID *ids;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ids = SDL_GetCameras(&count);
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

static int
camera_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"instance_id", NULL};
    unsigned long instance_id = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "k:NativeCamera", kwlist, &instance_id)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    NativeCameraObject *self = (NativeCameraObject *)self_obj;
    SDL_Camera *handle = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    handle = SDL_OpenCamera((SDL_CameraID)instance_id, NULL);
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
    self->camera = handle;
    self->gen = gen;
    return 0;
}

static void
camera_close_impl(NativeCameraObject *self, ModuleState *st)
{
    SDL_Camera *handle = NULL;
    PYSDL3_LOCK(st);
    if (self->camera && self->gen == st->generation) {
        handle = self->camera;
    }
    self->camera = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (handle) {
        PYSDL3_LOCK(st);
        SDL_CloseCamera(handle);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
camera_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    camera_close_impl((NativeCameraObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
camera_dealloc(PyObject *self_obj)
{
    NativeCameraObject *self = (NativeCameraObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->camera) {
        camera_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
camera_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
camera_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return camera_close(self_obj, NULL);
}

static PyObject *
camera_get_id(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_CameraID id = 0;
    PYSDL3_LOCK(st);
    SDL_Camera *cam = camera_state(self_obj, st, &errmsg);
    if (cam) {
        id = SDL_GetCameraID(cam);
    }
    PYSDL3_UNLOCK(st);
    if (!cam) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromUnsignedLong((unsigned long)id);
}

static PyObject *
camera_get_name(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    const char *name = NULL;
    PYSDL3_LOCK(st);
    SDL_Camera *cam = camera_state(self_obj, st, &errmsg);
    if (cam) {
        SDL_CameraID id = SDL_GetCameraID(cam);
        if (id != 0) {
            name = SDL_GetCameraName(id);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!cam) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(name ? name : "");
}

static PyObject *
camera_get_position(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int pos = SDL_CAMERA_POSITION_UNKNOWN;
    PYSDL3_LOCK(st);
    SDL_Camera *cam = camera_state(self_obj, st, &errmsg);
    if (cam) {
        SDL_CameraID id = SDL_GetCameraID(cam);
        if (id != 0) {
            pos = SDL_GetCameraPosition(id);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!cam) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyLong_FromLong(pos);
}

static PyObject *
camera_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (camera_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
camera_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    SDL_CameraID id = 0;
    const char *name = NULL;
    int pos = SDL_CAMERA_POSITION_UNKNOWN;
    PYSDL3_LOCK(st);
    SDL_Camera *cam = camera_state(self_obj, st, &errmsg);
    if (cam) {
        id = SDL_GetCameraID(cam);
        if (id != 0) {
            name = SDL_GetCameraName(id);
            pos = SDL_GetCameraPosition(id);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!cam) {
        return PyUnicode_FromString("<NativeCamera (closed)>");
    }
    return PyUnicode_FromFormat("<NativeCamera id=%lu name='%s' position=%d>", (unsigned long)id,
                                name ? name : "", pos);
}

static PyGetSetDef camera_getset[] = {
    {"id", camera_get_id, NULL, "Camera instance ID.", NULL},
    {"name", camera_get_name, NULL, "Camera human-readable name.", NULL},
    {"position", camera_get_position, NULL, "Camera position constant.", NULL},
    {"is_closed", camera_get_is_closed, NULL, "True if the camera handle is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef camera_methods[] = {
    {"close", camera_close, METH_NOARGS, "close() -> None\n\nClose the camera handle."},
    {"__enter__", camera_enter, METH_NOARGS, NULL},
    {"__exit__", camera_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeCamera_spec = {
    "sdl3.NativeCamera",
    sizeof(NativeCameraObject),
    0,
    Py_TPFLAGS_DEFAULT,
    (PyType_Slot[]){
        {Py_tp_doc, (void *)"NativeCamera(instance_id)\n\nOpen an SDL3 camera by instance ID."},
        {Py_tp_init, camera_init},
        {Py_tp_dealloc, camera_dealloc},
        {Py_tp_repr, camera_repr},
        {Py_tp_getset, camera_getset},
        {Py_tp_methods, camera_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* =========================================================================
 * Vulkan (SDL_vulkan.h)
 * ========================================================================= */

static PyObject *
media_vk_load_library(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", NULL};
    const char *path = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|z:vk_load_library", kwlist, &path)) {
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
    ok = SDL_Vulkan_LoadLibrary(path);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
media_vk_unload_library(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_Vulkan_UnloadLibrary();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
media_vk_get_instance_extensions(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    Uint32 count = 0;
    char const *const *exts = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    exts = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!exts) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!exts) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *list = PyList_New(0);
    if (!list) {
        return NULL;
    }
    for (Uint32 i = 0; i < count; i++) {
        PyObject *item = PyUnicode_FromString(exts[i] ? exts[i] : "");
        if (!item || PyList_Append(list, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(list);
            return NULL;
        }
        Py_DECREF(item);
    }
    return list;
}

static PyObject *
media_vk_get_proc_addr(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"instance", "name", NULL};
    unsigned long long instance_addr = 0;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "Ks:vk_get_proc_addr", kwlist, &instance_addr,
                                     &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    pysdl3_vk_get_instance_proc_addr_fn loader = NULL;
    pysdl3_vk_void_fn proc = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    loader = (pysdl3_vk_get_instance_proc_addr_fn)SDL_Vulkan_GetVkGetInstanceProcAddr();
    if (!loader) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    } else {
        /* NOLINTNEXTLINE(performance-no-int-to-ptr) */
        proc = loader((VkInstance)(uintptr_t)instance_addr, name);
    }
    PYSDL3_UNLOCK(st);
    if (!loader) {
        return pysdl3_raise(st, errbuf);
    }
    /* NOLINTNEXTLINE(performance-no-int-to-ptr) */
    return PyLong_FromVoidPtr((void *)(uintptr_t)proc);
}

/* =========================================================================
 * Metal (SDL_metal.h)
 * ========================================================================= */

static PyObject *
media_metal_supported(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
#if defined(PYSDL3_OS_MACOS)
    Py_RETURN_TRUE;
#else
    Py_RETURN_FALSE;
#endif
}

/* =========================================================================
 * OpenGL (SDL_video.h)
 * ========================================================================= */

typedef struct {
    PyObject_HEAD
    SDL_GLContext ctx;
    unsigned long gen;
} NativeGLContextObject;

/* Must be called with st->lock held. */
static SDL_GLContext
gl_context_state(PyObject *self_obj, ModuleState *st, const char **errmsg)
{
    NativeGLContextObject *self = (NativeGLContextObject *)self_obj;
    if (self->gen != st->generation) {
        self->ctx = NULL;
        self->gen = 0;
    }
    if (!self->ctx) {
        *errmsg = "GLContext is closed";
        return NULL;
    }
    return self->ctx;
}

static PyObject *
media_gl_set_attribute(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"attr", "value", NULL};
    int attr = 0;
    int value = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii:gl_set_attribute", kwlist, &attr, &value)) {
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
    ok = SDL_GL_SetAttribute((SDL_GLAttr)attr, value);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
media_gl_get_attribute(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"attr", NULL};
    int attr = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:gl_get_attribute", kwlist, &attr)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int value = 0;
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_GL_GetAttribute((SDL_GLAttr)attr, &value);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(value);
}

static PyObject *
media_gl_get_proc_address(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:gl_get_proc_address", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_FunctionPointer proc = NULL;
    PYSDL3_LOCK(st);
    proc = SDL_GL_GetProcAddress(name);
    PYSDL3_UNLOCK(st);
    /* NOLINTNEXTLINE(performance-no-int-to-ptr) */
    return PyLong_FromVoidPtr((void *)(uintptr_t)proc);
}

static PyObject *
media_gl_extension_supported(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ext", NULL};
    const char *ext = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:gl_extension_supported", kwlist, &ext)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool supported = false;
    PYSDL3_LOCK(st);
    supported = SDL_GL_ExtensionSupported(ext);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(supported);
}

static PyObject *
media_gl_get_swap_interval(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int interval = 0;
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_GL_GetSwapInterval(&interval);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLong(interval);
}

static PyObject *
media_gl_set_swap_interval(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"interval", NULL};
    int interval = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:gl_set_swap_interval", kwlist, &interval)) {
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
    ok = SDL_GL_SetSwapInterval(interval);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
media_gl_reset_attributes(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_GL_ResetAttributes();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static int
gl_context_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:NativeGLContext", kwlist, &window_obj)) {
        return -1;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    NativeGLContextObject *self = (NativeGLContextObject *)self_obj;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    SDL_GLContext ctx = NULL;
    unsigned long gen = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool win_ok = false;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Window *win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
    if (win) {
        win_ok = true;
        ctx = SDL_GL_CreateContext(win);
        if (ctx) {
            gen = st->generation;
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!win_ok) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return -1;
    }
    if (!ctx) {
        pysdl3_raise(st, errbuf);
        return -1;
    }
    self->ctx = ctx;
    self->gen = gen;
    return 0;
}

static void
gl_context_close_impl(NativeGLContextObject *self, ModuleState *st)
{
    SDL_GLContext ctx = NULL;
    PYSDL3_LOCK(st);
    if (self->ctx && self->gen == st->generation) {
        ctx = self->ctx;
    }
    self->ctx = NULL;
    self->gen = 0;
    PYSDL3_UNLOCK(st);
    if (ctx) {
        PYSDL3_LOCK(st);
        SDL_GL_DestroyContext(ctx);
        PYSDL3_UNLOCK(st);
    }
}

static PyObject *
gl_context_make_current(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:make_current", kwlist, &window_obj)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    bool ctx_ok = false;
    bool win_ok = false;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_GLContext ctx = gl_context_state(self_obj, st, &errmsg);
    if (ctx) {
        ctx_ok = true;
        SDL_Window *win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
        if (win) {
            win_ok = true;
            ok = SDL_GL_MakeCurrent(win, ctx);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ctx_ok) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!win_ok) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
gl_context_swap(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:swap", kwlist, &window_obj)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_VALUE;
    bool ctx_ok = false;
    bool win_ok = false;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_GLContext ctx = gl_context_state(self_obj, st, &errmsg);
    if (ctx) {
        ctx_ok = true;
        SDL_Window *win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
        if (win) {
            win_ok = true;
            ok = SDL_GL_SwapWindow(win);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ctx_ok) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!win_ok) {
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
gl_context_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    gl_context_close_impl((NativeGLContextObject *)self_obj, st);
    Py_RETURN_NONE;
}

static void
gl_context_dealloc(PyObject *self_obj)
{
    NativeGLContextObject *self = (NativeGLContextObject *)self_obj;
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    ModuleState *st = pysdl3_state(self_obj);
    if (st && self->ctx) {
        gl_context_close_impl(self, st);
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
gl_context_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    return Py_NewRef(self_obj);
}

static PyObject *
gl_context_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return gl_context_close(self_obj, NULL);
}

static PyObject *
gl_context_get_is_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (gl_context_state(self_obj, st, &errmsg) == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyObject *
gl_context_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    bool open;
    PYSDL3_LOCK(st);
    open = (gl_context_state(self_obj, st, &errmsg) != NULL);
    PYSDL3_UNLOCK(st);
    if (!open) {
        return PyUnicode_FromString("<NativeGLContext (closed)>");
    }
    return PyUnicode_FromString("<NativeGLContext (open)>");
}

static PyGetSetDef gl_context_getset[] = {
    {"is_closed", gl_context_get_is_closed, NULL, "True if the GL context is closed.", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyMethodDef gl_context_methods[] = {
    {"make_current", (PyCFunction)(void (*)(void))gl_context_make_current,
     METH_VARARGS | METH_KEYWORDS,
     "make_current(window) -> None\n\nSet up this OpenGL context for rendering into window."},
    {"swap", (PyCFunction)(void (*)(void))gl_context_swap, METH_VARARGS | METH_KEYWORDS,
     "swap(window) -> None\n\nUpdate window with OpenGL rendering."},
    {"close", gl_context_close, METH_NOARGS, "close() -> None\n\nDestroy the OpenGL context."},
    {"__enter__", gl_context_enter, METH_NOARGS, NULL},
    {"__exit__", gl_context_exit, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};

static PyType_Spec NativeGLContext_spec = {
    "sdl3.NativeGLContext",
    sizeof(NativeGLContextObject),
    0,
    Py_TPFLAGS_DEFAULT,
    (PyType_Slot[]){
        {Py_tp_doc,
         (void *)"NativeGLContext(window)\n\nCreate an OpenGL context for an OpenGL window."},
        {Py_tp_init, gl_context_init},
        {Py_tp_dealloc, gl_context_dealloc},
        {Py_tp_repr, gl_context_repr},
        {Py_tp_getset, gl_context_getset},
        {Py_tp_methods, gl_context_methods},
        {Py_tp_new, PyType_GenericNew},
        {0, NULL},
    },
};

/* =========================================================================
 * Module registration
 * ========================================================================= */

static PyMethodDef media_gfx_module_methods[] = {
    {"blend_compose", (PyCFunction)(void (*)(void))media_blend_compose,
     METH_VARARGS | METH_KEYWORDS,
     "blend_compose(src_color, dst_color, color_op, src_alpha, dst_alpha, alpha_op) -> int\n\n"
     "Compose a custom SDL blend mode."},
    {"camera_get_ids", media_camera_get_ids, METH_NOARGS,
     "camera_get_ids() -> list[int]\n\nReturn connected camera instance IDs."},
    {"vk_load_library", (PyCFunction)(void (*)(void))media_vk_load_library,
     METH_VARARGS | METH_KEYWORDS,
     "vk_load_library(path=None) -> None\n\nDynamically load the Vulkan loader library."},
    {"vk_unload_library", media_vk_unload_library, METH_NOARGS,
     "vk_unload_library() -> None\n\nUnload the Vulkan loader library."},
    {"vk_get_instance_extensions", media_vk_get_instance_extensions, METH_NOARGS,
     "vk_get_instance_extensions() -> list[str]\n\nReturn required Vulkan instance extensions."},
    {"vk_get_proc_addr", (PyCFunction)(void (*)(void))media_vk_get_proc_addr,
     METH_VARARGS | METH_KEYWORDS,
     "vk_get_proc_addr(instance, name) -> int\n\nResolve a Vulkan entry point address."},
    {"metal_supported", media_metal_supported, METH_NOARGS,
     "metal_supported() -> bool\n\nReturn True if Metal is supported on this platform."},
    {"gl_set_attribute", (PyCFunction)(void (*)(void))media_gl_set_attribute,
     METH_VARARGS | METH_KEYWORDS,
     "gl_set_attribute(attr, value) -> None\n\nSet an OpenGL window creation attribute."},
    {"gl_get_attribute", (PyCFunction)(void (*)(void))media_gl_get_attribute,
     METH_VARARGS | METH_KEYWORDS,
     "gl_get_attribute(attr) -> int\n\nGet the actual value for an OpenGL attribute."},
    {"gl_get_proc_address", (PyCFunction)(void (*)(void))media_gl_get_proc_address,
     METH_VARARGS | METH_KEYWORDS,
     "gl_get_proc_address(name) -> int\n\nGet an OpenGL function pointer by name."},
    {"gl_extension_supported", (PyCFunction)(void (*)(void))media_gl_extension_supported,
     METH_VARARGS | METH_KEYWORDS,
     "gl_extension_supported(ext) -> bool\n\nReturn True if the OpenGL extension is supported."},
    {"gl_get_swap_interval", media_gl_get_swap_interval, METH_NOARGS,
     "gl_get_swap_interval() -> int\n\nGet the swap interval for the current OpenGL context."},
    {"gl_set_swap_interval", (PyCFunction)(void (*)(void))media_gl_set_swap_interval,
     METH_VARARGS | METH_KEYWORDS,
     "gl_set_swap_interval(interval) -> None\n\nSet the swap interval for the current OpenGL "
     "context."},
    {"gl_reset_attributes", media_gl_reset_attributes, METH_NOARGS,
     "gl_reset_attributes() -> None\n\nReset all OpenGL attributes to their default values."},
    {NULL, NULL, 0, NULL}};

int
sdl_media_gfx_module(PyObject *m)
{
    PyObject *t_camera = pysdl3_type_from_module(m, &NativeCamera_spec);
    if (!t_camera) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, "NativeCamera", t_camera);
    Py_DECREF(t_camera);
    if (rc < 0) {
        return -1;
    }

    PyObject *t_gl_context = pysdl3_type_from_module(m, &NativeGLContext_spec);
    if (!t_gl_context) {
        return -1;
    }
    rc = PyModule_AddObjectRef(m, "NativeGLContext", t_gl_context);
    Py_DECREF(t_gl_context);
    if (rc < 0) {
        return -1;
    }

    if (PyModule_AddFunctions(m, media_gfx_module_methods) < 0) {
        return -1;
    }

    /* BlendMode constants */
    if (PyModule_AddIntConstant(m, "BLENDMODE_NONE", SDL_BLENDMODE_NONE) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_BLEND", SDL_BLENDMODE_BLEND) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_BLEND_PREMULTIPLIED",
                                SDL_BLENDMODE_BLEND_PREMULTIPLIED) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_ADD", SDL_BLENDMODE_ADD) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_ADD_PREMULTIPLIED", SDL_BLENDMODE_ADD_PREMULTIPLIED) <
            0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_MOD", SDL_BLENDMODE_MOD) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_MUL", SDL_BLENDMODE_MUL) < 0 ||
        PyModule_AddIntConstant(m, "BLENDMODE_INVALID", SDL_BLENDMODE_INVALID) < 0) {
        return -1;
    }

    /* BlendOperation constants */
    if (PyModule_AddIntConstant(m, "BLENDOP_ADD", SDL_BLENDOPERATION_ADD) < 0 ||
        PyModule_AddIntConstant(m, "BLENDOP_SUBTRACT", SDL_BLENDOPERATION_SUBTRACT) < 0 ||
        PyModule_AddIntConstant(m, "BLENDOP_REV_SUBTRACT", SDL_BLENDOPERATION_REV_SUBTRACT) < 0 ||
        PyModule_AddIntConstant(m, "BLENDOP_MINIMUM", SDL_BLENDOPERATION_MINIMUM) < 0 ||
        PyModule_AddIntConstant(m, "BLENDOP_MAXIMUM", SDL_BLENDOPERATION_MAXIMUM) < 0) {
        return -1;
    }

    /* BlendFactor constants */
    if (PyModule_AddIntConstant(m, "BLENDFACTOR_ZERO", SDL_BLENDFACTOR_ZERO) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_ONE", SDL_BLENDFACTOR_ONE) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_SRC_COLOR", SDL_BLENDFACTOR_SRC_COLOR) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_ONE_MINUS_SRC_COLOR",
                                SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_SRC_ALPHA", SDL_BLENDFACTOR_SRC_ALPHA) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_ONE_MINUS_SRC_ALPHA",
                                SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_DST_COLOR", SDL_BLENDFACTOR_DST_COLOR) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_ONE_MINUS_DST_COLOR",
                                SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_DST_ALPHA", SDL_BLENDFACTOR_DST_ALPHA) < 0 ||
        PyModule_AddIntConstant(m, "BLENDFACTOR_ONE_MINUS_DST_ALPHA",
                                SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA) < 0) {
        return -1;
    }

    /* Camera position constants */
    if (PyModule_AddIntConstant(m, "CAMERA_POSITION_UNKNOWN", SDL_CAMERA_POSITION_UNKNOWN) < 0 ||
        PyModule_AddIntConstant(m, "CAMERA_POSITION_FRONT_FACING",
                                SDL_CAMERA_POSITION_FRONT_FACING) < 0 ||
        PyModule_AddIntConstant(m, "CAMERA_POSITION_BACK_FACING", SDL_CAMERA_POSITION_BACK_FACING) <
            0) {
        return -1;
    }

    /* OpenGL attribute constants */
    if (PyModule_AddIntConstant(m, "GL_RED_SIZE", SDL_GL_RED_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_GREEN_SIZE", SDL_GL_GREEN_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_BLUE_SIZE", SDL_GL_BLUE_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_ALPHA_SIZE", SDL_GL_ALPHA_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_DEPTH_SIZE", SDL_GL_DEPTH_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_STENCIL_SIZE", SDL_GL_STENCIL_SIZE) < 0 ||
        PyModule_AddIntConstant(m, "GL_DOUBLEBUFFER", SDL_GL_DOUBLEBUFFER) < 0 ||
        PyModule_AddIntConstant(m, "GL_CONTEXT_MAJOR_VERSION", SDL_GL_CONTEXT_MAJOR_VERSION) < 0 ||
        PyModule_AddIntConstant(m, "GL_CONTEXT_MINOR_VERSION", SDL_GL_CONTEXT_MINOR_VERSION) < 0 ||
        PyModule_AddIntConstant(m, "GL_CONTEXT_PROFILE_MASK", SDL_GL_CONTEXT_PROFILE_MASK) < 0) {
        return -1;
    }

    return PyModule_AddIntConstant(m, "_media_gfx_available", 1);
}
