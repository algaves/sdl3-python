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
    "gpu",         "asyncio", "sensor", "app",       "mouse",      "touch",
    "haptic",      "timer",   "system", "ui",        "properties", "filesystem",
    "storage",     "process", "rect",   "blendmode", "camera",     "vulkan",
    "metal",       "gl",      "guid",   "hidapi",    "loadso",     "thread",
#if PYSDL3_HAS_SHADERCROSS
    "shadercross",
#endif
#if PYSDL3_HAS_SOUND
    "sound",
#endif
#if PYSDL3_HAS_GFX
    "gfx",
#endif
    NULL};

static const char *const sdl3_backing_names[] = {
#if PYSDL3_HAS_IMAGE
    "image_load", "image_load_texture", "image_save_png", "_image_available", "image_load_bytes",
    "image_load_io", "image_load_texture_bytes", "image_load_texture_io", "image_load_animation",
    "image_save_jpg", "image_save_webp",
#endif
#if PYSDL3_HAS_TTF
    "Font", "TTF_STYLE_NORMAL", "TTF_STYLE_BOLD", "TTF_STYLE_ITALIC", "TTF_STYLE_UNDERLINE",
    "TTF_STYLE_STRIKETHROUGH", "TTF_HINTING_NORMAL", "TTF_HINTING_LIGHT", "TTF_HINTING_MONO",
    "TTF_HINTING_NONE", "TTF_HINTING_LIGHT_SUBPIXEL", "_ttf_available",
#endif
#if PYSDL3_HAS_MIXER
    "Mixer", "Audio", "Track", "_mixer_available",
#endif
#if PYSDL3_HAS_NET
    "Address", "Server", "Stream", "DatagramSocket", "resolve_hostname", "connect",
    "_net_available", "net_get_version", "net_get_local_addresses", "net_compare_addresses",
    "net_simulate_resolution_loss", "net_wait_any",
#endif
    /* gpu: objects created by a Device, and its constants */
    "GpuGraphicsPipeline", "GpuComputePipeline", "GpuBuffer", "GpuTransferBuffer", "GpuTexture",
    "GpuSampler", "GpuFence", "GpuCommandBuffer", "GpuRenderPass", "GpuComputePass", "GpuCopyPass",
    "_gpu_constants",
    /* gpu: device, shader and driver queries */
    "Device", "Shader", "get_num_drivers", "get_driver", "get_drivers", "supports_shader_formats",
    "GPU_SHADERFORMAT_SPIRV", "GPU_SHADERFORMAT_DXBC", "GPU_SHADERFORMAT_DXIL",
    "GPU_SHADERFORMAT_MSL", "GPU_SHADERFORMAT_METALLIB", "GPUSHADERSTAGE_VERTEX",
    "GPUSHADERSTAGE_FRAGMENT", "_gpu_available", "AsyncIOQueue", "AsyncIO", "asyncio_load_file",
    "_asyncio_available", "Sensor", "sensor_get_ids", "sensor_update", "SENSOR_INVALID",
    "SENSOR_UNKNOWN", "SENSOR_ACCEL", "SENSOR_GYRO", "SENSOR_ACCEL_L", "SENSOR_GYRO_L",
    "SENSOR_ACCEL_R", "SENSOR_GYRO_R", "STANDARD_GRAVITY", "_sensor_available", "app_run",
    "APP_CONTINUE", "APP_SUCCESS", "APP_FAILURE", "_app_available",
    /* Wave 1: mouse, touch, haptic */
    "Cursor", "mouse_get_state", "mouse_get_global_state", "mouse_get_relative_state", "mouse_warp",
    "mouse_warp_global", "mouse_show", "mouse_hide", "mouse_is_visible",
    "mouse_create_system_cursor", "mouse_create_color_cursor", "MOUSE_BUTTON_LEFT",
    "MOUSE_BUTTON_MIDDLE", "MOUSE_BUTTON_RIGHT", "MOUSE_BUTTON_X1", "MOUSE_BUTTON_X2",
    "SYSTEM_CURSOR_DEFAULT", "SYSTEM_CURSOR_TEXT", "SYSTEM_CURSOR_WAIT", "SYSTEM_CURSOR_CROSSHAIR",
    "SYSTEM_CURSOR_PROGRESS", "SYSTEM_CURSOR_NWSE_RESIZE", "SYSTEM_CURSOR_NESW_RESIZE",
    "SYSTEM_CURSOR_EW_RESIZE", "SYSTEM_CURSOR_NS_RESIZE", "SYSTEM_CURSOR_MOVE",
    "SYSTEM_CURSOR_NOT_ALLOWED", "SYSTEM_CURSOR_POINTER", "touch_get_devices", "touch_get_fingers",
    "TOUCH_DEVICE_INVALID", "TOUCH_DEVICE_DIRECT", "TOUCH_DEVICE_INDIRECT_ABSOLUTE",
    "TOUCH_DEVICE_INDIRECT_RELATIVE", "PEN_INPUT_DOWN", "PEN_INPUT_BUTTON_1", "PEN_INPUT_BUTTON_2",
    "PEN_INPUT_BUTTON_3", "PEN_INPUT_BUTTON_4", "PEN_INPUT_BUTTON_5", "PEN_INPUT_ERASER_TIP",
    "PEN_AXIS_PRESSURE", "PEN_AXIS_XTILT", "PEN_AXIS_YTILT", "PEN_AXIS_DISTANCE",
    "PEN_AXIS_ROTATION", "PEN_AXIS_SLIDER", "PEN_AXIS_TANGENTIAL_PRESSURE", "Haptic",
    "haptic_get_ids",
    /* Wave 2: timer, system, ui */
    "timer_ticks", "timer_ticks_ns", "timer_perf_counter", "timer_perf_frequency", "timer_delay",
    "timer_delay_ns", "timer_delay_precise", "timer_now_ns", "sys_clipboard_get_text",
    "sys_clipboard_set_text", "sys_clipboard_has_text", "sys_clipboard_clear", "sys_get_hint",
    "sys_set_hint", "sys_reset_hint", "HINT_DEFAULT", "HINT_NORMAL", "HINT_OVERRIDE", "sys_log",
    "sys_set_log_priority", "sys_get_log_priority", "sys_reset_log_priorities",
    "LOG_PRIORITY_INVALID", "LOG_PRIORITY_TRACE", "LOG_PRIORITY_VERBOSE", "LOG_PRIORITY_DEBUG",
    "LOG_PRIORITY_INFO", "LOG_PRIORITY_WARN", "LOG_PRIORITY_ERROR", "LOG_PRIORITY_CRITICAL",
    "LOG_PRIORITY_COUNT", "LOG_CATEGORY_APPLICATION", "LOG_CATEGORY_ERROR", "LOG_CATEGORY_ASSERT",
    "LOG_CATEGORY_SYSTEM", "LOG_CATEGORY_AUDIO", "LOG_CATEGORY_VIDEO", "LOG_CATEGORY_RENDER",
    "LOG_CATEGORY_INPUT", "LOG_CATEGORY_TEST", "LOG_CATEGORY_CUSTOM", "sys_power_info",
    "POWERSTATE_ERROR", "POWERSTATE_UNKNOWN", "POWERSTATE_ON_BATTERY", "POWERSTATE_NO_BATTERY",
    "POWERSTATE_CHARGING", "POWERSTATE_CHARGED", "sys_locales", "sys_cpu_info", "sys_open_url",
    "sys_get_android_sdk_version", "sys_get_android_internal_storage_path",
    "sys_get_android_external_storage_path", "sys_get_android_external_storage_state",
    "sys_get_android_cache_path", "sys_send_android_back_button", "sys_get_android_jni_env",
    "sys_get_android_activity", "ui_message_box", "ui_show_dialog", "ui_poll_dialogs",
    "ui_tray_supported", "NativeTray", "DIALOG_OPEN_FILE", "DIALOG_SAVE_FILE", "DIALOG_OPEN_FOLDER",
    "TRAYENTRY_BUTTON", "TRAYENTRY_CHECKBOX", "TRAYENTRY_SUBMENU", "MESSAGEBOX_ERROR",
    "MESSAGEBOX_WARNING", "MESSAGEBOX_INFORMATION", "MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT",
    "MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT",
    /* Wave 3: properties, filesystem, storage, process */
    "NativeProperties", "NativeStorage", "NativeProcess", "fs_base_path", "fs_pref_path",
    "fs_user_folder", "fs_copy_file", "fs_remove", "fs_rename", "fs_create_dir", "fs_list_dir",
    "fs_stat", "storage_open_title", "storage_open_user", "storage_open_file", "process_create",
    "PROPERTY_TYPE_INVALID", "PROPERTY_TYPE_POINTER", "PROPERTY_TYPE_STRING",
    "PROPERTY_TYPE_NUMBER", "PROPERTY_TYPE_FLOAT", "PROPERTY_TYPE_BOOLEAN", "FOLDER_HOME",
    "FOLDER_DESKTOP", "FOLDER_DOCUMENTS", "FOLDER_DOWNLOADS", "FOLDER_MUSIC", "FOLDER_PICTURES",
    "FOLDER_PUBLICSHARE", "FOLDER_SAVEDGAMES", "FOLDER_SCREENSHOTS", "FOLDER_TEMPLATES",
    "FOLDER_VIDEOS", "FOLDER_COUNT", "PATHTYPE_NONE", "PATHTYPE_FILE", "PATHTYPE_DIRECTORY",
    "PATHTYPE_OTHER",
    /* Wave 4: blendmode, camera, vulkan, metal, gl */
    "NativeCamera", "NativeGLContext", "blend_compose", "camera_get_ids", "vk_load_library",
    "vk_unload_library", "vk_get_instance_extensions", "vk_get_proc_addr", "metal_supported",
    "gl_set_attribute", "gl_get_attribute", "gl_get_proc_address", "gl_extension_supported",
    "gl_get_swap_interval", "gl_set_swap_interval", "gl_reset_attributes", "BLENDMODE_NONE",
    "BLENDMODE_BLEND", "BLENDMODE_BLEND_PREMULTIPLIED", "BLENDMODE_ADD",
    "BLENDMODE_ADD_PREMULTIPLIED", "BLENDMODE_MOD", "BLENDMODE_MUL", "BLENDMODE_INVALID",
    "BLENDOP_ADD", "BLENDOP_SUBTRACT", "BLENDOP_REV_SUBTRACT", "BLENDOP_MINIMUM", "BLENDOP_MAXIMUM",
    "BLENDFACTOR_ZERO", "BLENDFACTOR_ONE", "BLENDFACTOR_SRC_COLOR",
    "BLENDFACTOR_ONE_MINUS_SRC_COLOR", "BLENDFACTOR_SRC_ALPHA", "BLENDFACTOR_ONE_MINUS_SRC_ALPHA",
    "BLENDFACTOR_DST_COLOR", "BLENDFACTOR_ONE_MINUS_DST_COLOR", "BLENDFACTOR_DST_ALPHA",
    "BLENDFACTOR_ONE_MINUS_DST_ALPHA", "CAMERA_POSITION_UNKNOWN", "CAMERA_POSITION_FRONT_FACING",
    "CAMERA_POSITION_BACK_FACING", "GL_RED_SIZE", "GL_GREEN_SIZE", "GL_BLUE_SIZE", "GL_ALPHA_SIZE",
    "GL_DEPTH_SIZE", "GL_STENCIL_SIZE", "GL_DOUBLEBUFFER", "GL_CONTEXT_MAJOR_VERSION",
    "GL_CONTEXT_MINOR_VERSION", "GL_CONTEXT_PROFILE_MASK", "_media_gfx_available",
    /* Wave 5: guid, hidapi, loadso, thread */
    "guid_to_string", "guid_from_string", "hid_init", "hid_exit", "hid_enumerate",
    "NativeHidDevice", "NativeSharedObject", "thread_current_id", "thread_set_priority",
    "THREAD_PRIORITY_LOW", "THREAD_PRIORITY_NORMAL", "THREAD_PRIORITY_HIGH",
    "THREAD_PRIORITY_TIME_CRITICAL", "NativeMutex", "NativeAtomicInt",
#if PYSDL3_HAS_SHADERCROSS
    "get_hlsl_shader_formats", "get_spirv_shader_formats", "compile_spirv_from_hlsl",
    "compile_dxbc_from_spirv", "compile_dxil_from_spirv", "transpile_msl_from_spirv",
    "reflect_graphics_spirv", "SHADERCROSS_SHADERSTAGE_VERTEX", "SHADERCROSS_SHADERSTAGE_FRAGMENT",
    "SHADERCROSS_SHADERSTAGE_COMPUTE", "_shadercross_available",
#endif
#if PYSDL3_HAS_SOUND
    "SoundSample", "sound_get_decoders",
#endif
#if PYSDL3_HAS_GFX
    "gfx_aa_line", "gfx_arc", "gfx_bezier", "gfx_circle", "gfx_ellipse", "gfx_filled_circle",
    "gfx_filled_ellipse", "gfx_pie", "gfx_polygon", "gfx_rotozoom", "gfx_rounded_rect",
    "gfx_shrink", "gfx_thick_line", "gfx_zoom", "_gfx_available",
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

static const char *const sdl3_public_submodules[] = {
    "image", "ttf", "mixer", "net", "gpu", "shadercross", "sound", "gfx", "asyncio", "input", NULL};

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
#if PYSDL3_HAS_SOUND
    st->sound_lock = PyThread_allocate_lock();
    if (!st->sound_lock) {
        PyErr_NoMemory();
        return -1;
    }
#endif
    if (PyModule_AddObjectRef(m, "SdlError", st->SdlError) < 0) {
        return -1;
    }
    PyObject *bases = PyTuple_Pack(2, st->SdlError, PyExc_MemoryError);
    if (!bases) {
        return -1;
    }
    st->SdlMemoryError = PyErr_NewException("sdl3.SdlMemoryError", bases, NULL);
    Py_DECREF(bases);
    if (!st->SdlMemoryError || PyModule_AddObjectRef(m, "SdlMemoryError", st->SdlMemoryError) < 0) {
        return -1;
    }

    if (sdl_init_module(m) < 0 || sdl_error_module(m) < 0 || sdl_events_module(m) < 0 ||
        sdl_video_module(m) < 0 || sdl_render_module(m) < 0 || sdl_audio_module(m) < 0 ||
        sdl_joystick_module(m) < 0 || sdl_keyboard_module(m) < 0 || sdl_keycodes_module(m) < 0 ||
        sdl_surface_module(m) < 0 || sdl_image_module(m) < 0 || sdl_ttf_module(m) < 0 ||
        sdl_mixer_module(m) < 0 || sdl_net_module(m) < 0 || sdl_gpu_module(m) < 0 ||
        sdl_shadercross_module(m) < 0 || sdl_sound_module(m) < 0 || sdl_gfx_module(m) < 0 ||
        sdl_iostream_module(m) < 0 || sdl_asyncio_module(m) < 0 || sdl_sensor_module(m) < 0 ||
        sdl_app_module(m) < 0 || sdl_mouse_module(m) < 0 || sdl_touch_module(m) < 0 ||
        sdl_haptic_module(m) < 0 || sdl_timer_module(m) < 0 || sdl_system_module(m) < 0 ||
        sdl_ui_module(m) < 0 || sdl_io_extra_module(m) < 0 || sdl_media_gfx_module(m) < 0 ||
        sdl_lowlevel_module(m) < 0 || PyModule_AddFunctions(m, sdl3_methods) < 0) {
        return -1;
    }
    if (sdl_pixels_module(m) < 0) {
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
    Py_CLEAR(st->SdlMemoryError);
    Py_CLEAR(st->t_error_scope);
    Py_CLEAR(st->t_window);
    Py_CLEAR(st->t_display_mode);
    Py_CLEAR(st->t_renderer);
    Py_CLEAR(st->t_event);
    Py_CLEAR(st->t_event_iterator);
    pysdl3_events_clear(st);
    Py_CLEAR(st->t_audio_device);
    Py_CLEAR(st->t_audio_stream);
    Py_CLEAR(st->t_joystick);
    Py_CLEAR(st->t_gamepad);
    Py_CLEAR(st->t_device_sequence);
    Py_CLEAR(st->t_surface);
    Py_CLEAR(st->t_surface_bytes);
    Py_CLEAR(st->t_texture);
    Py_CLEAR(st->t_texture_lock);
    Py_CLEAR(st->t_palette);
    Py_CLEAR(st->t_pixel_format_details);
    Py_CLEAR(st->t_font);
    Py_CLEAR(st->t_mixer);
    Py_CLEAR(st->t_mix_audio);
    Py_CLEAR(st->t_mix_track);
    Py_CLEAR(st->t_net_address);
    Py_CLEAR(st->t_net_server);
    Py_CLEAR(st->t_net_stream);
    Py_CLEAR(st->t_net_datagram);
    Py_CLEAR(st->t_gpu_device);
    for (int i = 0; i < PYSDL3_GPU_TYPE_COUNT; i++) {
        Py_CLEAR(st->t_gpu_types[i]);
    }
    Py_CLEAR(st->t_sound_sample);
    Py_CLEAR(st->t_iostream);
    Py_CLEAR(st->t_asyncio_queue);
    Py_CLEAR(st->t_asyncio);
    Py_CLEAR(st->t_sensor);
    Py_CLEAR(st->t_cursor);
    Py_CLEAR(st->t_storage);
    Py_CLEAR(st->t_process);
    Py_CLEAR(st->t_tray);
    pysdl3_ui_clear(st);
    return 0;
}

static void
sdl3_free(void *m)
{
    ModuleState *st = (ModuleState *)PyModule_GetState((PyObject *)m);
    if (st) {
        pysdl3_events_free(st);
        pysdl3_ui_free(st);
    }
    if (st && st->sound_lock) {
        PyThread_free_lock(st->sound_lock);
        st->sound_lock = NULL;
    }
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
        "    get_error() / set_error(e) / clear_error() / check_error(): the thread-local "
        "SDL error.\n"
        "    error_scope(): context manager isolating the SDL error of a block.\n"
        "    get_platform(): return the platform name.\n"
        "    get_revision(): return the SDL revision string.\n"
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
