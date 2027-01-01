#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_SHADERCROSS

static int
ensure_sc_init_locked(ModuleState *st, char *errbuf, size_t errbuf_size)
{
    if (st->shadercross_initialized) {
        return 0;
    }
    SDL_ClearError();
    if (!SDL_ShaderCross_Init()) {
        pysdl3_capture_error(errbuf, errbuf_size);
        return -1;
    }
    st->shadercross_initialized = 1;
    return 0;
}

static void
parse_spirv_info(Py_buffer *buf, const char *entrypoint, int stage,
                 SDL_ShaderCross_SPIRV_Info *info)
{
    SDL_zero(*info);
    info->bytecode = (const Uint8 *)buf->buf;
    info->bytecode_size = (size_t)buf->len;
    info->entrypoint = entrypoint;
    info->shader_stage = (SDL_ShaderCross_ShaderStage)stage;
}

static void
parse_hlsl_info(const char *source, const char *entrypoint, const char *include_dir, int stage,
                SDL_ShaderCross_HLSL_Info *info)
{
    SDL_zero(*info);
    info->source = source;
    info->entrypoint = entrypoint;
    info->include_dir = include_dir;
    info->shader_stage = (SDL_ShaderCross_ShaderStage)stage;
}

static PyObject *
build_bytes_result(void *data, size_t size)
{
    PyObject *result = PyBytes_FromStringAndSize((const char *)data, (Py_ssize_t)size);
    SDL_free(data);
    return result;
}

PyDoc_STRVAR(sc_get_hlsl_formats_doc,
             "get_hlsl_shader_formats() -> int\n\n"
             "Return the SDL_GPUShaderFormat flags that HLSL compilation can produce.");

static PyObject *
sc_get_hlsl_formats(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    unsigned long long formats;
    PYSDL3_LOCK(st);
    formats = (unsigned long long)SDL_ShaderCross_GetHLSLShaderFormats();
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLongLong(formats);
}

PyDoc_STRVAR(sc_get_spirv_formats_doc,
             "get_spirv_shader_formats() -> int\n\n"
             "Return the SDL_GPUShaderFormat flags that SPIR-V transpilation can produce.");

static PyObject *
sc_get_spirv_formats(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    unsigned long long formats;
    PYSDL3_LOCK(st);
    formats = (unsigned long long)SDL_ShaderCross_GetSPIRVShaderFormats();
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLongLong(formats);
}

PyDoc_STRVAR(sc_compile_spirv_doc,
             "compile_spirv_from_hlsl(source: str, entrypoint: str = \"main\", stage: int = 0,\n"
             "                        include_dir: str | None = None) -> bytes\n\n"
             "Compile HLSL source text to SPIR-V bytecode.");

static PyObject *
sc_compile_spirv(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"source", "entrypoint", "stage", "include_dir", NULL};
    const char *source;
    const char *entrypoint = "main";
    int stage = 0;
    const char *include_dir = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|siz:compile_spirv_from_hlsl", kwlist, &source,
                                     &entrypoint, &stage, &include_dir)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    void *data = NULL;
    size_t size = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_sc_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ShaderCross_HLSL_Info info;
        parse_hlsl_info(source, entrypoint, include_dir, stage, &info);
        SDL_ClearError();
        data = SDL_ShaderCross_CompileSPIRVFromHLSL(&info, &size);
        if (!data) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        }
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return build_bytes_result(data, size);
}

PyDoc_STRVAR(sc_compile_dxbc_doc,
             "compile_dxbc_from_spirv(spirv: bytes, entrypoint: str = \"main\",\n"
             "                        stage: int = 0) -> bytes\n\n"
             "Compile SPIR-V bytecode to DXBC shader bytecode.");

static PyObject *
sc_compile_dxbc(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"spirv", "entrypoint", "stage", NULL};
    Py_buffer buf;
    const char *entrypoint = "main";
    int stage = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|si:compile_dxbc_from_spirv", kwlist, &buf,
                                     &entrypoint, &stage)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    void *data = NULL;
    size_t size = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_sc_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ShaderCross_SPIRV_Info info;
        parse_spirv_info(&buf, entrypoint, stage, &info);
        SDL_ClearError();
        data = SDL_ShaderCross_CompileDXBCFromSPIRV(&info, &size);
        if (!data) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return build_bytes_result(data, size);
}

PyDoc_STRVAR(sc_compile_dxil_doc,
             "compile_dxil_from_spirv(spirv: bytes, entrypoint: str = \"main\",\n"
             "                        stage: int = 0) -> bytes\n\n"
             "Compile SPIR-V bytecode to DXIL shader bytecode.");

static PyObject *
sc_compile_dxil(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"spirv", "entrypoint", "stage", NULL};
    Py_buffer buf;
    const char *entrypoint = "main";
    int stage = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|si:compile_dxil_from_spirv", kwlist, &buf,
                                     &entrypoint, &stage)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    void *data = NULL;
    size_t size = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_sc_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ShaderCross_SPIRV_Info info;
        parse_spirv_info(&buf, entrypoint, stage, &info);
        SDL_ClearError();
        data = SDL_ShaderCross_CompileDXILFromSPIRV(&info, &size);
        if (!data) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return build_bytes_result(data, size);
}

PyDoc_STRVAR(sc_transpile_msl_doc,
             "transpile_msl_from_spirv(spirv: bytes, entrypoint: str = \"main\",\n"
             "                         stage: int = 0) -> str\n\n"
             "Transpile SPIR-V bytecode to Metal Shading Language source text.");

static PyObject *
sc_transpile_msl(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"spirv", "entrypoint", "stage", NULL};
    Py_buffer buf;
    const char *entrypoint = "main";
    int stage = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|si:transpile_msl_from_spirv", kwlist, &buf,
                                     &entrypoint, &stage)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    char *text = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_sc_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ShaderCross_SPIRV_Info info;
        parse_spirv_info(&buf, entrypoint, stage, &info);
        SDL_ClearError();
        text = (char *)SDL_ShaderCross_TranspileMSLFromSPIRV(&info);
        if (!text) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyUnicode_FromString(text);
    SDL_free(text);
    return result;
}

typedef struct {
    char *name;
    unsigned int location;
    unsigned int vector_type;
    unsigned int vector_size;
} CopiedIOVar;

static CopiedIOVar *
copy_iovars(const SDL_ShaderCross_IOVarMetadata *vars, unsigned int count)
{
    if (count == 0) {
        return NULL;
    }
    CopiedIOVar *out = (CopiedIOVar *)SDL_calloc(count, sizeof(CopiedIOVar));
    if (!out) {
        return NULL;
    }
    for (unsigned int i = 0; i < count; i++) {
        out[i].location = vars[i].location;
        out[i].vector_type = (unsigned int)vars[i].vector_type;
        out[i].vector_size = vars[i].vector_size;
        if (vars[i].name) {
            size_t len = SDL_strlen(vars[i].name) + 1;
            out[i].name = (char *)SDL_malloc(len);
            if (out[i].name) {
                SDL_memcpy(out[i].name, vars[i].name, len);
            }
        }
    }
    return out;
}

static void
free_iovars(CopiedIOVar *vars, unsigned int count)
{
    if (!vars) {
        return;
    }
    for (unsigned int i = 0; i < count; i++) {
        SDL_free(vars[i].name);
    }
    SDL_free(vars);
}

static PyObject *
iovars_to_pylist(CopiedIOVar *vars, unsigned int count)
{
    PyObject *list = PyList_New((Py_ssize_t)count);
    if (!list) {
        return NULL;
    }
    for (unsigned int i = 0; i < count; i++) {
        PyObject *item = Py_BuildValue("(sIkI)", vars[i].name ? vars[i].name : "", vars[i].location,
                                       vars[i].vector_type, vars[i].vector_size);
        if (!item) {
            Py_DECREF(list);
            return NULL;
        }
        PyList_SET_ITEM(list, (Py_ssize_t)i, item);
    }
    return list;
}

PyDoc_STRVAR(sc_reflect_graphics_doc,
             "reflect_graphics_spirv(spirv: bytes) -> dict\n\n"
             "Reflect graphics shader metadata from SPIR-V bytecode. Returns a dict with\n"
             "resource counts plus 'inputs' and 'outputs' lists of (name, location,\n"
             "vector_type, vector_size) tuples.");

static PyObject *
sc_reflect_graphics(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"spirv", NULL};
    Py_buffer buf;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*:reflect_graphics_spirv", kwlist, &buf)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    SDL_ShaderCross_GraphicsShaderMetadata *meta = NULL;
    CopiedIOVar *inputs = NULL;
    CopiedIOVar *outputs = NULL;
    unsigned int num_inputs = 0, num_outputs = 0;
    unsigned int num_samplers = 0, num_storage_textures = 0, num_storage_buffers = 0,
                 num_uniform_buffers = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_sc_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ClearError();
        meta = SDL_ShaderCross_ReflectGraphicsSPIRV((const Uint8 *)buf.buf, (size_t)buf.len, 0);
        if (!meta) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else {
            num_samplers = meta->resource_info.num_samplers;
            num_storage_textures = meta->resource_info.num_storage_textures;
            num_storage_buffers = meta->resource_info.num_storage_buffers;
            num_uniform_buffers = meta->resource_info.num_uniform_buffers;
            num_inputs = meta->num_inputs;
            num_outputs = meta->num_outputs;
            inputs = copy_iovars(meta->inputs, num_inputs);
            outputs = copy_iovars(meta->outputs, num_outputs);
            if ((num_inputs && !inputs) || (num_outputs && !outputs)) {
                SDL_strlcpy(errbuf, "out of memory", sizeof errbuf);
                ok = false;
            }
            SDL_free(meta);
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (!ok) {
        free_iovars(inputs, num_inputs);
        free_iovars(outputs, num_outputs);
        return pysdl3_raise(st, errbuf);
    }
    PyObject *in_list = iovars_to_pylist(inputs, num_inputs);
    PyObject *out_list = iovars_to_pylist(outputs, num_outputs);
    free_iovars(inputs, num_inputs);
    free_iovars(outputs, num_outputs);
    if (!in_list || !out_list) {
        Py_XDECREF(in_list);
        Py_XDECREF(out_list);
        return NULL;
    }
    PyObject *result = Py_BuildValue("{sIsIsIsIsOsO}", "num_samplers", (unsigned int)num_samplers,
                                     "num_storage_textures", (unsigned int)num_storage_textures,
                                     "num_storage_buffers", (unsigned int)num_storage_buffers,
                                     "num_uniform_buffers", (unsigned int)num_uniform_buffers,
                                     "inputs", in_list, "outputs", out_list);
    Py_DECREF(in_list);
    Py_DECREF(out_list);
    return result;
}

#endif /* PYSDL3_HAS_SHADERCROSS */

int
sdl_shadercross_module(PyObject *m)
{
#if PYSDL3_HAS_SHADERCROSS
    static PyMethodDef sc_methods[] = {
        {"get_hlsl_shader_formats", sc_get_hlsl_formats, METH_NOARGS, sc_get_hlsl_formats_doc},
        {"get_spirv_shader_formats", sc_get_spirv_formats, METH_NOARGS, sc_get_spirv_formats_doc},
        {"compile_spirv_from_hlsl", (PyCFunction)(void (*)(void))sc_compile_spirv,
         METH_VARARGS | METH_KEYWORDS, sc_compile_spirv_doc},
        {"compile_dxbc_from_spirv", (PyCFunction)(void (*)(void))sc_compile_dxbc,
         METH_VARARGS | METH_KEYWORDS, sc_compile_dxbc_doc},
        {"compile_dxil_from_spirv", (PyCFunction)(void (*)(void))sc_compile_dxil,
         METH_VARARGS | METH_KEYWORDS, sc_compile_dxil_doc},
        {"transpile_msl_from_spirv", (PyCFunction)(void (*)(void))sc_transpile_msl,
         METH_VARARGS | METH_KEYWORDS, sc_transpile_msl_doc},
        {"reflect_graphics_spirv", (PyCFunction)(void (*)(void))sc_reflect_graphics,
         METH_VARARGS | METH_KEYWORDS, sc_reflect_graphics_doc},
        {NULL, NULL, 0, NULL}};
    if (PyModule_AddFunctions(m, sc_methods) < 0) {
        return -1;
    }
    PyObject *v = PyLong_FromLong(SDL_SHADERCROSS_SHADERSTAGE_VERTEX);
    if (!v || PyModule_AddObjectRef(m, "SHADERCROSS_SHADERSTAGE_VERTEX", v) < 0) {
        Py_XDECREF(v);
        return -1;
    }
    Py_DECREF(v);
    v = PyLong_FromLong(SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT);
    if (!v || PyModule_AddObjectRef(m, "SHADERCROSS_SHADERSTAGE_FRAGMENT", v) < 0) {
        Py_XDECREF(v);
        return -1;
    }
    Py_DECREF(v);
    v = PyLong_FromLong(SDL_SHADERCROSS_SHADERSTAGE_COMPUTE);
    if (!v || PyModule_AddObjectRef(m, "SHADERCROSS_SHADERSTAGE_COMPUTE", v) < 0) {
        Py_XDECREF(v);
        return -1;
    }
    Py_DECREF(v);
    return PyModule_AddObjectRef(m, "_shadercross_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
