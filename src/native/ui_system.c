#define PY_SSIZE_T_CLEAN
#include "common.h"

/*
 * File dialogs and system trays
 *
 * SDL reports a finished dialog from a thread of its own, from inside the event
 * pump or from inside the Show call itself, and a clicked tray entry from the pump
 * or SDL_ClickTrayEntry(); PYSDL3_LOCK is often held at that point. As with event
 * filters (events.c), no Python runs there:
 *
 *  - dialog_done() and entry_clicked() are pure C. They copy the result into the
 *    `done` queue and take no lock but UiHooks.mutex.
 *  - pysdl3_ui_dispatch() runs the Python callbacks from the event functions once
 *    every lock has been released.
 *  - A UiRequest owns everything its dialog uses, until SDL has reported it. SDL
 *    may do so after quit() and even after the module is gone, so UiHooks is
 *    leaked if a dialog is still open by then.
 *  - Clicks are queued by entry id: an entry that was removed meanwhile is simply
 *    not found.
 *
 * Lock order: PYSDL3_LOCK -> SDL's locks -> UiHooks.mutex.
 */

typedef struct UiRequest {
    struct UiRequest *next;
    struct UiHooks *ui;
    uintptr_t click; /* id of the clicked tray entry, or 0 for a dialog */
    PyObject *callback;
    PyObject *window; /* SDL may use the parent window until the dialog closes */
    bool polled;      /* reported through ui_poll_dialogs(); never raises */
    SDL_DialogFileFilter *filters;
    int filter_count;
    char *location;
    /* Result */
    char **paths; /* NULL if the dialog failed */
    int path_count;
    int filter;
    bool out_of_memory;
    char *error;
} UiRequest;

/* One entry of a tray menu. */
typedef struct TrayNode {
    struct TrayNode *next;
    struct UiHooks *ui;
    uintptr_t id;
    uintptr_t menu_id; /* id of the entry owning the menu it is in, 0 for the root menu */
    SDL_TrayEntry *entry;
    SDL_TrayMenu *submenu;
    PyObject *callback; /* or NULL */
    bool separator;
    bool checkbox;
    bool enabled; /* as created; see NativeTray_get() */
} TrayNode;

typedef struct TrayObject {
    PyObject_HEAD
    SDL_Tray *tray; /* NULL once closed, also by quit() */
    SDL_TrayMenu *menu;
    TrayNode *nodes;
    struct TrayObject *next; /* in UiHooks.trays while open */
} TrayObject;

struct UiHooks {
    SDL_Mutex *mutex; /* guards the group below */
    UiRequest *pending;
    UiRequest *head;
    UiRequest *tail;
    int count;

    /* Guarded by PYSDL3_LOCK. */
    TrayObject *trays; /* borrowed */
    uintptr_t last_id;
};

static PyObject *
ui_message_box(PyObject *self, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"flags", "title", "message", "window", NULL};
    unsigned int flags = 0;
    const char *title = NULL;
    const char *message = NULL;
    PyObject *window_obj = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "Iss|O:ui_message_box", kwlist, &flags, &title,
                                     &message, &window_obj)) {
        return NULL;
    }
#ifdef PYSDL3_OS_EMSCRIPTEN
    /* SDL's message box sleeps with Asyncify, which Pyodide is built without. */
    PyErr_SetString(PyExc_NotImplementedError, "Message boxes are not supported on Emscripten");
    return NULL;
#endif
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_Window *win = NULL;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (window_obj != Py_None) {
        win = pysdl3_window_ptr(st, window_obj, &errmsg, &errkind);
        if (!win) {
            PYSDL3_UNLOCK(st);
            PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError,
                            errmsg);
            return NULL;
        }
    }
    ok = SDL_ShowSimpleMessageBox((SDL_MessageBoxFlags)flags, title, message, win);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    return pysdl3_check_result(st, ok, errbuf);
}

/* ---- Queue ---- */

/* ui->mutex held. */
static void
queue_append(struct UiHooks *ui, UiRequest *req)
{
    req->next = NULL;
    if (ui->tail) {
        ui->tail->next = req;
    } else {
        ui->head = req;
    }
    ui->tail = req;
    ui->count++;
}

/* Remove the first request, or the first polled one. */
static UiRequest *
queue_pop(struct UiHooks *ui, bool polled)
{
    SDL_LockMutex(ui->mutex);
    UiRequest *previous = NULL;
    UiRequest *req = ui->head;
    while (req && polled && !req->polled) {
        previous = req;
        req = req->next;
    }
    if (req) {
        if (previous) {
            previous->next = req->next;
        } else {
            ui->head = req->next;
        }
        if (ui->tail == req) {
            ui->tail = previous;
        }
        ui->count--;
    }
    SDL_UnlockMutex(ui->mutex);
    return req;
}

static void
strings_free(char **strings, int count)
{
    for (int i = 0; strings && i < count; i++) {
        SDL_free(strings[i]);
    }
    SDL_free((void *)strings);
}

/* Call without any lock. */
static void
request_free(UiRequest *req)
{
    for (int i = 0; req->filters && i < req->filter_count; i++) {
        SDL_free((void *)req->filters[i].name);
        SDL_free((void *)req->filters[i].pattern);
    }
    SDL_free(req->filters);
    SDL_free(req->location);
    SDL_free(req->error);
    strings_free(req->paths, req->path_count);
    Py_XDECREF(req->callback);
    Py_XDECREF(req->window);
    SDL_free(req);
}

/* Runs on any thread, possibly without a Python thread state. */
static void SDLCALL
dialog_done(void *userdata, const char *const *files, int filter)
{
    UiRequest *req = (UiRequest *)userdata;
    struct UiHooks *ui = req->ui;
    req->filter = filter;
    if (files) {
        int count = 0;
        while (files[count]) {
            count++;
        }
        req->paths = (char **)SDL_calloc((size_t)count + 1, sizeof(char *));
        bool ok = req->paths != NULL;
        for (int i = 0; ok && i < count; i++) {
            req->paths[i] = SDL_strdup(files[i]);
            ok = req->paths[i] != NULL;
            req->path_count += ok;
        }
        if (!ok) {
            strings_free(req->paths, req->path_count);
            req->paths = NULL;
            req->path_count = 0;
            req->out_of_memory = true;
        }
    } else {
        /* SDL errors are per thread: this is the only place to read it. */
        req->error = SDL_strdup(SDL_GetError());
    }
    SDL_LockMutex(ui->mutex);
    UiRequest **link = &ui->pending;
    while (*link && *link != req) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = req->next;
    }
    queue_append(ui, req);
    SDL_UnlockMutex(ui->mutex);
}

static void SDLCALL
entry_clicked(void *userdata, SDL_TrayEntry *Py_UNUSED(entry))
{
    const TrayNode *node = (const TrayNode *)userdata;
    UiRequest *req = (UiRequest *)SDL_calloc(1, sizeof(*req));
    if (!req) {
        return;
    }
    req->ui = node->ui;
    req->click = node->id;
    SDL_LockMutex(req->ui->mutex);
    queue_append(req->ui, req);
    SDL_UnlockMutex(req->ui->mutex);
}

/* ---- Running Python callbacks (no lock held) ---- */

/* Report an ordinary exception like those of event filters; let SystemExit,
   KeyboardInterrupt and the like through. */
static int
callback_failed(PyObject *callback)
{
    if (!PyErr_ExceptionMatches(PyExc_Exception)) {
        return -1;
    }
    PyErr_WriteUnraisable(callback);
    return 0;
}

static PyObject *
paths_to_list(const UiRequest *req)
{
    PyObject *list = PyList_New(req->path_count);
    for (int i = 0; list && i < req->path_count; i++) {
        /* Lossless for names that are not valid UTF-8, like os.fsdecode(). */
        PyObject *path = PyUnicode_DecodeUTF8(req->paths[i], (Py_ssize_t)SDL_strlen(req->paths[i]),
                                              "surrogateescape");
        if (!path) {
            Py_CLEAR(list);
            break;
        }
        PyList_SET_ITEM(list, i, path);
    }
    return list;
}

static int
run_dialog_callback(ModuleState *st, UiRequest *req)
{
    const char *error = NULL;
    PyObject *paths = NULL;
    if (req->paths) {
        paths = paths_to_list(req);
    } else {
        error = req->error && *req->error ? req->error : "The file dialog failed";
        error = req->out_of_memory ? PYSDL3_OOM_MESSAGE : error;
        paths = Py_NewRef(Py_None);
    }
    PyObject *message = error ? pysdl3_error_string(error) : Py_NewRef(Py_None);
    PyObject *res = NULL;
    if (paths && message) {
        res = PyObject_CallFunction(req->callback, "OiO", paths, req->filter, message);
    }
    Py_XDECREF(paths);
    Py_XDECREF(message);
    if (!res && callback_failed(req->callback) < 0) {
        return -1;
    }
    Py_XDECREF(res);
    if (error && !req->polled) {
        pysdl3_raise(st, error);
        return -1;
    }
    return 0;
}

static int
run_click_callback(ModuleState *st, uintptr_t id)
{
    PyObject *callback = NULL;
    PYSDL3_LOCK(st);
    for (const TrayObject *tray = st->ui->trays; tray && !callback; tray = tray->next) {
        for (const TrayNode *node = tray->nodes; node && !callback; node = node->next) {
            if (node->id == id) {
                callback = node->callback;
            }
        }
    }
    Py_XINCREF(callback);
    PYSDL3_UNLOCK(st);
    if (!callback) {
        return 0;
    }
    PyObject *res = PyObject_CallFunctionObjArgs(callback, NULL);
    int rc = res ? 0 : callback_failed(callback);
    Py_XDECREF(res);
    Py_DECREF(callback);
    return rc;
}

static int
ui_dispatch(ModuleState *st, bool polled)
{
    struct UiHooks *ui = st->ui;
    SDL_LockMutex(ui->mutex);
    int count = ui->count; /* what callbacks add waits for the next call */
    SDL_UnlockMutex(ui->mutex);
    for (; count > 0; count--) {
        UiRequest *req = queue_pop(ui, polled);
        if (!req) {
            break;
        }
        int rc = req->click ? run_click_callback(st, req->click) : run_dialog_callback(st, req);
        if (rc < 0) {
            /* Keep the exception away from finalizers run by request_free(). */
            PyObject *type;
            PyObject *value;
            PyObject *traceback;
            PyErr_Fetch(&type, &value, &traceback);
            request_free(req);
            PyErr_Restore(type, value, traceback);
            return -1;
        }
        request_free(req);
    }
    return 0;
}

int
pysdl3_ui_dispatch(ModuleState *st)
{
    return ui_dispatch(st, false);
}

/* ---- Hooks for init.c and module.c ---- */

struct TrayNode *
pysdl3_ui_quit(ModuleState *st)
{
    TrayNode *released = NULL;
    while (st->ui->trays) {
        TrayObject *self = st->ui->trays;
        st->ui->trays = self->next;
        SDL_DestroyTray(self->tray);
        self->tray = NULL;
        self->menu = NULL;
        while (self->nodes) {
            TrayNode *node = self->nodes;
            self->nodes = node->next;
            node->next = released;
            released = node;
        }
    }
    return released;
}

void
pysdl3_ui_release(struct TrayNode *nodes)
{
    while (nodes) {
        TrayNode *next = nodes->next;
        Py_XDECREF(nodes->callback);
        SDL_free(nodes);
        nodes = next;
    }
}

void
pysdl3_ui_clear(ModuleState *st)
{
    struct UiHooks *ui = st->ui;
    if (!ui) {
        return;
    }
    for (UiRequest *req = queue_pop(ui, false); req; req = queue_pop(ui, false)) {
        request_free(req);
    }
    /* Open dialogs keep their request; only its Python references can go. */
    for (;;) {
        PyObject *callback = NULL;
        PyObject *window = NULL;
        SDL_LockMutex(ui->mutex);
        for (UiRequest *req = ui->pending; req && !callback; req = req->next) {
            callback = req->callback;
            window = req->window;
            req->callback = NULL;
            req->window = NULL;
        }
        SDL_UnlockMutex(ui->mutex);
        if (!callback) {
            return;
        }
        Py_DECREF(callback);
        Py_XDECREF(window);
    }
}

void
pysdl3_ui_free(ModuleState *st)
{
    struct UiHooks *ui = st->ui;
    if (!ui) {
        return;
    }
    pysdl3_ui_clear(st);
    st->ui = NULL;
    SDL_LockMutex(ui->mutex);
    bool idle = ui->pending == NULL && ui->head == NULL;
    SDL_UnlockMutex(ui->mutex);
    if (idle) {
        SDL_DestroyMutex(ui->mutex);
        SDL_free(ui);
    }
}

/* ---- Shared checks ---- */

#if !defined(PYSDL3_OS_EMSCRIPTEN) && !defined(PYSDL3_OS_ANDROID)
/* The video driver in use, or the one requested before init(). PYSDL3_LOCK held. */
static bool
is_dummy_driver(void)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    if (!driver) {
        driver = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
    }
    return driver && SDL_strcmp(driver, "dummy") == 0;
}
#endif

/* Raise unless `what` ("File dialogs", ...) can be used here and now. */
static int
ui_require(ModuleState *st, const char *what)
{
#if defined(PYSDL3_OS_EMSCRIPTEN) || defined(PYSDL3_OS_ANDROID)
    (void)st;
    PyErr_Format(PyExc_NotImplementedError, "%s are not supported on this platform", what);
    return -1;
#else
    PYSDL3_LOCK(st);
    bool dummy = is_dummy_driver();
    bool video = SDL_WasInit(SDL_INIT_VIDEO) != 0;
    bool main_thread = SDL_IsMainThread();
    PYSDL3_UNLOCK(st);
    if (dummy) {
        PyErr_Format(PyExc_NotImplementedError, "%s are not supported by the dummy video driver",
                     what);
        return -1;
    }
    if (!video) {
        pysdl3_raise(st, "Video subsystem has not been initialized");
        return -1;
    }
    if (!main_thread) {
        PyErr_Format(PyExc_RuntimeError, "%s can only be used from the main thread", what);
        return -1;
    }
    return 0;
#endif
}

/* ---- File dialogs ---- */

enum { DIALOG_OPEN_FILE, DIALOG_SAVE_FILE, DIALOG_OPEN_FOLDER };

static char *
copy_string(PyObject *text)
{
    PyObject *bytes = PyUnicode_AsEncodedString(text, "utf-8", "surrogateescape");
    if (!bytes) {
        return NULL;
    }
    char *data = NULL;
    char *copy = NULL;
    if (PyBytes_AsStringAndSize(bytes, &data, NULL) == 0) { /* rejects null characters */
        copy = SDL_strdup(data);
        if (!copy) {
            PyErr_NoMemory();
        }
    }
    Py_DECREF(bytes);
    return copy;
}

static int
request_set_filters(UiRequest *req, PyObject *filters)
{
    Py_ssize_t count = PyTuple_GET_SIZE(filters);
    if (count == 0) {
        return 0;
    }
    if (count > 0xFFFF) {
        PyErr_SetString(PyExc_ValueError, "Too many file filters");
        return -1;
    }
    req->filters = (SDL_DialogFileFilter *)SDL_calloc((size_t)count, sizeof(*req->filters));
    if (!req->filters) {
        PyErr_NoMemory();
        return -1;
    }
    req->filter_count = (int)count;
    for (Py_ssize_t i = 0; i < count; i++) {
        PyObject *name;
        PyObject *pattern;
        if (!PyArg_ParseTuple(PyTuple_GET_ITEM(filters, i), "UU:filter", &name, &pattern)) {
            return -1;
        }
        req->filters[i].name = copy_string(name);
        req->filters[i].pattern = req->filters[i].name ? copy_string(pattern) : NULL;
        if (!req->filters[i].pattern) {
            return -1;
        }
    }
    return 0;
}

static PyObject *
ui_show_dialog(PyObject *self, PyObject *args)
{
    int kind;
    PyObject *callback;
    PyObject *window;
    PyObject *filters;
    PyObject *location;
    int allow_many;
    int polled;
    if (!PyArg_ParseTuple(args, "iOOO!Opp:ui_show_dialog", &kind, &callback, &window, &PyTuple_Type,
                          &filters, &location, &allow_many, &polled)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st || ui_require(st, "File dialogs") < 0) {
        return NULL;
    }
    struct UiHooks *ui = st->ui;
    UiRequest *req = (UiRequest *)SDL_calloc(1, sizeof(*req));
    if (!req) {
        return PyErr_NoMemory();
    }
    req->ui = ui;
    req->polled = polled != 0;
    bool ok = request_set_filters(req, filters) == 0;
    if (ok && location != Py_None) {
        req->location = copy_string(location);
        ok = req->location != NULL;
    }
    if (!ok) {
        request_free(req);
        return NULL;
    }
    req->callback = Py_NewRef(callback);
    req->window = window == Py_None ? NULL : Py_NewRef(window);

    SDL_Window *win = NULL;
    const char *errmsg = NULL;
    int errkind = PYSDL3_ERR_TYPE;
    PYSDL3_LOCK(st);
    if (window != Py_None) {
        win = pysdl3_window_ptr(st, window, &errmsg, &errkind);
    }
    if (errmsg) {
        PYSDL3_UNLOCK(st);
        request_free(req);
        PyErr_SetString(errkind == PYSDL3_ERR_VALUE ? PyExc_ValueError : PyExc_TypeError, errmsg);
        return NULL;
    }
    SDL_LockMutex(ui->mutex);
    req->next = ui->pending;
    ui->pending = req;
    SDL_UnlockMutex(ui->mutex);
    SDL_ClearError();
    /* This may run a program, wait for D-Bus or, on macOS without a parent window,
       last until the user is done. Unlocking before taking the GIL back avoids a
       deadlock with a thread that holds the GIL and waits for the lock. `req`
       belongs to SDL from here on, and may already be gone when the call returns. */
    Py_BEGIN_ALLOW_THREADS;
    if (kind == DIALOG_SAVE_FILE) {
        SDL_ShowSaveFileDialog(dialog_done, req, win, req->filters, req->filter_count,
                               req->location);
    } else if (kind == DIALOG_OPEN_FOLDER) {
        SDL_ShowOpenFolderDialog(dialog_done, req, win, req->location, allow_many != 0);
    } else {
        SDL_ShowOpenFileDialog(dialog_done, req, win, req->filters, req->filter_count,
                               req->location, allow_many != 0);
    }
    PYSDL3_UNLOCK(st);
    Py_END_ALLOW_THREADS;
    Py_RETURN_NONE;
}

static PyObject *
ui_poll_dialogs(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    pysdl3_events_pump(st);
    if (ui_dispatch(st, true) < 0) {
        return NULL;
    }
    Py_RETURN_NONE;
}

/* ---- Tray ---- */

static PyObject *
ui_tray_supported(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
#if defined(PYSDL3_OS_EMSCRIPTEN) || defined(PYSDL3_OS_ANDROID)
    Py_RETURN_FALSE;
#else
    PYSDL3_LOCK(st);
    bool dummy = is_dummy_driver();
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(!dummy);
#endif
}

enum { TRAY_OK, TRAY_CLOSED, TRAY_REMOVED, TRAY_THREAD };

static PyObject *
tray_raise(int status)
{
    if (status == TRAY_THREAD) {
        PyErr_SetString(PyExc_RuntimeError, "System trays can only be used from the main thread");
    } else {
        PyErr_SetString(PyExc_ValueError,
                        status == TRAY_REMOVED ? "Tray entry has been removed" : "Tray is closed");
    }
    return NULL;
}

/* PYSDL3_LOCK held. quit() closes trays, which covers the generation check. */
static int
tray_status(const TrayObject *self)
{
    if (!self->tray) {
        return TRAY_CLOSED;
    }
    return SDL_IsMainThread() ? TRAY_OK : TRAY_THREAD;
}

/* PYSDL3_LOCK held. */
static int
tray_find(const TrayObject *self, uintptr_t id, TrayNode **out)
{
    int status = tray_status(self);
    *out = NULL;
    if (status != TRAY_OK) {
        return status;
    }
    TrayNode *node = self->nodes;
    while (node && node->id != id) {
        node = node->next;
    }
    *out = node;
    return node ? TRAY_OK : TRAY_REMOVED;
}

static int
id_converter(PyObject *value, void *out)
{
    size_t id = PyLong_AsSize_t(value);
    if (id == (size_t)-1 && PyErr_Occurred()) {
        return 0;
    }
    *(uintptr_t *)out = (uintptr_t)id;
    return 1;
}

static PyObject *
tray_raise_icon(ModuleState *st, PyObject *icon, const char *errmsg)
{
    bool surface = PyObject_TypeCheck(icon, (PyTypeObject *)st->t_surface);
    PyErr_SetString(surface ? PyExc_ValueError : PyExc_TypeError, errmsg);
    return NULL;
}

/* PYSDL3_LOCK held. Take an open tray away from `self`. */
static TrayNode *
tray_detach(ModuleState *st, TrayObject *self, SDL_Tray **tray)
{
    TrayObject **link = &st->ui->trays;
    while (*link && *link != self) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = self->next;
    }
    TrayNode *nodes = self->nodes;
    *tray = self->tray;
    self->tray = NULL;
    self->menu = NULL;
    self->nodes = NULL;
    return nodes;
}

/* A tray dropped on a thread that may not destroy it. */
typedef struct {
    SDL_Tray *tray;
    TrayNode *nodes;
} OrphanTray;

static void SDLCALL
destroy_orphan_cb(void *userdata)
{
    OrphanTray *orphan = (OrphanTray *)userdata;
    SDL_DestroyTray(orphan->tray); /* does nothing if SDL_Quit() was faster */
    for (TrayNode *node = orphan->nodes; node;) {
        TrayNode *next = node->next;
        SDL_free(node);
        node = next;
    }
    SDL_free(orphan);
}

/* Leave the tray to the next pump. Its entries may be clicked until then, so the
   nodes stay, without the Python callbacks. They leak if there is no next pump;
   the tray itself is destroyed by quit(). */
static void
tray_orphan(ModuleState *st, SDL_Tray *tray, TrayNode *nodes)
{
    for (TrayNode *node = nodes; node; node = node->next) {
        Py_CLEAR(node->callback);
    }
    OrphanTray *orphan = (OrphanTray *)SDL_malloc(sizeof(*orphan));
    if (!orphan) {
        return;
    }
    orphan->tray = tray;
    orphan->nodes = nodes;
    PYSDL3_LOCK(st);
    /* Without the event subsystem SDL would run the callback on this thread. */
    bool queued =
        SDL_WasInit(SDL_INIT_EVENTS) && SDL_RunOnMainThread(destroy_orphan_cb, orphan, false);
    PYSDL3_UNLOCK(st);
    if (!queued) {
        SDL_free(orphan);
    }
}

static PyObject *
NativeTray_new(PyTypeObject *type, PyObject *args, PyObject *kwds)
{
    PyObject *icon;
    const char *tooltip;
    if (kwds && PyDict_GET_SIZE(kwds) != 0) {
        PyErr_SetString(PyExc_TypeError, "NativeTray() takes no keyword arguments");
        return NULL;
    }
    if (!PyArg_ParseTuple(args, "Os:NativeTray", &icon, &tooltip)) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)type->tp_alloc(type, 0); /* zero-filled */
    if (!self) {
        return NULL;
    }
    ModuleState *st = pysdl3_state((PyObject *)self);
    if (!st || ui_require(st, "System trays") < 0) {
        Py_DECREF(self);
        return NULL;
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE] = "";
    const char *errmsg = NULL;
    SDL_Surface *surface = NULL;
    PYSDL3_LOCK(st);
    if (icon != Py_None) {
        surface = pysdl3_surface_ptr(st, icon, &errmsg);
    }
    if (!errmsg) {
        SDL_ClearError();
        /* Never a NULL tooltip: the Windows backend would dereference it. */
        self->tray = SDL_CreateTray(surface, tooltip);
        if (self->tray) {
            self->next = st->ui->trays;
            st->ui->trays = self;
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    bool ok = self->tray != NULL;
    PYSDL3_UNLOCK(st);
    if (!ok) {
        Py_DECREF(self);
        if (errmsg) {
            return tray_raise_icon(st, icon, errmsg);
        }
        return pysdl3_raise(st, errbuf[0] ? errbuf : "Could not create a system tray");
    }
    return (PyObject *)self;
}

static int
NativeTray_traverse(PyObject *self_obj, visitproc visit, void *arg)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    Py_VISIT(Py_TYPE(self_obj));
#endif
    for (const TrayNode *node = ((TrayObject *)self_obj)->nodes; node; node = node->next) {
        Py_VISIT(node->callback);
    }
    return 0;
}

static int
NativeTray_clear(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        PyErr_Clear();
        return 0;
    }
    TrayObject *self = (TrayObject *)self_obj;
    SDL_Tray *tray = NULL;
    TrayNode *nodes = NULL;
    PYSDL3_LOCK(st);
    if (self->tray) {
        nodes = tray_detach(st, self, &tray);
    }
    if (tray && SDL_IsMainThread()) {
        SDL_DestroyTray(tray);
        tray = NULL;
    }
    PYSDL3_UNLOCK(st);
    if (tray) {
        tray_orphan(st, tray, nodes);
    } else {
        pysdl3_ui_release(nodes);
    }
    return 0;
}

static void
NativeTray_dealloc(PyObject *self_obj)
{
    PyTypeObject *tp = Py_TYPE(self_obj);
    PyObject_GC_UnTrack(self_obj);
    NativeTray_clear(self_obj);
    tp->tp_free(self_obj);
    Py_DECREF(tp);
}

static PyObject *
NativeTray_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    TrayNode *nodes = NULL;
    PYSDL3_LOCK(st);
    int status = tray_status(self);
    if (status == TRAY_OK) {
        SDL_Tray *tray;
        nodes = tray_detach(st, self, &tray);
        SDL_DestroyTray(tray);
    }
    PYSDL3_UNLOCK(st);
    if (status == TRAY_THREAD) {
        return tray_raise(status);
    }
    pysdl3_ui_release(nodes);
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_set_icon(PyObject *self_obj, PyObject *icon)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    int status = tray_status(self);
    if (status == TRAY_OK) {
        SDL_Surface *surface = icon == Py_None ? NULL : pysdl3_surface_ptr(st, icon, &errmsg);
        if (!errmsg) {
            SDL_SetTrayIcon(self->tray, surface);
        }
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    if (errmsg) {
        return tray_raise_icon(st, icon, errmsg);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_set_tooltip(PyObject *self_obj, PyObject *args)
{
    const char *tooltip;
    if (!PyArg_ParseTuple(args, "s:set_tooltip", &tooltip)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    PYSDL3_LOCK(st);
    int status = tray_status(self);
    if (status == TRAY_OK) {
        SDL_SetTrayTooltip(self->tray, tooltip);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_create_menu(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    bool ok = false;
    bool exists = false;
    PYSDL3_LOCK(st);
    int status = tray_status(self);
    if (status == TRAY_OK) {
        /* SDL would leak the first menu and leave its entries dangling. */
        exists = self->menu != NULL;
        if (!exists) {
            SDL_ClearError();
            self->menu = SDL_CreateTrayMenu(self->tray);
            ok = self->menu != NULL;
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    if (exists) {
        PyErr_SetString(PyExc_ValueError, "Tray already has a menu");
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
NativeTray_insert(PyObject *self_obj, PyObject *args)
{
    uintptr_t menu_id = 0;
    int index;
    int kind;
    const char *label; /* None: separator */
    int enabled;
    int checked;
    PyObject *callback;
    if (!PyArg_ParseTuple(args, "O&iizppO:insert", id_converter, &menu_id, &index, &kind, &label,
                          &enabled, &checked, &callback)) {
        return NULL;
    }
    SDL_TrayEntryFlags flags = (SDL_TrayEntryFlags)kind;
    flags |= enabled ? 0 : SDL_TRAYENTRY_DISABLED;
    flags |= checked ? SDL_TRAYENTRY_CHECKED : 0;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    TrayNode *node = (TrayNode *)SDL_calloc(1, sizeof(*node));
    if (!node) {
        return PyErr_NoMemory();
    }
    node->ui = st->ui;
    node->menu_id = menu_id;
    node->callback = callback == Py_None ? NULL : Py_NewRef(callback);
    node->separator = label == NULL;
    node->checkbox = (flags & SDL_TRAYENTRY_CHECKBOX) != 0;
    node->enabled = enabled != 0;

    char errbuf[PYSDL3_ERROR_BUFFER_SIZE] = "";
    bool ok = false;
    TrayNode *parent = NULL;
    PYSDL3_LOCK(st);
    int status = menu_id ? tray_find(self, menu_id, &parent) : tray_status(self);
    if (status == TRAY_OK) {
        SDL_ClearError();
        SDL_TrayMenu *menu = parent ? parent->submenu : self->menu;
        node->entry = SDL_InsertTrayEntryAt(menu, index, label, flags);
        ok = node->entry != NULL;
        if (ok && (flags & SDL_TRAYENTRY_SUBMENU)) {
            node->submenu = SDL_CreateTraySubmenu(node->entry);
            ok = node->submenu != NULL;
        }
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            if (node->entry) {
                SDL_RemoveTrayEntry(node->entry);
            }
        } else {
            st->ui->last_id += st->ui->last_id == UINTPTR_MAX ? 2 : 1; /* never 0 */
            node->id = st->ui->last_id;
            if (label && !node->submenu) {
                SDL_SetTrayEntryCallback(node->entry, entry_clicked, node);
            }
            node->next = self->nodes;
            self->nodes = node;
        }
    }
    uintptr_t id = node->id;
    PYSDL3_UNLOCK(st);
    if (!ok) {
        node->next = NULL;
        pysdl3_ui_release(node);
        return status == TRAY_OK ? pysdl3_raise(st, errbuf) : tray_raise(status);
    }
    return PyLong_FromSize_t((size_t)id);
}

/* PYSDL3_LOCK held. Move `node`, or the entries of a submenu if it is NULL, to the
   end of another list; returns the new end. */
static TrayNode **
nodes_take(TrayObject *self, const TrayNode *node, uintptr_t menu_id, TrayNode **tail)
{
    TrayNode **link = &self->nodes;
    while (*link) {
        TrayNode *current = *link;
        if (node ? current == node : current->menu_id == menu_id) {
            *link = current->next;
            current->next = NULL;
            *tail = current;
            tail = &current->next;
        } else {
            link = &current->next;
        }
    }
    return tail;
}

static PyObject *
NativeTray_remove(PyObject *self_obj, PyObject *arg)
{
    uintptr_t id;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st || !id_converter(arg, &id)) {
        return NULL;
    }
    TrayObject *self = (TrayObject *)self_obj;
    TrayNode *root;
    TrayNode *removed = NULL;
    PYSDL3_LOCK(st);
    int status = tray_find(self, id, &root);
    if (status == TRAY_OK) {
        /* SDL frees the entries of its submenus too. */
        SDL_RemoveTrayEntry(root->entry);
        TrayNode **tail = nodes_take(self, root, 0, &removed);
        for (const TrayNode *node = removed; node; node = node->next) {
            tail = nodes_take(self, NULL, node->id, tail);
        }
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    pysdl3_ui_release(removed);
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_click(PyObject *self_obj, PyObject *arg)
{
    uintptr_t id;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st || !id_converter(arg, &id)) {
        return NULL;
    }
    TrayNode *node;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        SDL_ClickTrayEntry(node->entry);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

/* get(id) -> (label, checked, enabled, callback) */
static PyObject *
NativeTray_get(PyObject *self_obj, PyObject *arg)
{
    uintptr_t id;
    ModuleState *st = pysdl3_state(self_obj);
    if (!st || !id_converter(arg, &id)) {
        return NULL;
    }
    TrayNode *node;
    char *label = NULL;
    bool checked = false;
    bool enabled = false;
    PyObject *callback = NULL;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        /* GTK would give a separator a label just for asking. */
        const char *text = node->separator ? NULL : SDL_GetTrayEntryLabel(node->entry);
        label = text ? SDL_strdup(text) : NULL;
        checked = SDL_GetTrayEntryChecked(node->entry);
        enabled = SDL_GetTrayEntryEnabled(node->entry);
#ifdef PYSDL3_OS_MACOS
        /* SDL only implements this for checkboxes, and ignores changes to others. */
        enabled = node->checkbox ? enabled : node->enabled;
#endif
        callback = node->callback;
        Py_XINCREF(callback);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    PyObject *text = label ? pysdl3_error_string(label) : Py_NewRef(Py_None);
    SDL_free(label);
    return Py_BuildValue("NNNN", text, PyBool_FromLong(checked), PyBool_FromLong(enabled),
                         callback ? callback : Py_NewRef(Py_None));
}

static PyObject *
NativeTray_set_label(PyObject *self_obj, PyObject *args)
{
    uintptr_t id = 0;
    const char *label;
    if (!PyArg_ParseTuple(args, "O&s:set_label", id_converter, &id, &label)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayNode *node;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        SDL_SetTrayEntryLabel(node->entry, label);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_set_checked(PyObject *self_obj, PyObject *args)
{
    uintptr_t id = 0;
    int checked;
    if (!PyArg_ParseTuple(args, "O&p:set_checked", id_converter, &id, &checked)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayNode *node;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        SDL_SetTrayEntryChecked(node->entry, checked != 0);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_set_enabled(PyObject *self_obj, PyObject *args)
{
    uintptr_t id = 0;
    int enabled;
    if (!PyArg_ParseTuple(args, "O&p:set_enabled", id_converter, &id, &enabled)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayNode *node;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        SDL_SetTrayEntryEnabled(node->entry, enabled != 0);
    }
    PYSDL3_UNLOCK(st);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_set_callback(PyObject *self_obj, PyObject *args)
{
    uintptr_t id = 0;
    PyObject *callback;
    if (!PyArg_ParseTuple(args, "O&O:set_callback", id_converter, &id, &callback)) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    TrayNode *node;
    PyObject *old = NULL;
    PYSDL3_LOCK(st);
    int status = tray_find((TrayObject *)self_obj, id, &node);
    if (status == TRAY_OK) {
        old = node->callback;
        node->callback = callback == Py_None ? NULL : Py_NewRef(callback);
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(old);
    if (status != TRAY_OK) {
        return tray_raise(status);
    }
    Py_RETURN_NONE;
}

static PyObject *
NativeTray_get_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    bool closed = ((TrayObject *)self_obj)->tray == NULL;
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

static PyMethodDef NativeTray_methods[] = {
    {"close", NativeTray_close, METH_NOARGS, "close() -> None"},
    {"set_icon", NativeTray_set_icon, METH_O, "set_icon(icon) -> None"},
    {"set_tooltip", NativeTray_set_tooltip, METH_VARARGS, "set_tooltip(tooltip) -> None"},
    {"create_menu", NativeTray_create_menu, METH_NOARGS, "create_menu() -> None"},
    {"insert", NativeTray_insert, METH_VARARGS,
     "insert(menu_id, index, kind, label, enabled, checked, callback) -> int\n\n"
     "Menu 0 is the tray's own menu; a label of None makes a separator."},
    {"remove", NativeTray_remove, METH_O, "remove(id) -> None"},
    {"click", NativeTray_click, METH_O, "click(id) -> None"},
    {"get", NativeTray_get, METH_O, "get(id) -> (label, checked, enabled, callback)"},
    {"set_label", NativeTray_set_label, METH_VARARGS, "set_label(id, label) -> None"},
    {"set_checked", NativeTray_set_checked, METH_VARARGS, "set_checked(id, checked) -> None"},
    {"set_enabled", NativeTray_set_enabled, METH_VARARGS, "set_enabled(id, enabled) -> None"},
    {"set_callback", NativeTray_set_callback, METH_VARARGS, "set_callback(id, callback) -> None"},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef NativeTray_getset[] = {
    {"closed", NativeTray_get_closed, NULL, "True once closed, also by quit().", NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot NativeTray_slots[] = {
    {Py_tp_doc, (void *)"NativeTray(icon, tooltip)\n\nTray icon and the entries of its menus "
                        "(internal; see sdl3.ui.Tray)."},
    {Py_tp_new, NativeTray_new},
    {Py_tp_dealloc, NativeTray_dealloc},
    {Py_tp_traverse, NativeTray_traverse},
    {Py_tp_clear, NativeTray_clear},
    {Py_tp_methods, NativeTray_methods},
    {Py_tp_getset, NativeTray_getset},
    {0, NULL},
};

static PyType_Spec NativeTray_spec = {
    "sdl3.NativeTray", sizeof(TrayObject), 0, Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC,
    NativeTray_slots,
};

static PyMethodDef ui_module_methods[] = {
    {"ui_message_box", (PyCFunction)(void (*)(void))ui_message_box, METH_VARARGS | METH_KEYWORDS,
     "ui_message_box(flags, title, message, window=None) -> None\n\n"
     "Show a simple modal message box."},
    {"ui_show_dialog", ui_show_dialog, METH_VARARGS,
     "ui_show_dialog(kind, callback, window, filters, location, allow_many, polled) -> None\n\n"
     "Show a file dialog; callback(paths, filter_index, error) runs in the event functions,\n"
     "or only needs ui_poll_dialogs() if polled is true."},
    {"ui_poll_dialogs", ui_poll_dialogs, METH_NOARGS,
     "ui_poll_dialogs() -> None\n\nPump events and run the callbacks of polled dialogs."},
    {"ui_tray_supported", ui_tray_supported, METH_NOARGS,
     "ui_tray_supported() -> bool\n\nReturn True if system tray APIs are supported on this "
     "platform and video driver."},
    {NULL, NULL, 0, NULL}};

int
sdl_ui_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->ui = (struct UiHooks *)SDL_calloc(1, sizeof(*st->ui));
    if (st->ui) {
        st->ui->mutex = SDL_CreateMutex();
    }
    if (!st->ui || !st->ui->mutex) {
        SDL_free(st->ui);
        st->ui = NULL;
        PyErr_NoMemory();
        return -1;
    }
    st->t_tray = pysdl3_type_from_module(m, &NativeTray_spec);
    if (!st->t_tray || PyModule_AddObjectRef(m, "NativeTray", st->t_tray) < 0 ||
        PyModule_AddFunctions(m, ui_module_methods) < 0) {
        return -1;
    }
    if (PyModule_AddIntConstant(m, "DIALOG_OPEN_FILE", DIALOG_OPEN_FILE) < 0 ||
        PyModule_AddIntConstant(m, "DIALOG_SAVE_FILE", DIALOG_SAVE_FILE) < 0 ||
        PyModule_AddIntConstant(m, "DIALOG_OPEN_FOLDER", DIALOG_OPEN_FOLDER) < 0 ||
        PyModule_AddIntConstant(m, "TRAYENTRY_BUTTON", SDL_TRAYENTRY_BUTTON) < 0 ||
        PyModule_AddIntConstant(m, "TRAYENTRY_CHECKBOX", SDL_TRAYENTRY_CHECKBOX) < 0 ||
        PyModule_AddIntConstant(m, "TRAYENTRY_SUBMENU", SDL_TRAYENTRY_SUBMENU) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_ERROR", SDL_MESSAGEBOX_ERROR) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_WARNING", SDL_MESSAGEBOX_WARNING) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_INFORMATION", SDL_MESSAGEBOX_INFORMATION) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT",
                                SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT) < 0 ||
        PyModule_AddIntConstant(m, "MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT",
                                SDL_MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT) < 0) {
        return -1;
    }
    return 0;
}
