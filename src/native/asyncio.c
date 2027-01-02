#define PY_SSIZE_T_CLEAN
#include "common.h"

#include <stdint.h>

/* The buffer of a queued write, which SDL reads until the task completes. */
typedef struct PendingWrite {
    struct PendingWrite *next;
    Py_buffer view;
    unsigned long long token;
} PendingWrite;

typedef struct {
    PyObject_HEAD
    SDL_AsyncIOQueue *queue;
    PendingWrite *writes; /* guarded by the module lock */
} AsyncIOQueueObject;

typedef struct {
    PyObject_HEAD
    SDL_AsyncIO *io;
} AsyncIOObject;

static ModuleState *
asyncio_state_from_class(PyTypeObject *cls)
{
#if PYSDL3_PY_AT_LEAST(3, 9)
    return (ModuleState *)PyType_GetModuleState(cls);
#else
    PyObject *capsule =
        cls->tp_dict ? PyDict_GetItemString(cls->tp_dict, "__pysdl3_state__") : NULL;
    if (!capsule) {
        PyErr_SetString(PyExc_SystemError, "sdl3 module state is unavailable");
        return NULL;
    }
    PyObject *dummy = cls->tp_alloc(cls, 0);
    if (!dummy) {
        return NULL;
    }
    ModuleState *st = pysdl3_state(dummy);
    Py_DECREF(dummy);
    return st;
#endif
}

static const char *
asyncio_task_type_name(SDL_AsyncIOTaskType type)
{
    switch (type) {
    case SDL_ASYNCIO_TASK_READ:
        return "read";
    case SDL_ASYNCIO_TASK_WRITE:
        return "write";
    case SDL_ASYNCIO_TASK_CLOSE:
        return "close";
    default:
        return "unknown";
    }
}

static const char *
asyncio_result_name(SDL_AsyncIOResult result)
{
    switch (result) {
    case SDL_ASYNCIO_COMPLETE:
        return "complete";
    case SDL_ASYNCIO_FAILURE:
        return "failure";
    case SDL_ASYNCIO_CANCELED:
        return "canceled";
    default:
        return "unknown";
    }
}

/* Convert an SDL_AsyncIOOutcome into a Python dict and free read buffers. */
static PyObject *
asyncio_outcome_to_dict(const SDL_AsyncIOOutcome *outcome, const char *errbuf)
{
    PyObject *dict = NULL;
    PyObject *token_obj = NULL;
    PyObject *type_obj = NULL;
    PyObject *result_obj = NULL;
    PyObject *data_obj = NULL;
    PyObject *xfer_obj = NULL;
    PyObject *err_obj = NULL;

    bool is_read = (outcome->type == SDL_ASYNCIO_TASK_READ);
    if (is_read && outcome->buffer && outcome->result == SDL_ASYNCIO_COMPLETE) {
        if (outcome->bytes_transferred > (Uint64)PY_SSIZE_T_MAX) {
            SDL_free(outcome->buffer);
            PyErr_SetString(PyExc_OverflowError, "async read result exceeds memory limit");
            return NULL;
        }
        data_obj = PyBytes_FromStringAndSize((const char *)outcome->buffer,
                                             (Py_ssize_t)outcome->bytes_transferred);
        SDL_free(outcome->buffer);
        if (!data_obj) {
            return NULL;
        }
    } else {
        if (is_read && outcome->buffer) {
            SDL_free(outcome->buffer);
        }
        data_obj = Py_NewRef(Py_None);
    }

    dict = PyDict_New();
    if (!dict) {
        goto fail;
    }

    token_obj = PyLong_FromUnsignedLongLong((unsigned long long)(uintptr_t)outcome->userdata);
    type_obj = PyUnicode_FromString(asyncio_task_type_name(outcome->type));
    result_obj = PyUnicode_FromString(asyncio_result_name(outcome->result));
    xfer_obj = PyLong_FromUnsignedLongLong((unsigned long long)outcome->bytes_transferred);
    if (outcome->result == SDL_ASYNCIO_FAILURE) {
        err_obj = PyUnicode_FromString(errbuf ? errbuf : "");
    } else {
        err_obj = Py_NewRef(Py_None);
    }

    if (!token_obj || !type_obj || !result_obj || !xfer_obj || !err_obj) {
        goto fail;
    }

    if (PyDict_SetItemString(dict, "token", token_obj) < 0 ||
        PyDict_SetItemString(dict, "type", type_obj) < 0 ||
        PyDict_SetItemString(dict, "result", result_obj) < 0 ||
        PyDict_SetItemString(dict, "data", data_obj) < 0 ||
        PyDict_SetItemString(dict, "bytes_transferred", xfer_obj) < 0 ||
        PyDict_SetItemString(dict, "error", err_obj) < 0) {
        goto fail;
    }

    Py_DECREF(token_obj);
    Py_DECREF(type_obj);
    Py_DECREF(result_obj);
    Py_DECREF(data_obj);
    Py_DECREF(xfer_obj);
    Py_DECREF(err_obj);
    return dict;

fail:
    Py_XDECREF(token_obj);
    Py_XDECREF(type_obj);
    Py_XDECREF(result_obj);
    Py_XDECREF(data_obj);
    Py_XDECREF(xfer_obj);
    Py_XDECREF(err_obj);
    Py_XDECREF(dict);
    return NULL;
}

static SDL_AsyncIOQueue *
asyncio_queue_ptr_locked(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_asyncio_queue)) {
        *errmsg = "expected an AsyncIOQueue";
        return NULL;
    }
    AsyncIOQueueObject *q = (AsyncIOQueueObject *)obj;
    if (!q->queue) {
        *errmsg = "AsyncIOQueue is closed";
        return NULL;
    }
    return q->queue;
}

/* ---------- AsyncIOQueue ---------- */

/*
 * Release buffers already unlinked from their queue. The module lock must not be
 * held: releasing a Surface view takes it.
 */
static void
asyncio_release_writes(PendingWrite *node)
{
    while (node) {
        PendingWrite *next = node->next;
        PyBuffer_Release(&node->view);
        PyMem_Free(node);
        node = next;
    }
}

/* Destroying the queue blocks until its tasks finish, so release only after. */
static void
asyncio_destroy_queue(SDL_AsyncIOQueue *queue, PendingWrite *writes)
{
    if (queue) {
        Py_BEGIN_ALLOW_THREADS SDL_DestroyAsyncIOQueue(queue);
        Py_END_ALLOW_THREADS
    }
    asyncio_release_writes(writes);
}

static void
asyncio_finish_write(ModuleState *st, AsyncIOQueueObject *self, const SDL_AsyncIOOutcome *outcome)
{
    if (outcome->type != SDL_ASYNCIO_TASK_WRITE) {
        return;
    }
    PendingWrite *found = NULL;
    PYSDL3_LOCK(st);
    for (PendingWrite **link = &self->writes; *link; link = &(*link)->next) {
        PendingWrite *node = *link;
        if (node->view.buf == outcome->buffer &&
            (Uint64)node->view.len == outcome->bytes_requested &&
            node->token == (unsigned long long)(uintptr_t)outcome->userdata) {
            *link = node->next;
            node->next = NULL;
            found = node;
            break;
        }
    }
    PYSDL3_UNLOCK(st);
    asyncio_release_writes(found);
}

static PyObject *
AsyncIOQueue_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    AsyncIOQueueObject *self = (AsyncIOQueueObject *)type->tp_alloc(type, 0);
    if (self) {
        self->queue = NULL;
        self->writes = NULL;
    }
    return (PyObject *)self;
}

static int
AsyncIOQueue_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, ":AsyncIOQueue", kwlist)) {
        return -1;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }

    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    SDL_AsyncIOQueue *queue = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    queue = SDL_CreateAsyncIOQueue();
    if (!queue) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);

    if (!queue) {
        pysdl3_raise(st, errbuf);
        return -1;
    }

    PYSDL3_LOCK(st);
    SDL_AsyncIOQueue *old = self->queue;
    PendingWrite *writes = self->writes;
    self->queue = queue;
    self->writes = NULL;
    PYSDL3_UNLOCK(st);

    asyncio_destroy_queue(old, writes);
    return 0;
}

static void
AsyncIOQueue_dealloc(PyObject *self_obj)
{
    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    SDL_AsyncIOQueue *queue = NULL;
    PendingWrite *writes = NULL;
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        queue = self->queue;
        writes = self->writes;
        self->queue = NULL;
        self->writes = NULL;
        PYSDL3_UNLOCK(st);
    } else {
        PyErr_Clear();
        queue = self->queue;
        writes = self->writes;
        self->queue = NULL;
        self->writes = NULL;
    }
    asyncio_destroy_queue(queue, writes);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(AsyncIOQueue_poll_result_doc, "poll_result() -> dict | None\n\n"
                                           "Poll the queue for a completed task without blocking.");

static PyObject *
AsyncIOQueue_poll_result(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    SDL_AsyncIOQueue *queue = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    queue = self->queue;
    PYSDL3_UNLOCK(st);

    if (!queue) {
        PyErr_SetString(PyExc_ValueError, "AsyncIOQueue is closed");
        return NULL;
    }

    SDL_AsyncIOOutcome outcome;
    memset(&outcome, 0, sizeof(outcome));
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    bool got = SDL_GetAsyncIOResult(queue, &outcome);
    if (!got) {
        Py_RETURN_NONE;
    }
    if (outcome.result == SDL_ASYNCIO_FAILURE) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    asyncio_finish_write(st, self, &outcome);
    return asyncio_outcome_to_dict(&outcome, errbuf);
}

PyDoc_STRVAR(AsyncIOQueue_wait_result_doc,
             "wait_result(timeout_ms=-1) -> dict | None\n\n"
             "Wait up to timeout_ms milliseconds for a completed task (releases the GIL).");

static PyObject *
AsyncIOQueue_wait_result(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"timeout_ms", NULL};
    int timeout_ms = -1;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:wait_result", kwlist, &timeout_ms)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    SDL_AsyncIOQueue *queue = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    queue = self->queue;
    PYSDL3_UNLOCK(st);

    if (!queue) {
        PyErr_SetString(PyExc_ValueError, "AsyncIOQueue is closed");
        return NULL;
    }

    SDL_AsyncIOOutcome outcome;
    memset(&outcome, 0, sizeof(outcome));
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';
    bool got = false;

    Py_BEGIN_ALLOW_THREADS got = SDL_WaitAsyncIOResult(queue, &outcome, (Sint32)timeout_ms);
    if (got && outcome.result == SDL_ASYNCIO_FAILURE) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        if (!got)
    {
        Py_RETURN_NONE;
    }
    asyncio_finish_write(st, self, &outcome);
    return asyncio_outcome_to_dict(&outcome, errbuf);
}

PyDoc_STRVAR(AsyncIOQueue_close_doc, "close() -> None\n\n"
                                     "Destroy the async I/O queue. Safe to call multiple times.");

static PyObject *
AsyncIOQueue_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    PYSDL3_LOCK(st);
    SDL_AsyncIOQueue *queue = self->queue;
    PendingWrite *writes = self->writes;
    self->queue = NULL;
    self->writes = NULL;
    PYSDL3_UNLOCK(st);

    asyncio_destroy_queue(queue, writes);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AsyncIOQueue_closed_doc, "True if the queue is closed (read-only).");

static PyObject *
AsyncIOQueue_get_closed(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (self->queue == NULL);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(closed);
}

PyDoc_STRVAR(AsyncIOQueue_enter_doc,
             "__enter__() -> AsyncIOQueue\n\nReturn self for use as a context manager.");

static PyObject *
AsyncIOQueue_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (self->queue == NULL);
    PYSDL3_UNLOCK(st);
    if (closed) {
        PyErr_SetString(PyExc_ValueError, "AsyncIOQueue is closed");
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(AsyncIOQueue_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the queue on exit.");

static PyObject *
AsyncIOQueue_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return AsyncIOQueue_close(self_obj, NULL);
}

static PyObject *
AsyncIOQueue_repr(PyObject *self_obj)
{
    AsyncIOQueueObject *self = (AsyncIOQueueObject *)self_obj;
    if (!self->queue) {
        return PyUnicode_FromString("<sdl3.AsyncIOQueue closed>");
    }
    return PyUnicode_FromString("<sdl3.AsyncIOQueue open>");
}

static PyMethodDef AsyncIOQueue_methods[] = {
    {"poll_result", AsyncIOQueue_poll_result, METH_NOARGS, AsyncIOQueue_poll_result_doc},
    {"wait_result", (PyCFunction)(void (*)(void))AsyncIOQueue_wait_result,
     METH_VARARGS | METH_KEYWORDS, AsyncIOQueue_wait_result_doc},
    {"close", AsyncIOQueue_close, METH_NOARGS, AsyncIOQueue_close_doc},
    {"__enter__", AsyncIOQueue_enter, METH_NOARGS, AsyncIOQueue_enter_doc},
    {"__exit__", AsyncIOQueue_exit, METH_VARARGS, AsyncIOQueue_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef AsyncIOQueue_getset[] = {
    {"closed", AsyncIOQueue_get_closed, NULL, AsyncIOQueue_closed_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot AsyncIOQueue_slots[] = {
    {Py_tp_doc, (void *)"A completion queue for SDL3 asynchronous I/O tasks."},
    {Py_tp_new, AsyncIOQueue_new},
    {Py_tp_init, AsyncIOQueue_init},
    {Py_tp_dealloc, AsyncIOQueue_dealloc},
    {Py_tp_repr, AsyncIOQueue_repr},
    {Py_tp_methods, AsyncIOQueue_methods},
    {Py_tp_getset, AsyncIOQueue_getset},
    {0, NULL},
};

static PyType_Spec AsyncIOQueue_spec = {
    "sdl3.AsyncIOQueue", sizeof(AsyncIOQueueObject), 0, Py_TPFLAGS_DEFAULT, AsyncIOQueue_slots,
};

/* ---------- AsyncIO ---------- */

static void
asyncio_sync_close_handle(SDL_AsyncIO *io)
{
    if (!io) {
        return;
    }
    Py_BEGIN_ALLOW_THREADS SDL_AsyncIOQueue *tmp = SDL_CreateAsyncIOQueue();
    if (tmp) {
        if (SDL_CloseAsyncIO(io, false, tmp, NULL)) {
            SDL_AsyncIOOutcome outcome;
            memset(&outcome, 0, sizeof(outcome));
            SDL_WaitAsyncIOResult(tmp, &outcome, -1);
        }
        SDL_DestroyAsyncIOQueue(tmp);
    }
    Py_END_ALLOW_THREADS
}

static PyObject *
AsyncIO_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    AsyncIOObject *self = (AsyncIOObject *)type->tp_alloc(type, 0);
    if (self) {
        self->io = NULL;
    }
    return (PyObject *)self;
}

static void
AsyncIO_dealloc(PyObject *self_obj)
{
    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    SDL_AsyncIO *io = NULL;
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        io = self->io;
        self->io = NULL;
        PYSDL3_UNLOCK(st);
    } else {
        PyErr_Clear();
        io = self->io;
        self->io = NULL;
    }
    asyncio_sync_close_handle(io);
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(AsyncIO_open_async_doc, "open_async(path, mode='r') -> AsyncIO\n\n"
                                     "Open a file for SDL3 asynchronous I/O.");

static PyObject *
AsyncIO_open_async(PyTypeObject *cls, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"path", "mode", NULL};
    PyObject *path_bytes = NULL;
    const char *mode = "r";

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|s:open_async", kwlist, PyUnicode_FSConverter,
                                     &path_bytes, &mode)) {
        return NULL;
    }

    ModuleState *st = asyncio_state_from_class(cls);
    if (!st) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    const char *path = PyBytes_AsString(path_bytes);
    if (!path) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    SDL_AsyncIO *io = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    Py_BEGIN_ALLOW_THREADS SDL_ClearError();
    io = SDL_AsyncIOFromFile(path, mode);
    if (!io) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    Py_END_ALLOW_THREADS

        Py_DECREF(path_bytes);

    if (!io) {
        return pysdl3_raise(st, errbuf);
    }

    AsyncIOObject *self = (AsyncIOObject *)cls->tp_alloc(cls, 0);
    if (!self) {
        asyncio_sync_close_handle(io);
        return NULL;
    }
    self->io = io;
    return (PyObject *)self;
}

PyDoc_STRVAR(AsyncIO_size_doc, "Total size of the file in bytes (read-only).");

static PyObject *
AsyncIO_get_size(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    SDL_AsyncIO *io = NULL;
    Sint64 size = -1;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    io = self->io;
    if (io) {
        size = SDL_GetAsyncIOSize(io);
        if (size < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);

    if (!io) {
        PyErr_SetString(PyExc_ValueError, "AsyncIO is closed");
        return NULL;
    }
    if (size < 0) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLongLong((long long)size);
}

PyDoc_STRVAR(AsyncIO_read_async_doc,
             "read_async(queue, offset, size, token) -> None\n\n"
             "Queue an asynchronous read of size bytes starting at offset.");

static PyObject *
AsyncIO_read_async(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"queue", "offset", "size", "token", NULL};
    PyObject *queue_obj = NULL;
    unsigned long long offset = 0;
    unsigned long long size = 0;
    unsigned long long token = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OKKK:read_async", kwlist, &queue_obj, &offset,
                                     &size, &token)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    void *buf = NULL;
    if (size > 0) {
        buf = SDL_malloc((size_t)size);
        if (!buf) {
            PyErr_NoMemory();
            return NULL;
        }
    }

    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AsyncIOQueue *queue = asyncio_queue_ptr_locked(st, queue_obj, &errmsg);
    if (queue) {
        if (!self->io) {
            errmsg = "AsyncIO is closed";
        } else {
            ok = SDL_ReadAsyncIO(self->io, buf, (Uint64)offset, (Uint64)size, queue,
                                 (void *)(uintptr_t)token /* NOLINT(performance-no-int-to-ptr) */);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);

    if (errmsg) {
        SDL_free(buf);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        SDL_free(buf);
        return pysdl3_raise(st, errbuf);
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AsyncIO_write_async_doc,
             "write_async(queue, data, offset, token) -> None\n\n"
             "Queue an asynchronous write of data starting at offset.\n"
             "The queue holds data's buffer until the result is collected\n"
             "or the queue is closed. Do not change data before then.");

static PyObject *
AsyncIO_write_async(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"queue", "data", "offset", "token", NULL};
    PyObject *queue_obj = NULL;
    PyObject *data_obj = NULL;
    unsigned long long offset = 0;
    unsigned long long token = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OOKK:write_async", kwlist, &queue_obj, &data_obj,
                                     &offset, &token)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    PendingWrite *node = (PendingWrite *)PyMem_Calloc(1, sizeof(*node));
    if (!node) {
        return PyErr_NoMemory();
    }
    if (PyObject_GetBuffer(data_obj, &node->view, PyBUF_SIMPLE) < 0) {
        PyMem_Free(node);
        return NULL;
    }
    node->token = token;

    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AsyncIOQueue *queue = asyncio_queue_ptr_locked(st, queue_obj, &errmsg);
    if (queue) {
        if (!self->io) {
            errmsg = "AsyncIO is closed";
        } else {
            /* Link first: another thread may collect the result at once. */
            AsyncIOQueueObject *owner = (AsyncIOQueueObject *)queue_obj;
            node->next = owner->writes;
            owner->writes = node;
            ok = SDL_WriteAsyncIO(self->io, node->view.buf, (Uint64)offset, (Uint64)node->view.len,
                                  queue,
                                  (void *)(uintptr_t)token /* NOLINT(performance-no-int-to-ptr) */);
            if (ok) {
                node = NULL; /* the queue owns it now */
            } else {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                owner->writes = node->next;
                node->next = NULL;
            }
        }
    }
    PYSDL3_UNLOCK(st);

    asyncio_release_writes(node);

    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(AsyncIO_close_async_doc, "close_async(queue, token) -> None\n\n"
                                      "Queue an asynchronous flush-and-close operation.");

static PyObject *
AsyncIO_close_async(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"queue", "token", NULL};
    PyObject *queue_obj = NULL;
    unsigned long long token = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OK:close_async", kwlist, &queue_obj, &token)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AsyncIOQueue *queue = asyncio_queue_ptr_locked(st, queue_obj, &errmsg);
    if (queue) {
        if (!self->io) {
            errmsg = "AsyncIO is closed";
        } else {
            SDL_AsyncIO *io = self->io;
            self->io = NULL;
            ok = SDL_CloseAsyncIO(io, true, queue,
                                  (void *)(uintptr_t)token /* NOLINT(performance-no-int-to-ptr) */);
            if (!ok) {
                self->io = io;
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
        }
    }
    PYSDL3_UNLOCK(st);

    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(AsyncIO_close_doc, "close() -> None\n\n"
                                "Close the AsyncIO handle synchronously if it is still open.");

static PyObject *
AsyncIO_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }

    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    SDL_AsyncIO *io = NULL;
    PYSDL3_LOCK(st);
    io = self->io;
    self->io = NULL;
    PYSDL3_UNLOCK(st);

    asyncio_sync_close_handle(io);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(AsyncIO_enter_doc,
             "__enter__() -> AsyncIO\n\nReturn self for use as a context manager.");

static PyObject *
AsyncIO_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    bool closed;
    PYSDL3_LOCK(st);
    closed = (self->io == NULL);
    PYSDL3_UNLOCK(st);
    if (closed) {
        PyErr_SetString(PyExc_ValueError, "AsyncIO is closed");
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(AsyncIO_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the handle on exit.");

static PyObject *
AsyncIO_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return AsyncIO_close(self_obj, NULL);
}

static PyObject *
AsyncIO_repr(PyObject *self_obj)
{
    AsyncIOObject *self = (AsyncIOObject *)self_obj;
    if (!self->io) {
        return PyUnicode_FromString("<sdl3.AsyncIO closed>");
    }
    return PyUnicode_FromString("<sdl3.AsyncIO open>");
}

static PyMethodDef AsyncIO_methods[] = {
    {"open_async", (PyCFunction)(void (*)(void))AsyncIO_open_async,
     METH_CLASS | METH_VARARGS | METH_KEYWORDS, AsyncIO_open_async_doc},
    {"read_async", (PyCFunction)(void (*)(void))AsyncIO_read_async, METH_VARARGS | METH_KEYWORDS,
     AsyncIO_read_async_doc},
    {"write_async", (PyCFunction)(void (*)(void))AsyncIO_write_async, METH_VARARGS | METH_KEYWORDS,
     AsyncIO_write_async_doc},
    {"close_async", (PyCFunction)(void (*)(void))AsyncIO_close_async, METH_VARARGS | METH_KEYWORDS,
     AsyncIO_close_async_doc},
    {"close", AsyncIO_close, METH_NOARGS, AsyncIO_close_doc},
    {"__enter__", AsyncIO_enter, METH_NOARGS, AsyncIO_enter_doc},
    {"__exit__", AsyncIO_exit, METH_VARARGS, AsyncIO_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef AsyncIO_getset[] = {{"size", AsyncIO_get_size, NULL, AsyncIO_size_doc, NULL},
                                       {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot AsyncIO_slots[] = {
    {Py_tp_doc, (void *)"An SDL3 asynchronous I/O file handle."},
    {Py_tp_new, AsyncIO_new},
    {Py_tp_dealloc, AsyncIO_dealloc},
    {Py_tp_repr, AsyncIO_repr},
    {Py_tp_methods, AsyncIO_methods},
    {Py_tp_getset, AsyncIO_getset},
    {0, NULL},
};

static PyType_Spec AsyncIO_spec = {
    "sdl3.AsyncIO", sizeof(AsyncIOObject), 0, Py_TPFLAGS_DEFAULT, AsyncIO_slots,
};

/* ---------- Module function ---------- */

PyDoc_STRVAR(asyncio_load_file_doc, "asyncio_load_file(queue, path, token) -> None\n\n"
                                    "Queue an asynchronous full-file read via SDL_LoadFileAsync.");

static PyObject *
py_asyncio_load_file(PyObject *m, PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"queue", "path", "token", NULL};
    PyObject *queue_obj = NULL;
    PyObject *path_bytes = NULL;
    unsigned long long token = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&K:asyncio_load_file", kwlist, &queue_obj,
                                     PyUnicode_FSConverter, &path_bytes, &token)) {
        return NULL;
    }

    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    const char *path = PyBytes_AsString(path_bytes);
    if (!path) {
        Py_DECREF(path_bytes);
        return NULL;
    }

    const char *errmsg = NULL;
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    errbuf[0] = '\0';

    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_AsyncIOQueue *queue = asyncio_queue_ptr_locked(st, queue_obj, &errmsg);
    if (queue) {
        ok = SDL_LoadFileAsync(path, queue,
                               (void *)(uintptr_t)token /* NOLINT(performance-no-int-to-ptr) */);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);

    Py_DECREF(path_bytes);

    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyMethodDef asyncio_functions[] = {{"asyncio_load_file",
                                           (PyCFunction)(void (*)(void))py_asyncio_load_file,
                                           METH_VARARGS | METH_KEYWORDS, asyncio_load_file_doc},
                                          {NULL, NULL, 0, NULL}};

int
sdl_asyncio_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }

    st->t_asyncio_queue = pysdl3_type_from_module(m, &AsyncIOQueue_spec);
    if (!st->t_asyncio_queue) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "AsyncIOQueue", st->t_asyncio_queue) < 0) {
        return -1;
    }

    st->t_asyncio = pysdl3_type_from_module(m, &AsyncIO_spec);
    if (!st->t_asyncio) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "AsyncIO", st->t_asyncio) < 0) {
        return -1;
    }

    if (PyModule_AddFunctions(m, asyncio_functions) < 0) {
        return -1;
    }

    return PyModule_AddObjectRef(m, "_asyncio_available", Py_True);
}
