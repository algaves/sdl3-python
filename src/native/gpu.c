#define PY_SSIZE_T_CLEAN
#include "common.h"

typedef struct {
    PyObject_HEAD
    SDL_GPUDevice *device;
    unsigned long gen;
} GpuDeviceObject;

typedef struct {
    PyObject_HEAD
    SDL_GPUShader *shader;
    PyObject *device;
    unsigned long gen;
} GpuShaderObject;

static SDL_GPUDevice *
gpu_device_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_gpu_device)) {
        *errmsg = "expected a Device";
        return NULL;
    }
    GpuDeviceObject *d = (GpuDeviceObject *)obj;
    if (d->gen != st->generation) {
        d->device = NULL;
    }
    if (!d->device) {
        *errmsg = "Device is closed";
        return NULL;
    }
    return d->device;
}

static void
device_close_locked(GpuDeviceObject *self, ModuleState *st)
{
    if (self->device && self->gen == st->generation) {
        SDL_DestroyGPUDevice(self->device);
    }
    self->device = NULL;
    self->gen = 0;
}

static PyObject *
Device_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    GpuDeviceObject *self = (GpuDeviceObject *)type->tp_alloc(type, 0);
    if (self) {
        self->device = NULL;
    }
    return (PyObject *)self;
}

static int
Device_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"shader_formats", "debug", "name", NULL};
    unsigned long long formats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC |
                                 SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL |
                                 SDL_GPU_SHADERFORMAT_METALLIB;
    int debug = 0;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|Kpz:Device", kwlist, &formats, &debug, &name)) {
        return -1;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    device_close_locked(self, st);
    SDL_ClearError();
    self->device = SDL_CreateGPUDevice((SDL_GPUShaderFormat)formats, debug != 0, name);
    if (!self->device) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
        result = -1;
    } else {
        self->gen = st->generation;
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        PyErr_SetString(st->SdlError, errbuf);
    }
    return result;
}

static void
Device_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        device_close_locked((GpuDeviceObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Device_driver_doc, "Name of the active GPU backend driver (read-only).");

static PyObject *
Device_get_driver(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[64] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &errmsg);
    if (dev) {
        const char *s = SDL_GetGPUDeviceDriver(dev);
        if (s) {
            SDL_strlcpy(name, s, sizeof name);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Device_claim_window_doc,
             "claim_window(window: Window) -> None\n\nAssign a Window to this GPU device for "
             "presenting.");

static PyObject *
Device_claim_window(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:claim_window", kwlist, &window_obj)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *argmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &argmsg);
    if (dev) {
        SDL_Window *win = NULL;
        if (!PyObject_TypeCheck(window_obj, (PyTypeObject *)st->t_window)) {
            argmsg = "expected a Window";
        } else {
            win = ((WindowObject *)window_obj)->win;
            if (!win) {
                argmsg = "Window is closed";
            }
        }
        if (!argmsg) {
            SDL_ClearError();
            ok = SDL_ClaimWindowForGPUDevice(dev, win);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (argmsg) {
        PyErr_SetString(PyExc_ValueError, argmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Device_release_window_doc,
             "release_window(window: Window) -> None\n\nRelease a previously claimed Window.");

static PyObject *
Device_release_window(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:release_window", kwlist, &window_obj)) {
        return NULL;
    }
    const char *argmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &argmsg);
    if (dev) {
        if (!PyObject_TypeCheck(window_obj, (PyTypeObject *)st->t_window)) {
            argmsg = "expected a Window";
        } else {
            WindowObject *wo = (WindowObject *)window_obj;
            if (!wo->win) {
                argmsg = "Window is closed";
            } else {
                SDL_ReleaseWindowFromGPUDevice(dev, wo->win);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (argmsg) {
        PyErr_SetString(PyExc_ValueError, argmsg);
        return NULL;
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Device_swapchain_format_doc,
             "swapchain_format(window: Window) -> int\n\n"
             "Return the SDL_GPUTextureFormat used by the window's swapchain.");

static PyObject *
Device_swapchain_format(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:swapchain_format", kwlist, &window_obj)) {
        return NULL;
    }
    const char *argmsg = NULL;
    long format = 0;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &argmsg);
    if (dev) {
        if (!PyObject_TypeCheck(window_obj, (PyTypeObject *)st->t_window)) {
            argmsg = "expected a Window";
        } else {
            WindowObject *wo = (WindowObject *)window_obj;
            if (!wo->win) {
                argmsg = "Window is closed";
            } else {
                format = (long)SDL_GetGPUSwapchainTextureFormat(dev, wo->win);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (argmsg) {
        PyErr_SetString(PyExc_ValueError, argmsg);
        return NULL;
    }
    return PyLong_FromLong(format);
}

PyDoc_STRVAR(
    Device_create_shader_doc,
    "create_shader(code: bytes, format: int, stage: int, entrypoint: str = \"main\",\n"
    "              num_samplers: int = 0, num_storage_textures: int = 0,\n"
    "              num_storage_buffers: int = 0, num_uniform_buffers: int = 0) -> Shader\n\n"
    "Create a GPU shader object from compiled shader bytecode.");

static PyObject *
Device_create_shader(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"code",
                             "format",
                             "stage",
                             "entrypoint",
                             "num_samplers",
                             "num_storage_textures",
                             "num_storage_buffers",
                             "num_uniform_buffers",
                             NULL};
    Py_buffer code;
    int format;
    int stage;
    const char *entrypoint = "main";
    unsigned int num_samplers = 0, num_storage_textures = 0, num_storage_buffers = 0,
                 num_uniform_buffers = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*ii|sIIII:create_shader", kwlist, &code, &format,
                                     &stage, &entrypoint, &num_samplers, &num_storage_textures,
                                     &num_storage_buffers, &num_uniform_buffers)) {
        return NULL;
    }
    GpuShaderObject *wrapped = (GpuShaderObject *)((PyTypeObject *)st->t_gpu_shader)
                                   ->tp_alloc((PyTypeObject *)st->t_gpu_shader, 0);
    if (!wrapped) {
        PyBuffer_Release(&code);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *argmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &argmsg);
    if (dev) {
        SDL_GPUShaderCreateInfo info;
        SDL_zero(info);
        info.code_size = code.len;
        info.code = (const Uint8 *)code.buf;
        info.entrypoint = entrypoint;
        info.format = (SDL_GPUShaderFormat)format;
        info.stage = (SDL_GPUShaderStage)stage;
        info.num_samplers = num_samplers;
        info.num_storage_textures = num_storage_textures;
        info.num_storage_buffers = num_storage_buffers;
        info.num_uniform_buffers = num_uniform_buffers;
        SDL_ClearError();
        SDL_GPUShader *shader = SDL_CreateGPUShader(dev, &info);
        if (!shader) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            wrapped->shader = shader;
            wrapped->device = Py_NewRef(self_obj);
            wrapped->gen = st->generation;
            ok = true;
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&code);
    if (!ok) {
        Py_DECREF(wrapped);
        if (argmsg) {
            PyErr_SetString(PyExc_ValueError, argmsg);
            return NULL;
        }
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(Device_close_doc, "close() -> None\n\nDestroy the GPU device.");

static PyObject *
Device_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    device_close_locked((GpuDeviceObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Device_enter_doc,
             "__enter__() -> Device\n\nReturn self for use as a context manager.");

static PyObject *
Device_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    gpu_device_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Device_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the device on context exit.");

static PyObject *
Device_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Device_close(self_obj, NULL);
}

static PyMethodDef Device_methods[] = {
    {"claim_window", (PyCFunction)(void (*)(void))Device_claim_window, METH_VARARGS | METH_KEYWORDS,
     Device_claim_window_doc},
    {"release_window", (PyCFunction)(void (*)(void))Device_release_window,
     METH_VARARGS | METH_KEYWORDS, Device_release_window_doc},
    {"swapchain_format", (PyCFunction)(void (*)(void))Device_swapchain_format,
     METH_VARARGS | METH_KEYWORDS, Device_swapchain_format_doc},
    {"create_shader", (PyCFunction)(void (*)(void))Device_create_shader,
     METH_VARARGS | METH_KEYWORDS, Device_create_shader_doc},
    {"close", Device_close, METH_NOARGS, Device_close_doc},
    {"__enter__", Device_enter, METH_NOARGS, Device_enter_doc},
    {"__exit__", Device_exit, METH_VARARGS, Device_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Device_getset[] = {{"driver", Device_get_driver, NULL, Device_driver_doc, NULL},
                                      {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Device_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[64] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = gpu_device_ptr(st, self_obj, &errmsg);
    if (dev) {
        const char *s = SDL_GetGPUDeviceDriver(dev);
        if (s) {
            SDL_strlcpy(name, s, sizeof name);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Device closed>");
    }
    PyObject *name_obj = PyUnicode_FromString(name);
    if (!name_obj) {
        return NULL;
    }
    PyObject *result = PyUnicode_FromFormat("<Device driver=%R>", name_obj);
    Py_DECREF(name_obj);
    return result;
}

static PyType_Slot Device_slots[] = {
    {Py_tp_doc, (void *)"Device(shader_formats=..., debug=False, name=None)\n\nAn SDL3 GPU device. "
                        "Supports the context manager protocol."},
    {Py_tp_new, Device_new},
    {Py_tp_init, Device_init},
    {Py_tp_dealloc, Device_dealloc},
    {Py_tp_repr, Device_repr},
    {Py_tp_methods, Device_methods},
    {Py_tp_getset, Device_getset},
    {0, NULL},
};

static PyType_Spec Device_spec = {
    "sdl3.gpu.Device", sizeof(GpuDeviceObject), 0, Py_TPFLAGS_DEFAULT, Device_slots,
};

/* ---- Shader ---------------------------------------------------------- */

static void
shader_close_locked(GpuShaderObject *self, ModuleState *st, PyObject **to_unref)
{
    if (self->shader && self->gen == st->generation && self->device) {
        const char *ignored = NULL;
        SDL_GPUDevice *dev = gpu_device_ptr(st, self->device, &ignored);
        if (dev) {
            SDL_ReleaseGPUShader(dev, self->shader);
        }
    }
    self->shader = NULL;
    self->gen = 0;
    if (self->device) {
        *to_unref = self->device;
        self->device = NULL;
    }
}

static PyObject *
Shader_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    GpuShaderObject *self = (GpuShaderObject *)type->tp_alloc(type, 0);
    if (self) {
        self->shader = NULL;
        self->device = NULL;
    }
    return (PyObject *)self;
}

static void
Shader_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    PyObject *to_unref = NULL;
    if (st) {
        PYSDL3_LOCK(st);
        shader_close_locked((GpuShaderObject *)self_obj, st, &to_unref);
        PYSDL3_UNLOCK(st);
    }
    Py_XDECREF(to_unref);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Shader_close_doc, "close() -> None\n\nRelease the shader object.");

static PyObject *
Shader_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *to_unref = NULL;
    PYSDL3_LOCK(st);
    shader_close_locked((GpuShaderObject *)self_obj, st, &to_unref);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(to_unref);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Shader_enter_doc,
             "__enter__() -> Shader\n\nReturn self for use as a context manager.");

static PyObject *
Shader_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool open = false;
    PYSDL3_LOCK(st);
    GpuShaderObject *s = (GpuShaderObject *)self_obj;
    if (s->gen == st->generation && s->shader && s->device) {
        const char *ignored = NULL;
        if (gpu_device_ptr(st, s->device, &ignored)) {
            open = true;
        }
    }
    PYSDL3_UNLOCK(st);
    if (!open) {
        PyErr_SetString(PyExc_ValueError, "Shader is closed");
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Shader_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nRelease the shader on context "
             "exit.");

static PyObject *
Shader_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Shader_close(self_obj, NULL);
}

static PyMethodDef Shader_methods[] = {{"close", Shader_close, METH_NOARGS, Shader_close_doc},
                                       {"__enter__", Shader_enter, METH_NOARGS, Shader_enter_doc},
                                       {"__exit__", Shader_exit, METH_VARARGS, Shader_exit_doc},
                                       {NULL, NULL, 0, NULL}};

static PyObject *
Shader_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    bool open = false;
    PYSDL3_LOCK(st);
    GpuShaderObject *s = (GpuShaderObject *)self_obj;
    if (s->gen == st->generation && s->shader && s->device) {
        const char *ignored = NULL;
        if (gpu_device_ptr(st, s->device, &ignored)) {
            open = true;
        }
    }
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromString(open ? "<Shader open>" : "<Shader closed>");
}

static PyType_Slot Shader_slots[] = {
    {Py_tp_doc, (void *)"A GPU shader object owned by a Device."},
    {Py_tp_new, Shader_new},
    {Py_tp_dealloc, Shader_dealloc},
    {Py_tp_repr, Shader_repr},
    {Py_tp_methods, Shader_methods},
    {0, NULL},
};

static PyType_Spec Shader_spec = {
    "sdl3.gpu.Shader", sizeof(GpuShaderObject), 0, Py_TPFLAGS_DEFAULT, Shader_slots,
};

/* ---- Module functions ------------------------------------------------ */

PyDoc_STRVAR(gpu_get_num_drivers_doc,
             "get_num_drivers() -> int\n\nReturn the number of available GPU backends.");

static PyObject *
gpu_get_num_drivers(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    int n;
    PYSDL3_LOCK(st);
    n = SDL_GetNumGPUDrivers();
    PYSDL3_UNLOCK(st);
    return PyLong_FromLong(n);
}

PyDoc_STRVAR(gpu_get_driver_doc,
             "get_driver(index: int) -> str\n\nReturn the name of a GPU backend by index.");

static PyObject *
gpu_get_driver(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"index", NULL};
    int index;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_driver", kwlist, &index)) {
        return NULL;
    }
    char name[64] = "";
    bool found = false;
    PYSDL3_LOCK(st);
    const char *s = SDL_GetGPUDriver(index);
    if (s) {
        SDL_strlcpy(name, s, sizeof name);
        found = true;
    }
    PYSDL3_UNLOCK(st);
    if (!found) {
        PyErr_SetString(PyExc_IndexError, "GPU driver index out of range");
        return NULL;
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(gpu_supports_shader_formats_doc,
             "supports_shader_formats(formats: int, name: str | None = None) -> bool\n\n"
             "Return True if a GPU backend supports the given shader format flags.");

static PyObject *
gpu_supports_shader_formats(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"formats", "name", NULL};
    unsigned long long formats;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "K|z:supports_shader_formats", kwlist, &formats,
                                     &name)) {
        return NULL;
    }
    bool supported;
    PYSDL3_LOCK(st);
    supported = SDL_GPUSupportsShaderFormats((SDL_GPUShaderFormat)formats, name);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(supported);
}

static int
gpu_add_const(PyObject *m, const char *name, unsigned long long value)
{
    PyObject *v = PyLong_FromUnsignedLongLong(value);
    if (!v) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, v);
    Py_DECREF(v);
    return rc;
}

PyDoc_STRVAR(gpu_get_drivers_doc,
             "get_drivers() -> list[str]\n\nReturn a list of all available GPU driver names.");

static PyObject *
gpu_get_drivers(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    typedef char GpuDriverName[64];
    GpuDriverName stack_names[16];
    GpuDriverName *names = stack_names;
    int n = 0;
    PYSDL3_LOCK(st);
    n = SDL_GetNumGPUDrivers();
    if (n > 0) {
        if (n > 16) {
            names = (GpuDriverName *)SDL_calloc((size_t)n, sizeof(*names));
        }
        if (names) {
            for (int i = 0; i < n; i++) {
                const char *s = SDL_GetGPUDriver(i);
                SDL_strlcpy(names[i], s ? s : "", sizeof(names[i]));
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (n > 0 && !names) {
        return PyErr_NoMemory();
    }
    PyObject *list = PyList_New(n > 0 ? n : 0);
    if (!list) {
        if (names != stack_names) {
            SDL_free(names);
        }
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        PyObject *item = PyUnicode_FromString(names[i]);
        if (!item) {
            Py_DECREF(list);
            if (names != stack_names) {
                SDL_free(names);
            }
            return NULL;
        }
        PyList_SET_ITEM(list, i, item);
    }
    if (names != stack_names) {
        SDL_free(names);
    }
    return list;
}

int
sdl_gpu_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_gpu_device = pysdl3_type_from_module(m, &Device_spec);
    if (!st->t_gpu_device) {
        return -1;
    }
    st->t_gpu_shader = pysdl3_type_from_module(m, &Shader_spec);
    if (!st->t_gpu_shader) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Device", st->t_gpu_device) < 0 ||
        PyModule_AddObjectRef(m, "Shader", st->t_gpu_shader) < 0) {
        return -1;
    }
    static PyMethodDef gpu_methods[] = {
        {"get_num_drivers", gpu_get_num_drivers, METH_NOARGS, gpu_get_num_drivers_doc},
        {"get_driver", (PyCFunction)(void (*)(void))gpu_get_driver, METH_VARARGS | METH_KEYWORDS,
         gpu_get_driver_doc},
        {"get_drivers", gpu_get_drivers, METH_NOARGS, gpu_get_drivers_doc},
        {"supports_shader_formats", (PyCFunction)(void (*)(void))gpu_supports_shader_formats,
         METH_VARARGS | METH_KEYWORDS, gpu_supports_shader_formats_doc},
        {NULL, NULL, 0, NULL}};
    if (PyModule_AddFunctions(m, gpu_methods) < 0) {
        return -1;
    }
    if (gpu_add_const(m, "GPU_SHADERFORMAT_SPIRV", SDL_GPU_SHADERFORMAT_SPIRV) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_DXBC", SDL_GPU_SHADERFORMAT_DXBC) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_DXIL", SDL_GPU_SHADERFORMAT_DXIL) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_MSL", SDL_GPU_SHADERFORMAT_MSL) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_METALLIB", SDL_GPU_SHADERFORMAT_METALLIB) < 0 ||
        gpu_add_const(m, "GPUSHADERSTAGE_VERTEX", SDL_GPU_SHADERSTAGE_VERTEX) < 0 ||
        gpu_add_const(m, "GPUSHADERSTAGE_FRAGMENT", SDL_GPU_SHADERSTAGE_FRAGMENT) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_gpu_available", Py_True);
}
