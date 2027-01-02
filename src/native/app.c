#define PY_SSIZE_T_CLEAN
#define SDL_MAIN_HANDLED
#include "common.h"
#include <SDL3/SDL_main.h>
#include <stdlib.h>

typedef struct {
    ModuleState *st;
    PyObject *init_cb;
    PyObject *iterate_cb;
    PyObject *event_cb;
    PyObject *quit_cb;
    PyObject *exc_type;
    PyObject *exc_value;
    PyObject *exc_tb;
    int has_error;
} AppCallbackState;

static void
app_capture_exception(AppCallbackState *ctx)
{
    if (!ctx->has_error) {
        PyErr_Fetch(&ctx->exc_type, &ctx->exc_value, &ctx->exc_tb);
        ctx->has_error = 1;
    } else {
        PyErr_Clear();
    }
}

static SDL_AppResult
app_parse_result(PyObject *res, AppCallbackState *ctx)
{
    long val = PyLong_AsLong(res);
    if (val == -1 && PyErr_Occurred()) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    if (val == SDL_APP_CONTINUE || val == SDL_APP_SUCCESS || val == SDL_APP_FAILURE) {
        return (SDL_AppResult)val;
    }
    PyErr_SetString(PyExc_ValueError, "SDL_App callback must return an AppResult value");
    app_capture_exception(ctx);
    return SDL_APP_FAILURE;
}

static AppCallbackState *g_active_app_ctx = NULL;

static SDL_AppResult SDLCALL
pysdl3_app_init(void **appstate, int argc, char *argv[])
{
    AppCallbackState *ctx = g_active_app_ctx;
    *appstate = ctx;
    if (!ctx || !ctx->init_cb || ctx->init_cb == Py_None) {
        return SDL_APP_CONTINUE;
    }
    PyObject *py_argv = PyList_New((Py_ssize_t)argc);
    if (!py_argv) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    for (int i = 0; i < argc; i++) {
        PyObject *item = PyUnicode_FromString(argv[i] ? argv[i] : "");
        if (!item) {
            Py_DECREF(py_argv);
            app_capture_exception(ctx);
            return SDL_APP_FAILURE;
        }
        PyList_SET_ITEM(py_argv, (Py_ssize_t)i, item);
    }
    PyObject *res = PyObject_CallFunctionObjArgs(ctx->init_cb, py_argv, NULL);
    Py_DECREF(py_argv);
    if (!res) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    SDL_AppResult rc = (res == Py_None) ? SDL_APP_CONTINUE : app_parse_result(res, ctx);
    Py_DECREF(res);
    return rc;
}

static SDL_AppResult SDLCALL
pysdl3_app_iterate(void *appstate)
{
    AppCallbackState *ctx = (AppCallbackState *)appstate;
    if (!ctx || !ctx->iterate_cb || ctx->iterate_cb == Py_None) {
        return SDL_APP_SUCCESS;
    }
    if (pysdl3_events_app_iterate(ctx->st) < 0) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    PyObject *res = PyObject_CallFunctionObjArgs(ctx->iterate_cb, NULL);
    if (!res) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    SDL_AppResult rc = (res == Py_None) ? SDL_APP_CONTINUE : app_parse_result(res, ctx);
    Py_DECREF(res);
    return rc;
}

static SDL_AppResult SDLCALL
pysdl3_app_event(void *appstate, SDL_Event *event)
{
    AppCallbackState *ctx = (AppCallbackState *)appstate;
    if (!ctx || !ctx->event_cb || ctx->event_cb == Py_None) {
        return SDL_APP_CONTINUE;
    }
    PyObject *res = pysdl3_events_app_call(ctx->st, ctx->event_cb, event);
    if (!res) {
        app_capture_exception(ctx);
        return SDL_APP_FAILURE;
    }
    SDL_AppResult rc = (res == Py_None) ? SDL_APP_CONTINUE : app_parse_result(res, ctx);
    Py_DECREF(res);
    return rc;
}

static void SDLCALL
pysdl3_app_quit(void *appstate, SDL_AppResult result)
{
    AppCallbackState *ctx = (AppCallbackState *)appstate;
    if (!ctx || !ctx->quit_cb || ctx->quit_cb == Py_None) {
        return;
    }
    PyObject *py_result = PyLong_FromLong((long)result);
    if (!py_result) {
        app_capture_exception(ctx);
        return;
    }
    PyObject *res = PyObject_CallFunctionObjArgs(ctx->quit_cb, py_result, NULL);
    Py_DECREF(py_result);
    if (!res) {
        app_capture_exception(ctx);
        return;
    }
    Py_DECREF(res);
}

/* SDL calls SDL_Quit() right after this, without the module lock and without
   invalidating handles. Do the full teardown first, so that call has no work left. */
static void SDLCALL
pysdl3_app_quit_all(void *appstate, SDL_AppResult result)
{
    AppCallbackState *ctx = (AppCallbackState *)appstate;
    pysdl3_app_quit(appstate, result);
    if (ctx) {
        pysdl3_quit_all(ctx->st);
    }
}

static void
free_c_argv(char **c_argv, int argc)
{
    if (!c_argv) {
        return;
    }
    for (int i = 0; i < argc; i++) {
        free(c_argv[i]);
    }
    free((void *)c_argv);
}

static PyObject *
app_run(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"init", "iterate", "event", "quit", "argv", NULL};
    PyObject *init_cb = Py_None;
    PyObject *iterate_cb = Py_None;
    PyObject *event_cb = Py_None;
    PyObject *quit_cb = Py_None;
    PyObject *argv_obj = Py_None;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|OOOOO:app_run", kwlist, &init_cb, &iterate_cb,
                                     &event_cb, &quit_cb, &argv_obj)) {
        return NULL;
    }
#ifdef __EMSCRIPTEN__
    /* SDL registers a browser main loop and returns at once, leaving the
       callback state dangling, and calls exit() when the app ends, which would
       take the Python interpreter with it. */
    PyErr_SetString(PyExc_NotImplementedError,
                    "SDL_App main callbacks are not supported on Emscripten");
    return NULL;
#endif
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }

    int argc = 0;
    char **c_argv = NULL;
    if (argv_obj != Py_None) {
        PyObject *seq = PySequence_Fast(argv_obj, "argv must be a sequence of strings");
        if (!seq) {
            return NULL;
        }
        Py_ssize_t len = PySequence_Fast_GET_SIZE(seq);
        if (len > 0) {
            c_argv = (char **)calloc((size_t)len, sizeof(char *));
            if (!c_argv) {
                Py_DECREF(seq);
                return PyErr_NoMemory();
            }
            for (Py_ssize_t i = 0; i < len; i++) {
                PyObject *item = PySequence_Fast_GET_ITEM(seq, i);
                Py_ssize_t utf8_len = 0;
                const char *utf8 = PyUnicode_AsUTF8AndSize(item, &utf8_len);
                if (!utf8) {
                    free_c_argv(c_argv, (int)i);
                    Py_DECREF(seq);
                    return NULL;
                }
                c_argv[i] = (char *)malloc((size_t)utf8_len + 1);
                if (!c_argv[i]) {
                    free_c_argv(c_argv, (int)i);
                    Py_DECREF(seq);
                    return PyErr_NoMemory();
                }
                memcpy(c_argv[i], utf8, (size_t)utf8_len + 1);
            }
            argc = (int)len;
        }
        Py_DECREF(seq);
    }

    AppCallbackState ctx = {
        .st = st,
        .init_cb = init_cb,
        .iterate_cb = iterate_cb,
        .event_cb = event_cb,
        .quit_cb = quit_cb,
        .exc_type = NULL,
        .exc_value = NULL,
        .exc_tb = NULL,
        .has_error = 0,
    };

    if (g_active_app_ctx != NULL) {
        free_c_argv(c_argv, argc);
        PyErr_SetString(PyExc_RuntimeError, "SDL_EnterAppMainCallbacks is already running");
        return NULL;
    }
    g_active_app_ctx = &ctx;
    pysdl3_events_app_begin(st);
    /* SDL_EnterAppMainCallbacks runs callbacks on the calling thread and
       returns a process exit code (0 = success, non-zero = failure). */
    int rc = SDL_EnterAppMainCallbacks(argc, c_argv, pysdl3_app_init, pysdl3_app_iterate,
                                       pysdl3_app_event, pysdl3_app_quit_all);
    g_active_app_ctx = NULL;
    pysdl3_events_app_end(st);
    free_c_argv(c_argv, argc);

    if (ctx.has_error) {
        PyErr_Restore(ctx.exc_type, ctx.exc_value, ctx.exc_tb);
        return NULL;
    }
    return PyLong_FromLong((long)(rc == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE));
}

static PyMethodDef app_module_methods[] = {
    {"app_run", (PyCFunction)(void (*)(void))app_run, METH_VARARGS | METH_KEYWORDS,
     "app_run(init=None, iterate=None, event=None, quit=None, argv=None) -> int\n\n"
     "Run an SDL3 main-callback application via SDL_EnterAppMainCallbacks."},
    {NULL, NULL, 0, NULL}};

int
sdl_app_module(PyObject *m)
{
    if (PyModule_AddFunctions(m, app_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "APP_CONTINUE", SDL_APP_CONTINUE) < 0 ||
        PyModule_AddIntConstant(m, "APP_SUCCESS", SDL_APP_SUCCESS) < 0 ||
        PyModule_AddIntConstant(m, "APP_FAILURE", SDL_APP_FAILURE) < 0 ||
        PyModule_AddIntConstant(m, "_app_available", 1) < 0) {
        return -1;
    }
    return 0;
}
