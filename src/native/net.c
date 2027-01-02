#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <limits.h>

#if PYSDL3_HAS_NET

typedef struct {
    PyObject_HEAD
    NET_Address *addr;
    unsigned long gen;
} NetAddressObject;

typedef struct {
    PyObject_HEAD
    NET_Server *server;
    int port;
    unsigned long gen;
} NetServerObject;

typedef struct {
    PyObject_HEAD
    NET_StreamSocket *sock;
    unsigned long gen;
} NetStreamObject;

typedef struct {
    PyObject_HEAD
    NET_DatagramSocket *sock;
    int port;
    unsigned long gen;
} NetDatagramObject;

static int
ensure_net_init_locked(ModuleState *st, char *errbuf, size_t errbuf_size)
{
    if (st->net_initialized) {
        return 0;
    }
    SDL_ClearError();
    if (!NET_Init()) {
        pysdl3_capture_error(errbuf, errbuf_size);
        return -1;
    }
    st->net_initialized = 1;
    return 0;
}

/* ---- Address --------------------------------------------------------- */

static void
net_address_close_locked(NetAddressObject *self, ModuleState *st)
{
    if (self->addr && self->gen == st->generation) {
        NET_UnrefAddress(self->addr);
    }
    self->addr = NULL;
    self->gen = 0;
}

static NET_Address *
net_address_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_net_address)) {
        *errmsg = "expected an Address";
        return NULL;
    }
    NetAddressObject *a = (NetAddressObject *)obj;
    if (a->gen != st->generation) {
        a->addr = NULL;
    }
    if (!a->addr) {
        *errmsg = "Address is closed";
        return NULL;
    }
    return a->addr;
}

static PyObject *
address_wrap_locked(ModuleState *st, NET_Address *addr)
{
    NetAddressObject *self = (NetAddressObject *)((PyTypeObject *)st->t_net_address)
                                 ->tp_alloc((PyTypeObject *)st->t_net_address, 0);
    if (!self) {
        return NULL;
    }
    self->addr = addr;
    self->gen = st->generation;
    return (PyObject *)self;
}

static PyObject *
NetAddress_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    NetAddressObject *self = (NetAddressObject *)type->tp_alloc(type, 0);
    if (self) {
        self->addr = NULL;
    }
    return (PyObject *)self;
}

static void
NetAddress_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        net_address_close_locked((NetAddressObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Address_address_doc, "Resolved IP address string (read-only).");

static PyObject *
Address_get_address(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char text[128] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_Address *addr = net_address_ptr(st, self_obj, &errmsg);
    if (addr) {
        const char *s = NET_GetAddressString(addr);
        if (s) {
            SDL_strlcpy(text, s, sizeof text);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(text);
}

static PyObject *
Address_str(PyObject *self_obj)
{
    return Address_get_address(self_obj, NULL);
}

static PyObject *
Address_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char text[128] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_Address *addr = net_address_ptr(st, self_obj, &errmsg);
    if (addr) {
        const char *s = NET_GetAddressString(addr);
        if (s) {
            SDL_strlcpy(text, s, sizeof text);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Address closed>");
    }
    PyObject *text_obj = PyUnicode_FromString(text);
    if (!text_obj) {
        return NULL;
    }
    PyObject *result = PyUnicode_FromFormat("<Address %R>", text_obj);
    Py_DECREF(text_obj);
    return result;
}

static PyObject *
Address_richcompare(PyObject *self_obj, PyObject *other_obj, int op)
{
    if (op != Py_EQ && op != Py_NE) {
        Py_RETURN_NOTIMPLEMENTED;
    }
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    if (!PyObject_TypeCheck(other_obj, (PyTypeObject *)st->t_net_address)) {
        Py_RETURN_NOTIMPLEMENTED;
    }
    char a_text[128] = "";
    char b_text[128] = "";
    const char *a_err = NULL;
    const char *b_err = NULL;
    PYSDL3_LOCK(st);
    NET_Address *a = net_address_ptr(st, self_obj, &a_err);
    if (a) {
        const char *s = NET_GetAddressString(a);
        if (s) {
            SDL_strlcpy(a_text, s, sizeof a_text);
        }
    }
    NET_Address *b = net_address_ptr(st, other_obj, &b_err);
    if (b) {
        const char *s = NET_GetAddressString(b);
        if (s) {
            SDL_strlcpy(b_text, s, sizeof b_text);
        }
    }
    PYSDL3_UNLOCK(st);
    bool equal = (!a_err && !b_err) ? (strcmp(a_text, b_text) == 0) : (a_err && b_err);
    return PyBool_FromLong(op == Py_EQ ? equal : !equal);
}

static Py_hash_t
Address_hash(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    char text[128] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_Address *addr = net_address_ptr(st, self_obj, &errmsg);
    if (addr) {
        const char *s = NET_GetAddressString(addr);
        if (s) {
            SDL_strlcpy(text, s, sizeof text);
        }
    }
    PYSDL3_UNLOCK(st);
    PyObject *text_obj = PyUnicode_FromString(errmsg ? "" : text);
    if (!text_obj) {
        return -1;
    }
    Py_hash_t h = PyObject_Hash(text_obj);
    Py_DECREF(text_obj);
    return h;
}

static PyGetSetDef NetAddress_getset[] = {
    {"address", Address_get_address, NULL, Address_address_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot NetAddress_slots[] = {
    {Py_tp_doc, (void *)"A resolved or resolving network address."},
    {Py_tp_new, NetAddress_new},
    {Py_tp_dealloc, NetAddress_dealloc},
    {Py_tp_repr, Address_repr},
    {Py_tp_str, Address_str},
    {Py_tp_richcompare, Address_richcompare},
    {Py_tp_hash, Address_hash},
    {Py_tp_getset, NetAddress_getset},
    {0, NULL},
};

static PyType_Spec NetAddress_spec = {
    "sdl3.net.Address", sizeof(NetAddressObject), 0, Py_TPFLAGS_DEFAULT, NetAddress_slots,
};

/* ---- Stream ---------------------------------------------------------- */

static void
net_stream_close_locked(NetStreamObject *self, ModuleState *st)
{
    if (self->sock && self->gen == st->generation) {
        NET_DestroyStreamSocket(self->sock);
    }
    self->sock = NULL;
    self->gen = 0;
}

static NET_StreamSocket *
net_stream_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_net_stream)) {
        *errmsg = "expected a Stream";
        return NULL;
    }
    NetStreamObject *s = (NetStreamObject *)obj;
    if (s->gen != st->generation) {
        s->sock = NULL;
    }
    if (!s->sock) {
        *errmsg = "Stream is closed";
        return NULL;
    }
    return s->sock;
}

static PyObject *
stream_wrap_locked(ModuleState *st, NET_StreamSocket *sock)
{
    NetStreamObject *self = (NetStreamObject *)((PyTypeObject *)st->t_net_stream)
                                ->tp_alloc((PyTypeObject *)st->t_net_stream, 0);
    if (!self) {
        return NULL;
    }
    self->sock = sock;
    self->gen = st->generation;
    return (PyObject *)self;
}

static PyObject *
NetStream_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    NetStreamObject *self = (NetStreamObject *)type->tp_alloc(type, 0);
    if (self) {
        self->sock = NULL;
    }
    return (PyObject *)self;
}

static void
NetStream_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        net_stream_close_locked((NetStreamObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Stream_send_doc, "send(data: bytes) -> None\n\nQueue bytes for transmission.");

static PyObject *
Stream_send(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"data", NULL};
    Py_buffer buf;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*:send", kwlist, &buf)) {
        return NULL;
    }
    if (buf.len > INT_MAX) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_OverflowError, "data is too large");
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_StreamSocket *sock = net_stream_ptr(st, self_obj, &errmsg);
    if (sock && buf.len > 0) {
        SDL_ClearError();
        ok = NET_WriteToStreamSocket(sock, buf.buf, (int)buf.len);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(Stream_recv_doc,
             "recv(max_bytes: int = 4096, timeout_ms: int = -1) -> bytes\n\n"
             "Wait up to timeout_ms for data and read up to max_bytes. Returns b'' on\n"
             "timeout or when no data is currently available.");

static PyObject *
Stream_recv(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"max_bytes", "timeout_ms", NULL};
    Py_ssize_t max_bytes = 4096;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|ni:recv", kwlist, &max_bytes, &timeout_ms)) {
        return NULL;
    }
    if (max_bytes <= 0 || max_bytes > 16 * 1024 * 1024) {
        PyErr_SetString(PyExc_ValueError, "max_bytes must be between 1 and 16777216");
        return NULL;
    }
    char stackbuf[4096];
    PyObject *heapbuf = NULL;
    void *buf = stackbuf;
    if (max_bytes > (Py_ssize_t)sizeof stackbuf) {
        heapbuf = PyBytes_FromStringAndSize(NULL, max_bytes);
        if (!heapbuf) {
            return NULL;
        }
        buf = PyBytes_AS_STRING(heapbuf);
    }
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    bool err = false;
    bool timeout = false;
    int nread = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    NET_StreamSocket *sock = net_stream_ptr(st, self_obj, &errmsg);
    if (sock) {
        if (timeout_ms != 0) {
            void *sockets[1] = {sock};
            int ready = NET_WaitUntilInputAvailable(sockets, 1, timeout_ms);
            if (ready < 0) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                err = true;
            } else if (ready == 0) {
                timeout = true;
            }
        }
        if (!err && !timeout) {
            SDL_ClearError();
            nread = NET_ReadFromStreamSocket(sock, buf, (int)max_bytes);
            if (nread < 0) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                err = true;
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        Py_XDECREF(heapbuf);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (err) {
        Py_XDECREF(heapbuf);
        return pysdl3_raise(st, errbuf);
    }
    PyObject *result = PyBytes_FromStringAndSize((const char *)buf, nread > 0 ? nread : 0);
    Py_XDECREF(heapbuf);
    return result;
}

PyDoc_STRVAR(Stream_address_doc, "Remote IP address string (read-only).");

static PyObject *
Stream_get_address(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char text[128] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_StreamSocket *sock = net_stream_ptr(st, self_obj, &errmsg);
    if (sock) {
        NET_Address *addr = NET_GetStreamSocketAddress(sock);
        if (addr) {
            const char *s = NET_GetAddressString(addr);
            if (s) {
                SDL_strlcpy(text, s, sizeof text);
            }
            NET_UnrefAddress(addr);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return PyUnicode_FromString(text);
}

PyDoc_STRVAR(Stream_close_doc, "close() -> None\n\nDestroy the stream socket.");

static PyObject *
Stream_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    net_stream_close_locked((NetStreamObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Stream_enter_doc,
             "__enter__() -> Stream\n\nReturn self for use as a context manager.");

static PyObject *
Stream_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    net_stream_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Stream_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the stream on context exit.");

static PyObject *
Stream_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Stream_close(self_obj, NULL);
}

static PyMethodDef NetStream_methods[] = {
    {"send", (PyCFunction)(void (*)(void))Stream_send, METH_VARARGS | METH_KEYWORDS,
     Stream_send_doc},
    {"recv", (PyCFunction)(void (*)(void))Stream_recv, METH_VARARGS | METH_KEYWORDS,
     Stream_recv_doc},
    {"close", Stream_close, METH_NOARGS, Stream_close_doc},
    {"__enter__", Stream_enter, METH_NOARGS, Stream_enter_doc},
    {"__exit__", Stream_exit, METH_VARARGS, Stream_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef NetStream_getset[] = {
    {"address", Stream_get_address, NULL, Stream_address_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyObject *
Stream_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char text[128] = "";
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_StreamSocket *sock = net_stream_ptr(st, self_obj, &errmsg);
    if (sock) {
        NET_Address *addr = NET_GetStreamSocketAddress(sock);
        if (addr) {
            const char *s = NET_GetAddressString(addr);
            if (s) {
                SDL_strlcpy(text, s, sizeof text);
            }
            NET_UnrefAddress(addr);
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Stream closed>");
    }
    PyObject *text_obj = PyUnicode_FromString(text);
    if (!text_obj) {
        return NULL;
    }
    PyObject *result = PyUnicode_FromFormat("<Stream address=%R>", text_obj);
    Py_DECREF(text_obj);
    return result;
}

static PyType_Slot NetStream_slots[] = {
    {Py_tp_doc, (void *)"A connected TCP stream socket. Supports the context manager protocol."},
    {Py_tp_new, NetStream_new},
    {Py_tp_dealloc, NetStream_dealloc},
    {Py_tp_repr, Stream_repr},
    {Py_tp_methods, NetStream_methods},
    {Py_tp_getset, NetStream_getset},
    {0, NULL},
};

static PyType_Spec NetStream_spec = {
    "sdl3.net.Stream", sizeof(NetStreamObject), 0, Py_TPFLAGS_DEFAULT, NetStream_slots,
};

/* ---- Server ---------------------------------------------------------- */

static void
net_server_close_locked(NetServerObject *self, ModuleState *st)
{
    if (self->server && self->gen == st->generation) {
        NET_DestroyServer(self->server);
    }
    self->server = NULL;
    self->gen = 0;
}

static NET_Server *
net_server_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_net_server)) {
        *errmsg = "expected a Server";
        return NULL;
    }
    NetServerObject *s = (NetServerObject *)obj;
    if (s->gen != st->generation) {
        s->server = NULL;
    }
    if (!s->server) {
        *errmsg = "Server is closed";
        return NULL;
    }
    return s->server;
}

static PyObject *
NetServer_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    NetServerObject *self = (NetServerObject *)type->tp_alloc(type, 0);
    if (self) {
        self->server = NULL;
    }
    return (PyObject *)self;
}

static int
Server_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"port", NULL};
    int port = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:Server", kwlist, &port)) {
        return -1;
    }
    if (port < 0 || port > 65535) {
        PyErr_SetString(PyExc_ValueError, "port must be in range 0..65535");
        return -1;
    }
    NetServerObject *self = (NetServerObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_net_init_locked(st, errbuf, sizeof errbuf) < 0) {
        result = -1;
    } else {
        net_server_close_locked(self, st);
        SDL_ClearError();
        self->server = NET_CreateServer(NULL, (Uint16)port, 0);
        if (!self->server) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else {
            self->port = port;
            self->gen = st->generation;
        }
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
NetServer_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        net_server_close_locked((NetServerObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(Server_accept_doc,
             "accept(timeout_ms: int = -1) -> Stream | None\n\n"
             "Wait for and accept a new client connection. Returns None on timeout.");

static PyObject *
Server_accept(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"timeout_ms", NULL};
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:accept", kwlist, &timeout_ms)) {
        return NULL;
    }
    bool ok = true;
    bool has_client = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    NET_StreamSocket *client = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    NET_Server *server = net_server_ptr(st, self_obj, &errmsg);
    if (server) {
        void *sockets[1] = {server};
        int ready = NET_WaitUntilInputAvailable(sockets, 1, timeout_ms);
        if (ready < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else if (ready > 0) {
            SDL_ClearError();
            ok = NET_AcceptClient(server, &client);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            } else if (client) {
                has_client = true;
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        if (client) {
            NET_DestroyStreamSocket(client);
        }
        return pysdl3_raise(st, errbuf);
    }
    if (has_client) {
        PyObject *result = stream_wrap_locked(st, client);
        if (!result) {
            NET_DestroyStreamSocket(client);
            return NULL;
        }
        return result;
    }
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Server_close_doc, "close() -> None\n\nDestroy the server socket.");

static PyObject *
Server_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    net_server_close_locked((NetServerObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Server_enter_doc,
             "__enter__() -> Server\n\nReturn self for use as a context manager.");

static PyObject *
Server_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    net_server_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Server_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the server on context exit.");

static PyObject *
Server_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Server_close(self_obj, NULL);
}

static PyMethodDef NetServer_methods[] = {
    {"accept", (PyCFunction)(void (*)(void))Server_accept, METH_VARARGS | METH_KEYWORDS,
     Server_accept_doc},
    {"close", Server_close, METH_NOARGS, Server_close_doc},
    {"__enter__", Server_enter, METH_NOARGS, Server_enter_doc},
    {"__exit__", Server_exit, METH_VARARGS, Server_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyObject *
Server_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int port = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_Server *server = net_server_ptr(st, self_obj, &errmsg);
    if (server) {
        port = ((NetServerObject *)self_obj)->port;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<Server closed>");
    }
    return PyUnicode_FromFormat("<Server port=%d>", port);
}

static PyType_Slot NetServer_slots[] = {
    {Py_tp_doc,
     (void *)"Server(port: int = 0)\n\nA listening TCP server. Supports the context manager "
             "protocol."},
    {Py_tp_new, NetServer_new},
    {Py_tp_init, Server_init},
    {Py_tp_dealloc, NetServer_dealloc},
    {Py_tp_repr, Server_repr},
    {Py_tp_methods, NetServer_methods},
    {0, NULL},
};

static PyType_Spec NetServer_spec = {
    "sdl3.net.Server", sizeof(NetServerObject), 0, Py_TPFLAGS_DEFAULT, NetServer_slots,
};

/* ---- DatagramSocket -------------------------------------------------- */

static void
net_datagram_close_locked(NetDatagramObject *self, ModuleState *st)
{
    if (self->sock && self->gen == st->generation) {
        NET_DestroyDatagramSocket(self->sock);
    }
    self->sock = NULL;
    self->gen = 0;
}

static NET_DatagramSocket *
net_datagram_ptr(ModuleState *st, PyObject *obj, const char **errmsg)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_net_datagram)) {
        *errmsg = "expected a DatagramSocket";
        return NULL;
    }
    NetDatagramObject *s = (NetDatagramObject *)obj;
    if (s->gen != st->generation) {
        s->sock = NULL;
    }
    if (!s->sock) {
        *errmsg = "DatagramSocket is closed";
        return NULL;
    }
    return s->sock;
}

static PyObject *
NetDatagram_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    NetDatagramObject *self = (NetDatagramObject *)type->tp_alloc(type, 0);
    if (self) {
        self->sock = NULL;
    }
    return (PyObject *)self;
}

static int
DatagramSocket_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"port", NULL};
    int port = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i:DatagramSocket", kwlist, &port)) {
        return -1;
    }
    if (port < 0 || port > 65535) {
        PyErr_SetString(PyExc_ValueError, "port must be in range 0..65535");
        return -1;
    }
    NetDatagramObject *self = (NetDatagramObject *)self_obj;
    int result = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_net_init_locked(st, errbuf, sizeof errbuf) < 0) {
        result = -1;
    } else {
        net_datagram_close_locked(self, st);
        SDL_ClearError();
        self->sock = NET_CreateDatagramSocket(NULL, (Uint16)port, 0);
        if (!self->sock) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            result = -1;
        } else {
            self->port = port;
            self->gen = st->generation;
        }
    }
    PYSDL3_UNLOCK(st);
    if (result < 0) {
        pysdl3_raise(st, errbuf);
    }
    return result;
}

static void
NetDatagram_dealloc(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        net_datagram_close_locked((NetDatagramObject *)self_obj, st);
        PYSDL3_UNLOCK(st);
    }
    Py_TYPE(self_obj)->tp_free(self_obj);
}

PyDoc_STRVAR(DatagramSocket_send_doc,
             "send(data: bytes, host: str, port: int, timeout_ms: int = -1) -> None\n\n"
             "Resolve host, if needed, and send data as one UDP packet.");

static PyObject *
DatagramSocket_send(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"data", "host", "port", "timeout_ms", NULL};
    Py_buffer buf;
    const char *host;
    int port;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*si|i:send", kwlist, &buf, &host, &port,
                                     &timeout_ms)) {
        return NULL;
    }
    if (port < 0 || port > 65535) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_ValueError, "port must be in range 0..65535");
        return NULL;
    }
    if (buf.len > INT_MAX) {
        PyBuffer_Release(&buf);
        PyErr_SetString(PyExc_OverflowError, "data is too large");
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_DatagramSocket *sock = net_datagram_ptr(st, self_obj, &errmsg);
    if (sock) {
        SDL_ClearError();
        NET_Address *addr = NET_ResolveHostname(host);
        if (!addr) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else {
            NET_Status status = NET_WaitUntilResolved(addr, timeout_ms);
            if (status != NET_SUCCESS) {
                if (status == NET_WAITING) {
                    SDL_strlcpy(errbuf, "hostname resolution timed out", sizeof errbuf);
                } else {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                    if (!errbuf[0]) {
                        SDL_strlcpy(errbuf, "could not resolve hostname", sizeof errbuf);
                    }
                }
                ok = false;
            } else {
                SDL_ClearError();
                ok = NET_SendDatagram(sock, addr, (Uint16)port, buf.buf, (int)buf.len);
                if (!ok) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                }
            }
            NET_UnrefAddress(addr);
        }
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&buf);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

static PyObject *
datagram_receive_impl(PyObject *self_obj, ModuleState *st, int max_bytes, int timeout_ms)
{
    if (max_bytes <= 0 || max_bytes > 16 * 1024 * 1024) {
        PyErr_SetString(PyExc_ValueError, "max_bytes must be between 1 and 16777216");
        return NULL;
    }
    bool ok = true;
    bool timed_out = false;
    bool has_packet = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    char *data = NULL;
    int data_len = 0;
    char addr_text[128] = "";
    unsigned int port = 0;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    NET_DatagramSocket *sock = net_datagram_ptr(st, self_obj, &errmsg);
    if (sock) {
        void *sockets[1] = {sock};
        int ready = NET_WaitUntilInputAvailable(sockets, 1, timeout_ms);
        if (ready < 0) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else if (ready == 0) {
            timed_out = true;
        } else {
            NET_Datagram *dgram = NULL;
            SDL_ClearError();
            ok = NET_ReceiveDatagram(sock, &dgram);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            } else if (dgram) {
                data_len = dgram->buflen;
                if (data_len > max_bytes) {
                    data_len = max_bytes;
                }
                if (data_len > 0) {
                    data = (char *)SDL_malloc((size_t)data_len);
                    if (data) {
                        SDL_memcpy(data, dgram->buf, (size_t)data_len);
                    }
                }
                if (dgram->addr) {
                    const char *s = NET_GetAddressString(dgram->addr);
                    if (s) {
                        SDL_strlcpy(addr_text, s, sizeof addr_text);
                    }
                }
                port = dgram->port;
                NET_DestroyDatagram(dgram);
                if (data_len > 0 && !data) {
                    SDL_strlcpy(errbuf, "out of memory", sizeof errbuf);
                    ok = false;
                } else {
                    has_packet = true;
                }
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        SDL_free(data);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        SDL_free(data);
        return pysdl3_raise(st, errbuf);
    }
    if (timed_out || !has_packet) {
        SDL_free(data);
        Py_RETURN_NONE;
    }
    PyObject *bytes = PyBytes_FromStringAndSize(data ? data : "", data_len);
    SDL_free(data);
    if (!bytes) {
        return NULL;
    }
    PyObject *result = Py_BuildValue("(SsI)", bytes, addr_text, port);
    Py_DECREF(bytes);
    return result;
}

PyDoc_STRVAR(DatagramSocket_recv_doc,
             "recv(max_bytes: int = 65536, timeout_ms: int = -1) -> (bytes, str, int) | None\n\n"
             "Wait for a UDP packet. Returns (data, sender_address, sender_port) or None on "
             "timeout.");

static PyObject *
DatagramSocket_recv(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"max_bytes", "timeout_ms", NULL};
    int max_bytes = 65536;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|ii:recv", kwlist, &max_bytes, &timeout_ms)) {
        return NULL;
    }
    return datagram_receive_impl(self_obj, st, max_bytes, timeout_ms);
}

PyDoc_STRVAR(DatagramSocket_receive_doc,
             "receive(timeout_ms: int = -1, max_bytes: int = 65536) -> (bytes, str, int) | None\n\n"
             "Backward-compatible alias for recv() with (timeout_ms, max_bytes) parameter order.");

static PyObject *
DatagramSocket_receive(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"timeout_ms", "max_bytes", NULL};
    int timeout_ms = -1;
    int max_bytes = 65536;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|ii:receive", kwlist, &timeout_ms, &max_bytes)) {
        return NULL;
    }
    return datagram_receive_impl(self_obj, st, max_bytes, timeout_ms);
}

PyDoc_STRVAR(DatagramSocket_close_doc, "close() -> None\n\nDestroy the datagram socket.");

static PyObject *
DatagramSocket_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PYSDL3_LOCK(st);
    net_datagram_close_locked((NetDatagramObject *)self_obj, st);
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(DatagramSocket_enter_doc,
             "__enter__() -> DatagramSocket\n\nReturn self for use as a context manager.");

static PyObject *
DatagramSocket_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    net_datagram_ptr(st, self_obj, &errmsg);
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    DatagramSocket_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nClose the socket on context exit.");

static PyObject *
DatagramSocket_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return DatagramSocket_close(self_obj, NULL);
}

static PyMethodDef NetDatagram_methods[] = {
    {"send", (PyCFunction)(void (*)(void))DatagramSocket_send, METH_VARARGS | METH_KEYWORDS,
     DatagramSocket_send_doc},
    {"recv", (PyCFunction)(void (*)(void))DatagramSocket_recv, METH_VARARGS | METH_KEYWORDS,
     DatagramSocket_recv_doc},
    {"receive", (PyCFunction)(void (*)(void))DatagramSocket_receive, METH_VARARGS | METH_KEYWORDS,
     DatagramSocket_receive_doc},
    {"close", DatagramSocket_close, METH_NOARGS, DatagramSocket_close_doc},
    {"__enter__", DatagramSocket_enter, METH_NOARGS, DatagramSocket_enter_doc},
    {"__exit__", DatagramSocket_exit, METH_VARARGS, DatagramSocket_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyObject *
DatagramSocket_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    int port = 0;
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    NET_DatagramSocket *sock = net_datagram_ptr(st, self_obj, &errmsg);
    if (sock) {
        port = ((NetDatagramObject *)self_obj)->port;
    }
    PYSDL3_UNLOCK(st);
    if (errmsg) {
        return PyUnicode_FromString("<DatagramSocket closed>");
    }
    return PyUnicode_FromFormat("<DatagramSocket port=%d>", port);
}

static PyType_Slot NetDatagram_slots[] = {
    {Py_tp_doc,
     (void *)"DatagramSocket(port: int = 0)\n\nA UDP datagram socket. Supports the context "
             "manager protocol."},
    {Py_tp_new, NetDatagram_new},
    {Py_tp_init, DatagramSocket_init},
    {Py_tp_dealloc, NetDatagram_dealloc},
    {Py_tp_repr, DatagramSocket_repr},
    {Py_tp_methods, NetDatagram_methods},
    {0, NULL},
};

static PyType_Spec NetDatagram_spec = {
    "sdl3.net.DatagramSocket", sizeof(NetDatagramObject), 0, Py_TPFLAGS_DEFAULT, NetDatagram_slots,
};

/* ---- Module functions ------------------------------------------------ */

PyDoc_STRVAR(net_resolve_hostname_doc,
             "resolve_hostname(host: str, timeout_ms: int = -1) -> Address\n\n"
             "Resolve a hostname to an IP Address, blocking until done.");

static PyObject *
net_resolve_hostname(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"host", "timeout_ms", NULL};
    const char *host;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|i:resolve_hostname", kwlist, &host,
                                     &timeout_ms)) {
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    NET_Address *addr = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_net_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ClearError();
        addr = NET_ResolveHostname(host);
        if (!addr) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else {
            NET_Status status = NET_WaitUntilResolved(addr, timeout_ms);
            if (status == NET_WAITING) {
                /* Caller owns addr; hand it back unresolved? Release it. */
                NET_UnrefAddress(addr);
                addr = NULL;
                SDL_strlcpy(errbuf, "hostname resolution timed out", sizeof errbuf);
                ok = false;
            } else if (status != NET_SUCCESS) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                if (!errbuf[0]) {
                    SDL_strlcpy(errbuf, "could not resolve hostname", sizeof errbuf);
                }
                NET_UnrefAddress(addr);
                addr = NULL;
                ok = false;
            }
        }
    }
    PyObject *result = NULL;
    if (ok && addr) {
        result = address_wrap_locked(st, addr);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    if (!result) {
        if (addr) {
            NET_UnrefAddress(addr);
        }
        return NULL;
    }
    return result;
}

PyDoc_STRVAR(net_connect_doc, "connect(host: str, port: int, timeout_ms: int = -1) -> Stream\n\n"
                              "Resolve host and open a TCP connection, blocking until connected.");

static PyObject *
net_connect(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"host", "port", "timeout_ms", NULL};
    const char *host;
    int port;
    int timeout_ms = -1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "si|i:connect", kwlist, &host, &port,
                                     &timeout_ms)) {
        return NULL;
    }
    if (port < 0 || port > 65535) {
        PyErr_SetString(PyExc_ValueError, "port must be in range 0..65535");
        return NULL;
    }
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    NET_StreamSocket *sock = NULL;
    NET_Address *addr = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (ensure_net_init_locked(st, errbuf, sizeof errbuf) < 0) {
        ok = false;
    } else {
        SDL_ClearError();
        addr = NET_ResolveHostname(host);
        if (!addr) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            ok = false;
        } else {
            NET_Status status = NET_WaitUntilResolved(addr, timeout_ms);
            if (status != NET_SUCCESS) {
                if (status == NET_WAITING) {
                    SDL_strlcpy(errbuf, "hostname resolution timed out", sizeof errbuf);
                } else {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                    if (!errbuf[0]) {
                        SDL_strlcpy(errbuf, "could not resolve hostname", sizeof errbuf);
                    }
                }
                ok = false;
            } else {
                SDL_ClearError();
                sock = NET_CreateClient(addr, (Uint16)port, 0);
                if (!sock) {
                    pysdl3_capture_error(errbuf, sizeof errbuf);
                    ok = false;
                } else {
                    status = NET_WaitUntilConnected(sock, timeout_ms);
                    if (status != NET_SUCCESS) {
                        if (status == NET_WAITING) {
                            SDL_strlcpy(errbuf, "connection timed out", sizeof errbuf);
                        } else {
                            pysdl3_capture_error(errbuf, sizeof errbuf);
                            if (!errbuf[0]) {
                                SDL_strlcpy(errbuf, "connection failed", sizeof errbuf);
                            }
                        }
                        NET_DestroyStreamSocket(sock);
                        sock = NULL;
                        ok = false;
                    }
                }
            }
            NET_UnrefAddress(addr);
        }
    }
    PyObject *result = NULL;
    if (ok && sock) {
        result = stream_wrap_locked(st, sock);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    if (!result) {
        if (sock) {
            NET_DestroyStreamSocket(sock);
        }
        return NULL;
    }
    return result;
}

#endif /* PYSDL3_HAS_NET */

int
sdl_net_module(PyObject *m)
{
#if PYSDL3_HAS_NET
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_net_address = pysdl3_type_from_module(m, &NetAddress_spec);
    if (!st->t_net_address) {
        return -1;
    }
    st->t_net_server = pysdl3_type_from_module(m, &NetServer_spec);
    if (!st->t_net_server) {
        return -1;
    }
    st->t_net_stream = pysdl3_type_from_module(m, &NetStream_spec);
    if (!st->t_net_stream) {
        return -1;
    }
    st->t_net_datagram = pysdl3_type_from_module(m, &NetDatagram_spec);
    if (!st->t_net_datagram) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Address", st->t_net_address) < 0 ||
        PyModule_AddObjectRef(m, "Server", st->t_net_server) < 0 ||
        PyModule_AddObjectRef(m, "Stream", st->t_net_stream) < 0 ||
        PyModule_AddObjectRef(m, "DatagramSocket", st->t_net_datagram) < 0) {
        return -1;
    }
    static PyMethodDef net_methods[] = {{"resolve_hostname",
                                         (PyCFunction)(void (*)(void))net_resolve_hostname,
                                         METH_VARARGS | METH_KEYWORDS, net_resolve_hostname_doc},
                                        {"connect", (PyCFunction)(void (*)(void))net_connect,
                                         METH_VARARGS | METH_KEYWORDS, net_connect_doc},
                                        {NULL, NULL, 0, NULL}};
    if (PyModule_AddFunctions(m, net_methods) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_net_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
