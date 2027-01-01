#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_IMAGE

PyDoc_STRVAR(image_load_doc,
             "load(path: str | os.PathLike[str]) -> Surface\n\nLoad an image file into a Surface.");

static PyObject *
image_load(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"path", NULL};
    PyObject *path_bytes = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:load", kwlist, PyUnicode_FSConverter,
                                     &path_bytes)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    SurfaceObject *wrapped = pysdl3_surface_alloc(st);
    if (!wrapped) {
        Py_DECREF(path_bytes);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_ClearError();
    SDL_Surface *surface = IMG_Load(path);
    if (!surface) {
        pysdl3_capture_error(errbuf, sizeof errbuf);
    } else {
        wrapped->surface = surface;
        wrapped->gen = st->generation;
        ok = true;
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
    if (!ok) {
        Py_DECREF(wrapped);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(image_load_texture_doc,
             "load_texture(renderer: Renderer, path: str | os.PathLike[str]) -> sdl3.Texture\n\n"
             "Load an image file directly into a Texture for the given Renderer.");

static PyObject *
image_load_texture(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"renderer", "path", NULL};
    PyObject *renderer_obj;
    PyObject *path_bytes = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&:load_texture", kwlist, &renderer_obj,
                                     PyUnicode_FSConverter, &path_bytes)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    TextureObject *wrapped = pysdl3_texture_alloc(st);
    if (!wrapped) {
        Py_DECREF(path_bytes);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = pysdl3_renderer_valid(st, renderer_obj);
    if (!ren) {
        errmsg = "Renderer is destroyed";
    } else {
        SDL_ClearError();
        SDL_Texture *tex = IMG_LoadTexture(ren, path);
        if (!tex) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        } else {
            wrapped->tex = tex;
            wrapped->renderer = Py_NewRef(renderer_obj);
            wrapped->gen = st->generation;
            ok = true;
        }
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
    if (errmsg) {
        Py_DECREF(wrapped);
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    if (!ok) {
        Py_DECREF(wrapped);
        return pysdl3_raise(st, errbuf);
    }
    return (PyObject *)wrapped;
}

PyDoc_STRVAR(image_save_png_doc,
             "save_png(surface: Surface, path: str | os.PathLike[str]) -> None\n\n"
             "Save a Surface to a PNG file.");

static PyObject *
image_save_png(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"surface", "path", NULL};
    PyObject *surface_obj;
    PyObject *path_bytes = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&:save_png", kwlist, &surface_obj,
                                     PyUnicode_FSConverter, &path_bytes)) {
        return NULL;
    }
    const char *path = PyBytes_AS_STRING(path_bytes);
    bool ok = true;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    PYSDL3_LOCK(st);
    SDL_Surface *surface = pysdl3_surface_ptr(st, surface_obj, &errmsg);
    if (surface) {
        SDL_ClearError();
        ok = IMG_SavePNG(surface, path);
        if (!ok) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(path_bytes);
    if (errmsg) {
        PyErr_SetString(PyExc_TypeError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

#endif /* PYSDL3_HAS_IMAGE */

int
sdl_image_module(PyObject *m)
{
#if PYSDL3_HAS_IMAGE
    static PyMethodDef image_methods[] = {
        {"image_load", (PyCFunction)(void (*)(void))image_load, METH_VARARGS | METH_KEYWORDS,
         image_load_doc},
        {"image_load_texture", (PyCFunction)(void (*)(void))image_load_texture,
         METH_VARARGS | METH_KEYWORDS, image_load_texture_doc},
        {"image_save_png", (PyCFunction)(void (*)(void))image_save_png,
         METH_VARARGS | METH_KEYWORDS, image_save_png_doc},
        {NULL, NULL, 0, NULL}};
    if (PyModule_AddFunctions(m, image_methods) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_image_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
