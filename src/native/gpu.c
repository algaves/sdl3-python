#define PY_SSIZE_T_CLEAN
#include "common.h"
#include <stddef.h>
#include <structmember.h>

/* Limits fixed by SDL_gpu (SDL_sysgpu.h). SDL only checks most of them in debug
   mode, through assertions, so every one is enforced here with an exception. */
#define GPU_MAX_SAMPLERS         16
#define GPU_MAX_STORAGE          8
#define GPU_MAX_UNIFORM_SLOTS    4
#define GPU_MAX_UNIFORM_SIZE     32768
#define GPU_MAX_VERTEX_BUFFERS   16
#define GPU_MAX_COLOR_TARGETS    8
#define GPU_MAX_SWAPCHAIN_IMAGES 16
#define GPU_UNSET                SDL_MAX_UINT32 /* optional size argument left as None */

typedef enum {
    GPU_SHADER,
    GPU_GRAPHICS_PIPELINE,
    GPU_COMPUTE_PIPELINE,
    GPU_BUFFER,
    GPU_TRANSFER_BUFFER,
    GPU_TEXTURE,
    GPU_SAMPLER,
    GPU_FENCE,
    GPU_COMMAND_BUFFER,
    GPU_RENDER_PASS,
    GPU_COMPUTE_PASS,
    GPU_COPY_PASS,
    GPU_KIND_COUNT
} GpuKind;

SDL_COMPILE_TIME_ASSERT(gpu_type_count, GPU_KIND_COUNT == PYSDL3_GPU_TYPE_COUNT);

static const char *const gpu_kind_names[GPU_KIND_COUNT] = {
    "Shader",         "GraphicsPipeline", "ComputePipeline", "Buffer",
    "TransferBuffer", "Texture",          "Sampler",         "Fence",
    "CommandBuffer",  "RenderPass",       "ComputePass",     "CopyPass"};

static const char *const gpu_expected_messages[GPU_KIND_COUNT] = {
    "expected a Shader",          "expected a GraphicsPipeline",
    "expected a ComputePipeline", "expected a Buffer",
    "expected a TransferBuffer",  "expected a Texture",
    "expected a Sampler",         "expected a Fence",
    "expected a CommandBuffer",   "expected a RenderPass",
    "expected a ComputePass",     "expected a CopyPass"};

static const char *const gpu_closed_messages[GPU_KIND_COUNT] = {
    "Shader is closed",          "GraphicsPipeline is closed",
    "ComputePipeline is closed", "Buffer is closed",
    "TransferBuffer is closed",  "Texture is closed",
    "Sampler is closed",         "Fence is closed",
    "CommandBuffer is closed",   "RenderPass has ended",
    "ComputePass has ended",     "CopyPass has ended"};

/* Resource classes that a shader stage binds; index of the need/bound masks. */
enum { GPU_RES_SAMPLER, GPU_RES_TEXTURE, GPU_RES_BUFFER, GPU_RES_COUNT };
enum { GPU_STAGE_VERTEX, GPU_STAGE_FRAGMENT, GPU_STAGE_COMPUTE };

/* Why a CommandBuffer no longer records. */
typedef enum { GPU_CMD_CLOSED, GPU_CMD_SUBMITTED, GPU_CMD_CANCELLED } GpuCommandEnd;

static const char *const gpu_command_end_names[] = {"closed", "submitted", "cancelled"};
static const char *const gpu_command_end_messages[] = {"CommandBuffer is closed",
                                                       "CommandBuffer was already submitted",
                                                       "CommandBuffer was cancelled"};

typedef struct GpuObject GpuObject;
typedef struct GpuPassObject GpuPassObject;

/* A Fence closed by Python whose native handle is not safe to release yet. */
typedef struct GpuRetiredFence {
    SDL_GPUFence *fence;
    struct GpuRetiredFence *next;
} GpuRetiredFence;

/* A window claimed by a device. `holder` is the recording CommandBuffer that
   acquired (or is acquiring) the window's swapchain texture. */
typedef struct GpuClaim {
    SDL_Window *window;
    GpuObject *holder;
    unsigned int count;
    struct GpuClaim *next;
} GpuClaim;

/* Lifetime rules. All fields are protected by ModuleState.lock.
 *
 *  - Every native handle created from a device belongs to a GpuObject linked in
 *    `children`. Destroying the device (close(), dealloc, quit()) releases them
 *    all first, so `ptr != NULL` implies that the device is alive.
 *  - Blocking SDL calls run without the GIL and without ModuleState.lock. They
 *    hold `blocking` for reading, taken under ModuleState.lock, and drop it
 *    BEFORE taking ModuleState.lock again. Whoever destroys something such a call
 *    may be using takes `blocking` for writing (with ModuleState.lock held),
 *    which waits for those calls to return.
 */
typedef struct GpuDeviceObject {
    PyObject_HEAD
    SDL_GPUDevice *device;
    SDL_RWLock *blocking;
    unsigned int blocking_count;
    GpuObject *children;
    GpuRetiredFence *retired;
    GpuClaim *claims;
    struct GpuDeviceObject *prev_device;
    struct GpuDeviceObject *next_device;
    bool debug;
    bool holds_video; /* owns a reference to the video subsystem */
} GpuDeviceObject;

typedef struct {
    Uint32 stage;
    Uint32 need[GPU_RES_COUNT];
} GpuShaderInfo;

typedef struct {
    Uint32 need[2][GPU_RES_COUNT];
    Uint32 vertex_slots;
} GpuGraphicsInfo;

typedef struct {
    Uint32 need[GPU_RES_COUNT];
    Uint32 write_textures;
    Uint32 write_buffers;
} GpuComputeInfo;

typedef struct {
    Uint32 usage;
    Uint32 size;
} GpuBufferInfo;

typedef struct {
    Uint32 type;
    Uint32 format;
    Uint32 usage;
    Uint32 width;
    Uint32 height;
    Uint32 layers; /* or depth, for 3D textures */
    Uint32 levels;
    Uint32 samples;
    GpuObject *owner; /* strong; the CommandBuffer of a swapchain texture, else NULL */
} GpuTextureInfo;

typedef struct {
    unsigned long thread;
    GpuCommandEnd end;
    Uint32 swapchain_images;
    GpuPassObject *pass; /* borrowed; the pass in progress */
} GpuCommandInfo;

struct GpuObject {
    PyObject_HEAD
    void *ptr;
    GpuDeviceObject *device; /* strong */
    GpuObject *prev;
    GpuObject *next;
    GpuKind kind;
    union {
        GpuShaderInfo shader;
        GpuGraphicsInfo graphics;
        GpuComputeInfo compute;
        GpuBufferInfo buffer;
        GpuTextureInfo texture;
        GpuRetiredFence *fence; /* node preallocated for retiring the handle */
        GpuCommandInfo command;
    } u;
};

struct GpuPassObject {
    PyObject_HEAD
    void *ptr;
    GpuObject *command; /* strong */
    GpuKind kind;
    Uint32 max_width;
    Uint32 max_height;
    GpuObject *pipeline; /* strong; the last one bound */
    bool has_index_buffer;
    Uint32 need[2][GPU_RES_COUNT];
    Uint32 bound[2][GPU_RES_COUNT];
    Uint32 need_vertex_slots;
    Uint32 bound_vertex_slots;
    Uint32 write_textures;
    Uint32 write_buffers;
};

/* ---- Errors and argument parsing -------------------------------------- */

/* First failure found inside the lock; raised by gpu_raise() after unlocking. */
typedef struct {
    PyObject *const *type; /* NULL while there is no error */
    const char *msg;
    char sdl[PYSDL3_ERROR_BUFFER_SIZE];
    ModuleState *st; /* set when the failure came from SDL */
} GpuError;

static bool
gpu_fail(GpuError *err, PyObject *const *type, const char *msg)
{
    if (!err->type) {
        err->st = NULL;
        err->type = type;
        err->msg = msg;
    }
    return false;
}

static bool
gpu_fail_value(GpuError *err, const char *msg)
{
    return gpu_fail(err, &PyExc_ValueError, msg);
}

static bool
gpu_fail_sdl(GpuError *err, ModuleState *st)
{
    if (!err->type) {
        pysdl3_capture_error(err->sdl, sizeof err->sdl);
        err->type = &st->SdlError;
        err->st = st;
        err->msg = err->sdl;
    }
    return false;
}

static PyObject *
gpu_raise(const GpuError *err)
{
    if (err->st) {
        return pysdl3_raise(err->st, err->msg);
    }
    PyErr_SetString(*err->type, err->msg);
    return NULL;
}

static PyObject *
gpu_none_or_raise(const GpuError *err)
{
    if (err->type) {
        return gpu_raise(err);
    }
    Py_RETURN_NONE;
}

/* "O&" converter: int in [0, 2**32) with no silent wrapping. */
static int
gpu_u32(PyObject *obj, void *out)
{
    PyObject *index = PyNumber_Index(obj);
    if (!index) {
        return 0;
    }
    unsigned long value = PyLong_AsUnsignedLong(index);
    Py_DECREF(index);
    if (value == (unsigned long)-1 && PyErr_Occurred()) {
        return 0;
    }
    if (value > SDL_MAX_UINT32) {
        PyErr_SetString(PyExc_OverflowError, "value does not fit in 32 bits");
        return 0;
    }
    *(Uint32 *)out = (Uint32)value;
    return 1;
}

/* "O&" converter: like gpu_u32, with None meaning "up to the end". */
static int
gpu_u32_or_none(PyObject *obj, void *out)
{
    if (obj == Py_None) {
        *(Uint32 *)out = GPU_UNSET;
        return 1;
    }
    if (!gpu_u32(obj, out)) {
        return 0;
    }
    if (*(Uint32 *)out == GPU_UNSET) {
        PyErr_SetString(PyExc_ValueError, "value is too large");
        return 0;
    }
    return 1;
}

static bool
gpu_check_enum(Uint32 value, Uint32 first, Uint32 last, const char *what)
{
    if (value < first || value > last) {
        PyErr_Format(PyExc_ValueError, "invalid %s: %u", what, (unsigned int)value);
        return false;
    }
    return true;
}

static bool
gpu_check_flags(Uint32 value, Uint32 known, const char *what)
{
    if (value == 0 || (value & ~known) != 0) {
        PyErr_Format(PyExc_ValueError, "invalid %s flags: %u", what, (unsigned int)value);
        return false;
    }
    return true;
}

static bool
gpu_check_max(Uint32 value, Uint32 max, const char *what)
{
    if (value > max) {
        PyErr_Format(PyExc_ValueError, "%s must be at most %u", what, (unsigned int)max);
        return false;
    }
    return true;
}

/* Snapshot a sequence argument: the tuple keeps the items alive and cannot be
   changed by other threads. */
static PyObject *
gpu_items(PyObject *seq, Uint32 max, const char *what)
{
    PyObject *items = PySequence_Tuple(seq);
    if (items && PyTuple_GET_SIZE(items) > (Py_ssize_t)max) {
        PyErr_Format(PyExc_ValueError, "at most %u %s are allowed", (unsigned int)max, what);
        Py_CLEAR(items);
    }
    return items;
}

static bool
gpu_check_tuple(PyObject *obj, const char *what)
{
    if (!PyTuple_Check(obj)) {
        PyErr_Format(PyExc_TypeError, "%s must be a tuple, not %.100s", what,
                     Py_TYPE(obj)->tp_name);
        return false;
    }
    return true;
}

static Uint32
gpu_mask(Uint32 count)
{
    return (1U << count) - 1U;
}

/* ---- Texture formats --------------------------------------------------- */

static bool
gpu_format_is_depth(Uint32 format)
{
    return format >= SDL_GPU_TEXTUREFORMAT_D16_UNORM &&
           format <= SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
}

static bool
gpu_format_is_integer(Uint32 format)
{
    return format >= SDL_GPU_TEXTUREFORMAT_R8_UINT &&
           format <= SDL_GPU_TEXTUREFORMAT_R32G32B32A32_INT;
}

static void
gpu_format_block(Uint32 format, Uint32 *width, Uint32 *height)
{
    /* The three ASTC groups list the same block sizes in the same order. */
    static const Uint8 astc[14][2] = {{4, 4},  {5, 4},   {5, 5},   {6, 5},  {6, 6},
                                      {8, 5},  {8, 6},   {8, 8},   {10, 5}, {10, 6},
                                      {10, 8}, {10, 10}, {12, 10}, {12, 12}};
    *width = 1;
    *height = 1;
    if ((format >= SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM &&
         format <= SDL_GPU_TEXTUREFORMAT_BC6H_RGB_UFLOAT) ||
        (format >= SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB &&
         format <= SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB)) {
        *width = 4;
        *height = 4;
    } else if (format >= SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM) {
        Uint32 i = (format - SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM) % SDL_arraysize(astc);
        *width = astc[i][0];
        *height = astc[i][1];
    }
}

/* ---- Lifetime (everything here runs with st->lock held) ---------------- */

static void
gpu_link(GpuObject *obj, GpuDeviceObject *dev, GpuKind kind, void *ptr)
{
    obj->kind = kind;
    obj->ptr = ptr;
    obj->device = (GpuDeviceObject *)Py_NewRef((PyObject *)dev);
    obj->prev = NULL;
    obj->next = dev->children;
    if (dev->children) {
        dev->children->prev = obj;
    }
    dev->children = obj;
}

static void
gpu_unlink(GpuObject *obj)
{
    if (obj->prev) {
        obj->prev->next = obj->next;
    } else {
        obj->device->children = obj->next;
    }
    if (obj->next) {
        obj->next->prev = obj->prev;
    }
    obj->prev = NULL;
    obj->next = NULL;
    obj->ptr = NULL;
}

/* Release closed fences once they are signalled: SDL puts a released fence back
   in its pool and resets it on reuse, which is invalid while the GPU or a
   blocked wait still uses it. */
static void
gpu_sweep_fences(GpuDeviceObject *dev)
{
    if (!dev->device || dev->blocking_count) {
        return;
    }
    GpuRetiredFence **link = &dev->retired;
    while (*link) {
        GpuRetiredFence *node = *link;
        if (SDL_QueryGPUFence(dev->device, node->fence)) {
            SDL_ReleaseGPUFence(dev->device, node->fence);
            *link = node->next;
            SDL_free(node);
        } else {
            link = &node->next;
        }
    }
}

/* Release the native handle of anything but a CommandBuffer. */
static void
gpu_release(GpuObject *obj)
{
    if (!obj->ptr) {
        return;
    }
    if (obj->kind == GPU_TEXTURE && obj->u.texture.owner) {
        obj->ptr = NULL; /* swapchain textures belong to SDL and are not linked */
        return;
    }
    SDL_GPUDevice *dev = obj->device->device;
    switch (obj->kind) {
    case GPU_SHADER:
        SDL_ReleaseGPUShader(dev, (SDL_GPUShader *)obj->ptr);
        break;
    case GPU_GRAPHICS_PIPELINE:
        SDL_ReleaseGPUGraphicsPipeline(dev, (SDL_GPUGraphicsPipeline *)obj->ptr);
        break;
    case GPU_COMPUTE_PIPELINE:
        SDL_ReleaseGPUComputePipeline(dev, (SDL_GPUComputePipeline *)obj->ptr);
        break;
    case GPU_BUFFER:
        SDL_ReleaseGPUBuffer(dev, (SDL_GPUBuffer *)obj->ptr);
        break;
    case GPU_TRANSFER_BUFFER:
        SDL_ReleaseGPUTransferBuffer(dev, (SDL_GPUTransferBuffer *)obj->ptr);
        break;
    case GPU_TEXTURE:
        SDL_ReleaseGPUTexture(dev, (SDL_GPUTexture *)obj->ptr);
        break;
    case GPU_SAMPLER:
        SDL_ReleaseGPUSampler(dev, (SDL_GPUSampler *)obj->ptr);
        break;
    case GPU_FENCE:
        obj->u.fence->fence = (SDL_GPUFence *)obj->ptr;
        obj->u.fence->next = obj->device->retired;
        obj->device->retired = obj->u.fence;
        obj->u.fence = NULL;
        break;
    default:
        break;
    }
    gpu_unlink(obj);
}

static void
gpu_command_end_pass(GpuObject *cmd)
{
    GpuPassObject *pass = cmd->u.command.pass;
    if (!pass) {
        return;
    }
    if (pass->kind == GPU_RENDER_PASS) {
        SDL_EndGPURenderPass((SDL_GPURenderPass *)pass->ptr);
    } else if (pass->kind == GPU_COMPUTE_PASS) {
        SDL_EndGPUComputePass((SDL_GPUComputePass *)pass->ptr);
    } else {
        SDL_EndGPUCopyPass((SDL_GPUCopyPass *)pass->ptr);
    }
    pass->ptr = NULL;
    cmd->u.command.pass = NULL;
}

/* SDL consumed the handle (submit or cancel, successful or not). */
static void
gpu_command_finish(GpuObject *cmd, GpuCommandEnd end)
{
    for (GpuClaim *claim = cmd->device->claims; claim; claim = claim->next) {
        if (claim->holder == cmd) {
            claim->holder = NULL;
        }
    }
    cmd->u.command.end = end;
    gpu_unlink(cmd);
}

/* Get rid of a command buffer that may still be recording. SDL forbids
   cancelling after a swapchain texture was acquired, so then it is submitted.
   `exclusive`: the caller already holds device->blocking for writing. */
static void
gpu_command_dispose(GpuObject *cmd, GpuCommandEnd end, bool exclusive)
{
    if (!cmd->ptr) {
        return;
    }
    /* A blocked swapchain acquire records on the command pool of its thread;
       only another thread can get here meanwhile. */
    bool take = !exclusive && cmd->u.command.thread != PyThread_get_thread_ident();
    SDL_RWLock *blocking = cmd->device->blocking;
    if (take) {
        SDL_LockRWLockForWriting(blocking);
    }
    gpu_command_end_pass(cmd);
    if (cmd->u.command.swapchain_images) {
        (void)SDL_SubmitGPUCommandBuffer((SDL_GPUCommandBuffer *)cmd->ptr);
        if (end == GPU_CMD_CANCELLED) {
            end = GPU_CMD_SUBMITTED;
        }
    } else {
        (void)SDL_CancelGPUCommandBuffer((SDL_GPUCommandBuffer *)cmd->ptr);
    }
    gpu_command_finish(cmd, end);
    if (take) {
        SDL_UnlockRWLock(blocking);
    }
}

static GpuClaim **
gpu_find_claim(GpuDeviceObject *dev, const SDL_Window *window)
{
    GpuClaim **link = &dev->claims;
    while (*link && (*link)->window != window) {
        link = &(*link)->next;
    }
    return link;
}

/* Undo every claim of a window. Needs device->blocking held for writing. */
static void
gpu_drop_claim(GpuDeviceObject *dev, GpuClaim **link)
{
    GpuClaim *claim = *link;
    for (; claim->count; claim->count--) {
        SDL_ReleaseWindowFromGPUDevice(dev->device, claim->window);
    }
    *link = claim->next;
    SDL_free(claim);
}

/* Destroy the SDL device. The caller must then give back its video reference. */
static void
gpu_device_destroy(ModuleState *st, GpuDeviceObject *dev)
{
    if (!dev->device) {
        return;
    }
    SDL_LockRWLockForWriting(dev->blocking);
    GpuObject *next = NULL;
    for (GpuObject *obj = dev->children; obj; obj = next) {
        next = obj->next;
        if (obj->kind == GPU_COMMAND_BUFFER) {
            gpu_command_dispose(obj, GPU_CMD_CLOSED, true);
        }
    }
    (void)SDL_WaitForGPUIdle(dev->device);
    while (dev->children) {
        gpu_release(dev->children);
    }
    while (dev->retired) {
        GpuRetiredFence *node = dev->retired;
        dev->retired = node->next;
        SDL_ReleaseGPUFence(dev->device, node->fence);
        SDL_free(node);
    }
    while (dev->claims) {
        gpu_drop_claim(dev, &dev->claims);
    }
    SDL_DestroyGPUDevice(dev->device);
    dev->device = NULL;
    if (dev->prev_device) {
        dev->prev_device->next_device = dev->next_device;
    } else {
        st->gpu_devices = dev->next_device;
    }
    if (dev->next_device) {
        dev->next_device->prev_device = dev->prev_device;
    }
    dev->prev_device = NULL;
    dev->next_device = NULL;
    SDL_UnlockRWLock(dev->blocking);
}

/* Destroy `dev`, which may be the last user of the video and event subsystems.
   Release the two references (possibly NULL) after unlocking. */
static void
gpu_device_shutdown(ModuleState *st, GpuDeviceObject *dev, PyObject *released[2])
{
    released[0] = NULL;
    released[1] = NULL;
    gpu_device_destroy(st, dev);
    if (dev->holds_video) {
        dev->holds_video = false;
        pysdl3_events_before_quit(st);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        pysdl3_events_after_quit(st, released);
    }
}

void
pysdl3_gpu_quit(ModuleState *st)
{
    while (st->gpu_devices) {
        GpuDeviceObject *dev = st->gpu_devices;
        gpu_device_destroy(st, dev);
        if (dev->holds_video) {
            dev->holds_video = false;
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }
}

void
pysdl3_gpu_window_closing(ModuleState *st, SDL_Window *window)
{
    for (GpuDeviceObject *dev = st->gpu_devices; dev; dev = dev->next_device) {
        GpuClaim **link = gpu_find_claim(dev, window);
        if (!*link) {
            continue;
        }
        SDL_LockRWLockForWriting(dev->blocking);
        if ((*link)->holder) {
            gpu_command_dispose((*link)->holder, GPU_CMD_CLOSED, true);
        }
        gpu_drop_claim(dev, link);
        SDL_UnlockRWLock(dev->blocking);
    }
}

/* Start a blocking SDL call on `dev`. The caller then unlocks st->lock and, with
   the GIL released, makes the call and unlocks dev->blocking. */
static void
gpu_blocking_begin(GpuDeviceObject *dev)
{
    dev->blocking_count++;
    SDL_LockRWLockForReading(dev->blocking);
}

/* Account for the end of a blocking call (st->lock held again). */
static void
gpu_blocking_end(GpuDeviceObject *dev)
{
    dev->blocking_count--;
    gpu_sweep_fences(dev);
}

/* ---- Handle validation (st->lock held) ---------------------------------- */

static bool
gpu_device_open(const GpuDeviceObject *dev, GpuError *err)
{
    return dev->device ? true : gpu_fail_value(err, "Device is closed");
}

static SDL_Window *
gpu_window(ModuleState *st, PyObject *obj, GpuError *err)
{
    const char *msg = NULL;
    int kind = PYSDL3_ERR_VALUE;
    SDL_Window *window = pysdl3_window_ptr(st, obj, &msg, &kind);
    if (!window) {
        gpu_fail(err, kind == PYSDL3_ERR_TYPE ? &PyExc_TypeError : &PyExc_ValueError, msg);
        return NULL;
    }
    if (((WindowObject *)obj)->gen != st->generation) {
        gpu_fail_value(err, "Window is closed");
        return NULL;
    }
    return window;
}

static GpuObject *
gpu_object(ModuleState *st, PyObject *obj, GpuKind kind, const GpuDeviceObject *dev, GpuError *err)
{
    if (!PyObject_TypeCheck(obj, (PyTypeObject *)st->t_gpu_types[kind])) {
        gpu_fail(err, &PyExc_TypeError, gpu_expected_messages[kind]);
        return NULL;
    }
    GpuObject *o = (GpuObject *)obj;
    if (!o->ptr) {
        gpu_fail_value(err, gpu_closed_messages[kind]);
        return NULL;
    }
    if (o->device != dev) {
        gpu_fail_value(err, "resource belongs to a different Device");
        return NULL;
    }
    return o;
}

static GpuObject *
gpu_buffer(ModuleState *st, PyObject *obj, const GpuObject *cmd, Uint32 usage, GpuError *err)
{
    GpuObject *buf = gpu_object(st, obj, GPU_BUFFER, cmd->device, err);
    if (buf && usage && !(buf->u.buffer.usage & usage)) {
        gpu_fail_value(err, "Buffer was not created with the usage flag this operation needs");
        return NULL;
    }
    return buf;
}

static GpuObject *
gpu_texture(ModuleState *st, PyObject *obj, const GpuObject *cmd, Uint32 usage, GpuError *err)
{
    GpuObject *tex = gpu_object(st, obj, GPU_TEXTURE, cmd->device, err);
    if (!tex) {
        return NULL;
    }
    const GpuObject *owner = tex->u.texture.owner;
    if (owner && !owner->ptr) {
        gpu_fail_value(err, "swapchain Texture is no longer valid: its CommandBuffer has ended");
        return NULL;
    }
    if (owner && owner != cmd) {
        gpu_fail_value(err, "swapchain Texture belongs to another CommandBuffer");
        return NULL;
    }
    if (usage && !(tex->u.texture.usage & usage)) {
        gpu_fail_value(err, "Texture was not created with the usage flag this operation needs");
        return NULL;
    }
    return tex;
}

static bool
gpu_texture_subresource(const GpuObject *tex, Uint32 mip, Uint32 layer, GpuError *err)
{
    const GpuTextureInfo *info = &tex->u.texture;
    if (mip >= info->levels) {
        return gpu_fail_value(err, "mip level out of range");
    }
    Uint32 layers = info->layers;
    if (info->type == SDL_GPU_TEXTURETYPE_3D) {
        layers = SDL_max(layers >> mip, 1U);
    }
    return layer < layers ? true : gpu_fail_value(err, "texture layer out of range");
}

static bool
gpu_command_thread(const GpuObject *cmd, GpuError *err)
{
    if (cmd->u.command.thread != PyThread_get_thread_ident()) {
        return gpu_fail(err, &PyExc_RuntimeError,
                        "CommandBuffer can only be used from the thread that acquired it");
    }
    return true;
}

static bool
gpu_command_recording(const GpuObject *cmd, GpuError *err)
{
    if (!cmd->ptr) {
        return gpu_fail_value(err, gpu_command_end_messages[cmd->u.command.end]);
    }
    return gpu_command_thread(cmd, err);
}

static bool
gpu_command_outside_pass(const GpuObject *cmd, GpuError *err)
{
    if (!gpu_command_recording(cmd, err)) {
        return false;
    }
    return cmd->u.command.pass ? gpu_fail_value(err, "a pass is still in progress; end it first")
                               : true;
}

/* Return the CommandBuffer of a pass in progress, or NULL. */
static GpuObject *
gpu_pass_command(const GpuPassObject *pass, GpuError *err)
{
    if (!pass->ptr) {
        gpu_fail_value(err, gpu_closed_messages[pass->kind]);
        return NULL;
    }
    return gpu_command_thread(pass->command, err) ? pass->command : NULL;
}

/* ---- Objects shared by every device resource ---------------------------- */

static GpuObject *
gpu_alloc(ModuleState *st, GpuKind kind)
{
    PyTypeObject *type = (PyTypeObject *)st->t_gpu_types[kind];
    GpuObject *obj = (GpuObject *)type->tp_alloc(type, 0);
    if (obj) {
        obj->kind = kind;
    }
    return obj;
}

static PyObject *
gpu_no_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    PyErr_Format(PyExc_TypeError, "cannot create '%.100s' instances directly", type->tp_name);
    return NULL;
}

static void
GpuObject_dealloc(PyObject *self_obj)
{
    GpuObject *self = (GpuObject *)self_obj;
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        /* The Device may be tearing this object down in another thread, so even
           `ptr` is only read under the lock. */
        PYSDL3_LOCK(st);
        if (self->kind == GPU_COMMAND_BUFFER) {
            gpu_command_dispose(self, GPU_CMD_CLOSED, false);
        } else {
            gpu_release(self);
        }
        if (self->device) {
            gpu_sweep_fences(self->device);
        }
        PYSDL3_UNLOCK(st);
    }
    if (self->kind == GPU_FENCE) {
        SDL_free(self->u.fence);
    } else if (self->kind == GPU_TEXTURE) {
        Py_XDECREF((PyObject *)self->u.texture.owner);
    }
    Py_XDECREF((PyObject *)self->device);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

PyDoc_STRVAR(GpuObject_close_doc, "close() -> None\n\nRelease the object. SDL frees it once the "
                                  "GPU no longer uses it. Closing twice is allowed.");

static PyObject *
GpuObject_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    PYSDL3_LOCK(st);
    if (self->ptr) {
        gpu_release(self);
        gpu_sweep_fences(self->device);
    }
    PYSDL3_UNLOCK(st);
    Py_RETURN_NONE;
}

static bool
gpu_is_open(const GpuObject *obj)
{
    if (obj->kind == GPU_TEXTURE && obj->u.texture.owner && !obj->u.texture.owner->ptr) {
        return false;
    }
    return obj->ptr != NULL;
}

PyDoc_STRVAR(Gpu_enter_doc, "__enter__()\n\nReturn self for use as a context manager.");

static PyObject *
GpuObject_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    PYSDL3_LOCK(st);
    bool open = gpu_is_open(self);
    PYSDL3_UNLOCK(st);
    if (!open) {
        PyErr_SetString(PyExc_ValueError, gpu_closed_messages[self->kind]);
        return NULL;
    }
    return Py_NewRef(self_obj);
}

PyDoc_STRVAR(Gpu_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\nRelease the object.");

static PyObject *
GpuObject_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return GpuObject_close(self_obj, NULL);
}

static PyObject *
GpuObject_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    PYSDL3_LOCK(st);
    bool open = gpu_is_open(self);
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromFormat("<%s %s>", gpu_kind_names[self->kind], open ? "open" : "closed");
}

static PyMethodDef GpuObject_methods[] = {
    {"close", GpuObject_close, METH_NOARGS, GpuObject_close_doc},
    {"__enter__", GpuObject_enter, METH_NOARGS, Gpu_enter_doc},
    {"__exit__", GpuObject_exit, METH_VARARGS, Gpu_exit_doc},
    {NULL, NULL, 0, NULL}};

/* Creation info never changes, so it is readable without the lock. */
#define GPU_BUFFER_FIELD(name)  (offsetof(GpuObject, u) + offsetof(GpuBufferInfo, name))
#define GPU_TEXTURE_FIELD(name) (offsetof(GpuObject, u) + offsetof(GpuTextureInfo, name))

static PyMemberDef Buffer_members[] = {
    {"size", T_UINT, GPU_BUFFER_FIELD(size), READONLY, "Size in bytes (read-only)."},
    {"usage", T_UINT, GPU_BUFFER_FIELD(usage), READONLY, "Usage given at creation (read-only)."},
    {NULL, 0, 0, 0, NULL}};

static PyMemberDef Texture_members[] = {
    {"type", T_UINT, GPU_TEXTURE_FIELD(type), READONLY, "GPU_TEXTURETYPE_* value (read-only)."},
    {"format", T_UINT, GPU_TEXTURE_FIELD(format), READONLY,
     "GPU_TEXTUREFORMAT_* value (read-only)."},
    {"usage", T_UINT, GPU_TEXTURE_FIELD(usage), READONLY, "GPU_TEXTUREUSAGE_* flags (read-only)."},
    {"width", T_UINT, GPU_TEXTURE_FIELD(width), READONLY, "Width in pixels (read-only)."},
    {"height", T_UINT, GPU_TEXTURE_FIELD(height), READONLY, "Height in pixels (read-only)."},
    {"layer_count_or_depth", T_UINT, GPU_TEXTURE_FIELD(layers), READONLY,
     "Number of layers, or depth of a 3D texture (read-only)."},
    {"num_levels", T_UINT, GPU_TEXTURE_FIELD(levels), READONLY,
     "Number of mip levels (read-only)."},
    {"sample_count", T_UINT, GPU_TEXTURE_FIELD(samples), READONLY,
     "GPU_SAMPLECOUNT_* value (read-only)."},
    {NULL, 0, 0, 0, NULL}};

/* ---- TransferBuffer data ------------------------------------------------ */

PyDoc_STRVAR(TransferBuffer_write_doc,
             "write(data: bytes, offset: int = 0, cycle: bool = False) -> None\n\n"
             "Copy data into an upload buffer. With cycle=True, data still used by submitted\n"
             "command buffers is kept and SDL switches to other memory.");

static PyObject *
TransferBuffer_write(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"data", "offset", "cycle", NULL};
    Py_buffer data;
    Uint32 offset = 0;
    int cycle = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*|O&p:write", kwlist, &data, gpu_u32, &offset,
                                     &cycle)) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    if (self->u.buffer.usage != SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD) {
        gpu_fail_value(&err, "only upload TransferBuffers can be written");
    } else if (offset > self->u.buffer.size ||
               (size_t)data.len > (size_t)(self->u.buffer.size - offset)) {
        gpu_fail_value(&err, "data does not fit in the TransferBuffer");
    } else {
        PYSDL3_LOCK(st);
        SDL_ClearError();
        if (!self->ptr) {
            gpu_fail_value(&err, gpu_closed_messages[GPU_TRANSFER_BUFFER]);
        } else {
            SDL_GPUDevice *dev = self->device->device;
            SDL_GPUTransferBuffer *buf = (SDL_GPUTransferBuffer *)self->ptr;
            void *mapped = SDL_MapGPUTransferBuffer(dev, buf, cycle != 0);
            if (!mapped) {
                gpu_fail_sdl(&err, st);
            } else {
                SDL_memcpy((Uint8 *)mapped + offset, data.buf, (size_t)data.len);
                SDL_UnmapGPUTransferBuffer(dev, buf);
            }
        }
        PYSDL3_UNLOCK(st);
    }
    PyBuffer_Release(&data);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(TransferBuffer_read_doc,
             "read(offset: int = 0, size: int | None = None) -> bytes\n\n"
             "Copy data out of a download buffer. Downloads are complete only after the fence of\n"
             "their command buffer is signalled.");

static PyObject *
TransferBuffer_read(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"offset", "size", NULL};
    Uint32 offset = 0;
    Uint32 size = GPU_UNSET;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|O&O&:read", kwlist, gpu_u32, &offset,
                                     gpu_u32_or_none, &size)) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    if (self->u.buffer.usage != SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD) {
        PyErr_SetString(PyExc_ValueError, "only download TransferBuffers can be read");
        return NULL;
    }
    Uint32 available = offset <= self->u.buffer.size ? self->u.buffer.size - offset : 0;
    if (size == GPU_UNSET && offset <= self->u.buffer.size) {
        size = available;
    }
    if (size > available) {
        PyErr_SetString(PyExc_ValueError, "range is outside the TransferBuffer");
        return NULL;
    }
    PyObject *result = PyBytes_FromStringAndSize(NULL, (Py_ssize_t)size);
    if (!result) {
        return NULL;
    }
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (!self->ptr) {
        gpu_fail_value(&err, gpu_closed_messages[GPU_TRANSFER_BUFFER]);
    } else {
        SDL_GPUDevice *dev = self->device->device;
        SDL_GPUTransferBuffer *buf = (SDL_GPUTransferBuffer *)self->ptr;
        const void *mapped = SDL_MapGPUTransferBuffer(dev, buf, false);
        if (!mapped) {
            gpu_fail_sdl(&err, st);
        } else {
            SDL_memcpy(PyBytes_AS_STRING(result), (const Uint8 *)mapped + offset, size);
            SDL_UnmapGPUTransferBuffer(dev, buf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (err.type) {
        Py_DECREF(result);
        return gpu_raise(&err);
    }
    return result;
}

static PyMethodDef TransferBuffer_methods[] = {
    {"write", (PyCFunction)(void (*)(void))TransferBuffer_write, METH_VARARGS | METH_KEYWORDS,
     TransferBuffer_write_doc},
    {"read", (PyCFunction)(void (*)(void))TransferBuffer_read, METH_VARARGS | METH_KEYWORDS,
     TransferBuffer_read_doc},
    {"close", GpuObject_close, METH_NOARGS, GpuObject_close_doc},
    {"__enter__", GpuObject_enter, METH_NOARGS, Gpu_enter_doc},
    {"__exit__", GpuObject_exit, METH_VARARGS, Gpu_exit_doc},
    {NULL, NULL, 0, NULL}};

/* ---- Device -------------------------------------------------------------- */

static PyObject *
Device_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

/* Wait for the GPU without blocking other threads, then destroy everything. */
static void
gpu_device_close(ModuleState *st, GpuDeviceObject *self)
{
    PYSDL3_LOCK(st);
    SDL_GPUDevice *dev = self->device;
    if (dev) {
        gpu_blocking_begin(self);
    }
    PYSDL3_UNLOCK(st);
    if (!dev) {
        return;
    }
    Py_BEGIN_ALLOW_THREADS;
    (void)SDL_WaitForGPUIdle(dev);
    SDL_UnlockRWLock(self->blocking);
    Py_END_ALLOW_THREADS;
    PYSDL3_LOCK(st);
    gpu_blocking_end(self);
    PyObject *released[2];
    gpu_device_shutdown(st, self, released);
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
}

static int
Device_init(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return -1;
    }
    static char *kwlist[] = {"shader_formats", "debug", "name", NULL};
    unsigned long long formats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC |
                                 SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL |
                                 SDL_GPU_SHADERFORMAT_METALLIB;
    int debug = 0;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|Kpz:Device", kwlist, &formats, &debug, &name)) {
        return -1;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    gpu_device_close(st, self);
    GpuError err;
    err.type = NULL;
    PyObject *released[2];
    PYSDL3_LOCK(st);
    gpu_device_shutdown(st, self, released); /* another thread may have initialized it again */
    SDL_ClearError();
    if (!self->blocking) {
        self->blocking = SDL_CreateRWLock();
    }
    if (self->blocking) {
        self->device = SDL_CreateGPUDevice((SDL_GPUShaderFormat)formats, debug != 0, name);
    }
    if (!self->device) {
        gpu_fail_sdl(&err, st);
    } else {
        self->debug = debug != 0;
        /* The device uses the Vulkan library and windows of the video subsystem,
           so quit_subsystem() must not shut it down yet. */
        self->holds_video = SDL_WasInit(SDL_INIT_VIDEO) && SDL_InitSubSystem(SDL_INIT_VIDEO);
        self->next_device = st->gpu_devices;
        if (self->next_device) {
            self->next_device->prev_device = self;
        }
        st->gpu_devices = self;
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF(released[0]);
    Py_XDECREF(released[1]);
    if (err.type) {
        gpu_raise(&err);
        return -1;
    }
    return 0;
}

static void
Device_dealloc(PyObject *self_obj)
{
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PyObject *released[2];
        PYSDL3_LOCK(st);
        gpu_device_shutdown(st, self, released);
        PYSDL3_UNLOCK(st);
        Py_XDECREF(released[0]);
        Py_XDECREF(released[1]);
    }
    SDL_DestroyRWLock(self->blocking);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

PyDoc_STRVAR(Device_driver_doc, "Name of the active GPU backend driver (read-only).");

/* Copy the driver name; false when the device is closed. */
static bool
gpu_driver_name(ModuleState *st, GpuDeviceObject *self, char *name, size_t size)
{
    PYSDL3_LOCK(st);
    bool open = self->device != NULL;
    if (open) {
        const char *s = SDL_GetGPUDeviceDriver(self->device);
        SDL_strlcpy(name, s ? s : "", size);
    }
    PYSDL3_UNLOCK(st);
    return open;
}

static PyObject *
Device_get_driver(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[64] = "";
    if (!gpu_driver_name(st, (GpuDeviceObject *)self_obj, name, sizeof name)) {
        PyErr_SetString(PyExc_ValueError, "Device is closed");
        return NULL;
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(Device_shader_formats_doc,
             "GPU_SHADERFORMAT_* flags that this device accepts (read-only).");

static PyObject *
Device_get_shader_formats(PyObject *self_obj, void *Py_UNUSED(closure))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    unsigned long formats = 0;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        formats = SDL_GetGPUShaderFormats(self->device);
    }
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : PyLong_FromUnsignedLong(formats);
}

PyDoc_STRVAR(Device_claim_window_doc,
             "claim_window(window: Window) -> None\n\nAssign a Window to this GPU device for "
             "presenting. Closing the window releases it.");

static PyObject *
Device_claim_window(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:claim_window", kwlist, &window_obj)) {
        return NULL;
    }
    GpuClaim *spare = (GpuClaim *)SDL_calloc(1, sizeof(GpuClaim));
    if (!spare) {
        return PyErr_NoMemory();
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    SDL_Window *window = gpu_device_open(self, &err) ? gpu_window(st, window_obj, &err) : NULL;
    if (window) {
        SDL_ClearError();
        if (!SDL_ClaimWindowForGPUDevice(self->device, window)) {
            gpu_fail_sdl(&err, st);
        } else {
            GpuClaim *claim = *gpu_find_claim(self, window);
            if (!claim) {
                claim = spare;
                spare = NULL;
                claim->window = window;
                claim->next = self->claims;
                self->claims = claim;
            }
            claim->count++;
        }
    }
    PYSDL3_UNLOCK(st);
    SDL_free(spare);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(Device_release_window_doc,
             "release_window(window: Window) -> None\n\nRelease a previously claimed Window. "
             "Raises ValueError while its swapchain texture is acquired by a CommandBuffer.");

static PyObject *
Device_release_window(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:release_window", kwlist, &window_obj)) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    SDL_Window *window = gpu_device_open(self, &err) ? gpu_window(st, window_obj, &err) : NULL;
    GpuClaim **link = window ? gpu_find_claim(self, window) : NULL;
    if (link && *link) {
        if ((*link)->holder) {
            gpu_fail_value(&err, "the window's swapchain texture is acquired; submit its "
                                 "CommandBuffer first");
        } else {
            SDL_LockRWLockForWriting(self->blocking);
            if ((*link)->count > 1) {
                (*link)->count--;
                SDL_ReleaseWindowFromGPUDevice(self->device, window);
            } else {
                gpu_drop_claim(self, link);
            }
            SDL_UnlockRWLock(self->blocking);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(Device_swapchain_format_doc,
             "swapchain_format(window: Window) -> int\n\n"
             "Return the GPU_TEXTUREFORMAT_* value used by the window's swapchain.");

static PyObject *
Device_swapchain_format(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:swapchain_format", kwlist, &window_obj)) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    long format = 0;
    PYSDL3_LOCK(st);
    SDL_Window *window = gpu_device_open(self, &err) ? gpu_window(st, window_obj, &err) : NULL;
    if (window) {
        format = (long)SDL_GetGPUSwapchainTextureFormat(self->device, window);
    }
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : PyLong_FromLong(format);
}

PyDoc_STRVAR(Device_supports_texture_format_doc,
             "supports_texture_format(format: int, type: int, usage: int) -> bool\n\n"
             "Return True if textures of this format, type and usage can be created.");

static PyObject *
Device_supports_texture_format(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"format", "type", "usage", NULL};
    Uint32 format;
    Uint32 type;
    Uint32 usage;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O&O&:supports_texture_format", kwlist, gpu_u32,
                                     &format, gpu_u32, &type, gpu_u32, &usage) ||
        !gpu_check_enum(format, 1, SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT, "texture format") ||
        !gpu_check_enum(type, 0, SDL_GPU_TEXTURETYPE_CUBE_ARRAY, "texture type") ||
        !gpu_check_flags(usage, gpu_mask(7), "texture usage")) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    bool supported = false;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        supported = SDL_GPUTextureSupportsFormat(self->device, (SDL_GPUTextureFormat)format,
                                                 (SDL_GPUTextureType)type, usage);
    }
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : PyBool_FromLong(supported);
}

/* Finish a create_*() call: adopt `ptr` or keep SDL's error. st->lock held. */
static void
gpu_adopt(ModuleState *st, GpuDeviceObject *dev, GpuObject *obj, void *ptr, GpuError *err)
{
    if (ptr) {
        gpu_link(obj, dev, obj->kind, ptr);
    } else {
        gpu_fail_sdl(err, st);
    }
}

static PyObject *
gpu_created(GpuObject *obj, const GpuError *err)
{
    if (err->type) {
        Py_DECREF((PyObject *)obj);
        return gpu_raise(err);
    }
    return (PyObject *)obj;
}

static bool
gpu_check_shader_format(const GpuDeviceObject *dev, Uint32 format, GpuError *err)
{
    return (format & SDL_GetGPUShaderFormats(dev->device))
               ? true
               : gpu_fail_value(err, "shader format is not supported by this Device");
}

PyDoc_STRVAR(Device_create_shader_doc,
             "create_shader(code: bytes, format: int, stage: int, entrypoint: str = \"main\", "
             "num_samplers: int = 0, num_storage_textures: int = 0, "
             "num_storage_buffers: int = 0, num_uniform_buffers: int = 0) -> Shader\n\n"
             "Create a GPU shader object from compiled shader bytecode.");

static PyObject *
Device_create_shader(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"code",
                             "format",
                             "stage",
                             "entrypoint",
                             "num_samplers",
                             "num_storage_textures",
                             "num_storage_buffers",
                             "num_uniform_buffers",
                             NULL};
    Py_buffer code;
    Uint32 format;
    Uint32 stage;
    const char *entrypoint = "main";
    Uint32 samplers = 0;
    Uint32 textures = 0;
    Uint32 buffers = 0;
    Uint32 uniforms = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "y*O&O&|sO&O&O&O&:create_shader", kwlist, &code,
                                     gpu_u32, &format, gpu_u32, &stage, &entrypoint, gpu_u32,
                                     &samplers, gpu_u32, &textures, gpu_u32, &buffers, gpu_u32,
                                     &uniforms)) {
        return NULL;
    }
    GpuObject *obj = NULL;
    if (gpu_check_enum(stage, 0, SDL_GPU_SHADERSTAGE_FRAGMENT, "shader stage") &&
        gpu_check_max(samplers, GPU_MAX_SAMPLERS, "num_samplers") &&
        gpu_check_max(textures, GPU_MAX_STORAGE, "num_storage_textures") &&
        gpu_check_max(buffers, GPU_MAX_STORAGE, "num_storage_buffers") &&
        gpu_check_max(uniforms, GPU_MAX_UNIFORM_SLOTS, "num_uniform_buffers")) {
        obj = gpu_alloc(st, GPU_SHADER);
    }
    if (!obj) {
        PyBuffer_Release(&code);
        return NULL;
    }
    obj->u.shader.stage = stage;
    obj->u.shader.need[GPU_RES_SAMPLER] = gpu_mask(samplers);
    obj->u.shader.need[GPU_RES_TEXTURE] = gpu_mask(textures);
    obj->u.shader.need[GPU_RES_BUFFER] = gpu_mask(buffers);
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err) && gpu_check_shader_format(self, format, &err)) {
        SDL_GPUShaderCreateInfo info;
        SDL_zero(info);
        info.code_size = (size_t)code.len;
        info.code = (const Uint8 *)code.buf;
        info.entrypoint = entrypoint;
        info.format = format;
        info.stage = (SDL_GPUShaderStage)stage;
        info.num_samplers = samplers;
        info.num_storage_textures = textures;
        info.num_storage_buffers = buffers;
        info.num_uniform_buffers = uniforms;
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_CreateGPUShader(self->device, &info), &err);
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&code);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(
    Device_create_compute_pipeline_doc,
    "create_compute_pipeline(code: bytes, format: int, entrypoint: str = \"main\", *, "
    "num_samplers: int = 0, num_readonly_storage_textures: int = 0, "
    "num_readonly_storage_buffers: int = 0, "
    "num_readwrite_storage_textures: int = 0, "
    "num_readwrite_storage_buffers: int = 0, "
    "num_uniform_buffers: int = 0, threadcount_x: int = 1, "
    "threadcount_y: int = 1, threadcount_z: int = 1) -> ComputePipeline\n\n"
    "Create a compute pipeline from compiled shader bytecode. The counts and thread counts\n"
    "must match the shader.");

static PyObject *
Device_create_compute_pipeline(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"code",
                             "format",
                             "entrypoint",
                             "num_samplers",
                             "num_readonly_storage_textures",
                             "num_readonly_storage_buffers",
                             "num_readwrite_storage_textures",
                             "num_readwrite_storage_buffers",
                             "num_uniform_buffers",
                             "threadcount_x",
                             "threadcount_y",
                             "threadcount_z",
                             NULL};
    Py_buffer code;
    SDL_GPUComputePipelineCreateInfo info;
    SDL_zero(info);
    info.entrypoint = "main";
    info.threadcount_x = 1;
    info.threadcount_y = 1;
    info.threadcount_z = 1;
    if (!PyArg_ParseTupleAndKeywords(
            args, kwds, "y*O&|s$O&O&O&O&O&O&O&O&O&:create_compute_pipeline", kwlist, &code, gpu_u32,
            &info.format, &info.entrypoint, gpu_u32, &info.num_samplers, gpu_u32,
            &info.num_readonly_storage_textures, gpu_u32, &info.num_readonly_storage_buffers,
            gpu_u32, &info.num_readwrite_storage_textures, gpu_u32,
            &info.num_readwrite_storage_buffers, gpu_u32, &info.num_uniform_buffers, gpu_u32,
            &info.threadcount_x, gpu_u32, &info.threadcount_y, gpu_u32, &info.threadcount_z)) {
        return NULL;
    }
    GpuObject *obj = NULL;
    if (!info.threadcount_x || !info.threadcount_y || !info.threadcount_z) {
        PyErr_SetString(PyExc_ValueError, "thread counts must be at least 1");
    } else if (gpu_check_max(info.num_samplers, GPU_MAX_SAMPLERS, "num_samplers") &&
               gpu_check_max(info.num_readonly_storage_textures, GPU_MAX_STORAGE,
                             "num_readonly_storage_textures") &&
               gpu_check_max(info.num_readonly_storage_buffers, GPU_MAX_STORAGE,
                             "num_readonly_storage_buffers") &&
               gpu_check_max(info.num_readwrite_storage_textures, GPU_MAX_STORAGE,
                             "num_readwrite_storage_textures") &&
               gpu_check_max(info.num_readwrite_storage_buffers, GPU_MAX_STORAGE,
                             "num_readwrite_storage_buffers") &&
               gpu_check_max(info.num_uniform_buffers, GPU_MAX_UNIFORM_SLOTS,
                             "num_uniform_buffers")) {
        obj = gpu_alloc(st, GPU_COMPUTE_PIPELINE);
    }
    if (!obj) {
        PyBuffer_Release(&code);
        return NULL;
    }
    obj->u.compute.need[GPU_RES_SAMPLER] = gpu_mask(info.num_samplers);
    obj->u.compute.need[GPU_RES_TEXTURE] = gpu_mask(info.num_readonly_storage_textures);
    obj->u.compute.need[GPU_RES_BUFFER] = gpu_mask(info.num_readonly_storage_buffers);
    obj->u.compute.write_textures = info.num_readwrite_storage_textures;
    obj->u.compute.write_buffers = info.num_readwrite_storage_buffers;
    info.code = (const Uint8 *)code.buf;
    info.code_size = (size_t)code.len;
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err) && gpu_check_shader_format(self, info.format, &err)) {
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_CreateGPUComputePipeline(self->device, &info), &err);
    }
    PYSDL3_UNLOCK(st);
    PyBuffer_Release(&code);
    return gpu_created(obj, &err);
}

/* Storage for everything a graphics pipeline description points to. */
typedef struct {
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_GPUColorTargetDescription targets[GPU_MAX_COLOR_TARGETS];
    SDL_GPUVertexBufferDescription buffers[GPU_MAX_VERTEX_BUFFERS];
    SDL_GPUVertexAttribute attributes[GPU_MAX_VERTEX_BUFFERS];
    Uint32 vertex_slots;
} GpuPipelineDesc;

static bool
gpu_parse_blend(PyObject *obj, SDL_GPUColorTargetBlendState *out)
{
    Uint32 v[6];
    Uint32 mask = gpu_mask(4);
    int enable = 1;
    int enable_mask = 0;
    if (!gpu_check_tuple(obj, "blend_state") ||
        !PyArg_ParseTuple(obj, "O&O&O&O&O&O&|O&pp:ColorTargetBlendState", gpu_u32, &v[0], gpu_u32,
                          &v[1], gpu_u32, &v[2], gpu_u32, &v[3], gpu_u32, &v[4], gpu_u32, &v[5],
                          gpu_u32, &mask, &enable, &enable_mask)) {
        return false;
    }
    const Uint32 factor = SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    if (!gpu_check_enum(v[0], 1, factor, "blend factor") ||
        !gpu_check_enum(v[1], 1, factor, "blend factor") ||
        !gpu_check_enum(v[2], 1, SDL_GPU_BLENDOP_MAX, "blend op") ||
        !gpu_check_enum(v[3], 1, factor, "blend factor") ||
        !gpu_check_enum(v[4], 1, factor, "blend factor") ||
        !gpu_check_enum(v[5], 1, SDL_GPU_BLENDOP_MAX, "blend op") ||
        !gpu_check_max(mask, gpu_mask(4), "color_write_mask")) {
        return false;
    }
    out->src_color_blendfactor = (SDL_GPUBlendFactor)v[0];
    out->dst_color_blendfactor = (SDL_GPUBlendFactor)v[1];
    out->color_blend_op = (SDL_GPUBlendOp)v[2];
    out->src_alpha_blendfactor = (SDL_GPUBlendFactor)v[3];
    out->dst_alpha_blendfactor = (SDL_GPUBlendFactor)v[4];
    out->alpha_blend_op = (SDL_GPUBlendOp)v[5];
    out->color_write_mask = (SDL_GPUColorComponentFlags)mask;
    out->enable_blend = enable != 0;
    out->enable_color_write_mask = enable_mask != 0;
    return true;
}

static bool
gpu_parse_color_targets(PyObject *seq, GpuPipelineDesc *desc)
{
    PyObject *items = gpu_items(seq, GPU_MAX_COLOR_TARGETS, "color targets");
    if (!items) {
        return false;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    bool ok = true;
    for (Uint32 i = 0; ok && i < count; i++) {
        PyObject *item = PyTuple_GET_ITEM(items, i);
        PyObject *blend = Py_None;
        Uint32 format = 0;
        ok = gpu_check_tuple(item, "color target") &&
             PyArg_ParseTuple(item, "O&|O:ColorTargetDescription", gpu_u32, &format, &blend) &&
             gpu_check_enum(format, 1, SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT, "texture format") &&
             (blend == Py_None || gpu_parse_blend(blend, &desc->targets[i].blend_state));
        desc->targets[i].format = (SDL_GPUTextureFormat)format;
    }
    Py_DECREF(items);
    desc->info.target_info.color_target_descriptions = desc->targets;
    desc->info.target_info.num_color_targets = count;
    return ok;
}

static bool
gpu_parse_vertex_buffers(PyObject *seq, GpuPipelineDesc *desc)
{
    PyObject *items = gpu_items(seq, GPU_MAX_VERTEX_BUFFERS, "vertex buffers");
    if (!items) {
        return false;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    bool ok = true;
    for (Uint32 i = 0; ok && i < count; i++) {
        PyObject *item = PyTuple_GET_ITEM(items, i);
        Uint32 slot = 0;
        Uint32 pitch = 0;
        Uint32 rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        ok = gpu_check_tuple(item, "vertex buffer") &&
             PyArg_ParseTuple(item, "O&O&|O&:VertexBufferDescription", gpu_u32, &slot, gpu_u32,
                              &pitch, gpu_u32, &rate) &&
             gpu_check_max(slot, GPU_MAX_VERTEX_BUFFERS - 1, "vertex buffer slot") &&
             gpu_check_enum(rate, 0, SDL_GPU_VERTEXINPUTRATE_INSTANCE, "vertex input rate");
        if (ok && (desc->vertex_slots & (1U << slot))) {
            PyErr_SetString(PyExc_ValueError, "vertex buffer slots must be unique");
            ok = false;
        }
        if (ok) {
            desc->vertex_slots |= 1U << slot;
            desc->buffers[i].slot = slot;
            desc->buffers[i].pitch = pitch;
            desc->buffers[i].input_rate = (SDL_GPUVertexInputRate)rate;
        }
    }
    Py_DECREF(items);
    desc->info.vertex_input_state.vertex_buffer_descriptions = desc->buffers;
    desc->info.vertex_input_state.num_vertex_buffers = count;
    return ok;
}

static bool
gpu_parse_vertex_attributes(PyObject *seq, GpuPipelineDesc *desc)
{
    PyObject *items = gpu_items(seq, GPU_MAX_VERTEX_BUFFERS, "vertex attributes");
    if (!items) {
        return false;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    bool ok = true;
    for (Uint32 i = 0; ok && i < count; i++) {
        PyObject *item = PyTuple_GET_ITEM(items, i);
        SDL_GPUVertexAttribute *attr = &desc->attributes[i];
        Uint32 format = 0;
        ok = gpu_check_tuple(item, "vertex attribute") &&
             PyArg_ParseTuple(item, "O&O&O&|O&:VertexAttribute", gpu_u32, &attr->location, gpu_u32,
                              &attr->buffer_slot, gpu_u32, &format, gpu_u32, &attr->offset) &&
             gpu_check_enum(format, 1, SDL_GPU_VERTEXELEMENTFORMAT_HALF4, "vertex element format");
        attr->format = (SDL_GPUVertexElementFormat)format;
        if (ok && (attr->buffer_slot >= GPU_MAX_VERTEX_BUFFERS ||
                   !(desc->vertex_slots & (1U << attr->buffer_slot)))) {
            PyErr_SetString(PyExc_ValueError, "vertex attribute uses an undescribed buffer slot");
            ok = false;
        }
        for (Uint32 j = 0; ok && j < i; j++) {
            if (desc->attributes[j].location == attr->location) {
                PyErr_SetString(PyExc_ValueError, "vertex attribute locations must be unique");
                ok = false;
            }
        }
    }
    Py_DECREF(items);
    desc->info.vertex_input_state.vertex_attributes = desc->attributes;
    desc->info.vertex_input_state.num_vertex_attributes = count;
    return ok;
}

static bool
gpu_parse_rasterizer(PyObject *obj, SDL_GPURasterizerState *out)
{
    Uint32 fill = 0;
    Uint32 cull = 0;
    Uint32 front = 0;
    int bias = 0;
    int clip = 0;
    if (!gpu_check_tuple(obj, "rasterizer_state") ||
        !PyArg_ParseTuple(obj, "|O&O&O&fffpp:RasterizerState", gpu_u32, &fill, gpu_u32, &cull,
                          gpu_u32, &front, &out->depth_bias_constant_factor, &out->depth_bias_clamp,
                          &out->depth_bias_slope_factor, &bias, &clip) ||
        !gpu_check_enum(fill, 0, SDL_GPU_FILLMODE_LINE, "fill mode") ||
        !gpu_check_enum(cull, 0, SDL_GPU_CULLMODE_BACK, "cull mode") ||
        !gpu_check_enum(front, 0, SDL_GPU_FRONTFACE_CLOCKWISE, "front face")) {
        return false;
    }
    out->fill_mode = (SDL_GPUFillMode)fill;
    out->cull_mode = (SDL_GPUCullMode)cull;
    out->front_face = (SDL_GPUFrontFace)front;
    out->enable_depth_bias = bias != 0;
    out->enable_depth_clip = clip != 0;
    return true;
}

static bool
gpu_parse_stencil_op(PyObject *obj, SDL_GPUStencilOpState *out)
{
    Uint32 v[4] = {SDL_GPU_STENCILOP_KEEP, SDL_GPU_STENCILOP_KEEP, SDL_GPU_STENCILOP_KEEP,
                   SDL_GPU_COMPAREOP_ALWAYS};
    if (obj != Py_None && (!gpu_check_tuple(obj, "stencil state") ||
                           !PyArg_ParseTuple(obj, "|O&O&O&O&:StencilOpState", gpu_u32, &v[0],
                                             gpu_u32, &v[1], gpu_u32, &v[2], gpu_u32, &v[3]))) {
        return false;
    }
    const Uint32 last = SDL_GPU_STENCILOP_DECREMENT_AND_WRAP;
    if (!gpu_check_enum(v[0], 1, last, "stencil op") ||
        !gpu_check_enum(v[1], 1, last, "stencil op") ||
        !gpu_check_enum(v[2], 1, last, "stencil op") ||
        !gpu_check_enum(v[3], 1, SDL_GPU_COMPAREOP_ALWAYS, "compare op")) {
        return false;
    }
    out->fail_op = (SDL_GPUStencilOp)v[0];
    out->pass_op = (SDL_GPUStencilOp)v[1];
    out->depth_fail_op = (SDL_GPUStencilOp)v[2];
    out->compare_op = (SDL_GPUCompareOp)v[3];
    return true;
}

static bool
gpu_parse_depth_stencil(PyObject *obj, SDL_GPUDepthStencilState *out)
{
    Uint32 compare = SDL_GPU_COMPAREOP_LESS;
    int depth_test = 1;
    int depth_write = 1;
    int stencil_test = 0;
    PyObject *back = Py_None;
    PyObject *front = Py_None;
    Uint32 compare_mask = 0xFF;
    Uint32 write_mask = 0xFF;
    if (!gpu_check_tuple(obj, "depth_stencil_state") ||
        !PyArg_ParseTuple(obj, "|O&pppOOO&O&:DepthStencilState", gpu_u32, &compare, &depth_test,
                          &depth_write, &stencil_test, &back, &front, gpu_u32, &compare_mask,
                          gpu_u32, &write_mask) ||
        !gpu_check_enum(compare, 1, SDL_GPU_COMPAREOP_ALWAYS, "compare op") ||
        !gpu_check_max(compare_mask, 0xFF, "compare_mask") ||
        !gpu_check_max(write_mask, 0xFF, "write_mask") ||
        !gpu_parse_stencil_op(back, &out->back_stencil_state) ||
        !gpu_parse_stencil_op(front, &out->front_stencil_state)) {
        return false;
    }
    out->compare_op = (SDL_GPUCompareOp)compare;
    out->compare_mask = (Uint8)compare_mask;
    out->write_mask = (Uint8)write_mask;
    out->enable_depth_test = depth_test != 0;
    out->enable_depth_write = depth_write != 0;
    out->enable_stencil_test = stencil_test != 0;
    return true;
}

static bool
gpu_check_pipeline_targets(const GpuDeviceObject *dev, const GpuPipelineDesc *desc, GpuError *err)
{
    const SDL_GPUGraphicsPipelineTargetInfo *targets = &desc->info.target_info;
    for (Uint32 i = 0; i < targets->num_color_targets; i++) {
        SDL_GPUTextureFormat format = desc->targets[i].format;
        if (gpu_format_is_depth(format) ||
            !SDL_GPUTextureSupportsFormat(dev->device, format, SDL_GPU_TEXTURETYPE_2D,
                                          SDL_GPU_TEXTUREUSAGE_COLOR_TARGET)) {
            return gpu_fail_value(err, "color target format is not supported by this Device");
        }
    }
    if (targets->has_depth_stencil_target &&
        (!gpu_format_is_depth(targets->depth_stencil_format) ||
         !SDL_GPUTextureSupportsFormat(dev->device, targets->depth_stencil_format,
                                       SDL_GPU_TEXTURETYPE_2D,
                                       SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))) {
        return gpu_fail_value(err, "depth_stencil_format is not supported by this Device");
    }
    return true;
}

PyDoc_STRVAR(Device_create_graphics_pipeline_doc,
             "create_graphics_pipeline(vertex_shader: Shader, fragment_shader: Shader, *, "
             "color_targets=(), vertex_buffers=(), vertex_attributes=(), "
             "primitive_type: int = GPU_PRIMITIVETYPE_TRIANGLELIST, "
             "rasterizer_state=None, depth_stencil_state=None, "
             "depth_stencil_format: int = 0, "
             "sample_count: int = GPU_SAMPLECOUNT_1, "
             "enable_alpha_to_coverage: bool = False) -> GraphicsPipeline\n\n"
             "Create a graphics pipeline. The state arguments take the ColorTargetDescription,\n"
             "VertexBufferDescription, VertexAttribute, RasterizerState and DepthStencilState\n"
             "named tuples. The shaders may be closed afterwards.");

static PyObject *
Device_create_graphics_pipeline(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"vertex_shader",    "fragment_shader",          "color_targets",
                             "vertex_buffers",   "vertex_attributes",        "primitive_type",
                             "rasterizer_state", "depth_stencil_state",      "depth_stencil_format",
                             "sample_count",     "enable_alpha_to_coverage", NULL};
    PyObject *vertex_obj;
    PyObject *fragment_obj;
    PyObject *targets = NULL;
    PyObject *buffers = NULL;
    PyObject *attributes = NULL;
    PyObject *rasterizer = Py_None;
    PyObject *depth = Py_None;
    Uint32 primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    Uint32 depth_format = SDL_GPU_TEXTUREFORMAT_INVALID;
    Uint32 samples = SDL_GPU_SAMPLECOUNT_1;
    int alpha_to_coverage = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO|$OOOO&OOO&O&p:create_graphics_pipeline",
                                     kwlist, &vertex_obj, &fragment_obj, &targets, &buffers,
                                     &attributes, gpu_u32, &primitive, &rasterizer, &depth, gpu_u32,
                                     &depth_format, gpu_u32, &samples, &alpha_to_coverage)) {
        return NULL;
    }
    GpuPipelineDesc desc;
    SDL_zero(desc);
    if ((targets && !gpu_parse_color_targets(targets, &desc)) ||
        (buffers && !gpu_parse_vertex_buffers(buffers, &desc)) ||
        (attributes && !gpu_parse_vertex_attributes(attributes, &desc)) ||
        (rasterizer != Py_None && !gpu_parse_rasterizer(rasterizer, &desc.info.rasterizer_state)) ||
        (depth != Py_None && !gpu_parse_depth_stencil(depth, &desc.info.depth_stencil_state)) ||
        !gpu_check_enum(primitive, 0, SDL_GPU_PRIMITIVETYPE_POINTLIST, "primitive type") ||
        !gpu_check_enum(samples, 0, SDL_GPU_SAMPLECOUNT_8, "sample count") ||
        !gpu_check_enum(depth_format, 0, SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT,
                        "texture format")) {
        return NULL;
    }
    if (depth != Py_None && depth_format == SDL_GPU_TEXTUREFORMAT_INVALID) {
        PyErr_SetString(PyExc_ValueError, "depth_stencil_state needs a depth_stencil_format");
        return NULL;
    }
    if (alpha_to_coverage && desc.info.target_info.num_color_targets == 0) {
        PyErr_SetString(PyExc_ValueError, "enable_alpha_to_coverage needs a color target");
        return NULL;
    }
    desc.info.primitive_type = (SDL_GPUPrimitiveType)primitive;
    desc.info.multisample_state.sample_count = (SDL_GPUSampleCount)samples;
    desc.info.multisample_state.enable_alpha_to_coverage = alpha_to_coverage != 0;
    desc.info.target_info.depth_stencil_format = (SDL_GPUTextureFormat)depth_format;
    desc.info.target_info.has_depth_stencil_target = depth_format != SDL_GPU_TEXTUREFORMAT_INVALID;

    GpuObject *obj = gpu_alloc(st, GPU_GRAPHICS_PIPELINE);
    if (!obj) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    GpuObject *vertex = NULL;
    GpuObject *fragment = NULL;
    if (gpu_device_open(self, &err)) {
        vertex = gpu_object(st, vertex_obj, GPU_SHADER, self, &err);
        fragment = gpu_object(st, fragment_obj, GPU_SHADER, self, &err);
    }
    if (vertex && fragment && gpu_check_pipeline_targets(self, &desc, &err)) {
        if (vertex->u.shader.stage != SDL_GPU_SHADERSTAGE_VERTEX ||
            fragment->u.shader.stage != SDL_GPU_SHADERSTAGE_FRAGMENT) {
            gpu_fail_value(&err, "shader stage does not match its argument");
        } else {
            desc.info.vertex_shader = (SDL_GPUShader *)vertex->ptr;
            desc.info.fragment_shader = (SDL_GPUShader *)fragment->ptr;
            for (int i = 0; i < GPU_RES_COUNT; i++) {
                obj->u.graphics.need[GPU_STAGE_VERTEX][i] = vertex->u.shader.need[i];
                obj->u.graphics.need[GPU_STAGE_FRAGMENT][i] = fragment->u.shader.need[i];
            }
            obj->u.graphics.vertex_slots = desc.vertex_slots;
            SDL_ClearError();
            gpu_adopt(st, self, obj, SDL_CreateGPUGraphicsPipeline(self->device, &desc.info), &err);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(Device_create_buffer_doc,
             "create_buffer(usage: int, size: int) -> Buffer\n\n"
             "Create a GPU buffer of size bytes (at least 4) for the GPU_BUFFERUSAGE_* flags.");

static PyObject *
Device_create_buffer(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"usage", "size", NULL};
    SDL_GPUBufferCreateInfo info;
    SDL_zero(info);
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O&:create_buffer", kwlist, gpu_u32, &info.usage,
                                     gpu_u32, &info.size) ||
        !gpu_check_flags(info.usage, gpu_mask(6), "buffer usage")) {
        return NULL;
    }
    if (info.size < 4) {
        PyErr_SetString(PyExc_ValueError, "size must be at least 4 bytes");
        return NULL;
    }
    GpuObject *obj = gpu_alloc(st, GPU_BUFFER);
    if (!obj) {
        return NULL;
    }
    obj->u.buffer.usage = info.usage;
    obj->u.buffer.size = info.size;
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_CreateGPUBuffer(self->device, &info), &err);
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(Device_create_transfer_buffer_doc,
             "create_transfer_buffer(usage: int, size: int) -> TransferBuffer\n\n"
             "Create a buffer of size bytes (at least 4) to move data to or from the GPU;\n"
             "usage is a GPU_TRANSFERBUFFERUSAGE_* value.");

static PyObject *
Device_create_transfer_buffer(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"usage", "size", NULL};
    Uint32 usage;
    Uint32 size;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O&:create_transfer_buffer", kwlist, gpu_u32,
                                     &usage, gpu_u32, &size) ||
        !gpu_check_enum(usage, 0, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, "transfer buffer usage")) {
        return NULL;
    }
    if (size < 4) {
        PyErr_SetString(PyExc_ValueError, "size must be at least 4 bytes");
        return NULL;
    }
    GpuObject *obj = gpu_alloc(st, GPU_TRANSFER_BUFFER);
    if (!obj) {
        return NULL;
    }
    obj->u.buffer.usage = usage;
    obj->u.buffer.size = size;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = (SDL_GPUTransferBufferUsage)usage;
    info.size = size;
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_CreateGPUTransferBuffer(self->device, &info), &err);
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

/* Rules SDL_CreateGPUTexture only asserts in debug mode; NULL when valid. */
static const char *
gpu_texture_problem(const GpuTextureInfo *t)
{
    const Uint32 max_size = t->type == SDL_GPU_TEXTURETYPE_3D ? 2048 : 16384;
    const bool cube =
        t->type == SDL_GPU_TEXTURETYPE_CUBE || t->type == SDL_GPU_TEXTURETYPE_CUBE_ARRAY;
    if (!t->width || !t->height || !t->layers || t->width > max_size || t->height > max_size ||
        t->layers > 2048) {
        return "texture dimensions out of range";
    }
    Uint32 largest = SDL_max(t->width, t->height);
    if (t->type == SDL_GPU_TEXTURETYPE_3D) {
        largest = SDL_max(largest, t->layers);
    }
    if (!t->levels || t->levels > 32 || (largest >> (t->levels - 1)) == 0) {
        return "num_levels out of range for the texture size";
    }
    if (t->type == SDL_GPU_TEXTURETYPE_2D && t->layers != 1) {
        return "2D textures must have a layer count of 1";
    }
    if (cube && t->width != t->height) {
        return "cube textures must be square";
    }
    if ((t->type == SDL_GPU_TEXTURETYPE_CUBE && t->layers != 6) || (cube && t->layers % 6 != 0)) {
        return "cube textures need 6 layers per cube";
    }
    if (t->samples != SDL_GPU_SAMPLECOUNT_1 &&
        (t->type != SDL_GPU_TEXTURETYPE_2D || t->levels != 1 ||
         (t->usage & (SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE |
                      SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE)))) {
        return "multisample textures must be 2D, have one level and not be compute-writable";
    }
    if ((t->usage & SDL_GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ) &&
        (t->usage & SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        return "usage cannot combine GRAPHICS_STORAGE_READ and SAMPLER";
    }
    if (gpu_format_is_depth(t->format)) {
        if (t->usage &
            ~(SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
            return "depth textures only allow DEPTH_STENCIL_TARGET and SAMPLER usage";
        }
        if (t->type == SDL_GPU_TEXTURETYPE_3D) {
            return "3D textures cannot have a depth format";
        }
    } else if (t->usage & SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET) {
        return "DEPTH_STENCIL_TARGET usage needs a depth format";
    }
    if (gpu_format_is_integer(t->format) && (t->usage & SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        return "integer textures cannot have SAMPLER usage";
    }
    return NULL;
}

PyDoc_STRVAR(Device_create_texture_doc,
             "create_texture(format: int, usage: int, width: int, height: int, *, "
             "type: int = GPU_TEXTURETYPE_2D, layer_count_or_depth: int = 1, "
             "num_levels: int = 1, sample_count: int = GPU_SAMPLECOUNT_1)"
             " -> Texture\n\n"
             "Create a GPU texture for the given GPU_TEXTUREUSAGE_* flags.");

static PyObject *
Device_create_texture(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"format",     "usage",        "width",
                             "height",     "type",         "layer_count_or_depth",
                             "num_levels", "sample_count", NULL};
    GpuTextureInfo t;
    SDL_zero(t);
    t.layers = 1;
    t.levels = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O&O&O&|$O&O&O&O&:create_texture", kwlist,
                                     gpu_u32, &t.format, gpu_u32, &t.usage, gpu_u32, &t.width,
                                     gpu_u32, &t.height, gpu_u32, &t.type, gpu_u32, &t.layers,
                                     gpu_u32, &t.levels, gpu_u32, &t.samples) ||
        !gpu_check_enum(t.format, 1, SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT, "texture format") ||
        !gpu_check_enum(t.type, 0, SDL_GPU_TEXTURETYPE_CUBE_ARRAY, "texture type") ||
        !gpu_check_enum(t.samples, 0, SDL_GPU_SAMPLECOUNT_8, "sample count") ||
        !gpu_check_flags(t.usage, gpu_mask(7), "texture usage")) {
        return NULL;
    }
    const char *problem = gpu_texture_problem(&t);
    if (problem) {
        PyErr_SetString(PyExc_ValueError, problem);
        return NULL;
    }
    GpuObject *obj = gpu_alloc(st, GPU_TEXTURE);
    if (!obj) {
        return NULL;
    }
    obj->u.texture = t;
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = (SDL_GPUTextureType)t.type;
    info.format = (SDL_GPUTextureFormat)t.format;
    info.usage = t.usage;
    info.width = t.width;
    info.height = t.height;
    info.layer_count_or_depth = t.layers;
    info.num_levels = t.levels;
    info.sample_count = (SDL_GPUSampleCount)t.samples;
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        if (!SDL_GPUTextureSupportsFormat(self->device, info.format, info.type, info.usage) ||
            (t.samples != SDL_GPU_SAMPLECOUNT_1 &&
             !SDL_GPUTextureSupportsSampleCount(self->device, info.format, info.sample_count))) {
            gpu_fail_value(&err, "this Device does not support the texture's format, type, usage "
                                 "and sample count together");
        } else {
            SDL_ClearError();
            gpu_adopt(st, self, obj, SDL_CreateGPUTexture(self->device, &info), &err);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(Device_create_sampler_doc,
             "create_sampler(*, min_filter: int = GPU_FILTER_NEAREST, mag_filter: int = ..., "
             "mipmap_mode: int = ..., address_mode_u: int = ..., address_mode_v: int = ..., "
             "address_mode_w: int = ..., mip_lod_bias: float = 0.0, "
             "max_anisotropy: float | None = None, compare_op: int | None = None, "
             "min_lod: float = 0.0, max_lod: float = 1000.0) -> Sampler\n\n"
             "Create a sampler. Modes default to nearest filtering and repeat addressing; passing\n"
             "max_anisotropy or compare_op enables that feature.");

static PyObject *
Device_create_sampler(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"min_filter",     "mag_filter",     "mipmap_mode",  "address_mode_u",
                             "address_mode_v", "address_mode_w", "mip_lod_bias", "max_anisotropy",
                             "compare_op",     "min_lod",        "max_lod",      NULL};
    Uint32 v[6] = {0};
    Uint32 compare = GPU_UNSET;
    PyObject *anisotropy = Py_None;
    SDL_GPUSamplerCreateInfo info;
    SDL_zero(info);
    info.max_lod = 1000.0F;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|$O&O&O&O&O&O&fOO&ff:create_sampler", kwlist,
                                     gpu_u32, &v[0], gpu_u32, &v[1], gpu_u32, &v[2], gpu_u32, &v[3],
                                     gpu_u32, &v[4], gpu_u32, &v[5], &info.mip_lod_bias,
                                     &anisotropy, gpu_u32_or_none, &compare, &info.min_lod,
                                     &info.max_lod) ||
        !gpu_check_enum(v[0], 0, SDL_GPU_FILTER_LINEAR, "filter") ||
        !gpu_check_enum(v[1], 0, SDL_GPU_FILTER_LINEAR, "filter") ||
        !gpu_check_enum(v[2], 0, SDL_GPU_SAMPLERMIPMAPMODE_LINEAR, "mipmap mode") ||
        !gpu_check_enum(v[3], 0, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE, "address mode") ||
        !gpu_check_enum(v[4], 0, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE, "address mode") ||
        !gpu_check_enum(v[5], 0, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE, "address mode") ||
        (compare != GPU_UNSET &&
         !gpu_check_enum(compare, 1, SDL_GPU_COMPAREOP_ALWAYS, "compare op"))) {
        return NULL;
    }
    if (anisotropy != Py_None) {
        double value = PyFloat_AsDouble(anisotropy);
        if (value == -1.0 && PyErr_Occurred()) {
            return NULL;
        }
        info.max_anisotropy = (float)value;
        info.enable_anisotropy = true;
    }
    info.min_filter = (SDL_GPUFilter)v[0];
    info.mag_filter = (SDL_GPUFilter)v[1];
    info.mipmap_mode = (SDL_GPUSamplerMipmapMode)v[2];
    info.address_mode_u = (SDL_GPUSamplerAddressMode)v[3];
    info.address_mode_v = (SDL_GPUSamplerAddressMode)v[4];
    info.address_mode_w = (SDL_GPUSamplerAddressMode)v[5];
    if (compare != GPU_UNSET) {
        info.compare_op = (SDL_GPUCompareOp)compare;
        info.enable_compare = true;
    }
    GpuObject *obj = gpu_alloc(st, GPU_SAMPLER);
    if (!obj) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_CreateGPUSampler(self->device, &info), &err);
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(Device_acquire_command_buffer_doc,
             "acquire_command_buffer() -> CommandBuffer\n\n"
             "Start recording a CommandBuffer. Only the calling thread may use it.");

static PyObject *
Device_acquire_command_buffer(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *obj = gpu_alloc(st, GPU_COMMAND_BUFFER);
    if (!obj) {
        return NULL;
    }
    obj->u.command.thread = PyThread_get_thread_ident();
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        SDL_ClearError();
        gpu_adopt(st, self, obj, SDL_AcquireGPUCommandBuffer(self->device), &err);
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(obj, &err);
}

PyDoc_STRVAR(Device_wait_for_idle_doc,
             "wait_for_idle() -> None\n\nBlock until the GPU has finished all submitted work. "
             "Other Python threads keep running.");

static PyObject *
Device_wait_for_idle(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    SDL_GPUDevice *dev = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (gpu_device_open(self, &err)) {
        dev = self->device;
        gpu_blocking_begin(self);
    }
    PYSDL3_UNLOCK(st);
    if (!dev) {
        return gpu_raise(&err);
    }
    Py_BEGIN_ALLOW_THREADS;
    if (!SDL_WaitForGPUIdle(dev)) {
        gpu_fail_sdl(&err, st);
    }
    SDL_UnlockRWLock(self->blocking);
    Py_END_ALLOW_THREADS;
    PYSDL3_LOCK(st);
    gpu_blocking_end(self);
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(Device_wait_for_fences_doc,
             "wait_for_fences(fences: Iterable[Fence], wait_all: bool = True) -> None\n\n"
             "Block until all the fences (or any of them) are signalled. Other Python threads\n"
             "keep running and may close the fences or the device meanwhile.");

static PyObject *
Device_wait_for_fences(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"fences", "wait_all", NULL};
    PyObject *fences_obj;
    int wait_all = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|p:wait_for_fences", kwlist, &fences_obj,
                                     &wait_all)) {
        return NULL;
    }
    PyObject *items = gpu_items(fences_obj, 4096, "fences"); /* SDL copies them to the stack */
    if (!items) {
        return NULL;
    }
    Py_ssize_t count = PyTuple_GET_SIZE(items);
    SDL_GPUFence **fences = PyMem_New(SDL_GPUFence *, count ? count : 1);
    if (!fences) {
        Py_DECREF(items);
        return PyErr_NoMemory();
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    SDL_GPUDevice *dev = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    bool ok = gpu_device_open(self, &err);
    for (Py_ssize_t i = 0; ok && i < count; i++) {
        GpuObject *fence = gpu_object(st, PyTuple_GET_ITEM(items, i), GPU_FENCE, self, &err);
        ok = fence != NULL;
        fences[i] = ok ? (SDL_GPUFence *)fence->ptr : NULL;
    }
    if (ok && count) {
        dev = self->device;
        gpu_blocking_begin(self);
    }
    PYSDL3_UNLOCK(st);
    if (dev) {
        Py_BEGIN_ALLOW_THREADS;
        if (!SDL_WaitForGPUFences(dev, wait_all != 0, fences, (Uint32)count)) {
            gpu_fail_sdl(&err, st);
        }
        SDL_UnlockRWLock(self->blocking);
        Py_END_ALLOW_THREADS;
        PYSDL3_LOCK(st);
        gpu_blocking_end(self);
        PYSDL3_UNLOCK(st);
    }
    PyMem_Free((void *)fences);
    Py_DECREF(items);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(Device_query_fence_doc, "query_fence(fence: Fence) -> bool\n\n"
                                     "Return True if the fence is signalled, without waiting.");

static PyObject *
Device_query_fence(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"fence", NULL};
    PyObject *fence_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:query_fence", kwlist, &fence_obj)) {
        return NULL;
    }
    GpuDeviceObject *self = (GpuDeviceObject *)self_obj;
    GpuError err;
    err.type = NULL;
    bool signalled = false;
    PYSDL3_LOCK(st);
    if (gpu_device_open(self, &err)) {
        GpuObject *fence = gpu_object(st, fence_obj, GPU_FENCE, self, &err);
        if (fence) {
            signalled = SDL_QueryGPUFence(self->device, (SDL_GPUFence *)fence->ptr);
        }
    }
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : PyBool_FromLong(signalled);
}

PyDoc_STRVAR(Device_close_doc,
             "close() -> None\n\nWait for the GPU and destroy the device with everything created "
             "from it. Command buffers still recording are discarded.");

static PyObject *
Device_close(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    gpu_device_close(st, (GpuDeviceObject *)self_obj);
    Py_RETURN_NONE;
}

PyDoc_STRVAR(Device_enter_doc,
             "__enter__() -> Device\n\nReturn self for use as a context manager.");

static PyObject *
Device_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    gpu_device_open((GpuDeviceObject *)self_obj, &err);
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : Py_NewRef(self_obj);
}

PyDoc_STRVAR(
    Device_exit_doc,
    "__exit__(exc_type, exc_value, traceback) -> None\n\nDestroy the device on context exit.");

static PyObject *
Device_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return Device_close(self_obj, NULL);
}

static PyObject *
Device_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    char name[64] = "";
    if (!gpu_driver_name(st, (GpuDeviceObject *)self_obj, name, sizeof name)) {
        return PyUnicode_FromString("<Device closed>");
    }
    return PyUnicode_FromFormat("<Device driver='%s'>", name);
}

/* clang-format off */
#define GPU_KW_METHOD(cls, name)                                                                   \
    {#name, (PyCFunction)(void (*)(void))cls##_##name, METH_VARARGS | METH_KEYWORDS,               \
     cls##_##name##_doc}
/* clang-format on */

static PyMethodDef Device_methods[] = {
    GPU_KW_METHOD(Device, claim_window),
    GPU_KW_METHOD(Device, release_window),
    GPU_KW_METHOD(Device, swapchain_format),
    GPU_KW_METHOD(Device, supports_texture_format),
    GPU_KW_METHOD(Device, create_shader),
    GPU_KW_METHOD(Device, create_graphics_pipeline),
    GPU_KW_METHOD(Device, create_compute_pipeline),
    GPU_KW_METHOD(Device, create_buffer),
    GPU_KW_METHOD(Device, create_transfer_buffer),
    GPU_KW_METHOD(Device, create_texture),
    GPU_KW_METHOD(Device, create_sampler),
    {"acquire_command_buffer", Device_acquire_command_buffer, METH_NOARGS,
     Device_acquire_command_buffer_doc},
    {"wait_for_idle", Device_wait_for_idle, METH_NOARGS, Device_wait_for_idle_doc},
    GPU_KW_METHOD(Device, wait_for_fences),
    GPU_KW_METHOD(Device, query_fence),
    {"close", Device_close, METH_NOARGS, Device_close_doc},
    {"__enter__", Device_enter, METH_NOARGS, Device_enter_doc},
    {"__exit__", Device_exit, METH_VARARGS, Device_exit_doc},
    {NULL, NULL, 0, NULL}};

static PyGetSetDef Device_getset[] = {
    {"driver", Device_get_driver, NULL, Device_driver_doc, NULL},
    {"shader_formats", Device_get_shader_formats, NULL, Device_shader_formats_doc, NULL},
    {NULL, NULL, NULL, NULL, NULL}};

static PyType_Slot Device_slots[] = {
    {Py_tp_doc, (void *)"Device(shader_formats=..., debug=False, name=None)\n\nAn SDL3 GPU device. "
                        "Supports the context manager protocol."},
    {Py_tp_new, Device_new},
    {Py_tp_init, Device_init},
    {Py_tp_dealloc, Device_dealloc},
    {Py_tp_repr, Device_repr},
    {Py_tp_methods, Device_methods},
    {Py_tp_getset, Device_getset},
    {0, NULL},
};

static PyType_Spec Device_spec = {
    "sdl3.gpu.Device", sizeof(GpuDeviceObject), 0, Py_TPFLAGS_DEFAULT, Device_slots,
};

/* ---- CommandBuffer ------------------------------------------------------- */

static GpuPassObject *
gpu_pass_alloc(ModuleState *st, GpuKind kind)
{
    PyTypeObject *type = (PyTypeObject *)st->t_gpu_types[kind];
    GpuPassObject *pass = (GpuPassObject *)type->tp_alloc(type, 0);
    if (pass) {
        pass->kind = kind;
        pass->max_width = SDL_MAX_UINT32;
        pass->max_height = SDL_MAX_UINT32;
    }
    return pass;
}

/* st->lock held. */
static void
gpu_pass_start(GpuPassObject *pass, GpuObject *cmd, void *ptr, ModuleState *st, GpuError *err)
{
    if (!ptr) {
        gpu_fail_sdl(err, st);
        return;
    }
    pass->ptr = ptr;
    pass->command = (GpuObject *)Py_NewRef((PyObject *)cmd);
    cmd->u.command.pass = pass;
}

static PyObject *
gpu_pass_created(GpuPassObject *pass, const GpuError *err)
{
    if (err->type) {
        Py_DECREF((PyObject *)pass);
        return gpu_raise(err);
    }
    return (PyObject *)pass;
}

/* Submit, optionally returning the fence handle. st->lock held. */
static bool
gpu_command_submit(ModuleState *st, GpuObject *cmd, SDL_GPUFence **fence, GpuError *err)
{
    if (!gpu_command_outside_pass(cmd, err)) {
        return false;
    }
    SDL_GPUCommandBuffer *native = (SDL_GPUCommandBuffer *)cmd->ptr;
    bool ok = false;
    SDL_ClearError();
    if (fence) {
        *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(native);
        ok = *fence != NULL;
    } else {
        ok = SDL_SubmitGPUCommandBuffer(native);
    }
    if (!ok) {
        gpu_fail_sdl(err, st);
    }
    gpu_command_finish(cmd, GPU_CMD_SUBMITTED);
    gpu_sweep_fences(cmd->device);
    return ok;
}

PyDoc_STRVAR(CommandBuffer_submit_doc,
             "submit() -> None\n\nSend the recorded commands to the GPU and present acquired "
             "swapchain textures.\n\nThe CommandBuffer cannot be used afterwards, even if this "
             "fails. Raises ValueError, leaving\nit recording, while a pass is in progress.");

static PyObject *
CommandBuffer_submit(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    gpu_command_submit(st, (GpuObject *)self_obj, NULL, &err);
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(CommandBuffer_submit_and_acquire_fence_doc,
             "submit_and_acquire_fence() -> Fence\n\nLike submit(), returning a Fence signalled "
             "when the commands have finished.");

static PyObject *
CommandBuffer_submit_and_acquire_fence(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *fence = gpu_alloc(st, GPU_FENCE);
    if (!fence) {
        return NULL;
    }
    fence->u.fence = (GpuRetiredFence *)SDL_calloc(1, sizeof(GpuRetiredFence));
    if (!fence->u.fence) {
        Py_DECREF((PyObject *)fence);
        return PyErr_NoMemory();
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    SDL_GPUFence *native = NULL;
    PYSDL3_LOCK(st);
    if (gpu_command_submit(st, self, &native, &err)) {
        gpu_link(fence, self->device, GPU_FENCE, native);
    }
    PYSDL3_UNLOCK(st);
    return gpu_created(fence, &err);
}

PyDoc_STRVAR(
    CommandBuffer_cancel_doc,
    "cancel() -> None\n\nDiscard the recorded commands, ending a pass in progress.\n\n"
    "Raises ValueError after a swapchain texture was acquired: SDL then requires submit().");

static PyObject *
CommandBuffer_cancel(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_command_recording(self, &err)) {
        if (self->u.command.swapchain_images) {
            gpu_fail_value(&err, "cannot cancel after acquiring a swapchain texture; submit() "
                                 "the CommandBuffer instead");
        } else {
            gpu_command_end_pass(self);
            SDL_ClearError();
            if (!SDL_CancelGPUCommandBuffer((SDL_GPUCommandBuffer *)self->ptr)) {
                gpu_fail_sdl(&err, st);
            }
            gpu_command_finish(self, GPU_CMD_CANCELLED);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(
    CommandBuffer_wait_and_acquire_swapchain_texture_doc,
    "wait_and_acquire_swapchain_texture(window: Window) -> Texture | None\n\n"
    "Block until the claimed window has a swapchain texture free and acquire it. Returns None\n"
    "when there is nothing to draw to, for example while the window is hidden or minimized.\n\n"
    "The texture is write-only and valid on this CommandBuffer until it is submitted. Call this\n"
    "only from the thread that created the window. Other Python threads keep running.");

static PyObject *
CommandBuffer_wait_and_acquire_swapchain_texture(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"window", NULL};
    PyObject *window_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:wait_and_acquire_swapchain_texture", kwlist,
                                     &window_obj)) {
        return NULL;
    }
    GpuObject *tex = gpu_alloc(st, GPU_TEXTURE);
    if (!tex) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuDeviceObject *dev = self->device;
    SDL_GPUCommandBuffer *native = NULL;
    SDL_Window *window = NULL;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    SDL_ClearError();
    if (gpu_command_outside_pass(self, &err)) {
        window = gpu_window(st, window_obj, &err);
    }
    if (window) {
        GpuClaim *claim = *gpu_find_claim(dev, window);
        if (!claim) {
            gpu_fail_value(&err, "Window is not claimed by this Device");
        } else if (claim->holder) {
            gpu_fail_value(&err, "the window's swapchain texture is already acquired; submit its "
                                 "CommandBuffer first");
        } else if (self->u.command.swapchain_images >= GPU_MAX_SWAPCHAIN_IMAGES) {
            gpu_fail_value(&err, "too many swapchain textures acquired on this CommandBuffer");
        } else {
            claim->holder = self;
            native = (SDL_GPUCommandBuffer *)self->ptr;
            gpu_blocking_begin(dev);
        }
    }
    PYSDL3_UNLOCK(st);
    if (!native) {
        Py_DECREF((PyObject *)tex);
        return gpu_raise(&err);
    }

    SDL_GPUTexture *image = NULL;
    GpuTextureInfo *info = &tex->u.texture;
    Py_BEGIN_ALLOW_THREADS;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(native, window, &image, &info->width,
                                               &info->height)) {
        gpu_fail_sdl(&err, st);
    }
    if (image) {
        info->format = (Uint32)SDL_GetGPUSwapchainTextureFormat(dev->device, window);
        /* Recorded before releasing `blocking`: whoever was waiting for it must
           know that this command buffer can no longer be cancelled. */
        self->u.command.swapchain_images++;
    }
    SDL_UnlockRWLock(dev->blocking);
    Py_END_ALLOW_THREADS;

    PYSDL3_LOCK(st);
    gpu_blocking_end(dev);
    if (!self->ptr) {
        /* The device or the window was closed meanwhile, disposing of `self`. */
        gpu_fail_value(&err, gpu_command_end_messages[self->u.command.end]);
    } else if (image) {
        info->usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info->layers = 1;
        info->levels = 1;
        info->owner = (GpuObject *)Py_NewRef(self_obj);
        tex->device = (GpuDeviceObject *)Py_NewRef((PyObject *)dev);
        tex->ptr = image;
    } else {
        GpuClaim *claim = *gpu_find_claim(dev, window);
        if (claim && claim->holder == self) {
            claim->holder = NULL;
        }
    }
    PYSDL3_UNLOCK(st);
    if (err.type || !image) {
        Py_DECREF((PyObject *)tex);
        return gpu_none_or_raise(&err);
    }
    return (PyObject *)tex;
}

/* Color target as given by Python; objects are borrowed from the items tuple. */
typedef struct {
    PyObject *texture;
    PyObject *resolve;
    SDL_GPUColorTargetInfo info;
} GpuColorTarget;

static bool
gpu_parse_color_target(PyObject *item, GpuColorTarget *out)
{
    SDL_GPUColorTargetInfo *info = &out->info;
    Uint32 load = SDL_GPU_LOADOP_CLEAR;
    Uint32 store = SDL_GPU_STOREOP_STORE;
    int cycle = 0;
    int cycle_resolve = 0;
    PyObject *clear_color = NULL;
    out->resolve = Py_None;
    if (!gpu_check_tuple(item, "color target") ||
        !PyArg_ParseTuple(item, "O|OO&O&O&O&OO&O&pp:ColorTargetInfo", &out->texture, &clear_color,
                          gpu_u32, &load, gpu_u32, &store, gpu_u32, &info->mip_level, gpu_u32,
                          &info->layer_or_depth_plane, &out->resolve, gpu_u32,
                          &info->resolve_mip_level, gpu_u32, &info->resolve_layer, &cycle,
                          &cycle_resolve) ||
        (clear_color && pysdl3_parse_fcolor(clear_color, &info->clear_color, "clear_color") < 0) ||
        !gpu_check_enum(load, 0, SDL_GPU_LOADOP_DONT_CARE, "load op") ||
        !gpu_check_enum(store, 0, SDL_GPU_STOREOP_RESOLVE_AND_STORE, "store op")) {
        return false;
    }
    info->load_op = (SDL_GPULoadOp)load;
    info->store_op = (SDL_GPUStoreOp)store;
    info->cycle = cycle != 0;
    info->cycle_resolve_texture = cycle_resolve != 0;
    if (info->cycle && load == SDL_GPU_LOADOP_LOAD) {
        PyErr_SetString(PyExc_ValueError, "cannot cycle a color target that is loaded");
        return false;
    }
    bool resolves = store == SDL_GPU_STOREOP_RESOLVE || store == SDL_GPU_STOREOP_RESOLVE_AND_STORE;
    if (resolves != (out->resolve != Py_None)) {
        PyErr_SetString(PyExc_ValueError,
                        "resolve_texture is required by, and only valid with, RESOLVE store ops");
        return false;
    }
    return true;
}

static bool
gpu_parse_depth_target(PyObject *obj, PyObject **texture, SDL_GPUDepthStencilTargetInfo *info)
{
    Uint32 v[4] = {SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_DONT_CARE, SDL_GPU_LOADOP_CLEAR,
                   SDL_GPU_STOREOP_DONT_CARE};
    Uint32 stencil = 0;
    Uint32 mip = 0;
    Uint32 layer = 0;
    int cycle = 0;
    info->clear_depth = 1.0F;
    if (!gpu_check_tuple(obj, "depth_stencil_target") ||
        !PyArg_ParseTuple(obj, "O|fO&O&O&O&O&O&O&p:DepthStencilTargetInfo", texture,
                          &info->clear_depth, gpu_u32, &v[0], gpu_u32, &v[1], gpu_u32, &v[2],
                          gpu_u32, &v[3], gpu_u32, &stencil, gpu_u32, &mip, gpu_u32, &layer,
                          &cycle) ||
        !gpu_check_enum(v[0], 0, SDL_GPU_LOADOP_DONT_CARE, "load op") ||
        !gpu_check_enum(v[1], 0, SDL_GPU_STOREOP_DONT_CARE, "depth-stencil store op") ||
        !gpu_check_enum(v[2], 0, SDL_GPU_LOADOP_DONT_CARE, "load op") ||
        !gpu_check_enum(v[3], 0, SDL_GPU_STOREOP_DONT_CARE, "depth-stencil store op") ||
        !gpu_check_max(stencil, 0xFF, "clear_stencil") || !gpu_check_max(mip, 0xFF, "mip_level") ||
        !gpu_check_max(layer, 0xFF, "layer")) {
        return false;
    }
    if (cycle && (v[0] == SDL_GPU_LOADOP_LOAD || v[2] == SDL_GPU_LOADOP_LOAD)) {
        PyErr_SetString(PyExc_ValueError, "cannot cycle a depth-stencil target that is loaded");
        return false;
    }
    info->load_op = (SDL_GPULoadOp)v[0];
    info->store_op = (SDL_GPUStoreOp)v[1];
    info->stencil_load_op = (SDL_GPULoadOp)v[2];
    info->stencil_store_op = (SDL_GPUStoreOp)v[3];
    info->clear_stencil = (Uint8)stencil;
    info->mip_level = (Uint8)mip;
    info->layer = (Uint8)layer;
    info->cycle = cycle != 0;
    return true;
}

/* Resolve one color target. st->lock held. */
static bool
gpu_color_target(ModuleState *st, const GpuObject *cmd, GpuColorTarget *target, GpuPassObject *pass,
                 Uint32 *samples, GpuError *err)
{
    SDL_GPUColorTargetInfo *info = &target->info;
    GpuObject *tex = gpu_texture(st, target->texture, cmd, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, err);
    if (!tex || !gpu_texture_subresource(tex, info->mip_level, info->layer_or_depth_plane, err)) {
        return false;
    }
    const GpuTextureInfo *t = &tex->u.texture;
    if (*samples != GPU_UNSET && *samples != t->samples) {
        return gpu_fail_value(err, "all targets of a render pass need the same sample count");
    }
    *samples = t->samples;
    info->texture = (SDL_GPUTexture *)tex->ptr;
    pass->max_width = SDL_min(pass->max_width, SDL_max(t->width >> info->mip_level, 1U));
    pass->max_height = SDL_min(pass->max_height, SDL_max(t->height >> info->mip_level, 1U));
    if (target->resolve == Py_None) {
        return true;
    }
    GpuObject *resolve =
        gpu_texture(st, target->resolve, cmd, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, err);
    if (!resolve ||
        !gpu_texture_subresource(resolve, info->resolve_mip_level, info->resolve_layer, err)) {
        return false;
    }
    const GpuTextureInfo *r = &resolve->u.texture;
    if (t->samples == SDL_GPU_SAMPLECOUNT_1 || r->samples != SDL_GPU_SAMPLECOUNT_1 ||
        r->format != t->format || r->type == SDL_GPU_TEXTURETYPE_3D ||
        SDL_max(r->width >> info->resolve_mip_level, 1U) != t->width ||
        SDL_max(r->height >> info->resolve_mip_level, 1U) != t->height) {
        return gpu_fail_value(err, "resolving needs a multisample target and a single-sample "
                                   "non-3D resolve_texture of the same format and size");
    }
    info->resolve_texture = (SDL_GPUTexture *)resolve->ptr;
    return true;
}

PyDoc_STRVAR(CommandBuffer_begin_render_pass_doc,
             "begin_render_pass(color_targets=(), depth_stencil_target=None) -> RenderPass\n\n"
             "Begin drawing to up to 8 ColorTargetInfo and one DepthStencilTargetInfo. Only one\n"
             "pass can be in progress; use it as a context manager to end it reliably.");

static PyObject *
CommandBuffer_begin_render_pass(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"color_targets", "depth_stencil_target", NULL};
    PyObject *colors = NULL;
    PyObject *depth = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|OO:begin_render_pass", kwlist, &colors,
                                     &depth)) {
        return NULL;
    }
    GpuColorTarget targets[GPU_MAX_COLOR_TARGETS];
    SDL_GPUColorTargetInfo infos[GPU_MAX_COLOR_TARGETS];
    SDL_GPUDepthStencilTargetInfo depth_info;
    PyObject *depth_texture = NULL;
    SDL_zeroa(targets);
    SDL_zeroa(infos);
    SDL_zero(depth_info);
    PyObject *items =
        colors ? gpu_items(colors, GPU_MAX_COLOR_TARGETS, "color targets") : PyTuple_New(0);
    if (!items) {
        return NULL;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    bool ok = depth == Py_None || gpu_parse_depth_target(depth, &depth_texture, &depth_info);
    for (Uint32 i = 0; ok && i < count; i++) {
        ok = gpu_parse_color_target(PyTuple_GET_ITEM(items, i), &targets[i]);
    }
    if (ok && count == 0 && depth == Py_None) {
        PyErr_SetString(PyExc_ValueError, "a render pass needs at least one target");
        ok = false;
    }
    GpuPassObject *pass = ok ? gpu_pass_alloc(st, GPU_RENDER_PASS) : NULL;
    if (!pass) {
        Py_DECREF(items);
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    Uint32 samples = GPU_UNSET;
    PYSDL3_LOCK(st);
    ok = gpu_command_outside_pass(self, &err);
    for (Uint32 i = 0; ok && i < count; i++) {
        ok = gpu_color_target(st, self, &targets[i], pass, &samples, &err);
        infos[i] = targets[i].info;
    }
    if (ok && depth_texture) {
        GpuObject *tex =
            gpu_texture(st, depth_texture, self, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, &err);
        ok = tex && gpu_texture_subresource(tex, depth_info.mip_level, depth_info.layer, &err);
        if (ok && samples != GPU_UNSET && samples != tex->u.texture.samples) {
            ok = gpu_fail_value(&err, "all targets of a render pass need the same sample count");
        }
        if (ok && tex->u.texture.layers > 255) {
            ok = gpu_fail_value(&err, "depth-stencil targets can have at most 255 layers");
        }
        if (ok) {
            depth_info.texture = (SDL_GPUTexture *)tex->ptr;
            pass->max_width =
                SDL_min(pass->max_width, SDL_max(tex->u.texture.width >> depth_info.mip_level, 1U));
            pass->max_height = SDL_min(pass->max_height,
                                       SDL_max(tex->u.texture.height >> depth_info.mip_level, 1U));
        }
    }
    if (ok) {
        SDL_ClearError();
        gpu_pass_start(pass, self,
                       SDL_BeginGPURenderPass((SDL_GPUCommandBuffer *)self->ptr, infos, count,
                                              depth_texture ? &depth_info : NULL),
                       st, &err);
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(items);
    return gpu_pass_created(pass, &err);
}

PyDoc_STRVAR(
    CommandBuffer_begin_compute_pass_doc,
    "begin_compute_pass(storage_textures=(), storage_buffers=()) -> ComputePass\n\n"
    "Begin a compute pass writing to the given resources: textures as Texture or\n"
    "(texture, mip_level, layer, cycle) tuples, buffers as Buffer or (buffer, cycle) tuples.");

static PyObject *
CommandBuffer_begin_compute_pass(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"storage_textures", "storage_buffers", NULL};
    PyObject *textures_arg = NULL;
    PyObject *buffers_arg = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|OO:begin_compute_pass", kwlist, &textures_arg,
                                     &buffers_arg)) {
        return NULL;
    }
    PyObject *texture_objs[GPU_MAX_STORAGE];
    PyObject *buffer_objs[GPU_MAX_STORAGE];
    SDL_GPUStorageTextureReadWriteBinding textures[GPU_MAX_STORAGE];
    SDL_GPUStorageBufferReadWriteBinding buffers[GPU_MAX_STORAGE];
    SDL_zeroa(textures);
    SDL_zeroa(buffers);
    PyObject *texture_items = textures_arg
                                  ? gpu_items(textures_arg, GPU_MAX_STORAGE, "storage textures")
                                  : PyTuple_New(0);
    PyObject *buffer_items = NULL;
    if (texture_items) {
        buffer_items = buffers_arg ? gpu_items(buffers_arg, GPU_MAX_STORAGE, "storage buffers")
                                   : PyTuple_New(0);
    }
    if (!buffer_items) {
        Py_XDECREF(texture_items);
        return NULL;
    }
    Uint32 num_textures = (Uint32)PyTuple_GET_SIZE(texture_items);
    Uint32 num_buffers = (Uint32)PyTuple_GET_SIZE(buffer_items);
    bool ok = true;
    for (Uint32 i = 0; ok && i < num_textures; i++) {
        texture_objs[i] = PyTuple_GET_ITEM(texture_items, i);
        int cycle = 0;
        if (PyTuple_Check(texture_objs[i])) {
            ok = PyArg_ParseTuple(texture_objs[i], "O|O&O&p:storage_textures", &texture_objs[i],
                                  gpu_u32, &textures[i].mip_level, gpu_u32, &textures[i].layer,
                                  &cycle);
        }
        textures[i].cycle = cycle != 0;
    }
    for (Uint32 i = 0; ok && i < num_buffers; i++) {
        buffer_objs[i] = PyTuple_GET_ITEM(buffer_items, i);
        int cycle = 0;
        if (PyTuple_Check(buffer_objs[i])) {
            ok = PyArg_ParseTuple(buffer_objs[i], "O|p:storage_buffers", &buffer_objs[i], &cycle);
        }
        buffers[i].cycle = cycle != 0;
    }
    GpuPassObject *pass = ok ? gpu_pass_alloc(st, GPU_COMPUTE_PASS) : NULL;
    if (!pass) {
        Py_DECREF(texture_items);
        Py_DECREF(buffer_items);
        return NULL;
    }
    pass->write_textures = num_textures;
    pass->write_buffers = num_buffers;
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    ok = gpu_command_outside_pass(self, &err);
    for (Uint32 i = 0; ok && i < num_textures; i++) {
        GpuObject *tex =
            gpu_texture(st, texture_objs[i], self,
                        SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE |
                            SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE,
                        &err);
        ok = tex && gpu_texture_subresource(tex, textures[i].mip_level, textures[i].layer, &err);
        textures[i].texture = ok ? (SDL_GPUTexture *)tex->ptr : NULL;
    }
    for (Uint32 i = 0; ok && i < num_buffers; i++) {
        GpuObject *buf =
            gpu_buffer(st, buffer_objs[i], self, SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, &err);
        ok = buf != NULL;
        buffers[i].buffer = ok ? (SDL_GPUBuffer *)buf->ptr : NULL;
    }
    if (ok) {
        SDL_ClearError();
        gpu_pass_start(pass, self,
                       SDL_BeginGPUComputePass((SDL_GPUCommandBuffer *)self->ptr, textures,
                                               num_textures, buffers, num_buffers),
                       st, &err);
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(texture_items);
    Py_DECREF(buffer_items);
    return gpu_pass_created(pass, &err);
}

PyDoc_STRVAR(CommandBuffer_begin_copy_pass_doc,
             "begin_copy_pass() -> CopyPass\n\nBegin copying data between buffers and textures.");

static PyObject *
CommandBuffer_begin_copy_pass(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuPassObject *pass = gpu_pass_alloc(st, GPU_COPY_PASS);
    if (!pass) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_command_outside_pass(self, &err)) {
        SDL_ClearError();
        gpu_pass_start(pass, self, SDL_BeginGPUCopyPass((SDL_GPUCommandBuffer *)self->ptr), st,
                       &err);
    }
    PYSDL3_UNLOCK(st);
    return gpu_pass_created(pass, &err);
}

static PyObject *
gpu_push_uniform(PyObject *self_obj, PyObject *args, PyObject *kwds, int stage)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"slot", "data", NULL};
    Uint32 slot;
    Py_buffer data;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&y*:push_uniform_data", kwlist, gpu_u32, &slot,
                                     &data)) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    if (slot >= GPU_MAX_UNIFORM_SLOTS) {
        gpu_fail_value(&err, "uniform slot must be at most 3");
    } else if (data.len < 1 || data.len > GPU_MAX_UNIFORM_SIZE) {
        gpu_fail_value(&err, "uniform data must be 1 to 32768 bytes long");
    } else {
        PYSDL3_LOCK(st);
        if (gpu_command_recording(self, &err)) {
            SDL_GPUCommandBuffer *cmd = (SDL_GPUCommandBuffer *)self->ptr;
            Uint32 length = (Uint32)data.len;
            if (stage == GPU_STAGE_VERTEX) {
                SDL_PushGPUVertexUniformData(cmd, slot, data.buf, length);
            } else if (stage == GPU_STAGE_FRAGMENT) {
                SDL_PushGPUFragmentUniformData(cmd, slot, data.buf, length);
            } else {
                SDL_PushGPUComputeUniformData(cmd, slot, data.buf, length);
            }
        }
        PYSDL3_UNLOCK(st);
    }
    PyBuffer_Release(&data);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(CommandBuffer_push_vertex_uniform_data_doc,
             "push_vertex_uniform_data(slot: int, data: bytes) -> None\n\n"
             "Set the vertex shader uniforms of a slot (std140 layout) for the next draws.");

static PyObject *
CommandBuffer_push_vertex_uniform_data(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_push_uniform(self, args, kwds, GPU_STAGE_VERTEX);
}

PyDoc_STRVAR(CommandBuffer_push_fragment_uniform_data_doc,
             "push_fragment_uniform_data(slot: int, data: bytes) -> None\n\n"
             "Set the fragment shader uniforms of a slot (std140 layout) for the next draws.");

static PyObject *
CommandBuffer_push_fragment_uniform_data(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_push_uniform(self, args, kwds, GPU_STAGE_FRAGMENT);
}

PyDoc_STRVAR(CommandBuffer_push_compute_uniform_data_doc,
             "push_compute_uniform_data(slot: int, data: bytes) -> None\n\n"
             "Set the compute shader uniforms of a slot (std140 layout) for the next dispatches.");

static PyObject *
CommandBuffer_push_compute_uniform_data(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_push_uniform(self, args, kwds, GPU_STAGE_COMPUTE);
}

PyDoc_STRVAR(CommandBuffer_generate_mipmaps_doc,
             "generate_mipmaps(texture: Texture) -> None\n\n"
             "Fill the lower mip levels from level 0. The texture needs more than one level and\n"
             "both SAMPLER and COLOR_TARGET usage. Not allowed during a pass.");

static PyObject *
CommandBuffer_generate_mipmaps(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"texture", NULL};
    PyObject *texture_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:generate_mipmaps", kwlist, &texture_obj)) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    GpuObject *tex = gpu_command_outside_pass(self, &err)
                         ? gpu_texture(st, texture_obj, self, SDL_GPU_TEXTUREUSAGE_SAMPLER, &err)
                         : NULL;
    if (tex) {
        if (tex->u.texture.levels < 2 ||
            !(tex->u.texture.usage & SDL_GPU_TEXTUREUSAGE_COLOR_TARGET)) {
            gpu_fail_value(&err, "generate_mipmaps() needs several levels and COLOR_TARGET usage");
        } else {
            SDL_GenerateMipmapsForGPUTexture((SDL_GPUCommandBuffer *)self->ptr,
                                             (SDL_GPUTexture *)tex->ptr);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(CommandBuffer_enter_doc, "__enter__() -> CommandBuffer\n\nReturn self: the block "
                                      "submits on success and cancels on error.");

static PyObject *
CommandBuffer_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    gpu_command_recording((GpuObject *)self_obj, &err);
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : Py_NewRef(self_obj);
}

PyDoc_STRVAR(CommandBuffer_exit_doc,
             "__exit__(exc_type, exc_value, traceback) -> None\n\n"
             "Submit if the block succeeded. If it raised, cancel, or submit when a swapchain\n"
             "texture was acquired, because SDL forbids cancelling then. Does nothing if the\n"
             "CommandBuffer was already submitted or cancelled.");

static PyObject *
CommandBuffer_exit(PyObject *self_obj, PyObject *args)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    PyObject *exc_type = Py_None;
    PyObject *exc_value = Py_None;
    PyObject *traceback = Py_None;
    if (!PyArg_UnpackTuple(args, "__exit__", 0, 3, &exc_type, &exc_value, &traceback)) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (self->ptr && gpu_command_thread(self, &err)) {
        if (exc_type != Py_None) {
            gpu_command_dispose(self, GPU_CMD_CANCELLED, false);
        } else if (self->u.command.pass) {
            gpu_command_dispose(self, GPU_CMD_CANCELLED, false);
            gpu_fail_value(&err, "a pass was still in progress at the end of the with block");
        } else {
            gpu_command_submit(st, self, NULL, &err);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

static PyObject *
CommandBuffer_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuObject *self = (GpuObject *)self_obj;
    PYSDL3_LOCK(st);
    const char *state = self->ptr ? "recording" : gpu_command_end_names[self->u.command.end];
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromFormat("<CommandBuffer %s>", state);
}

static PyMethodDef CommandBuffer_methods[] = {
    {"submit", CommandBuffer_submit, METH_NOARGS, CommandBuffer_submit_doc},
    {"submit_and_acquire_fence", CommandBuffer_submit_and_acquire_fence, METH_NOARGS,
     CommandBuffer_submit_and_acquire_fence_doc},
    {"cancel", CommandBuffer_cancel, METH_NOARGS, CommandBuffer_cancel_doc},
    GPU_KW_METHOD(CommandBuffer, wait_and_acquire_swapchain_texture),
    GPU_KW_METHOD(CommandBuffer, begin_render_pass),
    GPU_KW_METHOD(CommandBuffer, begin_compute_pass),
    {"begin_copy_pass", CommandBuffer_begin_copy_pass, METH_NOARGS,
     CommandBuffer_begin_copy_pass_doc},
    GPU_KW_METHOD(CommandBuffer, push_vertex_uniform_data),
    GPU_KW_METHOD(CommandBuffer, push_fragment_uniform_data),
    GPU_KW_METHOD(CommandBuffer, push_compute_uniform_data),
    GPU_KW_METHOD(CommandBuffer, generate_mipmaps),
    {"__enter__", CommandBuffer_enter, METH_NOARGS, CommandBuffer_enter_doc},
    {"__exit__", CommandBuffer_exit, METH_VARARGS, CommandBuffer_exit_doc},
    {NULL, NULL, 0, NULL}};

/* ---- Passes: shared behaviour --------------------------------------------- */

static void
GpuPass_dealloc(PyObject *self_obj)
{
    GpuPassObject *self = (GpuPassObject *)self_obj;
    PyTypeObject *type = Py_TYPE(self_obj);
    ModuleState *st = pysdl3_state(self_obj);
    if (st) {
        PYSDL3_LOCK(st);
        if (self->ptr) {
            /* Dropped without end(): end it, or the CommandBuffer would be stuck.
               From another thread, keep off a command pool in use (see
               gpu_command_dispose). */
            GpuObject *cmd = self->command;
            bool take = cmd->u.command.thread != PyThread_get_thread_ident();
            if (take) {
                SDL_LockRWLockForWriting(cmd->device->blocking);
            }
            gpu_command_end_pass(cmd);
            if (take) {
                SDL_UnlockRWLock(cmd->device->blocking);
            }
        }
        PYSDL3_UNLOCK(st);
    }
    Py_XDECREF((PyObject *)self->pipeline);
    Py_XDECREF((PyObject *)self->command);
    type->tp_free(self_obj);
    Py_DECREF(type);
}

PyDoc_STRVAR(GpuPass_end_doc, "end() -> None\n\nEnd the pass. Ending twice is allowed.");

static PyObject *
GpuPass_end(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (self->ptr && gpu_command_thread(self->command, &err)) {
        gpu_command_end_pass(self->command);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

static PyObject *
GpuPass_enter(PyObject *self_obj, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    (void)gpu_pass_command((GpuPassObject *)self_obj, &err);
    PYSDL3_UNLOCK(st);
    return err.type ? gpu_raise(&err) : Py_NewRef(self_obj);
}

PyDoc_STRVAR(GpuPass_exit_doc, "__exit__(exc_type, exc_value, traceback) -> None\n\n"
                               "End the pass, also when the block raised.");

static PyObject *
GpuPass_exit(PyObject *self_obj, PyObject *Py_UNUSED(args))
{
    return GpuPass_end(self_obj, NULL);
}

static PyObject *
GpuPass_repr(PyObject *self_obj)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    PYSDL3_LOCK(st);
    bool open = self->ptr != NULL;
    PYSDL3_UNLOCK(st);
    return PyUnicode_FromFormat("<%s %s>", gpu_kind_names[self->kind], open ? "open" : "ended");
}

#define GPU_PASS_METHODS                                                                           \
    {"end", GpuPass_end, METH_NOARGS, GpuPass_end_doc},                                            \
        {"__enter__", GpuPass_enter, METH_NOARGS, Gpu_enter_doc},                                  \
        {"__exit__", GpuPass_exit, METH_VARARGS, GpuPass_exit_doc},                                \
    {                                                                                              \
        NULL, NULL, 0, NULL                                                                        \
    }

#define GPU_BINDING(stage, resource) (((stage) * GPU_RES_COUNT) + (resource))

/* Bind samplers, storage textures or storage buffers to a shader stage. */
static PyObject *
gpu_bind_resources(PyObject *self_obj, PyObject *args, PyObject *kwds, int stage, int resource)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"first_slot", "bindings", NULL};
    Uint32 first;
    PyObject *bindings;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O:bind", kwlist, gpu_u32, &first, &bindings)) {
        return NULL;
    }
    const Uint32 max = resource == GPU_RES_SAMPLER ? GPU_MAX_SAMPLERS : GPU_MAX_STORAGE;
    PyObject *items = gpu_items(bindings, max, "bindings");
    if (!items) {
        return NULL;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    PyObject *objs[GPU_MAX_SAMPLERS] = {NULL};
    PyObject *samplers[GPU_MAX_SAMPLERS] = {NULL};
    bool ok = true;
    if (first > max || count > max - first) {
        PyErr_Format(PyExc_ValueError, "only slots 0 to %u exist", (unsigned int)(max - 1));
        ok = false;
    }
    for (Uint32 i = 0; ok && i < count; i++) {
        objs[i] = PyTuple_GET_ITEM(items, i);
        if (resource == GPU_RES_SAMPLER) {
            ok = gpu_check_tuple(objs[i], "sampler binding") &&
                 PyArg_ParseTuple(objs[i], "OO:sampler binding", &objs[i], &samplers[i]);
        }
    }
    if (!ok) {
        Py_DECREF(items);
        return NULL;
    }
    SDL_GPUTextureSamplerBinding pairs[GPU_MAX_SAMPLERS];
    SDL_GPUTexture *textures[GPU_MAX_STORAGE] = {NULL};
    SDL_GPUBuffer *buffers[GPU_MAX_STORAGE] = {NULL};
    SDL_zeroa(pairs);
    GpuPassObject *pass = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    GpuObject *cmd = gpu_pass_command(pass, &err);
    ok = cmd != NULL;
    for (Uint32 i = 0; ok && i < count; i++) {
        GpuObject *obj = NULL;
        if (resource == GPU_RES_SAMPLER) {
            obj = gpu_texture(st, objs[i], cmd, SDL_GPU_TEXTUREUSAGE_SAMPLER, &err);
            GpuObject *sampler = gpu_object(st, samplers[i], GPU_SAMPLER, cmd->device, &err);
            if (obj && obj->u.texture.samples != SDL_GPU_SAMPLECOUNT_1) {
                gpu_fail_value(&err, "multisample textures cannot be sampled");
            }
            pairs[i].texture = obj ? (SDL_GPUTexture *)obj->ptr : NULL;
            pairs[i].sampler = sampler ? (SDL_GPUSampler *)sampler->ptr : NULL;
        } else if (resource == GPU_RES_TEXTURE) {
            obj = gpu_texture(st, objs[i], cmd,
                              stage == GPU_STAGE_COMPUTE
                                  ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ |
                                        SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE
                                  : SDL_GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ,
                              &err);
            textures[i] = obj ? (SDL_GPUTexture *)obj->ptr : NULL;
        } else {
            obj = gpu_buffer(st, objs[i], cmd,
                             stage == GPU_STAGE_COMPUTE ? SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ
                                                        : SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                             &err);
            buffers[i] = obj ? (SDL_GPUBuffer *)obj->ptr : NULL;
        }
        ok = !err.type;
    }
    if (ok && count) {
        SDL_GPURenderPass *render = (SDL_GPURenderPass *)pass->ptr;
        SDL_GPUComputePass *compute = (SDL_GPUComputePass *)pass->ptr;
        switch (GPU_BINDING(stage, resource)) {
        case GPU_BINDING(GPU_STAGE_VERTEX, GPU_RES_SAMPLER):
            SDL_BindGPUVertexSamplers(render, first, pairs, count);
            break;
        case GPU_BINDING(GPU_STAGE_VERTEX, GPU_RES_TEXTURE):
            SDL_BindGPUVertexStorageTextures(render, first, textures, count);
            break;
        case GPU_BINDING(GPU_STAGE_VERTEX, GPU_RES_BUFFER):
            SDL_BindGPUVertexStorageBuffers(render, first, buffers, count);
            break;
        case GPU_BINDING(GPU_STAGE_FRAGMENT, GPU_RES_SAMPLER):
            SDL_BindGPUFragmentSamplers(render, first, pairs, count);
            break;
        case GPU_BINDING(GPU_STAGE_FRAGMENT, GPU_RES_TEXTURE):
            SDL_BindGPUFragmentStorageTextures(render, first, textures, count);
            break;
        case GPU_BINDING(GPU_STAGE_FRAGMENT, GPU_RES_BUFFER):
            SDL_BindGPUFragmentStorageBuffers(render, first, buffers, count);
            break;
        case GPU_BINDING(GPU_STAGE_COMPUTE, GPU_RES_SAMPLER):
            SDL_BindGPUComputeSamplers(compute, first, pairs, count);
            break;
        case GPU_BINDING(GPU_STAGE_COMPUTE, GPU_RES_TEXTURE):
            SDL_BindGPUComputeStorageTextures(compute, first, textures, count);
            break;
        default:
            SDL_BindGPUComputeStorageBuffers(compute, first, buffers, count);
            break;
        }
        /* A compute pass has a single stage, tracked in row 0. */
        pass->bound[stage == GPU_STAGE_FRAGMENT][resource] |= gpu_mask(count) << first;
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(items);
    return gpu_none_or_raise(&err);
}

#define GPU_BIND_METHOD(cls, name, stage, resource, doc)                                           \
    PyDoc_STRVAR(cls##_##name##_doc, #name doc);                                                   \
    static PyObject *cls##_##name(PyObject *self, PyObject *args, PyObject *kwds)                  \
    {                                                                                              \
        return gpu_bind_resources(self, args, kwds, stage, resource);                              \
    }

GPU_BIND_METHOD(RenderPass, bind_vertex_samplers, GPU_STAGE_VERTEX, GPU_RES_SAMPLER,
                "(first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]) -> None\n\n"
                "Bind texture and sampler pairs to the vertex shader.")
GPU_BIND_METHOD(RenderPass, bind_vertex_storage_textures, GPU_STAGE_VERTEX, GPU_RES_TEXTURE,
                "(first_slot: int, bindings: Iterable[Texture]) -> None\n\n"
                "Bind storage textures to the vertex shader.")
GPU_BIND_METHOD(RenderPass, bind_vertex_storage_buffers, GPU_STAGE_VERTEX, GPU_RES_BUFFER,
                "(first_slot: int, bindings: Iterable[Buffer]) -> None\n\n"
                "Bind storage buffers to the vertex shader.")
GPU_BIND_METHOD(RenderPass, bind_fragment_samplers, GPU_STAGE_FRAGMENT, GPU_RES_SAMPLER,
                "(first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]) -> None\n\n"
                "Bind texture and sampler pairs to the fragment shader.")
GPU_BIND_METHOD(RenderPass, bind_fragment_storage_textures, GPU_STAGE_FRAGMENT, GPU_RES_TEXTURE,
                "(first_slot: int, bindings: Iterable[Texture]) -> None\n\n"
                "Bind storage textures to the fragment shader.")
GPU_BIND_METHOD(RenderPass, bind_fragment_storage_buffers, GPU_STAGE_FRAGMENT, GPU_RES_BUFFER,
                "(first_slot: int, bindings: Iterable[Buffer]) -> None\n\n"
                "Bind storage buffers to the fragment shader.")
GPU_BIND_METHOD(ComputePass, bind_samplers, GPU_STAGE_COMPUTE, GPU_RES_SAMPLER,
                "(first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]) -> None\n\n"
                "Bind texture and sampler pairs.")
GPU_BIND_METHOD(ComputePass, bind_storage_textures, GPU_STAGE_COMPUTE, GPU_RES_TEXTURE,
                "(first_slot: int, bindings: Iterable[Texture]) -> None\n\n"
                "Bind read-only storage textures.")
GPU_BIND_METHOD(ComputePass, bind_storage_buffers, GPU_STAGE_COMPUTE, GPU_RES_BUFFER,
                "(first_slot: int, bindings: Iterable[Buffer]) -> None\n\n"
                "Bind read-only storage buffers.")

/* SDL dereferences missing bindings, so check them before drawing. */
static bool
gpu_bindings_ready(const GpuPassObject *pass, GpuError *err)
{
    if (!pass->pipeline) {
        return gpu_fail_value(err, "no pipeline is bound");
    }
    if (!pass->pipeline->ptr) {
        /* Metal frees a released pipeline at once, while the pass still uses it. */
        return gpu_fail_value(err, "the bound pipeline is closed");
    }
    for (int stage = 0; stage < 2; stage++) {
        for (int i = 0; i < GPU_RES_COUNT; i++) {
            if (pass->need[stage][i] & ~pass->bound[stage][i]) {
                return gpu_fail_value(err, "a sampler, storage texture or storage buffer that the "
                                           "pipeline uses is not bound");
            }
        }
    }
    return true;
}

/* ---- RenderPass ------------------------------------------------------------ */

PyDoc_STRVAR(RenderPass_bind_graphics_pipeline_doc,
             "bind_graphics_pipeline(pipeline: GraphicsPipeline) -> None\n\n"
             "Use a pipeline for the next draws. Its target formats and sample count must match\n"
             "the targets of the pass.");

static PyObject *
RenderPass_bind_graphics_pipeline(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"pipeline", NULL};
    PyObject *pipeline_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:bind_graphics_pipeline", kwlist,
                                     &pipeline_obj)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    GpuObject *previous = NULL;
    PYSDL3_LOCK(st);
    GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *pipeline =
        cmd ? gpu_object(st, pipeline_obj, GPU_GRAPHICS_PIPELINE, cmd->device, &err) : NULL;
    if (pipeline) {
        SDL_BindGPUGraphicsPipeline((SDL_GPURenderPass *)self->ptr,
                                    (SDL_GPUGraphicsPipeline *)pipeline->ptr);
        SDL_memcpy(self->need, pipeline->u.graphics.need, sizeof self->need);
        self->need_vertex_slots = pipeline->u.graphics.vertex_slots;
        previous = self->pipeline;
        self->pipeline = (GpuObject *)Py_NewRef(pipeline_obj);
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF((PyObject *)previous);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_set_viewport_doc,
             "set_viewport(x: float, y: float, w: float, h: float, min_depth: float = 0.0, "
             "max_depth: float = 1.0) -> None\n\nSet the viewport of the next draws.");

static PyObject *
RenderPass_set_viewport(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"x", "y", "w", "h", "min_depth", "max_depth", NULL};
    SDL_GPUViewport v = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ffff|ff:set_viewport", kwlist, &v.x, &v.y, &v.w,
                                     &v.h, &v.min_depth, &v.max_depth)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    if (cmd) {
        if (!(v.w > 0.0F && v.h > 0.0F)) {
            gpu_fail_value(&err, "viewport width and height must be positive");
        } else if (!(v.min_depth >= 0.0F && v.min_depth <= 1.0F && v.max_depth >= 0.0F &&
                     v.max_depth <= 1.0F)) {
            gpu_fail_value(&err, "viewport depths must be between 0 and 1");
        } else if (cmd->device->debug &&
                   (v.x + v.w > (float)self->max_width || v.y + v.h > (float)self->max_height)) {
            gpu_fail_value(&err, "viewport exceeds the render targets");
        } else {
            SDL_SetGPUViewport((SDL_GPURenderPass *)self->ptr, &v);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_set_scissor_doc,
             "set_scissor(x: int, y: int, w: int, h: int) -> None\n\n"
             "Limit the next draws to a rectangle inside the render targets.");

static PyObject *
RenderPass_set_scissor(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"x", "y", "w", "h", NULL};
    SDL_Rect r;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "iiii:set_scissor", kwlist, &r.x, &r.y, &r.w,
                                     &r.h)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err)) {
        if (r.x < 0 || r.y < 0 || r.w < 0 || r.h < 0 ||
            (Uint64)r.x + (Uint64)r.w > self->max_width ||
            (Uint64)r.y + (Uint64)r.h > self->max_height) {
            gpu_fail_value(&err, "scissor rectangle is outside the render targets");
        } else {
            SDL_SetGPUScissor((SDL_GPURenderPass *)self->ptr, &r);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_set_blend_constants_doc,
             "set_blend_constants(r: float, g: float, b: float, a: float) -> None\n\n"
             "Set the color used by the CONSTANT_COLOR blend factors.");

static PyObject *
RenderPass_set_blend_constants(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"r", "g", "b", "a", NULL};
    SDL_FColor color;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ffff:set_blend_constants", kwlist, &color.r,
                                     &color.g, &color.b, &color.a)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err)) {
        SDL_SetGPUBlendConstants((SDL_GPURenderPass *)self->ptr, color);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_set_stencil_reference_doc,
             "set_stencil_reference(reference: int) -> None\n\n"
             "Set the stencil reference value (0-255) of the next draws.");

static PyObject *
RenderPass_set_stencil_reference(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"reference", NULL};
    Uint32 reference;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&:set_stencil_reference", kwlist, gpu_u32,
                                     &reference) ||
        !gpu_check_max(reference, 0xFF, "reference")) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err)) {
        SDL_SetGPUStencilReference((SDL_GPURenderPass *)self->ptr, (Uint8)reference);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_bind_vertex_buffers_doc,
             "bind_vertex_buffers(first_slot: int, bindings) -> None\n\n"
             "Bind vertex buffers, each a Buffer or a (buffer, offset) tuple, to consecutive\n"
             "slots.");

static PyObject *
RenderPass_bind_vertex_buffers(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"first_slot", "bindings", NULL};
    Uint32 first;
    PyObject *bindings;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&O:bind_vertex_buffers", kwlist, gpu_u32, &first,
                                     &bindings)) {
        return NULL;
    }
    PyObject *items = gpu_items(bindings, GPU_MAX_VERTEX_BUFFERS, "vertex buffers");
    if (!items) {
        return NULL;
    }
    Uint32 count = (Uint32)PyTuple_GET_SIZE(items);
    PyObject *objs[GPU_MAX_VERTEX_BUFFERS] = {NULL};
    SDL_GPUBufferBinding native[GPU_MAX_VERTEX_BUFFERS];
    SDL_zeroa(native);
    bool ok = true;
    if (first > GPU_MAX_VERTEX_BUFFERS || count > GPU_MAX_VERTEX_BUFFERS - first) {
        PyErr_SetString(PyExc_ValueError, "only slots 0 to 15 exist");
        ok = false;
    }
    for (Uint32 i = 0; ok && i < count; i++) {
        objs[i] = PyTuple_GET_ITEM(items, i);
        if (PyTuple_Check(objs[i])) {
            ok = PyArg_ParseTuple(objs[i], "OO&:vertex buffer", &objs[i], gpu_u32,
                                  &native[i].offset);
        }
    }
    if (!ok) {
        Py_DECREF(items);
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    ok = cmd != NULL;
    for (Uint32 i = 0; ok && i < count; i++) {
        GpuObject *buf = gpu_buffer(st, objs[i], cmd, SDL_GPU_BUFFERUSAGE_VERTEX, &err);
        if (buf && native[i].offset >= buf->u.buffer.size) {
            gpu_fail_value(&err, "offset is outside the Buffer");
        }
        native[i].buffer = buf ? (SDL_GPUBuffer *)buf->ptr : NULL;
        ok = !err.type;
    }
    if (ok && count) {
        SDL_BindGPUVertexBuffers((SDL_GPURenderPass *)self->ptr, first, native, count);
        self->bound_vertex_slots |= gpu_mask(count) << first;
    }
    PYSDL3_UNLOCK(st);
    Py_DECREF(items);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_bind_index_buffer_doc,
             "bind_index_buffer(buffer: Buffer, index_element_size: int, offset: int = 0) -> None"
             "\n\nBind the indices of draw_indexed_primitives(); index_element_size is a\n"
             "GPU_INDEXELEMENTSIZE_* value.");

static PyObject *
RenderPass_bind_index_buffer(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"buffer", "index_element_size", "offset", NULL};
    PyObject *buffer_obj;
    Uint32 size;
    SDL_GPUBufferBinding binding;
    SDL_zero(binding);
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OO&|O&:bind_index_buffer", kwlist, &buffer_obj,
                                     gpu_u32, &size, gpu_u32, &binding.offset) ||
        !gpu_check_enum(size, 0, SDL_GPU_INDEXELEMENTSIZE_32BIT, "index element size")) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *buf = cmd ? gpu_buffer(st, buffer_obj, cmd, SDL_GPU_BUFFERUSAGE_INDEX, &err) : NULL;
    if (buf) {
        Uint32 align = size == SDL_GPU_INDEXELEMENTSIZE_16BIT ? 2 : 4;
        if (binding.offset >= buf->u.buffer.size || binding.offset % align) {
            gpu_fail_value(&err, "offset is outside the Buffer or not aligned to the index size");
        } else {
            binding.buffer = (SDL_GPUBuffer *)buf->ptr;
            SDL_BindGPUIndexBuffer((SDL_GPURenderPass *)self->ptr, &binding,
                                   (SDL_GPUIndexElementSize)size);
            self->has_index_buffer = true;
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

static bool
gpu_draw_ready(const GpuPassObject *pass, bool indexed, GpuError *err)
{
    if (!gpu_bindings_ready(pass, err)) {
        return false;
    }
    if (pass->need_vertex_slots & ~pass->bound_vertex_slots) {
        return gpu_fail_value(err, "a vertex buffer that the pipeline uses is not bound");
    }
    if (indexed && !pass->has_index_buffer) {
        return gpu_fail_value(err, "no index buffer is bound");
    }
    return true;
}

PyDoc_STRVAR(RenderPass_draw_primitives_doc,
             "draw_primitives(num_vertices: int, num_instances: int = 1, first_vertex: int = 0, "
             "first_instance: int = 0) -> None\n\n"
             "Draw with the bound pipeline. As in SDL, reading vertices past the end of a buffer\n"
             "is not detected.");

static PyObject *
RenderPass_draw_primitives(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"num_vertices", "num_instances", "first_vertex", "first_instance",
                             NULL};
    Uint32 v[4] = {0, 1, 0, 0};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|O&O&O&:draw_primitives", kwlist, gpu_u32,
                                     &v[0], gpu_u32, &v[1], gpu_u32, &v[2], gpu_u32, &v[3])) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err) && gpu_draw_ready(self, false, &err)) {
        SDL_DrawGPUPrimitives((SDL_GPURenderPass *)self->ptr, v[0], v[1], v[2], v[3]);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_draw_indexed_primitives_doc,
             "draw_indexed_primitives(num_indices: int, num_instances: int = 1, "
             "first_index: int = 0, vertex_offset: int = 0, "
             "first_instance: int = 0) -> None\n\n"
             "Draw with the bound pipeline and index buffer.");

static PyObject *
RenderPass_draw_indexed_primitives(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"num_indices",   "num_instances",  "first_index",
                             "vertex_offset", "first_instance", NULL};
    Uint32 v[4] = {0, 1, 0, 0};
    int vertex_offset = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|O&O&iO&:draw_indexed_primitives", kwlist,
                                     gpu_u32, &v[0], gpu_u32, &v[1], gpu_u32, &v[2], &vertex_offset,
                                     gpu_u32, &v[3])) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err) && gpu_draw_ready(self, true, &err)) {
        SDL_DrawGPUIndexedPrimitives((SDL_GPURenderPass *)self->ptr, v[0], v[1], v[2],
                                     vertex_offset, v[3]);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

/* Validate the buffer of an indirect command. st->lock held. */
static GpuObject *
gpu_indirect_buffer(ModuleState *st, PyObject *obj, const GpuObject *cmd, Uint32 offset,
                    Uint64 size, GpuError *err)
{
    GpuObject *buf = gpu_buffer(st, obj, cmd, SDL_GPU_BUFFERUSAGE_INDIRECT, err);
    if (buf && (offset % 4 || offset + size > buf->u.buffer.size)) {
        gpu_fail_value(err, "indirect commands are outside the Buffer or not 4-byte aligned");
        return NULL;
    }
    return buf;
}

static PyObject *
gpu_draw_indirect(PyObject *self_obj, PyObject *args, PyObject *kwds, bool indexed)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"buffer", "offset", "draw_count", NULL};
    PyObject *buffer_obj;
    Uint32 offset = 0;
    Uint32 count = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|O&O&:draw_indirect", kwlist, &buffer_obj,
                                     gpu_u32, &offset, gpu_u32, &count)) {
        return NULL;
    }
    const Uint64 stride =
        indexed ? sizeof(SDL_GPUIndexedIndirectDrawCommand) : sizeof(SDL_GPUIndirectDrawCommand);
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    if (cmd && gpu_draw_ready(self, indexed, &err)) {
        GpuObject *buf = gpu_indirect_buffer(st, buffer_obj, cmd, offset, stride * count, &err);
        if (buf && indexed) {
            SDL_DrawGPUIndexedPrimitivesIndirect((SDL_GPURenderPass *)self->ptr,
                                                 (SDL_GPUBuffer *)buf->ptr, offset, count);
        } else if (buf) {
            SDL_DrawGPUPrimitivesIndirect((SDL_GPURenderPass *)self->ptr, (SDL_GPUBuffer *)buf->ptr,
                                          offset, count);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(RenderPass_draw_primitives_indirect_doc,
             "draw_primitives_indirect(buffer: Buffer, offset: int = 0, draw_count: int = 1)"
             " -> None\n\nDraw with parameters read from a buffer: 4 uint32 per draw\n"
             "(num_vertices, num_instances, first_vertex, first_instance).");

static PyObject *
RenderPass_draw_primitives_indirect(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_draw_indirect(self, args, kwds, false);
}

PyDoc_STRVAR(RenderPass_draw_indexed_primitives_indirect_doc,
             "draw_indexed_primitives_indirect(buffer: Buffer, offset: int = 0, "
             "draw_count: int = 1) -> None\n\n"
             "Draw with parameters read from a buffer: 5 32-bit integers per draw (num_indices,\n"
             "num_instances, first_index, signed vertex_offset, first_instance).");

static PyObject *
RenderPass_draw_indexed_primitives_indirect(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_draw_indirect(self, args, kwds, true);
}

static PyMethodDef RenderPass_methods[] = {
    GPU_KW_METHOD(RenderPass, bind_graphics_pipeline),
    GPU_KW_METHOD(RenderPass, set_viewport),
    GPU_KW_METHOD(RenderPass, set_scissor),
    GPU_KW_METHOD(RenderPass, set_blend_constants),
    GPU_KW_METHOD(RenderPass, set_stencil_reference),
    GPU_KW_METHOD(RenderPass, bind_vertex_buffers),
    GPU_KW_METHOD(RenderPass, bind_index_buffer),
    GPU_KW_METHOD(RenderPass, bind_vertex_samplers),
    GPU_KW_METHOD(RenderPass, bind_vertex_storage_textures),
    GPU_KW_METHOD(RenderPass, bind_vertex_storage_buffers),
    GPU_KW_METHOD(RenderPass, bind_fragment_samplers),
    GPU_KW_METHOD(RenderPass, bind_fragment_storage_textures),
    GPU_KW_METHOD(RenderPass, bind_fragment_storage_buffers),
    GPU_KW_METHOD(RenderPass, draw_primitives),
    GPU_KW_METHOD(RenderPass, draw_indexed_primitives),
    GPU_KW_METHOD(RenderPass, draw_primitives_indirect),
    GPU_KW_METHOD(RenderPass, draw_indexed_primitives_indirect),
    GPU_PASS_METHODS};

/* ---- ComputePass ------------------------------------------------------------ */

PyDoc_STRVAR(ComputePass_bind_compute_pipeline_doc,
             "bind_compute_pipeline(pipeline: ComputePipeline) -> None\n\n"
             "Use a pipeline for the next dispatches.");

static PyObject *
ComputePass_bind_compute_pipeline(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"pipeline", NULL};
    PyObject *pipeline_obj;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O:bind_compute_pipeline", kwlist,
                                     &pipeline_obj)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    GpuObject *previous = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *pipeline =
        cmd ? gpu_object(st, pipeline_obj, GPU_COMPUTE_PIPELINE, cmd->device, &err) : NULL;
    if (pipeline) {
        const GpuComputeInfo *info = &pipeline->u.compute;
        if (info->write_textures > self->write_textures ||
            info->write_buffers > self->write_buffers) {
            gpu_fail_value(&err, "the pipeline writes more textures or buffers than were given to "
                                 "begin_compute_pass()");
        } else {
            SDL_BindGPUComputePipeline((SDL_GPUComputePass *)self->ptr,
                                       (SDL_GPUComputePipeline *)pipeline->ptr);
            SDL_memcpy(self->need[0], info->need, sizeof self->need[0]);
            previous = self->pipeline;
            self->pipeline = (GpuObject *)Py_NewRef(pipeline_obj);
        }
    }
    PYSDL3_UNLOCK(st);
    Py_XDECREF((PyObject *)previous);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(ComputePass_dispatch_doc,
             "dispatch(groupcount_x: int, groupcount_y: int = 1, groupcount_z: int = 1) -> None"
             "\n\nRun the bound pipeline on a grid of workgroups.");

static PyObject *
ComputePass_dispatch(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"groupcount_x", "groupcount_y", "groupcount_z", NULL};
    Uint32 v[3] = {0, 1, 1};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O&|O&O&:dispatch", kwlist, gpu_u32, &v[0],
                                     gpu_u32, &v[1], gpu_u32, &v[2])) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    if (gpu_pass_command(self, &err) && gpu_bindings_ready(self, &err)) {
        SDL_DispatchGPUCompute((SDL_GPUComputePass *)self->ptr, v[0], v[1], v[2]);
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(ComputePass_dispatch_indirect_doc,
             "dispatch_indirect(buffer: Buffer, offset: int = 0) -> None\n\n"
             "Run the bound pipeline with the 3 uint32 workgroup counts read from a buffer.");

static PyObject *
ComputePass_dispatch_indirect(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"buffer", "offset", NULL};
    PyObject *buffer_obj;
    Uint32 offset = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "O|O&:dispatch_indirect", kwlist, &buffer_obj,
                                     gpu_u32, &offset)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    if (cmd && gpu_bindings_ready(self, &err)) {
        GpuObject *buf = gpu_indirect_buffer(st, buffer_obj, cmd, offset,
                                             sizeof(SDL_GPUIndirectDispatchCommand), &err);
        if (buf) {
            SDL_DispatchGPUComputeIndirect((SDL_GPUComputePass *)self->ptr,
                                           (SDL_GPUBuffer *)buf->ptr, offset);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

static PyMethodDef ComputePass_methods[] = {GPU_KW_METHOD(ComputePass, bind_compute_pipeline),
                                            GPU_KW_METHOD(ComputePass, bind_samplers),
                                            GPU_KW_METHOD(ComputePass, bind_storage_textures),
                                            GPU_KW_METHOD(ComputePass, bind_storage_buffers),
                                            GPU_KW_METHOD(ComputePass, dispatch),
                                            GPU_KW_METHOD(ComputePass, dispatch_indirect),
                                            GPU_PASS_METHODS};

/* ---- CopyPass ---------------------------------------------------------------- */

/* Part of one mip level; w, h and d may be GPU_UNSET (up to the edge). */
typedef struct {
    Uint32 mip;
    Uint32 layer;
    Uint32 x;
    Uint32 y;
    Uint32 z;
    Uint32 w;
    Uint32 h;
    Uint32 d;
} GpuRegion;

static bool
gpu_span(Uint32 start, Uint32 *count, Uint32 size, Uint32 block)
{
    if (start >= size || start % block) {
        return false;
    }
    if (*count == GPU_UNSET) {
        *count = size - start;
    }
    return *count > 0 && *count <= size - start && (*count % block == 0 || *count == size - start);
}

static bool
gpu_check_region(const GpuObject *tex, GpuRegion *r, GpuError *err)
{
    const GpuTextureInfo *t = &tex->u.texture;
    const bool volume = t->type == SDL_GPU_TEXTURETYPE_3D;
    if (!gpu_texture_subresource(tex, r->mip, volume ? 0 : r->layer, err)) {
        return false;
    }
    Uint32 block_w = 1;
    Uint32 block_h = 1;
    gpu_format_block(t->format, &block_w, &block_h);
    Uint32 depth = volume ? SDL_max(t->layers >> r->mip, 1U) : 1;
    if ((volume && r->layer) || !gpu_span(r->x, &r->w, SDL_max(t->width >> r->mip, 1U), block_w) ||
        !gpu_span(r->y, &r->h, SDL_max(t->height >> r->mip, 1U), block_h) ||
        !gpu_span(r->z, &r->d, depth, 1)) {
        return gpu_fail_value(err, "region is outside the Texture or not aligned to its blocks");
    }
    return true;
}

/* Check that the texels of a region fit in a TransferBuffer at the given layout. */
static bool
gpu_check_layout(const GpuObject *tex, const GpuRegion *r, const GpuObject *buf, Uint32 offset,
                 Uint32 row, Uint32 rows, GpuError *err)
{
    Uint32 block_w = 1;
    Uint32 block_h = 1;
    gpu_format_block(tex->u.texture.format, &block_w, &block_h);
    const Uint64 texel =
        SDL_GPUTextureFormatTexelBlockSize((SDL_GPUTextureFormat)tex->u.texture.format);
    if ((row && (row < r->w || row % block_w)) || (rows && (rows < r->h || rows % block_h))) {
        return gpu_fail_value(err, "pixels_per_row or rows_per_layer is too small or not a "
                                   "multiple of the block size");
    }
    if (offset % texel && !gpu_format_is_depth(tex->u.texture.format)) {
        return gpu_fail_value(err, "offset must be a multiple of the texel size");
    }
    /* Blocks used up to the last one copied. Each size is checked before it is
       multiplied again, so nothing overflows 64 bits. */
    const Uint64 used_w = ((Uint64)r->w + block_w - 1) / block_w;
    const Uint64 used_h = ((Uint64)r->h + block_h - 1) / block_h;
    const Uint64 row_blocks = row ? row / block_w : used_w;
    const Uint64 layer_rows = rows ? rows / block_h : used_h;
    const Uint64 size = buf->u.buffer.size;
    const Uint64 full_rows = (layer_rows * (r->d - 1)) + (used_h - 1);
    if (full_rows > size || full_rows * row_blocks > size ||
        offset + (((full_rows * row_blocks) + used_w) * texel) > size) {
        return gpu_fail_value(err, "the texture data does not fit in the TransferBuffer");
    }
    return true;
}

static SDL_GPUTextureRegion
gpu_native_region(const GpuObject *tex, const GpuRegion *r)
{
    SDL_GPUTextureRegion region;
    region.texture = (SDL_GPUTexture *)tex->ptr;
    region.mip_level = r->mip;
    region.layer = r->layer;
    region.x = r->x;
    region.y = r->y;
    region.z = r->z;
    region.w = r->w;
    region.h = r->h;
    region.d = r->d;
    return region;
}

/* Texture that a copy reads. st->lock held. */
static GpuObject *
gpu_copy_source(ModuleState *st, PyObject *obj, const GpuObject *cmd, GpuError *err)
{
    GpuObject *tex = gpu_texture(st, obj, cmd, 0, err);
    if (tex && tex->u.texture.owner) {
        gpu_fail_value(err, "swapchain textures are write-only");
        return NULL;
    }
    return tex;
}

static GpuObject *
gpu_transfer_buffer(ModuleState *st, PyObject *obj, const GpuObject *cmd, Uint32 usage,
                    GpuError *err)
{
    GpuObject *buf = gpu_object(st, obj, GPU_TRANSFER_BUFFER, cmd->device, err);
    if (buf && buf->u.buffer.usage != usage) {
        gpu_fail_value(err, usage == SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD
                                ? "expected an upload TransferBuffer"
                                : "expected a download TransferBuffer");
        return NULL;
    }
    return buf;
}

/* Texture <-> TransferBuffer copies take the same layout arguments. */
static PyObject *
gpu_copy_texture_data(PyObject *self_obj, PyObject *args, PyObject *kwds, bool upload)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    /* Downloads have no "cycle", the last name. */
    static char *upload_names[] = {"source",
                                   "destination",
                                   "offset",
                                   "pixels_per_row",
                                   "rows_per_layer",
                                   "mip_level",
                                   "layer",
                                   "x",
                                   "y",
                                   "z",
                                   "w",
                                   "h",
                                   "d",
                                   "cycle",
                                   NULL};
    static char *download_names[] = {"source",
                                     "destination",
                                     "offset",
                                     "pixels_per_row",
                                     "rows_per_layer",
                                     "mip_level",
                                     "layer",
                                     "x",
                                     "y",
                                     "z",
                                     "w",
                                     "h",
                                     "d",
                                     NULL};
    PyObject *source;
    PyObject *destination;
    Uint32 offset = 0;
    Uint32 row = 0;
    Uint32 rows = 0;
    GpuRegion r = {0, 0, 0, 0, 0, GPU_UNSET, GPU_UNSET, GPU_UNSET};
    int cycle = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds,
                                     upload ? "OO|$O&O&O&O&O&O&O&O&O&O&O&p:upload_to_texture"
                                            : "OO|$O&O&O&O&O&O&O&O&O&O&O&:download_from_texture",
                                     upload ? upload_names : download_names, &source, &destination,
                                     gpu_u32, &offset, gpu_u32, &row, gpu_u32, &rows, gpu_u32,
                                     &r.mip, gpu_u32, &r.layer, gpu_u32, &r.x, gpu_u32, &r.y,
                                     gpu_u32, &r.z, gpu_u32_or_none, &r.w, gpu_u32_or_none, &r.h,
                                     gpu_u32_or_none, &r.d, &cycle)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *buf = NULL;
    GpuObject *tex = NULL;
    if (cmd && upload) {
        buf = gpu_transfer_buffer(st, source, cmd, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, &err);
        tex = gpu_texture(st, destination, cmd, 0, &err);
    } else if (cmd) {
        tex = gpu_copy_source(st, source, cmd, &err);
        buf = gpu_transfer_buffer(st, destination, cmd, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, &err);
    }
    if (tex && tex->u.texture.samples != SDL_GPU_SAMPLECOUNT_1) {
        gpu_fail_value(&err, "multisample textures cannot be copied to or from buffers");
    }
    if (buf && tex && !err.type && gpu_check_region(tex, &r, &err) &&
        gpu_check_layout(tex, &r, buf, offset, row, rows, &err)) {
        SDL_GPUTextureTransferInfo info;
        info.transfer_buffer = (SDL_GPUTransferBuffer *)buf->ptr;
        info.offset = offset;
        info.pixels_per_row = row;
        info.rows_per_layer = rows;
        SDL_GPUTextureRegion region = gpu_native_region(tex, &r);
        if (upload) {
            SDL_UploadToGPUTexture((SDL_GPUCopyPass *)self->ptr, &info, &region, cycle != 0);
        } else {
            SDL_DownloadFromGPUTexture((SDL_GPUCopyPass *)self->ptr, &region, &info);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(
    CopyPass_upload_to_texture_doc,
    "upload_to_texture(source: TransferBuffer, destination: Texture, *, offset: int = 0, "
    "pixels_per_row: int = 0, rows_per_layer: int = 0, mip_level: int = 0, "
    "layer: int = 0, x: int = 0, y: int = 0, z: int = 0, w: int | None = None, "
    "h: int | None = None, d: int | None = None, cycle: bool = False) -> None"
    "\n\nCopy texels starting at offset into a texture region. Sizes left as None reach the\n"
    "edge of the mip level; zero pitches mean tightly packed.");

static PyObject *
CopyPass_upload_to_texture(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_copy_texture_data(self, args, kwds, true);
}

PyDoc_STRVAR(
    CopyPass_download_from_texture_doc,
    "download_from_texture(source: Texture, destination: TransferBuffer, *, offset: int = 0, "
    "pixels_per_row: int = 0, rows_per_layer: int = 0, "
    "mip_level: int = 0, layer: int = 0, x: int = 0, y: int = 0, "
    "z: int = 0, w: int | None = None, h: int | None = None, "
    "d: int | None = None) -> None\n\n"
    "Copy a texture region into a download buffer. The data can be read once the fence of the\n"
    "CommandBuffer is signalled.");

static PyObject *
CopyPass_download_from_texture(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_copy_texture_data(self, args, kwds, false);
}

typedef enum { GPU_COPY_UPLOAD, GPU_COPY_DOWNLOAD, GPU_COPY_BUFFER } GpuBufferCopy;

/* All copies where both sides are linear memory. */
static PyObject *
gpu_copy_buffer_data(PyObject *self_obj, PyObject *args, PyObject *kwds, GpuBufferCopy copy)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *cycle_names[] = {
        "source", "destination", "size", "source_offset", "destination_offset", "cycle", NULL};
    static char *download_names[] = {"source",        "destination",        "size",
                                     "source_offset", "destination_offset", NULL};
    PyObject *source_obj;
    PyObject *destination_obj;
    Uint32 size = GPU_UNSET;
    Uint32 from = 0;
    Uint32 to = 0;
    int cycle = 0;
    const bool download = copy == GPU_COPY_DOWNLOAD;
    if (!PyArg_ParseTupleAndKeywords(
            args, kwds, download ? "OO|O&$O&O&:download_from_buffer" : "OO|O&$O&O&p:copy_buffer",
            download ? download_names : cycle_names, &source_obj, &destination_obj, gpu_u32_or_none,
            &size, gpu_u32, &from, gpu_u32, &to, &cycle)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *src = NULL;
    GpuObject *dst = NULL;
    if (cmd) {
        src =
            copy == GPU_COPY_UPLOAD
                ? gpu_transfer_buffer(st, source_obj, cmd, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, &err)
                : gpu_buffer(st, source_obj, cmd, 0, &err);
        dst = download ? gpu_transfer_buffer(st, destination_obj, cmd,
                                             SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, &err)
                       : gpu_buffer(st, destination_obj, cmd, 0, &err);
    }
    if (src && dst) {
        SDL_GPUCopyPass *pass = (SDL_GPUCopyPass *)self->ptr;
        Uint32 src_size = src->u.buffer.size;
        Uint32 dst_size = dst->u.buffer.size;
        if (size == GPU_UNSET && from < src_size && to < dst_size) {
            size = SDL_min(src_size - from, dst_size - to);
        }
        if (size == 0 || (Uint64)from + size > src_size || (Uint64)to + size > dst_size) {
            gpu_fail_value(&err, "the copied range is empty or outside a buffer");
        } else if (src == dst && from < (Uint64)to + size && to < (Uint64)from + size) {
            gpu_fail_value(&err, "source and destination ranges overlap");
        } else if (copy == GPU_COPY_UPLOAD) {
            SDL_GPUTransferBufferLocation location = {(SDL_GPUTransferBuffer *)src->ptr, from};
            SDL_GPUBufferRegion region = {(SDL_GPUBuffer *)dst->ptr, to, size};
            SDL_UploadToGPUBuffer(pass, &location, &region, cycle != 0);
        } else if (download) {
            SDL_GPUBufferRegion region = {(SDL_GPUBuffer *)src->ptr, from, size};
            SDL_GPUTransferBufferLocation location = {(SDL_GPUTransferBuffer *)dst->ptr, to};
            SDL_DownloadFromGPUBuffer(pass, &region, &location);
        } else {
            SDL_GPUBufferLocation a = {(SDL_GPUBuffer *)src->ptr, from};
            SDL_GPUBufferLocation b = {(SDL_GPUBuffer *)dst->ptr, to};
            SDL_CopyGPUBufferToBuffer(pass, &a, &b, size, cycle != 0);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

PyDoc_STRVAR(CopyPass_upload_to_buffer_doc,
             "upload_to_buffer(source: TransferBuffer, destination: Buffer, "
             "size: int | None = None, *, source_offset: int = 0, "
             "destination_offset: int = 0, cycle: bool = False) -> None\n\n"
             "Copy bytes from an upload buffer. By default, copy as much as fits.");

static PyObject *
CopyPass_upload_to_buffer(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_copy_buffer_data(self, args, kwds, GPU_COPY_UPLOAD);
}

PyDoc_STRVAR(CopyPass_download_from_buffer_doc,
             "download_from_buffer(source: Buffer, destination: TransferBuffer, "
             "size: int | None = None, *, source_offset: int = 0, "
             "destination_offset: int = 0) -> None\n\n"
             "Copy bytes into a download buffer. The data can be read once the fence of the\n"
             "CommandBuffer is signalled.");

static PyObject *
CopyPass_download_from_buffer(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_copy_buffer_data(self, args, kwds, GPU_COPY_DOWNLOAD);
}

PyDoc_STRVAR(CopyPass_copy_buffer_to_buffer_doc,
             "copy_buffer_to_buffer(source: Buffer, destination: Buffer, "
             "size: int | None = None, *, source_offset: int = 0, "
             "destination_offset: int = 0, cycle: bool = False) -> None\n\n"
             "Copy bytes between GPU buffers. By default, copy as much as fits.");

static PyObject *
CopyPass_copy_buffer_to_buffer(PyObject *self, PyObject *args, PyObject *kwds)
{
    return gpu_copy_buffer_data(self, args, kwds, GPU_COPY_BUFFER);
}

PyDoc_STRVAR(
    CopyPass_copy_texture_to_texture_doc,
    "copy_texture_to_texture(source: Texture, destination: Texture, w: int | None = None, "
    "h: int | None = None, d: int | None = None, *, "
    "source_mip_level: int = 0, source_layer: int = 0, "
    "source_x: int = 0, source_y: int = 0, source_z: int = 0, "
    "destination_mip_level: int = 0, destination_layer: int = 0, "
    "destination_x: int = 0, destination_y: int = 0, "
    "destination_z: int = 0, cycle: bool = False) -> None\n\n"
    "Copy texels between textures of the same format. Sizes left as None reach the edge of the\n"
    "source mip level.");

static PyObject *
CopyPass_copy_texture_to_texture(PyObject *self_obj, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state(self_obj);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"source",
                             "destination",
                             "w",
                             "h",
                             "d",
                             "source_mip_level",
                             "source_layer",
                             "source_x",
                             "source_y",
                             "source_z",
                             "destination_mip_level",
                             "destination_layer",
                             "destination_x",
                             "destination_y",
                             "destination_z",
                             "cycle",
                             NULL};
    PyObject *source_obj;
    PyObject *destination_obj;
    GpuRegion a = {0, 0, 0, 0, 0, GPU_UNSET, GPU_UNSET, GPU_UNSET};
    GpuRegion b = {0, 0, 0, 0, 0, 0, 0, 0};
    int cycle = 0;
    if (!PyArg_ParseTupleAndKeywords(
            args, kwds, "OO|O&O&O&$O&O&O&O&O&O&O&O&O&O&p:copy_texture_to_texture", kwlist,
            &source_obj, &destination_obj, gpu_u32_or_none, &a.w, gpu_u32_or_none, &a.h,
            gpu_u32_or_none, &a.d, gpu_u32, &a.mip, gpu_u32, &a.layer, gpu_u32, &a.x, gpu_u32, &a.y,
            gpu_u32, &a.z, gpu_u32, &b.mip, gpu_u32, &b.layer, gpu_u32, &b.x, gpu_u32, &b.y,
            gpu_u32, &b.z, &cycle)) {
        return NULL;
    }
    GpuPassObject *self = (GpuPassObject *)self_obj;
    GpuError err;
    err.type = NULL;
    PYSDL3_LOCK(st);
    const GpuObject *cmd = gpu_pass_command(self, &err);
    GpuObject *src = cmd ? gpu_copy_source(st, source_obj, cmd, &err) : NULL;
    GpuObject *dst = src ? gpu_texture(st, destination_obj, cmd, 0, &err) : NULL;
    if (dst && (src->u.texture.format != dst->u.texture.format ||
                src->u.texture.samples != dst->u.texture.samples)) {
        gpu_fail_value(&err, "textures must have the same format and sample count");
    } else if (dst && gpu_check_region(src, &a, &err)) {
        b.w = a.w;
        b.h = a.h;
        b.d = a.d;
        if (src == dst && a.mip == b.mip && a.layer == b.layer) {
            gpu_fail_value(&err, "cannot copy within one mip level and layer");
        } else if (gpu_check_region(dst, &b, &err)) {
            SDL_GPUTextureLocation from = {
                (SDL_GPUTexture *)src->ptr, a.mip, a.layer, a.x, a.y, a.z};
            SDL_GPUTextureLocation to = {(SDL_GPUTexture *)dst->ptr, b.mip, b.layer, b.x, b.y, b.z};
            SDL_CopyGPUTextureToTexture((SDL_GPUCopyPass *)self->ptr, &from, &to, a.w, a.h, a.d,
                                        cycle != 0);
        }
    }
    PYSDL3_UNLOCK(st);
    return gpu_none_or_raise(&err);
}

static PyMethodDef CopyPass_methods[] = {GPU_KW_METHOD(CopyPass, upload_to_texture),
                                         GPU_KW_METHOD(CopyPass, upload_to_buffer),
                                         GPU_KW_METHOD(CopyPass, copy_texture_to_texture),
                                         GPU_KW_METHOD(CopyPass, copy_buffer_to_buffer),
                                         GPU_KW_METHOD(CopyPass, download_from_texture),
                                         GPU_KW_METHOD(CopyPass, download_from_buffer),
                                         GPU_PASS_METHODS};

/* ---- Types --------------------------------------------------------------------- */

static PyObject *
Shader_new(PyTypeObject *type, PyObject *Py_UNUSED(args), PyObject *Py_UNUSED(kwds))
{
    return type->tp_alloc(type, 0);
}

#define GPU_TYPE_SPEC(cls, new_func, object, dealloc, repr, methods, members, doc)                 \
    static PyType_Slot cls##_slots[] = {                                                           \
        {Py_tp_doc, (void *)(doc)},                                                                \
        {Py_tp_new, new_func},                                                                     \
        {Py_tp_dealloc, dealloc},                                                                  \
        {Py_tp_repr, repr},                                                                        \
        {Py_tp_methods, methods},                                                                  \
        {Py_tp_members, members},                                                                  \
        {0, NULL},                                                                                 \
    };                                                                                             \
    static PyType_Spec cls##_spec = {                                                              \
        "sdl3.gpu." #cls, sizeof(object), 0, Py_TPFLAGS_DEFAULT, cls##_slots,                      \
    }

static PyMemberDef no_members[] = {{NULL, 0, 0, 0, NULL}};

GPU_TYPE_SPEC(Shader, Shader_new, GpuObject, GpuObject_dealloc, GpuObject_repr, GpuObject_methods,
              no_members, "A GPU shader object owned by a Device.");
GPU_TYPE_SPEC(GraphicsPipeline, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr,
              GpuObject_methods, no_members,
              "Shaders and fixed-function state for drawing. Created by "
              "Device.create_graphics_pipeline().");
GPU_TYPE_SPEC(ComputePipeline, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr,
              GpuObject_methods, no_members,
              "A compute shader ready to dispatch. Created by Device.create_compute_pipeline().");
GPU_TYPE_SPEC(Buffer, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr, GpuObject_methods,
              Buffer_members,
              "GPU memory for vertices, indices, storage or indirect commands. "
              "Created by Device.create_buffer().");
GPU_TYPE_SPEC(TransferBuffer, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr,
              TransferBuffer_methods, Buffer_members,
              "CPU-accessible memory used by a CopyPass. Created by "
              "Device.create_transfer_buffer().");
GPU_TYPE_SPEC(Texture, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr, GpuObject_methods,
              Texture_members,
              "A GPU texture. Created by Device.create_texture() or "
              "CommandBuffer.wait_and_acquire_swapchain_texture().");
GPU_TYPE_SPEC(Sampler, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr, GpuObject_methods,
              no_members, "How shaders sample a texture. Created by Device.create_sampler().");
GPU_TYPE_SPEC(Fence, gpu_no_new, GpuObject, GpuObject_dealloc, GpuObject_repr, GpuObject_methods,
              no_members,
              "Signals that submitted commands have finished. Created by "
              "CommandBuffer.submit_and_acquire_fence().");
GPU_TYPE_SPEC(CommandBuffer, gpu_no_new, GpuObject, GpuObject_dealloc, CommandBuffer_repr,
              CommandBuffer_methods, no_members,
              "Commands recorded for the GPU. Created by Device.acquire_command_buffer().\n\n"
              "Usable from the acquiring thread until submitted or cancelled. One dropped while\n"
              "recording is cancelled, or submitted if it acquired a swapchain texture.");
GPU_TYPE_SPEC(RenderPass, gpu_no_new, GpuPassObject, GpuPass_dealloc, GpuPass_repr,
              RenderPass_methods, no_members,
              "Draw commands. Created by CommandBuffer.begin_render_pass().");
GPU_TYPE_SPEC(ComputePass, gpu_no_new, GpuPassObject, GpuPass_dealloc, GpuPass_repr,
              ComputePass_methods, no_members,
              "Compute commands. Created by CommandBuffer.begin_compute_pass().");
GPU_TYPE_SPEC(CopyPass, gpu_no_new, GpuPassObject, GpuPass_dealloc, GpuPass_repr, CopyPass_methods,
              no_members, "Copy commands. Created by CommandBuffer.begin_copy_pass().");

/* Names in the sdl3 module dict. All but Shader carry a prefix because
   sdl3.Texture already is the renderer's texture. */
static const struct {
    const char *name;
    PyType_Spec *spec;
} gpu_types[GPU_KIND_COUNT] = {{"Shader", &Shader_spec},
                               {"GpuGraphicsPipeline", &GraphicsPipeline_spec},
                               {"GpuComputePipeline", &ComputePipeline_spec},
                               {"GpuBuffer", &Buffer_spec},
                               {"GpuTransferBuffer", &TransferBuffer_spec},
                               {"GpuTexture", &Texture_spec},
                               {"GpuSampler", &Sampler_spec},
                               {"GpuFence", &Fence_spec},
                               {"GpuCommandBuffer", &CommandBuffer_spec},
                               {"GpuRenderPass", &RenderPass_spec},
                               {"GpuComputePass", &ComputePass_spec},
                               {"GpuCopyPass", &CopyPass_spec}};

/* Passed to sdl3.gpu as one dict, _gpu_constants. */
static const struct {
    const char *name;
    Uint32 value;
} gpu_constants[] = {
    {"GPU_TEXTUREFORMAT_INVALID", SDL_GPU_TEXTUREFORMAT_INVALID},
    {"GPU_TEXTUREFORMAT_A8_UNORM", SDL_GPU_TEXTUREFORMAT_A8_UNORM},
    {"GPU_TEXTUREFORMAT_R8_UNORM", SDL_GPU_TEXTUREFORMAT_R8_UNORM},
    {"GPU_TEXTUREFORMAT_R8G8_UNORM", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM},
    {"GPU_TEXTUREFORMAT_R8G8B8A8_UNORM", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM},
    {"GPU_TEXTUREFORMAT_R16_UNORM", SDL_GPU_TEXTUREFORMAT_R16_UNORM},
    {"GPU_TEXTUREFORMAT_R16G16_UNORM", SDL_GPU_TEXTUREFORMAT_R16G16_UNORM},
    {"GPU_TEXTUREFORMAT_R16G16B16A16_UNORM", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM},
    {"GPU_TEXTUREFORMAT_R10G10B10A2_UNORM", SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM},
    {"GPU_TEXTUREFORMAT_B5G6R5_UNORM", SDL_GPU_TEXTUREFORMAT_B5G6R5_UNORM},
    {"GPU_TEXTUREFORMAT_B5G5R5A1_UNORM", SDL_GPU_TEXTUREFORMAT_B5G5R5A1_UNORM},
    {"GPU_TEXTUREFORMAT_B4G4R4A4_UNORM", SDL_GPU_TEXTUREFORMAT_B4G4R4A4_UNORM},
    {"GPU_TEXTUREFORMAT_B8G8R8A8_UNORM", SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM},
    {"GPU_TEXTUREFORMAT_BC1_RGBA_UNORM", SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM},
    {"GPU_TEXTUREFORMAT_BC2_RGBA_UNORM", SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM},
    {"GPU_TEXTUREFORMAT_BC3_RGBA_UNORM", SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM},
    {"GPU_TEXTUREFORMAT_BC4_R_UNORM", SDL_GPU_TEXTUREFORMAT_BC4_R_UNORM},
    {"GPU_TEXTUREFORMAT_BC5_RG_UNORM", SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM},
    {"GPU_TEXTUREFORMAT_BC7_RGBA_UNORM", SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM},
    {"GPU_TEXTUREFORMAT_BC6H_RGB_FLOAT", SDL_GPU_TEXTUREFORMAT_BC6H_RGB_FLOAT},
    {"GPU_TEXTUREFORMAT_BC6H_RGB_UFLOAT", SDL_GPU_TEXTUREFORMAT_BC6H_RGB_UFLOAT},
    {"GPU_TEXTUREFORMAT_R8_SNORM", SDL_GPU_TEXTUREFORMAT_R8_SNORM},
    {"GPU_TEXTUREFORMAT_R8G8_SNORM", SDL_GPU_TEXTUREFORMAT_R8G8_SNORM},
    {"GPU_TEXTUREFORMAT_R8G8B8A8_SNORM", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_SNORM},
    {"GPU_TEXTUREFORMAT_R16_SNORM", SDL_GPU_TEXTUREFORMAT_R16_SNORM},
    {"GPU_TEXTUREFORMAT_R16G16_SNORM", SDL_GPU_TEXTUREFORMAT_R16G16_SNORM},
    {"GPU_TEXTUREFORMAT_R16G16B16A16_SNORM", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_SNORM},
    {"GPU_TEXTUREFORMAT_R16_FLOAT", SDL_GPU_TEXTUREFORMAT_R16_FLOAT},
    {"GPU_TEXTUREFORMAT_R16G16_FLOAT", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT},
    {"GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT},
    {"GPU_TEXTUREFORMAT_R32_FLOAT", SDL_GPU_TEXTUREFORMAT_R32_FLOAT},
    {"GPU_TEXTUREFORMAT_R32G32_FLOAT", SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT},
    {"GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT", SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT},
    {"GPU_TEXTUREFORMAT_R11G11B10_UFLOAT", SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT},
    {"GPU_TEXTUREFORMAT_R8_UINT", SDL_GPU_TEXTUREFORMAT_R8_UINT},
    {"GPU_TEXTUREFORMAT_R8G8_UINT", SDL_GPU_TEXTUREFORMAT_R8G8_UINT},
    {"GPU_TEXTUREFORMAT_R8G8B8A8_UINT", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UINT},
    {"GPU_TEXTUREFORMAT_R16_UINT", SDL_GPU_TEXTUREFORMAT_R16_UINT},
    {"GPU_TEXTUREFORMAT_R16G16_UINT", SDL_GPU_TEXTUREFORMAT_R16G16_UINT},
    {"GPU_TEXTUREFORMAT_R16G16B16A16_UINT", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UINT},
    {"GPU_TEXTUREFORMAT_R32_UINT", SDL_GPU_TEXTUREFORMAT_R32_UINT},
    {"GPU_TEXTUREFORMAT_R32G32_UINT", SDL_GPU_TEXTUREFORMAT_R32G32_UINT},
    {"GPU_TEXTUREFORMAT_R32G32B32A32_UINT", SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT},
    {"GPU_TEXTUREFORMAT_R8_INT", SDL_GPU_TEXTUREFORMAT_R8_INT},
    {"GPU_TEXTUREFORMAT_R8G8_INT", SDL_GPU_TEXTUREFORMAT_R8G8_INT},
    {"GPU_TEXTUREFORMAT_R8G8B8A8_INT", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_INT},
    {"GPU_TEXTUREFORMAT_R16_INT", SDL_GPU_TEXTUREFORMAT_R16_INT},
    {"GPU_TEXTUREFORMAT_R16G16_INT", SDL_GPU_TEXTUREFORMAT_R16G16_INT},
    {"GPU_TEXTUREFORMAT_R16G16B16A16_INT", SDL_GPU_TEXTUREFORMAT_R16G16B16A16_INT},
    {"GPU_TEXTUREFORMAT_R32_INT", SDL_GPU_TEXTUREFORMAT_R32_INT},
    {"GPU_TEXTUREFORMAT_R32G32_INT", SDL_GPU_TEXTUREFORMAT_R32G32_INT},
    {"GPU_TEXTUREFORMAT_R32G32B32A32_INT", SDL_GPU_TEXTUREFORMAT_R32G32B32A32_INT},
    {"GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_BC2_RGBA_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_D16_UNORM", SDL_GPU_TEXTUREFORMAT_D16_UNORM},
    {"GPU_TEXTUREFORMAT_D24_UNORM", SDL_GPU_TEXTUREFORMAT_D24_UNORM},
    {"GPU_TEXTUREFORMAT_D32_FLOAT", SDL_GPU_TEXTUREFORMAT_D32_FLOAT},
    {"GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT", SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT},
    {"GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT", SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT},
    {"GPU_TEXTUREFORMAT_ASTC_4x4_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_5x4_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_5x4_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_5x5_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_5x5_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_6x5_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_6x5_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_6x6_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_6x6_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_8x5_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_8x5_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_8x6_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_8x6_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_8x8_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_8x8_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_10x5_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_10x5_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_10x6_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_10x6_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_10x8_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_10x8_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_10x10_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_10x10_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_12x10_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_12x10_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_12x12_UNORM", SDL_GPU_TEXTUREFORMAT_ASTC_12x12_UNORM},
    {"GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_5x4_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_5x4_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_5x5_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_5x5_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_6x5_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_6x5_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_6x6_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_6x6_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_8x5_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_8x5_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_8x6_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_8x6_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_8x8_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_8x8_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_10x5_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_10x5_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_10x6_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_10x6_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_10x8_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_10x8_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_10x10_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_10x10_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_12x10_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_12x10_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_12x12_UNORM_SRGB", SDL_GPU_TEXTUREFORMAT_ASTC_12x12_UNORM_SRGB},
    {"GPU_TEXTUREFORMAT_ASTC_4x4_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_4x4_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_5x4_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_5x4_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_5x5_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_5x5_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_6x5_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_6x5_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_6x6_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_6x6_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_8x5_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_8x5_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_8x6_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_8x6_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_8x8_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_8x8_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_10x5_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_10x5_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_10x6_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_10x6_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_10x8_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_10x8_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_10x10_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_10x10_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_12x10_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_12x10_FLOAT},
    {"GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT", SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT},
    {"GPU_TEXTUREUSAGE_SAMPLER", SDL_GPU_TEXTUREUSAGE_SAMPLER},
    {"GPU_TEXTUREUSAGE_COLOR_TARGET", SDL_GPU_TEXTUREUSAGE_COLOR_TARGET},
    {"GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET", SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET},
    {"GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ", SDL_GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ},
    {"GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ", SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ},
    {"GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE", SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE},
    {"GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE",
     SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE},
    {"GPU_TEXTURETYPE_2D", SDL_GPU_TEXTURETYPE_2D},
    {"GPU_TEXTURETYPE_2D_ARRAY", SDL_GPU_TEXTURETYPE_2D_ARRAY},
    {"GPU_TEXTURETYPE_3D", SDL_GPU_TEXTURETYPE_3D},
    {"GPU_TEXTURETYPE_CUBE", SDL_GPU_TEXTURETYPE_CUBE},
    {"GPU_TEXTURETYPE_CUBE_ARRAY", SDL_GPU_TEXTURETYPE_CUBE_ARRAY},
    {"GPU_SAMPLECOUNT_1", SDL_GPU_SAMPLECOUNT_1},
    {"GPU_SAMPLECOUNT_2", SDL_GPU_SAMPLECOUNT_2},
    {"GPU_SAMPLECOUNT_4", SDL_GPU_SAMPLECOUNT_4},
    {"GPU_SAMPLECOUNT_8", SDL_GPU_SAMPLECOUNT_8},
    {"GPU_BUFFERUSAGE_VERTEX", SDL_GPU_BUFFERUSAGE_VERTEX},
    {"GPU_BUFFERUSAGE_INDEX", SDL_GPU_BUFFERUSAGE_INDEX},
    {"GPU_BUFFERUSAGE_INDIRECT", SDL_GPU_BUFFERUSAGE_INDIRECT},
    {"GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ},
    {"GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ", SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ},
    {"GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE", SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE},
    {"GPU_TRANSFERBUFFERUSAGE_UPLOAD", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD},
    {"GPU_TRANSFERBUFFERUSAGE_DOWNLOAD", SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD},
    {"GPU_PRIMITIVETYPE_TRIANGLELIST", SDL_GPU_PRIMITIVETYPE_TRIANGLELIST},
    {"GPU_PRIMITIVETYPE_TRIANGLESTRIP", SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP},
    {"GPU_PRIMITIVETYPE_LINELIST", SDL_GPU_PRIMITIVETYPE_LINELIST},
    {"GPU_PRIMITIVETYPE_LINESTRIP", SDL_GPU_PRIMITIVETYPE_LINESTRIP},
    {"GPU_PRIMITIVETYPE_POINTLIST", SDL_GPU_PRIMITIVETYPE_POINTLIST},
    {"GPU_LOADOP_LOAD", SDL_GPU_LOADOP_LOAD},
    {"GPU_LOADOP_CLEAR", SDL_GPU_LOADOP_CLEAR},
    {"GPU_LOADOP_DONT_CARE", SDL_GPU_LOADOP_DONT_CARE},
    {"GPU_STOREOP_STORE", SDL_GPU_STOREOP_STORE},
    {"GPU_STOREOP_DONT_CARE", SDL_GPU_STOREOP_DONT_CARE},
    {"GPU_STOREOP_RESOLVE", SDL_GPU_STOREOP_RESOLVE},
    {"GPU_STOREOP_RESOLVE_AND_STORE", SDL_GPU_STOREOP_RESOLVE_AND_STORE},
    {"GPU_INDEXELEMENTSIZE_16BIT", SDL_GPU_INDEXELEMENTSIZE_16BIT},
    {"GPU_INDEXELEMENTSIZE_32BIT", SDL_GPU_INDEXELEMENTSIZE_32BIT},
    {"GPU_VERTEXELEMENTFORMAT_INVALID", SDL_GPU_VERTEXELEMENTFORMAT_INVALID},
    {"GPU_VERTEXELEMENTFORMAT_INT", SDL_GPU_VERTEXELEMENTFORMAT_INT},
    {"GPU_VERTEXELEMENTFORMAT_INT2", SDL_GPU_VERTEXELEMENTFORMAT_INT2},
    {"GPU_VERTEXELEMENTFORMAT_INT3", SDL_GPU_VERTEXELEMENTFORMAT_INT3},
    {"GPU_VERTEXELEMENTFORMAT_INT4", SDL_GPU_VERTEXELEMENTFORMAT_INT4},
    {"GPU_VERTEXELEMENTFORMAT_UINT", SDL_GPU_VERTEXELEMENTFORMAT_UINT},
    {"GPU_VERTEXELEMENTFORMAT_UINT2", SDL_GPU_VERTEXELEMENTFORMAT_UINT2},
    {"GPU_VERTEXELEMENTFORMAT_UINT3", SDL_GPU_VERTEXELEMENTFORMAT_UINT3},
    {"GPU_VERTEXELEMENTFORMAT_UINT4", SDL_GPU_VERTEXELEMENTFORMAT_UINT4},
    {"GPU_VERTEXELEMENTFORMAT_FLOAT", SDL_GPU_VERTEXELEMENTFORMAT_FLOAT},
    {"GPU_VERTEXELEMENTFORMAT_FLOAT2", SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2},
    {"GPU_VERTEXELEMENTFORMAT_FLOAT3", SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3},
    {"GPU_VERTEXELEMENTFORMAT_FLOAT4", SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4},
    {"GPU_VERTEXELEMENTFORMAT_BYTE2", SDL_GPU_VERTEXELEMENTFORMAT_BYTE2},
    {"GPU_VERTEXELEMENTFORMAT_BYTE4", SDL_GPU_VERTEXELEMENTFORMAT_BYTE4},
    {"GPU_VERTEXELEMENTFORMAT_UBYTE2", SDL_GPU_VERTEXELEMENTFORMAT_UBYTE2},
    {"GPU_VERTEXELEMENTFORMAT_UBYTE4", SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4},
    {"GPU_VERTEXELEMENTFORMAT_BYTE2_NORM", SDL_GPU_VERTEXELEMENTFORMAT_BYTE2_NORM},
    {"GPU_VERTEXELEMENTFORMAT_BYTE4_NORM", SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM},
    {"GPU_VERTEXELEMENTFORMAT_UBYTE2_NORM", SDL_GPU_VERTEXELEMENTFORMAT_UBYTE2_NORM},
    {"GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM", SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM},
    {"GPU_VERTEXELEMENTFORMAT_SHORT2", SDL_GPU_VERTEXELEMENTFORMAT_SHORT2},
    {"GPU_VERTEXELEMENTFORMAT_SHORT4", SDL_GPU_VERTEXELEMENTFORMAT_SHORT4},
    {"GPU_VERTEXELEMENTFORMAT_USHORT2", SDL_GPU_VERTEXELEMENTFORMAT_USHORT2},
    {"GPU_VERTEXELEMENTFORMAT_USHORT4", SDL_GPU_VERTEXELEMENTFORMAT_USHORT4},
    {"GPU_VERTEXELEMENTFORMAT_SHORT2_NORM", SDL_GPU_VERTEXELEMENTFORMAT_SHORT2_NORM},
    {"GPU_VERTEXELEMENTFORMAT_SHORT4_NORM", SDL_GPU_VERTEXELEMENTFORMAT_SHORT4_NORM},
    {"GPU_VERTEXELEMENTFORMAT_USHORT2_NORM", SDL_GPU_VERTEXELEMENTFORMAT_USHORT2_NORM},
    {"GPU_VERTEXELEMENTFORMAT_USHORT4_NORM", SDL_GPU_VERTEXELEMENTFORMAT_USHORT4_NORM},
    {"GPU_VERTEXELEMENTFORMAT_HALF2", SDL_GPU_VERTEXELEMENTFORMAT_HALF2},
    {"GPU_VERTEXELEMENTFORMAT_HALF4", SDL_GPU_VERTEXELEMENTFORMAT_HALF4},
    {"GPU_VERTEXINPUTRATE_VERTEX", SDL_GPU_VERTEXINPUTRATE_VERTEX},
    {"GPU_VERTEXINPUTRATE_INSTANCE", SDL_GPU_VERTEXINPUTRATE_INSTANCE},
    {"GPU_FILLMODE_FILL", SDL_GPU_FILLMODE_FILL},
    {"GPU_FILLMODE_LINE", SDL_GPU_FILLMODE_LINE},
    {"GPU_CULLMODE_NONE", SDL_GPU_CULLMODE_NONE},
    {"GPU_CULLMODE_FRONT", SDL_GPU_CULLMODE_FRONT},
    {"GPU_CULLMODE_BACK", SDL_GPU_CULLMODE_BACK},
    {"GPU_FRONTFACE_COUNTER_CLOCKWISE", SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE},
    {"GPU_FRONTFACE_CLOCKWISE", SDL_GPU_FRONTFACE_CLOCKWISE},
    {"GPU_COMPAREOP_INVALID", SDL_GPU_COMPAREOP_INVALID},
    {"GPU_COMPAREOP_NEVER", SDL_GPU_COMPAREOP_NEVER},
    {"GPU_COMPAREOP_LESS", SDL_GPU_COMPAREOP_LESS},
    {"GPU_COMPAREOP_EQUAL", SDL_GPU_COMPAREOP_EQUAL},
    {"GPU_COMPAREOP_LESS_OR_EQUAL", SDL_GPU_COMPAREOP_LESS_OR_EQUAL},
    {"GPU_COMPAREOP_GREATER", SDL_GPU_COMPAREOP_GREATER},
    {"GPU_COMPAREOP_NOT_EQUAL", SDL_GPU_COMPAREOP_NOT_EQUAL},
    {"GPU_COMPAREOP_GREATER_OR_EQUAL", SDL_GPU_COMPAREOP_GREATER_OR_EQUAL},
    {"GPU_COMPAREOP_ALWAYS", SDL_GPU_COMPAREOP_ALWAYS},
    {"GPU_STENCILOP_INVALID", SDL_GPU_STENCILOP_INVALID},
    {"GPU_STENCILOP_KEEP", SDL_GPU_STENCILOP_KEEP},
    {"GPU_STENCILOP_ZERO", SDL_GPU_STENCILOP_ZERO},
    {"GPU_STENCILOP_REPLACE", SDL_GPU_STENCILOP_REPLACE},
    {"GPU_STENCILOP_INCREMENT_AND_CLAMP", SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP},
    {"GPU_STENCILOP_DECREMENT_AND_CLAMP", SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP},
    {"GPU_STENCILOP_INVERT", SDL_GPU_STENCILOP_INVERT},
    {"GPU_STENCILOP_INCREMENT_AND_WRAP", SDL_GPU_STENCILOP_INCREMENT_AND_WRAP},
    {"GPU_STENCILOP_DECREMENT_AND_WRAP", SDL_GPU_STENCILOP_DECREMENT_AND_WRAP},
    {"GPU_BLENDOP_INVALID", SDL_GPU_BLENDOP_INVALID},
    {"GPU_BLENDOP_ADD", SDL_GPU_BLENDOP_ADD},
    {"GPU_BLENDOP_SUBTRACT", SDL_GPU_BLENDOP_SUBTRACT},
    {"GPU_BLENDOP_REVERSE_SUBTRACT", SDL_GPU_BLENDOP_REVERSE_SUBTRACT},
    {"GPU_BLENDOP_MIN", SDL_GPU_BLENDOP_MIN},
    {"GPU_BLENDOP_MAX", SDL_GPU_BLENDOP_MAX},
    {"GPU_BLENDFACTOR_INVALID", SDL_GPU_BLENDFACTOR_INVALID},
    {"GPU_BLENDFACTOR_ZERO", SDL_GPU_BLENDFACTOR_ZERO},
    {"GPU_BLENDFACTOR_ONE", SDL_GPU_BLENDFACTOR_ONE},
    {"GPU_BLENDFACTOR_SRC_COLOR", SDL_GPU_BLENDFACTOR_SRC_COLOR},
    {"GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR", SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR},
    {"GPU_BLENDFACTOR_DST_COLOR", SDL_GPU_BLENDFACTOR_DST_COLOR},
    {"GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR", SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR},
    {"GPU_BLENDFACTOR_SRC_ALPHA", SDL_GPU_BLENDFACTOR_SRC_ALPHA},
    {"GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA", SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA},
    {"GPU_BLENDFACTOR_DST_ALPHA", SDL_GPU_BLENDFACTOR_DST_ALPHA},
    {"GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA", SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA},
    {"GPU_BLENDFACTOR_CONSTANT_COLOR", SDL_GPU_BLENDFACTOR_CONSTANT_COLOR},
    {"GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR", SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR},
    {"GPU_BLENDFACTOR_SRC_ALPHA_SATURATE", SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE},
    {"GPU_COLORCOMPONENT_R", SDL_GPU_COLORCOMPONENT_R},
    {"GPU_COLORCOMPONENT_G", SDL_GPU_COLORCOMPONENT_G},
    {"GPU_COLORCOMPONENT_B", SDL_GPU_COLORCOMPONENT_B},
    {"GPU_COLORCOMPONENT_A", SDL_GPU_COLORCOMPONENT_A},
    {"GPU_FILTER_NEAREST", SDL_GPU_FILTER_NEAREST},
    {"GPU_FILTER_LINEAR", SDL_GPU_FILTER_LINEAR},
    {"GPU_SAMPLERMIPMAPMODE_NEAREST", SDL_GPU_SAMPLERMIPMAPMODE_NEAREST},
    {"GPU_SAMPLERMIPMAPMODE_LINEAR", SDL_GPU_SAMPLERMIPMAPMODE_LINEAR},
    {"GPU_SAMPLERADDRESSMODE_REPEAT", SDL_GPU_SAMPLERADDRESSMODE_REPEAT},
    {"GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT", SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT},
    {"GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE", SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE},
    {"GPU_CUBEMAPFACE_POSITIVEX", SDL_GPU_CUBEMAPFACE_POSITIVEX},
    {"GPU_CUBEMAPFACE_NEGATIVEX", SDL_GPU_CUBEMAPFACE_NEGATIVEX},
    {"GPU_CUBEMAPFACE_POSITIVEY", SDL_GPU_CUBEMAPFACE_POSITIVEY},
    {"GPU_CUBEMAPFACE_NEGATIVEY", SDL_GPU_CUBEMAPFACE_NEGATIVEY},
    {"GPU_CUBEMAPFACE_POSITIVEZ", SDL_GPU_CUBEMAPFACE_POSITIVEZ},
    {"GPU_CUBEMAPFACE_NEGATIVEZ", SDL_GPU_CUBEMAPFACE_NEGATIVEZ},
};

static int
gpu_add_constants(PyObject *m)
{
    PyObject *dict = PyDict_New();
    if (!dict) {
        return -1;
    }
    int rc = 0;
    for (size_t i = 0; rc == 0 && i < SDL_arraysize(gpu_constants); i++) {
        PyObject *value = PyLong_FromUnsignedLong(gpu_constants[i].value);
        rc = value ? PyDict_SetItemString(dict, gpu_constants[i].name, value) : -1;
        Py_XDECREF(value);
    }
    if (rc == 0) {
        rc = PyModule_AddObjectRef(m, "_gpu_constants", dict);
    }
    Py_DECREF(dict);
    return rc;
}

/* ---- Module functions ------------------------------------------------ */

PyDoc_STRVAR(gpu_get_num_drivers_doc,
             "get_num_drivers() -> int\n\nReturn the number of available GPU backends.");

static PyObject *
gpu_get_num_drivers(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    int n;
    PYSDL3_LOCK(st);
    n = SDL_GetNumGPUDrivers();
    PYSDL3_UNLOCK(st);
    return PyLong_FromLong(n);
}

PyDoc_STRVAR(gpu_get_driver_doc,
             "get_driver(index: int) -> str\n\nReturn the name of a GPU backend by index.");

static PyObject *
gpu_get_driver(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"index", NULL};
    int index;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i:get_driver", kwlist, &index)) {
        return NULL;
    }
    char name[64] = "";
    bool found = false;
    PYSDL3_LOCK(st);
    const char *s = SDL_GetGPUDriver(index);
    if (s) {
        SDL_strlcpy(name, s, sizeof name);
        found = true;
    }
    PYSDL3_UNLOCK(st);
    if (!found) {
        PyErr_SetString(PyExc_IndexError, "GPU driver index out of range");
        return NULL;
    }
    return PyUnicode_FromString(name);
}

PyDoc_STRVAR(gpu_supports_shader_formats_doc,
             "supports_shader_formats(formats: int, name: str | None = None) -> bool\n\n"
             "Return True if a GPU backend supports the given shader format flags.");

static PyObject *
gpu_supports_shader_formats(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    static char *kwlist[] = {"formats", "name", NULL};
    unsigned long long formats;
    const char *name = NULL;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "K|z:supports_shader_formats", kwlist, &formats,
                                     &name)) {
        return NULL;
    }
    bool supported;
    PYSDL3_LOCK(st);
    supported = SDL_GPUSupportsShaderFormats((SDL_GPUShaderFormat)formats, name);
    PYSDL3_UNLOCK(st);
    return PyBool_FromLong(supported);
}

static int
gpu_add_const(PyObject *m, const char *name, unsigned long long value)
{
    PyObject *v = PyLong_FromUnsignedLongLong(value);
    if (!v) {
        return -1;
    }
    int rc = PyModule_AddObjectRef(m, name, v);
    Py_DECREF(v);
    return rc;
}

PyDoc_STRVAR(gpu_get_drivers_doc,
             "get_drivers() -> list[str]\n\nReturn a list of all available GPU driver names.");

static PyObject *
gpu_get_drivers(PyObject *module, PyObject *Py_UNUSED(ignored))
{
    ModuleState *st = pysdl3_state_from_module(module);
    if (!st) {
        return NULL;
    }
    typedef char GpuDriverName[64];
    GpuDriverName stack_names[16];
    GpuDriverName *names = stack_names;
    int n = 0;
    PYSDL3_LOCK(st);
    n = SDL_GetNumGPUDrivers();
    if (n > 0) {
        if (n > 16) {
            names = (GpuDriverName *)SDL_calloc((size_t)n, sizeof(*names));
        }
        if (names) {
            for (int i = 0; i < n; i++) {
                const char *s = SDL_GetGPUDriver(i);
                SDL_strlcpy(names[i], s ? s : "", sizeof(names[i]));
            }
        }
    }
    PYSDL3_UNLOCK(st);
    if (n > 0 && !names) {
        return PyErr_NoMemory();
    }
    PyObject *list = PyList_New(n > 0 ? n : 0);
    if (!list) {
        if (names != stack_names) {
            SDL_free(names);
        }
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        PyObject *item = PyUnicode_FromString(names[i]);
        if (!item) {
            Py_DECREF(list);
            if (names != stack_names) {
                SDL_free(names);
            }
            return NULL;
        }
        PyList_SET_ITEM(list, i, item);
    }
    if (names != stack_names) {
        SDL_free(names);
    }
    return list;
}

int
sdl_gpu_module(PyObject *m)
{
    ModuleState *st = pysdl3_state_from_module(m);
    if (!st) {
        return -1;
    }
    st->t_gpu_device = pysdl3_type_from_module(m, &Device_spec);
    if (!st->t_gpu_device) {
        return -1;
    }
    if (PyModule_AddObjectRef(m, "Device", st->t_gpu_device) < 0) {
        return -1;
    }
    for (int i = 0; i < GPU_KIND_COUNT; i++) {
        st->t_gpu_types[i] = pysdl3_type_from_module(m, gpu_types[i].spec);
        if (!st->t_gpu_types[i] ||
            PyModule_AddObjectRef(m, gpu_types[i].name, st->t_gpu_types[i]) < 0) {
            return -1;
        }
    }
    static PyMethodDef gpu_methods[] = {
        {"get_num_drivers", gpu_get_num_drivers, METH_NOARGS, gpu_get_num_drivers_doc},
        {"get_driver", (PyCFunction)(void (*)(void))gpu_get_driver, METH_VARARGS | METH_KEYWORDS,
         gpu_get_driver_doc},
        {"get_drivers", gpu_get_drivers, METH_NOARGS, gpu_get_drivers_doc},
        {"supports_shader_formats", (PyCFunction)(void (*)(void))gpu_supports_shader_formats,
         METH_VARARGS | METH_KEYWORDS, gpu_supports_shader_formats_doc},
        {NULL, NULL, 0, NULL}};
    if (PyModule_AddFunctions(m, gpu_methods) < 0) {
        return -1;
    }
    if (gpu_add_const(m, "GPU_SHADERFORMAT_SPIRV", SDL_GPU_SHADERFORMAT_SPIRV) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_DXBC", SDL_GPU_SHADERFORMAT_DXBC) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_DXIL", SDL_GPU_SHADERFORMAT_DXIL) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_MSL", SDL_GPU_SHADERFORMAT_MSL) < 0 ||
        gpu_add_const(m, "GPU_SHADERFORMAT_METALLIB", SDL_GPU_SHADERFORMAT_METALLIB) < 0 ||
        gpu_add_const(m, "GPUSHADERSTAGE_VERTEX", SDL_GPU_SHADERSTAGE_VERTEX) < 0 ||
        gpu_add_const(m, "GPUSHADERSTAGE_FRAGMENT", SDL_GPU_SHADERSTAGE_FRAGMENT) < 0 ||
        gpu_add_constants(m) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_gpu_available", Py_True);
}
