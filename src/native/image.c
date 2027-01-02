#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_IMAGE

#include <string.h>

/* Codecs that are off by default. A disabled one answers false to IMG_isXXX(), so
   SDL only reports "Unsupported image format"; sniff the data to say why. The
   probe is the smallest header an enabled codec recognizes. */
typedef struct {
    bool(SDLCALL *is)(SDL_IOStream *src);
    const char *probe;
    size_t probe_size;
    const char *hint;
} ImageCodec;

#define IMAGE_HINT(name)                                                                           \
    name " support is not available in this build of SDL_image (rebuild with "                     \
         "-DPYSDL3_IMAGE_" name "=ON) or its runtime library is missing"
#define IMAGE_PROBE(bytes) bytes, sizeof(bytes) - 1

#define IMAGE_CODEC_WEBP 0
#define IMAGE_CODEC_AVIF 1
#define IMAGE_CODEC_TIFF 2
#define IMAGE_CODEC_JXL  3

static const ImageCodec image_codecs[] = {
    {IMG_isWEBP, IMAGE_PROBE("RIFF\x0c\0\0\0WEBPVP8 \0\0\0\0"), IMAGE_HINT("WEBP")},
    {IMG_isAVIF,
     IMAGE_PROBE("\0\0\0\x14"
                 "ftypavif\0\0\0\0avif"),
     IMAGE_HINT("AVIF")},
    {IMG_isTIF, IMAGE_PROBE("II\x2a\0"),
     "TIFF support is not available in this build of "
     "SDL_image (rebuild with -DPYSDL3_IMAGE_TIFF=ON)"},
    {IMG_isJXL, IMAGE_PROBE("\xff\x0a"), IMAGE_HINT("JXL")},
};

/* Call with the lock held. */
static bool
image_codec_available(int codec)
{
    SDL_IOStream *io =
        SDL_IOFromConstMem(image_codecs[codec].probe, image_codecs[codec].probe_size);
    if (!io) {
        return false;
    }
    bool available = image_codecs[codec].is(io);
    SDL_CloseIO(io);
    return available;
}

/* After a failed load: replace errbuf if the data is in a format this build
   cannot read. Call with the lock held. */
static void
image_explain(const Uint8 *d, size_t n, char *errbuf, size_t errsize)
{
    int codec = -1;
    if (n >= 12 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WEBP", 4)) {
        codec = IMAGE_CODEC_WEBP;
    } else if (n >= 12 && (!memcmp(d + 4, "ftypavif", 8) || !memcmp(d + 4, "ftypavis", 8))) {
        codec = IMAGE_CODEC_AVIF;
    } else if (n >= 4 && (!memcmp(d, "II\x2a\0", 4) || !memcmp(d, "MM\0\x2a", 4))) {
        codec = IMAGE_CODEC_TIFF;
    } else if ((n >= 2 && !memcmp(d, "\xff\x0a", 2)) ||
               (n >= 12 && !memcmp(d, "\0\0\0\x0cJXL \r\n\x87\n", 12))) {
        codec = IMAGE_CODEC_JXL;
    }
    if (codec >= 0 && !image_codec_available(codec)) {
        SDL_strlcpy(errbuf, image_codecs[codec].hint, errsize);
    }
}

static void
image_explain_file(const char *path, char *errbuf, size_t errsize)
{
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (io) {
        Uint8 header[12];
        size_t n = SDL_ReadIO(io, header, sizeof header);
        SDL_CloseIO(io);
        image_explain(header, n, errbuf, errsize);
    }
}

/* SDL_image 3.4.10 also writes through a NULL or undersized pixel buffer when a
   GIF frame has no width or height. Its decoder resynchronizes inside damaged
   data, so where frames start cannot be told from the file alone: watch what it
   reads instead. A frame is a read of one ',' followed by a read of the 9-byte
   descriptor (SDL_ReadIO() passes each call on unchanged). */
typedef struct {
    SDL_IOStream *io; /* owned; closed with the wrapping stream */
    bool comma;       /* the last read returned one ',' */
    bool bad_frame;   /* an empty frame was refused; report end of file */
} GifGuard;

static Sint64 SDLCALL
image_gif_size(void *userdata)
{
    return SDL_GetIOSize(((GifGuard *)userdata)->io);
}

static Sint64 SDLCALL
image_gif_seek(void *userdata, Sint64 offset, SDL_IOWhence whence)
{
    GifGuard *guard = userdata;
    if (offset != 0 || whence != SDL_IO_SEEK_CUR) {
        guard->comma = false;
    }
    return SDL_SeekIO(guard->io, offset, whence);
}

static size_t SDLCALL
image_gif_read(void *userdata, void *ptr, size_t size, SDL_IOStatus *status)
{
    GifGuard *guard = userdata;
    const Uint8 *d = ptr;
    size_t n = guard->bad_frame ? 0 : SDL_ReadIO(guard->io, ptr, size);
    if (guard->comma && n == 9 && size == 9 && (!(d[4] | d[5]) || !(d[6] | d[7]))) {
        guard->bad_frame = true;
        n = 0;
    }
    guard->comma = n == 1 && size == 1 && d[0] == ',';
    if (n == 0) {
        *status = SDL_IO_STATUS_EOF;
    }
    return n;
}

static bool SDLCALL
image_gif_close(void *userdata)
{
    return SDL_CloseIO(((GifGuard *)userdata)->io);
}

/* Replaces errbuf if the guard stopped the decoder; the load must then be
   discarded, even if it returned earlier frames. */
static bool
image_gif_refused(const GifGuard *guard, char *errbuf, size_t errsize)
{
    if (guard->bad_frame) {
        SDL_strlcpy(errbuf, "Corrupt GIF image: frame with no width or height", errsize);
    }
    return guard->bad_frame;
}

/* SDL_image 3.4.10 recurses until the stack overflows on a GIF (or animated WEBP)
   whose header does not parse: its decoder falls back to a single-frame decoder
   that calls the same loader again. Refuse such data first. A decoder that did
   read the header publishes the loop count; the fallback does not. Leaves the
   stream position unchanged. Call with the lock held. */
static bool
image_header_ok(SDL_IOStream *io, const char *type, char *errbuf, size_t errsize)
{
    Sint64 start = SDL_TellIO(io);
    SDL_ClearError();
    IMG_AnimationDecoder *decoder = IMG_CreateAnimationDecoder_IO(io, false, type);
    bool ok = decoder && SDL_HasProperty(IMG_GetAnimationDecoderProperties(decoder),
                                         IMG_PROP_METADATA_LOOP_COUNT_NUMBER);
    if (!ok) {
        SDL_snprintf(errbuf, errsize, "Corrupt or truncated %s image: %s", type, SDL_GetError());
    }
    if (decoder) {
        IMG_CloseAnimationDecoder(decoder);
    }
    SDL_SeekIO(io, start, SDL_IO_SEEK_SET);
    return ok;
}

/* Apply both checks. Takes io and returns the stream to decode from, which is a
   guarded one for GIF, or NULL with errbuf set. guard must outlive it. */
static SDL_IOStream *
image_checked(SDL_IOStream *io, GifGuard *guard, char *errbuf, size_t errsize)
{
    bool gif = IMG_isGIF(io);
    if (!gif && !IMG_isWEBP(io)) {
        return io;
    }
    if (!image_header_ok(io, gif ? "gif" : "webp", errbuf, errsize)) {
        SDL_CloseIO(io);
        return NULL;
    }
    if (!gif) {
        return io;
    }
    SDL_IOStreamInterface iface;
    SDL_INIT_INTERFACE(&iface);
    iface.size = image_gif_size;
    iface.seek = image_gif_seek;
    iface.read = image_gif_read;
    iface.close = image_gif_close;
    guard->io = io;
    SDL_IOStream *wrapped = SDL_OpenIO(&iface, guard);
    if (!wrapped) {
        pysdl3_capture_error(errbuf, errsize);
        SDL_CloseIO(io);
    }
    return wrapped;
}

/* For path loads. False if the file is refused (errbuf set). *io is the guarded
   stream to decode a GIF from, else NULL: load the path as usual. */
static bool
image_checked_file(const char *path, GifGuard *guard, SDL_IOStream **io, char *errbuf,
                   size_t errsize)
{
    *io = NULL;
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    if (!file) {
        return true; /* the loader reports it */
    }
    bool gif = IMG_isGIF(file);
    SDL_IOStream *checked = image_checked(file, guard, errbuf, errsize);
    if (gif) {
        *io = checked;
    } else if (checked) {
        SDL_CloseIO(checked);
    }
    return checked != NULL;
}

/* Wrong argument types raise TypeError; the locked checks that follow then only
   reject closed or destroyed objects, with ValueError. */
static bool
image_check_type(PyObject *obj, PyObject *type, const char *message)
{
    if (PyObject_TypeCheck(obj, (PyTypeObject *)type)) {
        return true;
    }
    PyErr_SetString(PyExc_TypeError, message);
    return false;
}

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
    GifGuard guard = {0};
    SDL_IOStream *gif = NULL;
    PYSDL3_LOCK(st);
    if (image_checked_file(path, &guard, &gif, errbuf, sizeof errbuf)) {
        SDL_ClearError();
        SDL_Surface *surface = gif ? IMG_Load_IO(gif, true) : IMG_Load(path);
        if (image_gif_refused(&guard, errbuf, sizeof errbuf)) {
            SDL_DestroySurface(surface);
        } else if (!surface) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            image_explain_file(path, errbuf, sizeof errbuf);
        } else {
            wrapped->surface = surface;
            wrapped->gen = st->generation;
            ok = true;
        }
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
    if (!image_check_type(renderer_obj, st->t_renderer, "expected a Renderer")) {
        Py_DECREF(path_bytes);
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
    GifGuard guard = {0};
    SDL_IOStream *gif = NULL;
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = pysdl3_renderer_valid(st, renderer_obj);
    if (!ren) {
        errmsg = "Renderer is destroyed";
    } else if (image_checked_file(path, &guard, &gif, errbuf, sizeof errbuf)) {
        SDL_ClearError();
        SDL_Texture *tex = gif ? IMG_LoadTexture_IO(ren, gif, true) : IMG_LoadTexture(ren, path);
        if (image_gif_refused(&guard, errbuf, sizeof errbuf)) {
            SDL_DestroyTexture(tex);
        } else if (!tex) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            image_explain_file(path, errbuf, sizeof errbuf);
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

/* Where an in-memory load reads from: a buffer the caller exported, or the rest
   of an sdl3.IOStream copied into SDL memory. */
typedef struct {
    Py_buffer view;   /* view.obj is NULL unless a buffer was exported */
    PyObject *stream; /* borrowed sdl3.IOStream, or NULL */
    void *copy;       /* SDL_LoadFile_IO() result */
    const void *data;
    size_t size;
} ImageData;

/* Accepts obj as an IOStream (want_stream) or a bytes-like object. */
static int
image_data_init(ModuleState *st, ImageData *src, PyObject *obj, bool want_stream)
{
    memset(src, 0, sizeof *src);
    if (want_stream) {
        if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_iostream)) {
            PyErr_SetString(PyExc_TypeError, "stream must be an sdl3.IOStream");
            return -1;
        }
        src->stream = obj;
        return 0;
    }
    if (PyObject_GetBuffer(obj, &src->view, PyBUF_SIMPLE) < 0) {
        return -1;
    }
    src->data = src->view.buf;
    src->size = (size_t)src->view.len;
    return 0;
}

/* Open a read-only stream over the data; NULL with errbuf or *errmsg set. The
   caller's stream is read to its end but never closed. Call with the lock held. */
static SDL_IOStream *
image_data_open(ModuleState *st, ImageData *src, GifGuard *guard, const char **errmsg, char *errbuf,
                size_t errsize)
{
    SDL_ClearError();
    if (src->stream) {
        SDL_IOStream *stream = pysdl3_iostream_ptr(st, src->stream, errmsg);
        if (!stream) {
            return NULL;
        }
        src->copy = SDL_LoadFile_IO(stream, &src->size, false);
        if (!src->copy) {
            pysdl3_capture_error(errbuf, errsize);
            return NULL;
        }
        src->data = src->copy;
    }
    if (src->size == 0) {
        *errmsg = "image data is empty";
        return NULL;
    }
    SDL_IOStream *io = SDL_IOFromConstMem(src->data, src->size);
    if (!io) {
        pysdl3_capture_error(errbuf, errsize);
        return NULL;
    }
    return image_checked(io, guard, errbuf, errsize);
}

/* Call without the lock: releasing the buffer runs Python code. */
static void
image_data_release(ImageData *src)
{
    SDL_free(src->copy);
    if (src->view.obj) {
        PyBuffer_Release(&src->view);
    }
}

/* load_bytes() and load_io(): returns a Surface. */
static PyObject *
image_decode_surface(ModuleState *st, PyObject *obj, bool is_stream, const char *type)
{
    ImageData src;
    if (image_data_init(st, &src, obj, is_stream) < 0) {
        return NULL;
    }
    SurfaceObject *wrapped = pysdl3_surface_alloc(st);
    if (!wrapped) {
        image_data_release(&src);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    GifGuard guard = {0};
    PYSDL3_LOCK(st);
    SDL_IOStream *io = image_data_open(st, &src, &guard, &errmsg, errbuf, sizeof errbuf);
    if (io) {
        SDL_Surface *surface = IMG_LoadTyped_IO(io, true, type);
        if (image_gif_refused(&guard, errbuf, sizeof errbuf)) {
            SDL_DestroySurface(surface);
        } else if (!surface) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
            image_explain(src.data, src.size, errbuf, sizeof errbuf);
        } else {
            wrapped->surface = surface;
            wrapped->gen = st->generation;
            ok = true;
        }
    }
    PYSDL3_UNLOCK(st);
    image_data_release(&src);
    if (ok) {
        return (PyObject *)wrapped;
    }
    Py_DECREF(wrapped);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
}

static PyObject *
image_load_memory(PyObject *module, PyObject *args, PyObject *kwds, bool is_stream)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *data_kw[] = {"data", "type", NULL};
    static char *stream_kw[] = {"stream", "type", NULL};
    PyObject *obj;
    const char *type = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, is_stream ? "O|z:load_io" : "O|z:load_bytes",
                                     is_stream ? stream_kw : data_kw, &obj, &type)) {
        return NULL;
    }
    return image_decode_surface(st, obj, is_stream, type);
}

PyDoc_STRVAR(image_load_bytes_doc,
             "load_bytes(data: bytes | bytearray | memoryview, type: str | None = None) -> Surface"
             "\n\nDecode an image held in memory. The format is detected from the data; type\n"
             "(an extension such as \"tga\") is only needed for formats without a signature.");

static PyObject *
image_load_bytes(PyObject *module, PyObject *args, PyObject *kwds)
{
    return image_load_memory(module, args, kwds, false);
}

PyDoc_STRVAR(image_load_io_doc,
             "load_io(stream: sdl3.IOStream, type: str | None = None) -> Surface\n\n"
             "Decode an image read from the current position to the end of the stream.\n"
             "The stream is left open.");

static PyObject *
image_load_io(PyObject *module, PyObject *args, PyObject *kwds)
{
    return image_load_memory(module, args, kwds, true);
}

static PyObject *
image_load_texture_memory(PyObject *module, PyObject *args, PyObject *kwds, bool is_stream)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *data_kw[] = {"renderer", "data", "type", NULL};
    static char *stream_kw[] = {"renderer", "stream", "type", NULL};
    PyObject *renderer_obj;
    PyObject *obj;
    const char *type = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds,
                                     is_stream ? "OO|z:load_texture_io" : "OO|z:load_texture_bytes",
                                     is_stream ? stream_kw : data_kw, &renderer_obj, &obj, &type)) {
        return NULL;
    }
    if (!image_check_type(renderer_obj, st->t_renderer, "expected a Renderer")) {
        return NULL;
    }
    ImageData src;
    if (image_data_init(st, &src, obj, is_stream) < 0) {
        return NULL;
    }
    TextureObject *wrapped = pysdl3_texture_alloc(st);
    if (!wrapped) {
        image_data_release(&src);
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    GifGuard guard = {0};
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = pysdl3_renderer_valid(st, renderer_obj);
    if (!ren) {
        errmsg = "Renderer is destroyed";
    } else {
        SDL_IOStream *io = image_data_open(st, &src, &guard, &errmsg, errbuf, sizeof errbuf);
        if (io) {
            SDL_Texture *tex = IMG_LoadTextureTyped_IO(ren, io, true, type);
            if (image_gif_refused(&guard, errbuf, sizeof errbuf)) {
                SDL_DestroyTexture(tex);
            } else if (!tex) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                image_explain(src.data, src.size, errbuf, sizeof errbuf);
            } else {
                wrapped->tex = tex;
                wrapped->renderer = Py_NewRef(renderer_obj);
                wrapped->gen = st->generation;
                ok = true;
            }
        }
    }
    PYSDL3_UNLOCK(st);
    image_data_release(&src);
    if (ok) {
        return (PyObject *)wrapped;
    }
    Py_DECREF(wrapped);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
}

PyDoc_STRVAR(image_load_texture_bytes_doc,
             "load_texture_bytes(renderer: Renderer, data: bytes | bytearray | memoryview, "
             "type: str | None = None) -> sdl3.Texture\n\n"
             "Like load_bytes(), but create a Texture for the given Renderer.");

static PyObject *
image_load_texture_bytes(PyObject *module, PyObject *args, PyObject *kwds)
{
    return image_load_texture_memory(module, args, kwds, false);
}

PyDoc_STRVAR(image_load_texture_io_doc,
             "load_texture_io(renderer: Renderer, stream: sdl3.IOStream, "
             "type: str | None = None) -> sdl3.Texture\n\n"
             "Like load_io(), but create a Texture for the given Renderer.");

static PyObject *
image_load_texture_io(PyObject *module, PyObject *args, PyObject *kwds)
{
    return image_load_texture_memory(module, args, kwds, true);
}

/* Move the frames of anim into a new list of (Surface, delay_ms). Takes anim,
   which is private to the caller, and frees it. Call without the lock. */
static PyObject *
image_animation_list(ModuleState *st, IMG_Animation *anim, unsigned long generation)
{
    PyObject *list = PyList_New(anim->count);
    for (int i = 0; list && i < anim->count; i++) {
        SurfaceObject *frame = pysdl3_surface_alloc(st);
        PyObject *item = frame ? Py_BuildValue("(Oi)", frame, anim->delays[i]) : NULL;
        if (!item) {
            Py_XDECREF(frame);
            Py_CLEAR(list);
            break;
        }
        /* Not yet visible to other threads: no lock needed for the wrapper. */
        frame->surface = anim->frames[i];
        frame->gen = generation;
        anim->frames[i] = NULL; /* now owned by the Surface */
        Py_DECREF(frame);
        PyList_SET_ITEM(list, i, item);
    }
    PYSDL3_LOCK(st);
    IMG_FreeAnimation(anim);
    PYSDL3_UNLOCK(st);
    return list;
}

PyDoc_STRVAR(image_load_animation_doc,
             "load_animation(source: str | os.PathLike[str] | bytes | bytearray | memoryview | "
             "sdl3.IOStream) -> list[tuple[Surface, int]]\n\n"
             "Load every frame of an animated image with its delay in milliseconds. A str or\n"
             "path-like source names a file; bytes are image data, not a path. A still image\n"
             "gives a single frame.");

static PyObject *
image_load_animation(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"source", NULL};
    PyObject *source;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:load_animation", kwlist, &source)) {
        return NULL;
    }
    ImageData src;
    memset(&src, 0, sizeof src);
    PyObject *path_bytes = NULL;
    const char *path = NULL;
    bool is_stream = PyObject_TypeCheck(source, (PyTypeObject *)st->t_iostream);
    if (is_stream || PyObject_CheckBuffer(source)) {
        if (image_data_init(st, &src, source, is_stream) < 0) {
            return NULL;
        }
    } else {
        if (!PyUnicode_FSConverter(source, (void *)&path_bytes)) {
            return NULL;
        }
        path = PyBytes_AS_STRING(path_bytes);
    }
    IMG_Animation *anim = NULL;
    unsigned long generation = 0;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    const char *errmsg = NULL;
    GifGuard guard = {0};
    PYSDL3_LOCK(st);
    if (path) {
        SDL_IOStream *gif = NULL;
        if (image_checked_file(path, &guard, &gif, errbuf, sizeof errbuf)) {
            SDL_ClearError();
            anim = gif ? IMG_LoadAnimation_IO(gif, true) : IMG_LoadAnimation(path);
            if (!anim) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                image_explain_file(path, errbuf, sizeof errbuf);
            }
        }
    } else {
        SDL_IOStream *io = image_data_open(st, &src, &guard, &errmsg, errbuf, sizeof errbuf);
        if (io) {
            anim = IMG_LoadAnimation_IO(io, true);
            if (!anim) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                image_explain(src.data, src.size, errbuf, sizeof errbuf);
            }
        }
    }
    if (image_gif_refused(&guard, errbuf, sizeof errbuf)) {
        IMG_FreeAnimation(anim);
        anim = NULL;
    }
    generation = st->generation;
    PYSDL3_UNLOCK(st);
    image_data_release(&src);
    Py_XDECREF(path_bytes);
    if (anim) {
        return image_animation_list(st, anim, generation);
    }
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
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
    if (!image_check_type(surface_obj, st->t_surface, "expected a Surface")) {
        Py_DECREF(path_bytes);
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
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

/* save_jpg() and save_webp(). Takes ownership of path_bytes. */
static PyObject *
image_save_lossy(ModuleState *st, PyObject *surface_obj, PyObject *path_bytes, double quality,
                 bool webp)
{
    if (!image_check_type(surface_obj, st->t_surface, "expected a Surface")) {
        Py_DECREF(path_bytes);
        return NULL;
    }
    if (!(quality >= 0 && quality <= 100)) { /* also rejects NaN */
        Py_DECREF(path_bytes);
        PyErr_SetString(PyExc_ValueError, "quality must be between 0 and 100");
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
        if (webp && !image_codec_available(IMAGE_CODEC_WEBP)) {
            SDL_strlcpy(errbuf, image_codecs[IMAGE_CODEC_WEBP].hint, sizeof errbuf);
            ok = false;
        } else {
            ok = webp ? IMG_SaveWEBP(surface, path, (float)quality)
                      : IMG_SaveJPG(surface, path, (int)quality);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
            }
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

PyDoc_STRVAR(image_save_jpg_doc,
             "save_jpg(surface: Surface, path: str | os.PathLike[str], quality: int = 90) -> None"
             "\n\nSave a Surface to a JPEG file (no alpha). quality is 0..100; the built-in\n"
             "encoder only tells apart 0-33, 34-66 and 67-100.");

static PyObject *
image_save_jpg(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"surface", "path", "quality", NULL};
    PyObject *surface_obj;
    PyObject *path_bytes = NULL;
    int quality = 90;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&|i:save_jpg", kwlist, &surface_obj,
                                     PyUnicode_FSConverter, &path_bytes, &quality)) {
        return NULL;
    }
    return image_save_lossy(st, surface_obj, path_bytes, quality, false);
}

PyDoc_STRVAR(image_save_webp_doc,
             "save_webp(surface: Surface, path: str | os.PathLike[str], quality: float = 90.0) "
             "-> None\n\nSave a Surface to a lossy WEBP file; quality is 0..100. Needs a build "
             "with\nPYSDL3_IMAGE_WEBP=ON.");

static PyObject *
image_save_webp(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"surface", "path", "quality", NULL};
    PyObject *surface_obj;
    PyObject *path_bytes = NULL;
    double quality = 90.0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&|d:save_webp", kwlist, &surface_obj,
                                     PyUnicode_FSConverter, &path_bytes, &quality)) {
        return NULL;
    }
    return image_save_lossy(st, surface_obj, path_bytes, quality, true);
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
        {"image_load_bytes", (PyCFunction)(void (*)(void))image_load_bytes,
         METH_VARARGS | METH_KEYWORDS, image_load_bytes_doc},
        {"image_load_io", (PyCFunction)(void (*)(void))image_load_io, METH_VARARGS | METH_KEYWORDS,
         image_load_io_doc},
        {"image_load_texture_bytes", (PyCFunction)(void (*)(void))image_load_texture_bytes,
         METH_VARARGS | METH_KEYWORDS, image_load_texture_bytes_doc},
        {"image_load_texture_io", (PyCFunction)(void (*)(void))image_load_texture_io,
         METH_VARARGS | METH_KEYWORDS, image_load_texture_io_doc},
        {"image_load_animation", (PyCFunction)(void (*)(void))image_load_animation,
         METH_VARARGS | METH_KEYWORDS, image_load_animation_doc},
        {"image_save_jpg", (PyCFunction)(void (*)(void))image_save_jpg,
         METH_VARARGS | METH_KEYWORDS, image_save_jpg_doc},
        {"image_save_webp", (PyCFunction)(void (*)(void))image_save_webp,
         METH_VARARGS | METH_KEYWORDS, image_save_webp_doc},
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
