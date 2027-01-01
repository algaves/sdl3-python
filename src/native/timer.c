#define PY_SSIZE_T_CLEAN
#include "common.h"

static PyObject *
timer_ticks(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return PyLong_FromUnsignedLongLong((unsigned long long)SDL_GetTicks());
}

static PyObject *
timer_ticks_ns(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return PyLong_FromUnsignedLongLong((unsigned long long)SDL_GetTicksNS());
}

static PyObject *
timer_perf_counter(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return PyLong_FromUnsignedLongLong((unsigned long long)SDL_GetPerformanceCounter());
}

static PyObject *
timer_perf_frequency(PyObject *Py_UNUSED(self), PyObject *Py_UNUSED(ignored))
{
    return PyLong_FromUnsignedLongLong((unsigned long long)SDL_GetPerformanceFrequency());
}

static PyObject *
timer_delay(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ms", NULL};
    unsigned long ms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "k:timer_delay", kwlist, &ms)) {
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS SDL_Delay((Uint32)ms);
    Py_END_ALLOW_THREADS Py_RETURN_NONE;
}

static PyObject *
timer_delay_ns(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ns", NULL};
    unsigned long long ns = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "K:timer_delay_ns", kwlist, &ns)) {
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS SDL_DelayNS((Uint64)ns);
    Py_END_ALLOW_THREADS Py_RETURN_NONE;
}

static PyObject *
timer_delay_precise(PyObject *Py_UNUSED(self), PyObject *args, PyObject *kwds)
{
    static char *kwlist[] = {"ns", NULL};
    unsigned long long ns = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "K:timer_delay_precise", kwlist, &ns)) {
        return NULL;
    }
    Py_BEGIN_ALLOW_THREADS SDL_DelayPrecise((Uint64)ns);
    Py_END_ALLOW_THREADS Py_RETURN_NONE;
}

static PyObject *
timer_now_ns(PyObject *self, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(self);
    if (!st) {
        return NULL;
    }
    SDL_Time ticks = 0;
    bool ok;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    ok = SDL_GetCurrentTime(&ticks);
    if (!ok) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    }
    PYSDL3_UNLOCK(st);
    if (!ok) {
        return pysdl3_raise(st, errbuf);
    }
    return PyLong_FromLongLong((long long)ticks);
}

static PyMethodDef timer_module_methods[] = {
    {"timer_ticks", timer_ticks, METH_NOARGS,
     "timer_ticks() -> int\n\nMilliseconds since SDL initialization."},
    {"timer_ticks_ns", timer_ticks_ns, METH_NOARGS,
     "timer_ticks_ns() -> int\n\nNanoseconds since SDL initialization."},
    {"timer_perf_counter", timer_perf_counter, METH_NOARGS,
     "timer_perf_counter() -> int\n\nCurrent value of the high-resolution counter."},
    {"timer_perf_frequency", timer_perf_frequency, METH_NOARGS,
     "timer_perf_frequency() -> int\n\nCount per second of the high-resolution counter."},
    {"timer_delay", (PyCFunction)(void (*)(void))timer_delay, METH_VARARGS | METH_KEYWORDS,
     "timer_delay(ms) -> None\n\nSleep for at least the specified milliseconds."},
    {"timer_delay_ns", (PyCFunction)(void (*)(void))timer_delay_ns, METH_VARARGS | METH_KEYWORDS,
     "timer_delay_ns(ns) -> None\n\nSleep for at least the specified nanoseconds."},
    {"timer_delay_precise", (PyCFunction)(void (*)(void))timer_delay_precise,
     METH_VARARGS | METH_KEYWORDS,
     "timer_delay_precise(ns) -> None\n\nSleep precisely for the specified nanoseconds."},
    {"timer_now_ns", timer_now_ns, METH_NOARGS,
     "timer_now_ns() -> int\n\nCurrent wall-clock time in nanoseconds since the Unix epoch."},
    {NULL, NULL, 0, NULL}};

int
sdl_timer_module(PyObject *m)
{
    return PyModule_AddFunctions(m, timer_module_methods);
}
