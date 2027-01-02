#define PY_SSIZE_T_CLEAN
#include "common.h"

static PyObject *
sys_clipboard_get_text(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char *text = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    text = SDL_GetClipboardText();
    if (!text) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!text) {
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyUnicode_FromString(text);
    SDL_free(text);
    return result;
}

static PyObject *
sys_clipboard_set_text(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"text", NULL};
    const char *text = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:sys_clipboard_set_text", kwlist, &text)) {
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
    ok = SDL_SetClipboardText(text);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
sys_clipboard_has_text(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool has;
    PYSDL3_LOCK(st);
    has = SDL_HasClipboardText();
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(has);
}

static PyObject *
sys_clipboard_clear(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_ClearClipboardData();
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
sys_get_hint(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:sys_get_hint", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    char *copy = NULL;
    PYSDL3_LOCK(st);
    const char *val = SDL_GetHint(name);
    if (val) {
        copy = SDL_strdup(val);
    }
    PYSDL3_UNLOCK(st);
    if (!copy) {
        Py_RETURN_NONE;
    }
    PyObject *result = PyUnicode_FromString(copy);
    SDL_free(copy);
    return result;
}

static PyObject *
sys_set_hint(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", "value", "priority", NULL};
    const char *name = NULL;
    const char *value = NULL;
    int priority = SDL_HINT_NORMAL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ss|i:sys_set_hint", kwlist, &name, &value,
                                     &priority)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    PYSDL3_LOCK(st);
    ok = SDL_SetHintWithPriority(name, value, (SDL_HintPriority)priority);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(ok);
}

static PyObject *
sys_reset_hint(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"name", NULL};
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:sys_reset_hint", kwlist, &name)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    bool ok;
    PYSDL3_LOCK(st);
    ok = SDL_ResetHint(name);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(ok);
}

static PyObject *
sys_log(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"message", "category", "priority", NULL};
    const char *message = NULL;
    int category = SDL_LOG_CATEGORY_APPLICATION;
    int priority = SDL_LOG_PRIORITY_INFO;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|ii:sys_log", kwlist, &message, &category,
                                     &priority)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_LogMessage(category, (SDL_LogPriority)priority, "%s", message);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sys_set_log_priority(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"category", "priority", NULL};
    int category = 0;
    int priority = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii:sys_set_log_priority", kwlist, &category,
                                     &priority)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_SetLogPriority(category, (SDL_LogPriority)priority);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sys_get_log_priority(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"category", NULL};
    int category = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:sys_get_log_priority", kwlist, &category)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int priority;
    PYSDL3_LOCK(st);
    priority = (int)SDL_GetLogPriority(category);
    PYSDL3_UNLOCK(st);
    return PyLong_FromLong(priority);
}

static PyObject *
sys_reset_log_priorities(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_ResetLogPriorities();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sys_power_info(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int secs = -1;
    int pct = -1;
    SDL_PowerState state;
    PYSDL3_LOCK(st);
    state = SDL_GetPowerInfo(&secs, &pct);
    PYSDL3_UNLOCK(st);
    return Py_BuildValue("(iii)", (int)state, secs, pct);
}

static PyObject *
sys_locales(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int count = 0;
    SDL_Locale **locs = NULL;
    PYSDL3_LOCK(st);
    locs = SDL_GetPreferredLocales(&count);
    PYSDL3_UNLOCK(st);
    PyObject *list = PyList_New(0);
    if (!list) {
        if (locs) {
            SDL_free((void *)locs);
        }
        return NULL;
    }
    if (!locs) {
        return list;
    }
    for (int i = 0; i < count; i++) {
        if (!locs[i] || !locs[i]->language) {
            continue;
        }
        PyObject *lang = PyUnicode_FromString(locs[i]->language);
        PyObject *country =
            locs[i]->country ? PyUnicode_FromString(locs[i]->country) : Py_NewRef(Py_None);
        if (!lang || !country) {
            Py_XDECREF(lang);
            Py_XDECREF(country);
            Py_DECREF(list);
            SDL_free((void *)locs);
            return NULL;
        }
        PyObject *item = PyTuple_Pack(2, lang, country);
        Py_DECREF(lang);
        Py_DECREF(country);
        if (!item || PyList_Append(list, item) < 0) {
            Py_XDECREF(item);
            Py_DECREF(list);
            SDL_free((void *)locs);
            return NULL;
        }
        Py_DECREF(item);
    }
    SDL_free((void *)locs);
    return list;
}

static PyObject *
sys_cpu_info(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    PyObject *dict = PyDict_New();
    if (!dict) {
        return NULL;
    }
    struct {
        const char *key;
        int val;
        int is_bool;
    } fields[] = {
        {"logical_cores", SDL_GetNumLogicalCPUCores(), 0},
        {"cache_line_size", SDL_GetCPUCacheLineSize(), 0},
        {"system_ram_mb", SDL_GetSystemRAM(), 0},
        {"has_sse", SDL_HasSSE() ? 1 : 0, 1},
        {"has_sse2", SDL_HasSSE2() ? 1 : 0, 1},
        {"has_avx", SDL_HasAVX() ? 1 : 0, 1},
        {"has_avx2", SDL_HasAVX2() ? 1 : 0, 1},
        {"has_neon", SDL_HasNEON() ? 1 : 0, 1},
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        PyObject *obj =
            fields[i].is_bool ? PyBool_FromLong(fields[i].val) : PyLong_FromLong(fields[i].val);
        if (!obj || PyDict_SetItemString(dict, fields[i].key, obj) < 0) {
            Py_XDECREF(obj);
            Py_DECREF(dict);
            return NULL;
        }
        Py_DECREF(obj);
    }
    return dict;
}

static PyObject *
sys_open_url(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"url", NULL};
    const char *url = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s:sys_open_url", kwlist, &url)) {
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
    ok = SDL_OpenURL(url);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

/*
 * Android helpers from SDL_system.h. The SDL declarations only exist on
 * Android, so the real implementations are compiled only for PYSDL3_OS_ANDROID.
 * Every other platform maps these names to sys_android_unsupported, which
 * raises NotImplementedError.
 */
#ifdef PYSDL3_OS_ANDROID

#include <jni.h>

static PyObject *
sys_get_android_sdk_version(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    int level;
    PYSDL3_LOCK(st);
    level = SDL_GetAndroidSDKVersion();
    PYSDL3_UNLOCK(st);
    return PyLong_FromLong(level);
}

typedef const char *(*sys_android_path_fn)(void);

/* SDL owns the returned path; copy it while locked and build the str unlocked. */
static PyObject *
sys_android_path(PyObject *self, sys_android_path_fn getter)
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    const char *path = NULL;
    char *copy = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    path = getter();
    if (path) {
        copy = SDL_strdup(path);
    } else {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!path) {
        return pysdl3_raise(st, errbuf);
    }
    if (!copy) {
        return PyErr_NoMemory();
    }
    PyObject *result = PyUnicode_FromString(copy);
    SDL_free(copy);
    return result;
}

static PyObject *
sys_get_android_internal_storage_path(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    return sys_android_path(self, SDL_GetAndroidInternalStoragePath);
}

static PyObject *
sys_get_android_external_storage_path(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    return sys_android_path(self, SDL_GetAndroidExternalStoragePath);
}

static PyObject *
sys_get_android_cache_path(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    return sys_android_path(self, SDL_GetAndroidCachePath);
}

static PyObject *
sys_get_android_external_storage_state(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    Uint32 state;
    PYSDL3_LOCK(st);
    state = SDL_GetAndroidExternalStorageState();
    PYSDL3_UNLOCK(st);
    return PyLong_FromUnsignedLong((unsigned long)state);
}

static PyObject *
sys_send_android_back_button(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    SDL_SendAndroidBackButton();
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static PyObject *
sys_get_android_jni_env(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    void *env = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    env = SDL_GetAndroidJNIEnv();
    if (!env) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!env) {
        return pysdl3_raise(st, errbuf);
    }
    /* Valid only on the calling thread; the pointer is an int to Python. */
    return PyLong_FromVoidPtr(env);
}

static PyObject *
sys_get_android_activity(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    void *global = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    /* SDL returns a local reference, which dies with this thread's native
       frame. Convert it to a global reference and drop the local one so the
       Python int stays valid; the caller must DeleteGlobalRef it. */
    jobject local = (jobject)SDL_GetAndroidActivity();
    if (!local) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    } else {
        JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
        if (!env) {
            /* Cannot release the local ref without the thread's JNIEnv. */
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            global = (*env)->NewGlobalRef(env, local);
            (*env)->DeleteLocalRef(env, local);
            if (!global) {
                (*env)->ExceptionClear(env);
                SDL_strlcpy(errbuf, "could not create a JNI global reference to the activity",
                            sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (!global) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromVoidPtr(global);
}

#else /* !PYSDL3_OS_ANDROID */

static PyObject *
sys_android_unsupported(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    PyErr_SetString(PyExc_NotImplementedError, "Android helpers are only available on Android");
    return NULL;
}

#define sys_get_android_sdk_version            sys_android_unsupported
#define sys_get_android_internal_storage_path  sys_android_unsupported
#define sys_get_android_external_storage_path  sys_android_unsupported
#define sys_get_android_external_storage_state sys_android_unsupported
#define sys_get_android_cache_path             sys_android_unsupported
#define sys_send_android_back_button           sys_android_unsupported
#define sys_get_android_jni_env                sys_android_unsupported
#define sys_get_android_activity               sys_android_unsupported

#endif /* PYSDL3_OS_ANDROID */

static PyMethodDef system_module_methods[] = {
    {"sys_clipboard_get_text", sys_clipboard_get_text, METH_NOARGS,
     "sys_clipboard_get_text() -> str\n\nReturn UTF-8 text from the clipboard."},
    {"sys_clipboard_set_text", (PyCFunction)(void (*)(void))sys_clipboard_set_text,
     METH_VARARGS | METH_KEYWORDS,
     "sys_clipboard_set_text(text) -> None\n\nPut UTF-8 text into the clipboard."},
    {"sys_clipboard_has_text", sys_clipboard_has_text, METH_NOARGS,
     "sys_clipboard_has_text() -> bool\n\nReturn True if the clipboard contains non-empty text."},
    {"sys_clipboard_clear", sys_clipboard_clear, METH_NOARGS,
     "sys_clipboard_clear() -> None\n\nClear the clipboard data."},
    {"sys_get_hint", (PyCFunction)(void (*)(void))sys_get_hint, METH_VARARGS | METH_KEYWORDS,
     "sys_get_hint(name) -> str | None\n\nReturn the value of an SDL hint."},
    {"sys_set_hint", (PyCFunction)(void (*)(void))sys_set_hint, METH_VARARGS | METH_KEYWORDS,
     "sys_set_hint(name, value, priority=HINT_NORMAL) -> bool\n\nSet an SDL hint with priority."},
    {"sys_reset_hint", (PyCFunction)(void (*)(void))sys_reset_hint, METH_VARARGS | METH_KEYWORDS,
     "sys_reset_hint(name) -> bool\n\nReset an SDL hint to its default value."},
    {"sys_log", (PyCFunction)(void (*)(void))sys_log, METH_VARARGS | METH_KEYWORDS,
     "sys_log(message, category=LOG_CATEGORY_APPLICATION, priority=LOG_PRIORITY_INFO) -> None"},
    {"sys_set_log_priority", (PyCFunction)(void (*)(void))sys_set_log_priority,
     METH_VARARGS | METH_KEYWORDS, "sys_set_log_priority(category, priority) -> None"},
    {"sys_get_log_priority", (PyCFunction)(void (*)(void))sys_get_log_priority,
     METH_VARARGS | METH_KEYWORDS, "sys_get_log_priority(category) -> int"},
    {"sys_reset_log_priorities", sys_reset_log_priorities, METH_NOARGS,
     "sys_reset_log_priorities() -> None"},
    {"sys_power_info", sys_power_info, METH_NOARGS, "sys_power_info() -> tuple[int, int, int]"},
    {"sys_locales", sys_locales, METH_NOARGS, "sys_locales() -> list[tuple[str, str | None]]"},
    {"sys_cpu_info", sys_cpu_info, METH_NOARGS, "sys_cpu_info() -> dict[str, int | bool]"},
    {"sys_open_url", (PyCFunction)(void (*)(void))sys_open_url, METH_VARARGS | METH_KEYWORDS,
     "sys_open_url(url) -> None"},
    {"sys_get_android_sdk_version", sys_get_android_sdk_version, METH_NOARGS,
     "sys_get_android_sdk_version() -> int\n\nReturn the Android API level (Android only)."},
    {"sys_get_android_internal_storage_path", sys_get_android_internal_storage_path, METH_NOARGS,
     "sys_get_android_internal_storage_path() -> str\n\nReturn the app's internal storage path."},
    {"sys_get_android_external_storage_path", sys_get_android_external_storage_path, METH_NOARGS,
     "sys_get_android_external_storage_path() -> str\n\nReturn the app's external storage path."},
    {"sys_get_android_external_storage_state", sys_get_android_external_storage_state, METH_NOARGS,
     "sys_get_android_external_storage_state() -> int\n\nReturn the external storage state "
     "bitmask (1 = read, 2 = write, 0 = unavailable)."},
    {"sys_get_android_cache_path", sys_get_android_cache_path, METH_NOARGS,
     "sys_get_android_cache_path() -> str\n\nReturn the app's cache path."},
    {"sys_send_android_back_button", sys_send_android_back_button, METH_NOARGS,
     "sys_send_android_back_button() -> None\n\nTrigger the Android back button behaviour."},
    {"sys_get_android_jni_env", sys_get_android_jni_env, METH_NOARGS,
     "sys_get_android_jni_env() -> int\n\nReturn the JNIEnv pointer of the calling thread."},
    {"sys_get_android_activity", sys_get_android_activity, METH_NOARGS,
     "sys_get_android_activity() -> int\n\nReturn a JNI global reference to the activity; "
     "the caller must release it with DeleteGlobalRef."},
    {NULL, NULL, 0, NULL}};

int
sdl_system_module(PyObject *m)
{
    if (PyModule_AddFunctions(m, system_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "HINT_DEFAULT", SDL_HINT_DEFAULT) < 0 ||
        PyModule_AddIntConstant(m, "HINT_NORMAL", SDL_HINT_NORMAL) < 0 ||
        PyModule_AddIntConstant(m, "HINT_OVERRIDE", SDL_HINT_OVERRIDE) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_INVALID", SDL_LOG_PRIORITY_INVALID) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_TRACE", SDL_LOG_PRIORITY_TRACE) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_VERBOSE", SDL_LOG_PRIORITY_VERBOSE) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_DEBUG", SDL_LOG_PRIORITY_DEBUG) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_INFO", SDL_LOG_PRIORITY_INFO) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_WARN", SDL_LOG_PRIORITY_WARN) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_ERROR", SDL_LOG_PRIORITY_ERROR) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_CRITICAL", SDL_LOG_PRIORITY_CRITICAL) < 0 ||
        PyModule_AddIntConstant(m, "LOG_PRIORITY_COUNT", SDL_LOG_PRIORITY_COUNT) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_APPLICATION", SDL_LOG_CATEGORY_APPLICATION) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_ERROR", SDL_LOG_CATEGORY_ERROR) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_ASSERT", SDL_LOG_CATEGORY_ASSERT) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_SYSTEM", SDL_LOG_CATEGORY_SYSTEM) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_AUDIO", SDL_LOG_CATEGORY_AUDIO) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_VIDEO", SDL_LOG_CATEGORY_VIDEO) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_RENDER", SDL_LOG_CATEGORY_RENDER) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_INPUT", SDL_LOG_CATEGORY_INPUT) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_TEST", SDL_LOG_CATEGORY_TEST) < 0 ||
        PyModule_AddIntConstant(m, "LOG_CATEGORY_CUSTOM", SDL_LOG_CATEGORY_CUSTOM) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_ERROR", SDL_POWERSTATE_ERROR) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_UNKNOWN", SDL_POWERSTATE_UNKNOWN) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_ON_BATTERY", SDL_POWERSTATE_ON_BATTERY) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_NO_BATTERY", SDL_POWERSTATE_NO_BATTERY) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_CHARGING", SDL_POWERSTATE_CHARGING) < 0 ||
        PyModule_AddIntConstant(m, "POWERSTATE_CHARGED", SDL_POWERSTATE_CHARGED) < 0) {
        return -1;
    }
    return 0;
}
