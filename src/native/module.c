#include "common.h"
#include <string.h>

/* Satellite modules are Python wrappers in the same package. Load the ones
   compiled into this build during package initialization, then remove the raw
   backing names from sdl3 so they are only reachable through sdl3.<module>. */
static const char *const sdl3_satellite_names[] = {
#if PYSDL3_HAS_IMAGE
    "image",
#endif
#if PYSDL3_HAS_TTF
    "ttf",
#endif
#if PYSDL3_HAS_MIXER
    "mixer",
#endif
#if PYSDL3_HAS_NET
    "net",
#endif
    "gpu",         "asyncio",
#if PYSDL3_HAS_SHADERCROSS
    "shadercross",
#endif
    NULL};

static const char *const sdl3_backing_names[] = {
#if PYSDL3_HAS_IMAGE
    "image_load",
    "image_load_texture",
    "image_save_png",
    "_image_available",
#endif
#if PYSDL3_HAS_TTF
    "Font",
    "TTF_STYLE_NORMAL",
    "TTF_STYLE_BOLD",
    "TTF_STYLE_ITALIC",
    "TTF_STYLE_UNDERLINE",
    "TTF_STYLE_STRIKETHROUGH",
    "_ttf_available",
#endif
#if PYSDL3_HAS_MIXER
    "Mixer",
    "Audio",
    "Track",
    "_mixer_available",
#endif
#if PYSDL3_HAS_NET
    "Address",
    "Server",
    "Stream",
    "DatagramSocket",
    "resolve_hostname",
    "connect",
    "_net_available",
#endif
    "Device",
    "Shader",
    "get_num_drivers",
    "get_driver",
    "get_drivers",
    "supports_shader_formats",
    "GPU_SHADERFORMAT_SPIRV",
    "GPU_SHADERFORMAT_DXBC",
    "GPU_SHADERFORMAT_DXIL",
    "GPU_SHADERFORMAT_MSL",
    "GPU_SHADERFORMAT_METALLIB",
    "GPUSHADERSTAGE_VERTEX",
    "GPUSHADERSTAGE_FRAGMENT",
    "_gpu_available",
    "AsyncIOQueue",
    "AsyncIO",
    "asyncio_load_file",
    "_asyncio_available",
#if PYSDL3_HAS_SHADERCROSS
    "get_hlsl_shader_formats",
    "get_spirv_shader_formats",
    "compile_spirv_from_hlsl",
    "compile_dxbc_from_spirv",
    "compile_dxil_from_spirv",
    "transpile_msl_from_spirv",
    "reflect_graphics_spirv",
    "SHADERCROSS_SHADERSTAGE_VERTEX",
    "SHADERCROSS_SHADERSTAGE_FRAGMENT",
    "SHADERCROSS_SHADERSTAGE_COMPUTE",
    "_shadercross_available",
#endif
    NULL};

static int
sdl3_import_satellites(PyObject *m)
{
    char fullname[64];
    for (size_t i = 0; sdl3_satellite_names[i]; i++) {
        PyOS_snprintf(fullname, sizeof fullname, "sdl3.%s", sdl3_satellite_names[i]);
        PyObject *sub = PyImport_ImportModule(fullname);
        if (!sub) {
            return -1;
        }
        Py_DECREF(sub);
    }
    PyObject *dict = PyModule_GetDict(m);
    for (size_t i = 0; sdl3_backing_names[i]; i++) {
        if (PyDict_DelItemString(dict, sdl3_backing_names[i]) < 0) {
            return -1;
        }
    }
    return 0;
}

static int
sdl3_set_all(PyObject *m)
{
    PyObject *dict = PyModule_GetDict(m);
    PyObject *names = PyList_New(0);
    if (!names) {
        return -1;
    }
    Py_ssize_t pos = 0;
    PyObject *key;
    PyObject *value;
    while (PyDict_Next(dict, &pos, &key, &value)) {
        if (!PyUnicode_Check(key)) {
            continue;
        }
        Py_ssize_t len = 0;
        const char *name = PyUnicode_AsUTF8AndSize(key, &len);
        if (!name) {
            Py_DECREF(names);
            return -1;
        }
        if (len == 0 || name[0] == '_') {
            continue;
        }
        if (PyList_Append(names, key) < 0) {
            Py_DECREF(names);
            return -1;
        }
    }
    if (PyList_Sort(names) < 0 || PyDict_SetItemString(dict, "__all__", names) < 0) {
        Py_DECREF(names);
        return -1;
    }
    Py_DECREF(names);
    return 0;
}

static const char *const sdl3_public_submodules[] = {"image", "ttf",         "mixer",   "net",
                                                     "gpu",   "shadercross", "asyncio", NULL};

static PyObject *
sdl3_getattr(PyObject *module, PyObject *name)
{
    const char *subname = PyUnicode_AsUTF8(name);
    if (!subname) {
        return NULL;
    }
    bool known = false;
    for (size_t i = 0; sdl3_public_submodules[i]; i++) {
        if (strcmp(subname, sdl3_public_submodules[i]) == 0) {
            known = true;
            break;
        }
    }
    if (!known) {
        PyErr_Format(PyExc_AttributeError, "module 'sdl3' has no attribute '%s'", subname);
        return NULL;
    }
    char fullname[64];
    PyOS_snprintf(fullname, sizeof fullname, "sdl3.%s", subname);
    PyObject *sub = PyImport_ImportModule(fullname);
    if (!sub) {
        return NULL;
    }
    if (PyObject_SetAttrString(module, subname, sub) < 0) {
        Py_DECREF(sub);
        return NULL;
    }
    return sub;
}

static PyMethodDef sdl3_methods[] = {
    {"__getattr__", sdl3_getattr, METH_O, "Lazily import a satellite submodule."},
    {NULL, NULL, 0, NULL}};

static int
sdl3_exec(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->generation = 1;
    st->lock = PyThread_allocate_lock();
    if (!st->lock) {
        PyErr_NoMemory();
        return -1;
    }
    st->SdlError = PyErr_NewException("sdl3.SdlError", PyExc_RuntimeError, NULL);
    if (!st->SdlError) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "SdlError", st->SdlError) < 0) {
        return -1;
    }

    if (sdl_init_module(m) < 0 || sdl_events_module(m) < 0 || sdl_video_module(m) < 0 ||
        sdl_render_module(m) < 0 || sdl_audio_module(m) < 0 || sdl_joystick_module(m) < 0 ||
        sdl_keyboard_module(m) < 0 || sdl_keycodes_module(m) < 0 || sdl_surface_module(m) < 0 ||
        sdl_image_module(m) < 0 || sdl_ttf_module(m) < 0 || sdl_mixer_module(m) < 0 ||
        sdl_net_module(m) < 0 || sdl_gpu_module(m) < 0 || sdl_shadercross_module(m) < 0 ||
        sdl_iostream_module(m) < 0 || sdl_asyncio_module(m) < 0 ||
        PyModule_AddFunctions(m, sdl3_methods) < 0) {
        return -1;
    }
    if (sdl3_import_satellites(m) < 0 || sdl3_set_all(m) < 0) {
        return -1;
    }
    return 0;
}

static int
sdl3_clear(PyObject *m)
{
    ModuleState *st = (ModuleState *)PyModule_GetState(m);
    if (!st) {
        return 0;
    }
    Py_CLEAR(st->SdlError);
    Py_CLEAR(st->t_window);
    Py_CLEAR(st->t_renderer);
    Py_CLEAR(st->t_event);
    Py_CLEAR(st->t_event_iterator);
    Py_CLEAR(st->t_audio_device);
    Py_CLEAR(st->t_joystick);
    Py_CLEAR(st->t_gamepad);
    Py_CLEAR(st->t_device_sequence);
    Py_CLEAR(st->t_surface);
    Py_CLEAR(st->t_texture);
    Py_CLEAR(st->t_font);
    Py_CLEAR(st->t_mixer);
    Py_CLEAR(st->t_mix_audio);
    Py_CLEAR(st->t_mix_track);
    Py_CLEAR(st->t_net_address);
    Py_CLEAR(st->t_net_server);
    Py_CLEAR(st->t_net_stream);
    Py_CLEAR(st->t_net_datagram);
    Py_CLEAR(st->t_gpu_device);
    Py_CLEAR(st->t_gpu_shader);
    Py_CLEAR(st->t_iostream);
    Py_CLEAR(st->t_asyncio_queue);
    Py_CLEAR(st->t_asyncio);
    return 0;
}

static void
sdl3_free(void *m)
{
    ModuleState *st = (ModuleState *)PyModule_GetState((PyObject *)m);
    if (st && st->lock) {
        PyThread_free_lock(st->lock);
        st->lock = NULL;
    }
}

static struct PyModuleDef sdl3_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "sdl3",
    .m_doc =
        "Thin, SDL3-faithful Python bindings for video, events, rendering, audio, and input.\n"
        "\n"
        "Key functions:\n"
        "    init(flags): initialize SDL subsystems (video only by default, opt in via "
        "init_subsystem).\n"
        "    quit(): shut down all initialized subsystems.\n"
        "    init_subsystem(flags) / quit_subsystem(flags): manage individual subsystems.\n"
        "    was_init(flags): return a bitmask of initialized subsystems.\n"
        "    get_version(): return the linked SDL version as ``(major, minor, micro)``.\n"
        "    get_error(): return the last SDL error message.\n"
        "    get_platform(): return the platform name.\n"
        "    pump_events() / poll_event() / poll_events() / wait_event(timeout_ms): process "
        "events;\n"
        "    poll_events() returns an iterator that drains the queue, one Event per "
        "iteration.\n"
        "    get_keyboard_state(): return the set of SDLK_* keys currently held down.\n"
        "    get_joysticks() / get_gamepads(): return connected device instance IDs.\n"
        "\n"
        "Key classes:\n"
        "    Window, Renderer, AudioDevice, Joystick, and Gamepad support the context manager\n"
        "    protocol; attribute access uses properties (e.g. ``Renderer.draw_color``,\n"
        "    ``Window.position``, ``Joystick.axes``, ``AudioDevice.frequency``).\n"
        "\n"
        "Key constants:\n"
        "    ``SDLK_*`` key codes, plus ``INIT_*``, ``WINDOW_*``, ``EVENT_*``, and "
        "``AUDIO_*``.\n",
    .m_size = sizeof(ModuleState),
    .m_clear = sdl3_clear,
    .m_free = sdl3_free,
    .m_slots =
        (PyModuleDef_Slot[]){
#if PYSDL3_PY_AT_LEAST(3, 13)
            {Py_mod_gil, Py_MOD_GIL_NOT_USED},
#endif
#if PYSDL3_PY_AT_LEAST(3, 12)
            /* SDL is process-global: init/quit from several interpreters would
           conflict, so reject subinterpreters instead of corrupting state. */
            {Py_mod_multiple_interpreters, Py_MOD_MULTIPLE_INTERPRETERS_NOT_SUPPORTED},
#endif
            {Py_mod_exec, sdl3_exec},
            {0, NULL}},
};

PyMODINIT_FUNC
PyInit_sdl3(void)
{
    return PyModuleDef_Init(&sdl3_module);
}
