#define PY_SSIZE_T_CLEAN
#include "common.h"

#if PYSDL3_HAS_GFX
#include <float.h>
#include <limits.h>
#include <stdlib.h>
#include <SDL3_gfxPrimitives.h>
#include <SDL3_rotozoom.h>

/* Bindings for the drawing and rotozoom functions of SDL3_gfx, a community port
   of SDL_gfx. It checks almost nothing itself, so every limit below protects its
   32-bit arithmetic or its buffers.

   Not exposed: the character and string functions, which cache textures in
   globals shared by all renderers; texturedPolygon(); and the 8-bit rotozoom
   paths, which dereference a missing palette. */

/* Polygons compute 65536 * (x2 - x1) in an int. At this limit it fits even after
   a pie radius or a line width has been added to both ends. */
#define MAX_COORD 16000.0f
/* The ellipse code computes 2 * rx * rx * ry in an int; its antialiased variant
   already draws stray pixels a little above this. */
#define MAX_RADIUS 1000.0f
#define MAX_WIDTH  1000.0f
/* More control points underflow pow(1 - t, n - 1) near the end of the curve,
   which then jumps to (0, 0). */
#define MIN_BEZIER_POINTS 3
#define MAX_BEZIER_POINTS 20
#define MIN_BEZIER_STEPS  2
#define MAX_BEZIER_STEPS  1000
/* Filling costs the number of points times the height, with the lock held. */
#define MAX_POLYGON_POINTS 65535

/* Surface side and output area (256 MiB of RGBA32). */
#define MAX_SIDE 16384
#define MAX_AREA (1 << 26)
#define MIN_ZOOM 0.001

/* Exported by SDL3_gfxPrimitives.c but missing from its header. With our own
   cache pointer a failed allocation is reported. filledPolygonRGBA() uses a global
   buffer instead and, if realloc() fails, writes past the old, smaller one. Thick
   lines and filled pies still go through it, with at most a few KiB. */
extern bool filledPolygonRGBAMT(SDL_Renderer *renderer, const float *vx, const float *vy, Sint32 n,
                                Uint8 r, Uint8 g, Uint8 b, Uint8 a, Sint32 **polyInts,
                                bool *polyAllocated);

typedef enum {
    SHAPE_NOTHING,
    SHAPE_AA_LINE,
    SHAPE_THICK_LINE,
    SHAPE_ELLIPSE,
    SHAPE_AA_ELLIPSE,
    SHAPE_FILLED_ELLIPSE,
    SHAPE_ARC,
    SHAPE_PIE,
    SHAPE_FILLED_PIE,
    SHAPE_RECT,
    SHAPE_FILLED_RECT,
    SHAPE_ROUNDED_RECT,
    SHAPE_FILLED_ROUNDED_RECT,
    SHAPE_POLYGON,
    SHAPE_AA_POLYGON,
    SHAPE_FILLED_POLYGON,
    SHAPE_BEZIER
} ShapeKind;

typedef struct {
    ShapeKind kind;
    SDL_Color color;
    SDL_FPoint p1; /* start, or center */
    SDL_FPoint p2; /* end */
    float rx;      /* radius, or line width */
    float ry;
    int start; /* degrees, 0..359 */
    int end;
    SDL_FRect rect;
    float *vx; /* count coordinates, followed by those of vy */
    float *vy;
    int count;
    int steps;
} Shape;

static int
check_coords(const float *values, int count, const char *what)
{
    for (int i = 0; i < count; i++) {
        if (!(values[i] >= -MAX_COORD && values[i] <= MAX_COORD)) {
            PyErr_Format(PyExc_ValueError, "%s must be within -%d..%d", what, (int)MAX_COORD,
                         (int)MAX_COORD);
            return -1;
        }
    }
    return 0;
}

static int
check_radius(float radius, const char *what)
{
    if (!(radius >= 0.0f && radius <= MAX_RADIUS)) {
        PyErr_Format(PyExc_ValueError, "%s must be within 0..%d", what, (int)MAX_RADIUS);
        return -1;
    }
    return 0;
}

static int
parse_position(PyObject *obj, SDL_FPoint *out, const char *what)
{
    if (pysdl3_parse_fpoint(obj, out, what) < 0) {
        return -1;
    }
    const float xy[] = {out->x, out->y};
    return check_coords(xy, 2, what);
}

/* Fills vx, vy and count; the caller frees shape->vx with PyMem_Free(). */
static int
parse_points(PyObject *obj, Shape *shape, int min, int max)
{
    PyObject *tup = PySequence_Tuple(obj);
    if (!tup) {
        return -1;
    }
    Py_ssize_t n = PyTuple_GET_SIZE(tup);
    int result = -1;
    if (n < min || n > max) {
        PyErr_Format(PyExc_ValueError, "points must have %d to %d items, got %zd", min, max, n);
        goto done;
    }
    shape->vx = PyMem_New(float, 2 * n);
    if (!shape->vx) {
        PyErr_NoMemory();
        goto done;
    }
    shape->vy = shape->vx + n;
    shape->count = (int)n;
    for (Py_ssize_t i = 0; i < n; i++) {
        SDL_FPoint point;
        if (parse_position(PyTuple_GET_ITEM(tup, i), &point, "point") < 0) {
            goto done;
        }
        shape->vx[i] = point.x;
        shape->vy[i] = point.y;
    }
    result = 0;
done:
    Py_DECREF(tup);
    return result;
}

static bool
draw_plain_rect(SDL_Renderer *ren, const Shape *s)
{
    const SDL_Color c = s->color;
    return SDL_SetRenderDrawBlendMode(ren, c.a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND) &&
           SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a) &&
           (s->kind == SHAPE_RECT ? SDL_RenderRect(ren, &s->rect)
                                  : SDL_RenderFillRect(ren, &s->rect));
}

static bool
draw_filled_polygon(SDL_Renderer *ren, const Shape *s)
{
    const SDL_Color c = s->color;
    Sint32 *buffer = NULL;
    bool allocated = false;
    bool ok =
        filledPolygonRGBAMT(ren, s->vx, s->vy, s->count, c.r, c.g, c.b, c.a, &buffer, &allocated);
    free(buffer); /* malloc() of SDL3_gfx */
    return ok;
}

/* Must be called with st->lock held, after SDL_ClearError(). */
static bool
draw_shape_locked(SDL_Renderer *ren, const Shape *s)
{
    const Uint8 r = s->color.r, g = s->color.g, b = s->color.b, a = s->color.a;
    const float x = s->p1.x, y = s->p1.y;
    /* SDL3_gfx takes inclusive corners. */
    const float right = s->rect.x + s->rect.w - 1.0f;
    const float bottom = s->rect.y + s->rect.h - 1.0f;
    switch (s->kind) {
    case SHAPE_NOTHING:
        return true;
    case SHAPE_AA_LINE:
        return aalineRGBA(ren, x, y, s->p2.x, s->p2.y, r, g, b, a);
    case SHAPE_THICK_LINE:
        return thickLineRGBA(ren, x, y, s->p2.x, s->p2.y, s->rx, r, g, b, a);
    case SHAPE_ELLIPSE:
        return ellipseRGBA(ren, x, y, s->rx, s->ry, r, g, b, a);
    case SHAPE_AA_ELLIPSE:
        return aaellipseRGBA(ren, x, y, s->rx, s->ry, r, g, b, a);
    case SHAPE_FILLED_ELLIPSE:
        return filledEllipseRGBA(ren, x, y, s->rx, s->ry, r, g, b, a);
    case SHAPE_ARC:
        return arcRGBA(ren, x, y, s->rx, s->start, s->end, r, g, b, a);
    case SHAPE_PIE:
        return pieRGBA(ren, x, y, s->rx, s->start, s->end, r, g, b, a);
    case SHAPE_FILLED_PIE:
        return filledPieRGBA(ren, x, y, s->rx, s->start, s->end, r, g, b, a);
    case SHAPE_RECT:
    case SHAPE_FILLED_RECT:
        return draw_plain_rect(ren, s);
    case SHAPE_ROUNDED_RECT:
        /* Returns false even when it succeeds. */
        (void)roundedRectangleRGBA(ren, s->rect.x, s->rect.y, right, bottom, s->rx, r, g, b, a);
        return SDL_GetError()[0] == '\0';
    case SHAPE_FILLED_ROUNDED_RECT:
        return roundedBoxRGBA(ren, s->rect.x, s->rect.y, right, bottom, s->rx, r, g, b, a);
    case SHAPE_POLYGON:
        return polygonRGBA(ren, s->vx, s->vy, s->count, r, g, b, a);
    case SHAPE_AA_POLYGON:
        return aapolygonRGBA(ren, s->vx, s->vy, s->count, r, g, b, a);
    case SHAPE_FILLED_POLYGON:
        return draw_filled_polygon(ren, s);
    case SHAPE_BEZIER:
        return bezierRGBA(ren, s->vx, s->vy, s->count, s->steps, r, g, b, a);
    }
    return true;
}

/* Draws shape and frees its points. SDL3_gfx changes the draw color and blend
   mode, which are properties of Renderer, so both are restored. */
static PyObject *
draw_shape(ModuleState *st, PyObject *renderer_obj, Shape *shape)
{
    if (!PyObject_TypeCheck(renderer_obj, (PyTypeObject *)st->t_renderer)) {
        PyMem_Free(shape->vx);
        PyErr_SetString(PyExc_TypeError, "expected a Renderer");
        return NULL;
    }
    bool ok = false;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Renderer *ren = pysdl3_renderer_valid(st, renderer_obj);
    if (ren) {
        SDL_FColor color;
        SDL_BlendMode blend;
        SDL_ClearError();
        if (SDL_GetRenderDrawColorFloat(ren, &color.r, &color.g, &color.b, &color.a) &&
            SDL_GetRenderDrawBlendMode(ren, &blend)) {
            ok = draw_shape_locked(ren, shape);
            if (!ok) {
                pysdl3_capture_error(errbuf, sizeof errbuf);
                if (!errbuf[0]) {
                    /* The arguments are valid, so only malloc() can have failed. */
                    SDL_strlcpy(errbuf, PYSDL3_OOM_MESSAGE, sizeof errbuf);
                }
            }
            SDL_SetRenderDrawColorFloat(ren, color.r, color.g, color.b, color.a);
            SDL_SetRenderDrawBlendMode(ren, blend);
        } else {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    PyMem_Free(shape->vx);
    if (!ren) {
        PyErr_SetString(PyExc_ValueError, "Renderer is destroyed");
        return NULL;
    }
    return pysdl3_check_result(st, ok, errbuf);
}

PyDoc_STRVAR(gfx_aa_line_doc, "aa_line(renderer, start, end, color) -> None\n\n"
                              "Draw an antialiased line between two (x, y) points.");

static PyObject *
gfx_aa_line(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "start", "end", "color", NULL};
    PyObject *renderer, *start, *end, *color;
    Shape shape = {.kind = SHAPE_AA_LINE};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OOOO:aa_line", kwlist, &renderer, &start, &end,
                                     &color) ||
        parse_position(start, &shape.p1, "start") < 0 ||
        parse_position(end, &shape.p2, "end") < 0 ||
        pysdl3_parse_color(color, &shape.color, "color") < 0) {
        return NULL;
    }
    return draw_shape(st, renderer, &shape);
}

PyDoc_STRVAR(gfx_thick_line_doc,
             "thick_line(renderer, start, end, width, color) -> None\n\n"
             "Draw a line of the given width, from 1 to 1000, between two (x, y) points.");

static PyObject *
gfx_thick_line(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "start", "end", "width", "color", NULL};
    PyObject *renderer, *start, *end, *color;
    Shape shape = {.kind = SHAPE_THICK_LINE};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OOOfO:thick_line", kwlist, &renderer, &start,
                                     &end, &shape.rx, &color) ||
        parse_position(start, &shape.p1, "start") < 0 ||
        parse_position(end, &shape.p2, "end") < 0 ||
        pysdl3_parse_color(color, &shape.color, "color") < 0) {
        return NULL;
    }
    if (!(shape.rx >= 1.0f && shape.rx <= MAX_WIDTH)) {
        PyErr_Format(PyExc_ValueError, "width must be within 1..%d", (int)MAX_WIDTH);
        return NULL;
    }
    if (shape.p1.x == shape.p2.x && shape.p1.y == shape.p2.y) {
        /* SDL3_gfx draws an off-center box of about 1.5 times the width. */
        const float half = SDL_floorf(shape.rx / 2.0f);
        const SDL_FRect dot = {shape.p1.x - half, shape.p1.y - half, shape.rx, shape.rx};
        shape.kind = SHAPE_FILLED_RECT;
        shape.rect = dot;
    }
    return draw_shape(st, renderer, &shape);
}

/* Finishes circle() and ellipse(): checks the values parsed into shape. */
static PyObject *
draw_ellipse(ModuleState *st, PyObject *renderer, PyObject *color, Shape *shape)
{
    const float center[] = {shape->p1.x, shape->p1.y};
    if (check_coords(center, 2, "x and y") < 0 || check_radius(shape->rx, "radius") < 0 ||
        check_radius(shape->ry, "radius") < 0 ||
        pysdl3_parse_color(color, &shape->color, "color") < 0) {
        return NULL;
    }
    if (shape->kind == SHAPE_AA_ELLIPSE) {
        /* Below 1 the antialiased code divides by zero; the other one does this itself. */
        shape->rx = shape->rx > 0.0f ? SDL_max(shape->rx, 1.0f) : 0.0f;
        shape->ry = shape->ry > 0.0f ? SDL_max(shape->ry, 1.0f) : 0.0f;
    }
    return draw_shape(st, renderer, shape);
}

PyDoc_STRVAR(gfx_circle_doc, "circle(renderer, x, y, radius, color, *, aa=False) -> None\n\n"
                             "Draw the outline of a circle, antialiased if aa is true. The radius\n"
                             "is at most 1000.");

static PyObject *
gfx_circle(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x", "y", "radius", "color", "aa", NULL};
    PyObject *renderer, *color;
    int aa = 0;
    Shape shape = {0};
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "OfffO|$p:circle", kwlist, &renderer,
                                            &shape.p1.x, &shape.p1.y, &shape.rx, &color, &aa)) {
        return NULL;
    }
    shape.kind = aa ? SHAPE_AA_ELLIPSE : SHAPE_ELLIPSE;
    shape.ry = shape.rx;
    return draw_ellipse(st, renderer, color, &shape);
}

PyDoc_STRVAR(gfx_filled_circle_doc, "filled_circle(renderer, x, y, radius, color) -> None\n\n"
                                    "Draw a filled circle. The radius is at most 1000.");

static PyObject *
gfx_filled_circle(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x", "y", "radius", "color", NULL};
    PyObject *renderer, *color;
    Shape shape = {.kind = SHAPE_FILLED_ELLIPSE};
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "OfffO:filled_circle", kwlist, &renderer,
                                            &shape.p1.x, &shape.p1.y, &shape.rx, &color)) {
        return NULL;
    }
    shape.ry = shape.rx;
    return draw_ellipse(st, renderer, color, &shape);
}

PyDoc_STRVAR(gfx_ellipse_doc,
             "ellipse(renderer, x, y, rx, ry, color, *, aa=False) -> None\n\n"
             "Draw the outline of an ellipse, antialiased if aa is true. The radii\n"
             "are at most 1000.");

static PyObject *
gfx_ellipse(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x", "y", "rx", "ry", "color", "aa", NULL};
    PyObject *renderer, *color;
    int aa = 0;
    Shape shape = {0};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OffffO|$p:ellipse", kwlist, &renderer,
                                     &shape.p1.x, &shape.p1.y, &shape.rx, &shape.ry, &color, &aa)) {
        return NULL;
    }
    shape.kind = aa ? SHAPE_AA_ELLIPSE : SHAPE_ELLIPSE;
    return draw_ellipse(st, renderer, color, &shape);
}

PyDoc_STRVAR(gfx_filled_ellipse_doc, "filled_ellipse(renderer, x, y, rx, ry, color) -> None\n\n"
                                     "Draw a filled ellipse. The radii are at most 1000.");

static PyObject *
gfx_filled_ellipse(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x", "y", "rx", "ry", "color", NULL};
    PyObject *renderer, *color;
    Shape shape = {.kind = SHAPE_FILLED_ELLIPSE};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OffffO:filled_ellipse", kwlist, &renderer,
                                     &shape.p1.x, &shape.p1.y, &shape.rx, &shape.ry, &color)) {
        return NULL;
    }
    return draw_ellipse(st, renderer, color, &shape);
}

/* Angles as SDL3_gfx handles them: 0..359, going through 0 when start > end. It
   reduces both modulo 360, so a whole turn becomes `full` instead of nothing. */
static void
set_angles(Shape *shape, int start, int end, ShapeKind full)
{
    shape->start = ((start % 360) + 360) % 360;
    shape->end = ((end % 360) + 360) % 360;
    if ((long long)end - start >= 360) {
        shape->kind = full;
        shape->ry = shape->rx;
    }
}

PyDoc_STRVAR(gfx_arc_doc,
             "arc(renderer, x, y, radius, start, end, color) -> None\n\n"
             "Draw part of the outline of a circle, from start to end degrees. Angles\n"
             "begin at the positive x axis and grow clockwise; if end is before start,\n"
             "the arc goes through 0. A span of 360 or more draws the whole circle. The\n"
             "radius is at most 1000.");

static PyObject *
gfx_arc(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x", "y", "radius", "start", "end", "color", NULL};
    PyObject *renderer, *color;
    int start, end;
    Shape shape = {.kind = SHAPE_ARC};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OfffiiO:arc", kwlist, &renderer, &shape.p1.x,
                                     &shape.p1.y, &shape.rx, &start, &end, &color)) {
        return NULL;
    }
    set_angles(&shape, start, end, SHAPE_ELLIPSE);
    return draw_ellipse(st, renderer, color, &shape);
}

PyDoc_STRVAR(gfx_pie_doc,
             "pie(renderer, x, y, radius, start, end, color, *, filled=False) -> None\n\n"
             "Draw a pie slice: an arc closed through its center. Angles work as in\n"
             "arc(), and a span of 360 or more draws the whole circle.");

static PyObject *
gfx_pie(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "x",     "y",      "radius", "start",
                             "end",      "color", "filled", NULL};
    PyObject *renderer, *color;
    int start, end, filled = 0;
    Shape shape = {0};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OfffiiO|$p:pie", kwlist, &renderer, &shape.p1.x,
                                     &shape.p1.y, &shape.rx, &start, &end, &color, &filled)) {
        return NULL;
    }
    shape.kind = filled ? SHAPE_FILLED_PIE : SHAPE_PIE;
    set_angles(&shape, start, end, filled ? SHAPE_FILLED_ELLIPSE : SHAPE_ELLIPSE);
    return draw_ellipse(st, renderer, color, &shape);
}

PyDoc_STRVAR(gfx_rounded_rect_doc,
             "rounded_rect(renderer, rect, radius, color, *, filled=False) -> None\n\n"
             "Draw an (x, y, w, h) rectangle with rounded corners. The radius is limited\n"
             "to half of the shorter side.");

static PyObject *
gfx_rounded_rect(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "rect", "radius", "color", "filled", NULL};
    PyObject *renderer, *rect, *color;
    int filled = 0;
    Shape shape = {0};
    if (!st ||
        !PyArg_ParseTupleAndKeywords(args, kwds, "OOfO|$p:rounded_rect", kwlist, &renderer, &rect,
                                     &shape.rx, &color, &filled) ||
        pysdl3_parse_frect(rect, &shape.rect, "rect") < 0 ||
        pysdl3_parse_color(color, &shape.color, "color") < 0) {
        return NULL;
    }
    const SDL_FRect box = shape.rect;
    const float edges[] = {box.x, box.y, box.x + box.w, box.y + box.h};
    if (check_coords(edges, 4, "rect edges") < 0) {
        return NULL;
    }
    if (box.w < 0.0f || box.h < 0.0f) {
        PyErr_SetString(PyExc_ValueError, "rect width and height must not be negative");
        return NULL;
    }
    if (!(shape.rx >= 0.0f && shape.rx <= FLT_MAX)) {
        PyErr_SetString(PyExc_ValueError, "radius must be a finite number, 0 or greater");
        return NULL;
    }
    /* SDL3_gfx draws outside of the box when it has to reduce the radius itself. */
    const float side = SDL_min(box.w, box.h) - (filled ? 0.0f : 1.0f);
    shape.rx = SDL_min(shape.rx, SDL_floorf(side / 2.0f));
    if (box.w == 0.0f || box.h == 0.0f) {
        shape.kind = SHAPE_NOTHING;
    } else if (shape.rx <= 1.0f) {
        shape.kind = filled ? SHAPE_FILLED_RECT : SHAPE_RECT;
    } else {
        shape.kind = filled ? SHAPE_FILLED_ROUNDED_RECT : SHAPE_ROUNDED_RECT;
    }
    return draw_shape(st, renderer, &shape);
}

PyDoc_STRVAR(gfx_polygon_doc,
             "polygon(renderer, points, color, *, filled=False, aa=False) -> None\n\n"
             "Draw a closed polygon through 3 or more (x, y) points. filled and aa cannot\n"
             "be combined; draw the antialiased outline over the filled polygon instead.");

static PyObject *
gfx_polygon(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "points", "color", "filled", "aa", NULL};
    PyObject *renderer, *points, *color;
    int filled = 0, aa = 0;
    Shape shape = {0};
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "OOO|$pp:polygon", kwlist, &renderer,
                                            &points, &color, &filled, &aa)) {
        return NULL;
    }
    if (filled && aa) {
        PyErr_SetString(PyExc_ValueError, "filled and aa cannot be combined");
        return NULL;
    }
    if (pysdl3_parse_color(color, &shape.color, "color") < 0 ||
        parse_points(points, &shape, 3, MAX_POLYGON_POINTS) < 0) {
        PyMem_Free(shape.vx);
        return NULL;
    }
    if (filled) {
        shape.kind = SHAPE_FILLED_POLYGON;
    } else {
        shape.kind = aa ? SHAPE_AA_POLYGON : SHAPE_POLYGON;
    }
    return draw_shape(st, renderer, &shape);
}

PyDoc_STRVAR(gfx_bezier_doc,
             "bezier(renderer, points, steps, color) -> None\n\n"
             "Draw a Bezier curve with 3 to 20 control points. steps, from 2 to 1000, is\n"
             "the number of line segments per control point.");

static PyObject *
gfx_bezier(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"renderer", "points", "steps", "color", NULL};
    PyObject *renderer, *points, *color;
    Shape shape = {.kind = SHAPE_BEZIER};
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "OOiO:bezier", kwlist, &renderer, &points,
                                            &shape.steps, &color)) {
        return NULL;
    }
    if (shape.steps < MIN_BEZIER_STEPS || shape.steps > MAX_BEZIER_STEPS) {
        PyErr_Format(PyExc_ValueError, "steps must be within %d..%d", MIN_BEZIER_STEPS,
                     MAX_BEZIER_STEPS);
        return NULL;
    }
    if (pysdl3_parse_color(color, &shape.color, "color") < 0 ||
        parse_points(points, &shape, MIN_BEZIER_POINTS, MAX_BEZIER_POINTS) < 0) {
        PyMem_Free(shape.vx);
        return NULL;
    }
    return draw_shape(st, renderer, &shape);
}

typedef struct {
    bool shrink;
    bool smooth;
    double angle; /* degrees; only with zoom_x == zoom_y, which is all SDL3_gfx supports */
    double zoom_x;
    double zoom_y;
    int factor_x;
    int factor_y;
} Transform;

/* SDL3_gfx rotates around the middle of a surface with sides rounded down to even
   numbers, which crops odd ones, and smoothing skips the last row and column, which
   is all there is of a side of 1. Adds a transparent row or column where needed.
   Replaces rgba; NULL with the SDL error set on failure. */
static SDL_Surface *
pad_to_even(SDL_Surface *rgba)
{
    if (rgba->w % 2 == 0 && rgba->h % 2 == 0) {
        return rgba;
    }
    SDL_Surface *padded =
        SDL_CreateSurface(rgba->w + (rgba->w % 2), rgba->h + (rgba->h % 2), rgba->format);
    if (padded) { /* zero-filled by SDL */
        for (int y = 0; y < rgba->h; y++) {
            SDL_memcpy((Uint8 *)padded->pixels + ((size_t)y * (size_t)padded->pitch),
                       (Uint8 *)rgba->pixels + ((size_t)y * (size_t)rgba->pitch),
                       (size_t)rgba->w * 4);
        }
    }
    SDL_DestroySurface(rgba);
    return padded;
}

/* Must be called with st->lock held. Returns a new surface, or NULL with *errmsg
   set to a static message or the SDL error set. */
static SDL_Surface *
transform_surface_locked(SDL_Surface *source, const Transform *t, const char **errmsg)
{
    const int w = source->w, h = source->h;
    int out_w = 1, out_h = 1;
    /* SDL3_gfx ignores smaller angles too. */
    const bool rotate = !t->shrink && SDL_fabs(t->angle) > MIN_ZOOM;
    if (w < 1 || h < 1) {
        *errmsg = "Surface is empty";
        return NULL;
    }
    if (w > MAX_SIDE || h > MAX_SIDE) {
        *errmsg = "Surface is larger than 16384 pixels on a side";
        return NULL;
    }
    if (t->shrink) {
        if (t->factor_x > w || t->factor_y > h) {
            *errmsg = "factors must not exceed the surface size";
            return NULL;
        }
        /* The color sums of one box must fit in an int. */
        if ((Sint64)t->factor_x * t->factor_y > INT_MAX / 255) {
            *errmsg = "factors are too large";
            return NULL;
        }
    } else if (rotate) {
        rotozoomSurfaceSize(w + (w % 2), h + (h % 2), t->angle, t->zoom_x, &out_w, &out_h);
    } else {
        zoomSurfaceSize(w, h, t->zoom_x, t->zoom_y, &out_w, &out_h);
    }
    if (out_w > MAX_SIDE || out_h > MAX_SIDE || (Sint64)out_w * out_h > MAX_AREA) {
        *errmsg = "the result would exceed 16384 pixels on a side or 67108864 in total";
        return NULL;
    }
    /* Always convert: SDL3_gfx does not check its own conversion, and misreads
       8-bit surfaces without a palette and 32-bit formats like XRGB2101010. */
    SDL_Surface *rgba = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
    if (rgba && rotate) {
        rgba = pad_to_even(rgba);
    }
    if (!rgba) {
        return NULL;
    }
    SDL_Surface *result;
    if (t->shrink) {
        result = shrinkSurface(rgba, t->factor_x, t->factor_y);
    } else if (rotate) {
        result = rotozoomSurface(rgba, t->angle, t->zoom_x, t->smooth);
    } else {
        /* Smoothing divides by the output size minus one. */
        result = zoomSurface(rgba, t->zoom_x, t->zoom_y, t->smooth && out_w > 1 && out_h > 1);
    }
    SDL_DestroySurface(rgba);
    if (result) {
        /* It still covers two guard rows that SDL3_gfx hides by reducing h. */
        SDL_SetSurfaceClipRect(result, NULL);
    }
    return result;
}

static PyObject *
transform_surface(ModuleState *st, PyObject *surface_obj, const Transform *t)
{
    if (!PyObject_TypeCheck(surface_obj, (PyTypeObject *)st->t_surface)) {
        PyErr_SetString(PyExc_TypeError, "expected a Surface");
        return NULL;
    }
    /* Allocated first, so that quit() cannot run between creation and wrapping. */
    SurfaceObject *wrapped = pysdl3_surface_alloc(st);
    if (!wrapped) {
        return NULL;
    }
    const char *errmsg = NULL;
    char errbuf[PYSDL3_ERROR_BUFFER_SIZE];
    PYSDL3_LOCK(st);
    SDL_Surface *source = pysdl3_surface_ptr(st, surface_obj, &errmsg);
    if (source) {
        SDL_ClearError();
        wrapped->surface = transform_surface_locked(source, t, &errmsg);
        wrapped->gen = st->generation;
        if (!wrapped->surface) {
            pysdl3_capture_error(errbuf, sizeof errbuf);
        }
    }
    PYSDL3_UNLOCK(st);
    if (wrapped->surface) {
        return (PyObject *)wrapped;
    }
    Py_DECREF(wrapped);
    if (errmsg) {
        PyErr_SetString(PyExc_ValueError, errmsg);
        return NULL;
    }
    return pysdl3_raise(st, errbuf);
}

/* The upper limit keeps the computed output size within an int. */
static int
check_zoom(double zoom, const char *what)
{
    if (!(zoom >= MIN_ZOOM && zoom <= MAX_SIDE)) {
        PyErr_Format(PyExc_ValueError, "%s must be within 0.001..%d", what, MAX_SIDE);
        return -1;
    }
    return 0;
}

PyDoc_STRVAR(gfx_rotozoom_doc,
             "rotozoom(surface, angle, zoom=1.0, smooth=True) -> Surface\n\n"
             "Return a copy rotated counterclockwise by angle degrees and scaled by zoom,\n"
             "large enough for the whole image. The result is RGBA32 with transparent\n"
             "corners. smooth interpolates between pixels.");

static PyObject *
gfx_rotozoom(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"surface", "angle", "zoom", "smooth", NULL};
    PyObject *surface;
    double angle, zoom = 1.0;
    int smooth = 1;
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "Od|dp:rotozoom", kwlist, &surface, &angle,
                                            &zoom, &smooth)) {
        return NULL;
    }
    if (!(SDL_fabs(angle) <= DBL_MAX)) {
        PyErr_SetString(PyExc_ValueError, "angle must be finite");
        return NULL;
    }
    if (check_zoom(zoom, "zoom") < 0) {
        return NULL;
    }
    const Transform t = {.angle = angle, .zoom_x = zoom, .zoom_y = zoom, .smooth = smooth != 0};
    return transform_surface(st, surface, &t);
}

PyDoc_STRVAR(gfx_zoom_doc, "zoom(surface, zoom_x, zoom_y, smooth=True) -> Surface\n\n"
                           "Return a scaled RGBA32 copy. A negative factor also flips that axis.");

static PyObject *
gfx_zoom(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"surface", "zoom_x", "zoom_y", "smooth", NULL};
    PyObject *surface;
    double zoom_x, zoom_y;
    int smooth = 1;
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "Odd|p:zoom", kwlist, &surface, &zoom_x,
                                            &zoom_y, &smooth)) {
        return NULL;
    }
    if (check_zoom(SDL_fabs(zoom_x), "zoom_x (absolute value)") < 0 ||
        check_zoom(SDL_fabs(zoom_y), "zoom_y (absolute value)") < 0) {
        return NULL;
    }
    const Transform t = {.zoom_x = zoom_x, .zoom_y = zoom_y, .smooth = smooth != 0};
    return transform_surface(st, surface, &t);
}

PyDoc_STRVAR(gfx_shrink_doc,
             "shrink(surface, factor_x, factor_y) -> Surface\n\n"
             "Return an RGBA32 copy reduced by whole factors (2 is half the size), where\n"
             "each pixel is the average of a factor_x by factor_y box.");

static PyObject *
gfx_shrink(PyObject *module, PyObject *args, PyObject *kwds)
{
    ModuleState *st = pysdl3_state_from_module(module);
    static char *kwlist[] = {"surface", "factor_x", "factor_y", NULL};
    PyObject *surface;
    Transform t = {.shrink = true};
    if (!st || !PyArg_ParseTupleAndKeywords(args, kwds, "Oii:shrink", kwlist, &surface, &t.factor_x,
                                            &t.factor_y)) {
        return NULL;
    }
    if (t.factor_x < 1 || t.factor_y < 1) {
        PyErr_SetString(PyExc_ValueError, "factors must be 1 or greater");
        return NULL;
    }
    return transform_surface(st, surface, &t);
}
#endif

int
sdl_gfx_module(PyObject *m)
{
#if PYSDL3_HAS_GFX
#define GFX_METHOD(name)                                                                           \
    {                                                                                              \
        "gfx_" #name, (PyCFunction)(void (*)(void))gfx_##name, METH_VARARGS | METH_KEYWORDS,       \
            gfx_##name##_doc                                                                       \
    }
    static PyMethodDef gfx_methods[] = {
        GFX_METHOD(aa_line),        GFX_METHOD(arc),          GFX_METHOD(bezier),
        GFX_METHOD(circle),         GFX_METHOD(ellipse),      GFX_METHOD(filled_circle),
        GFX_METHOD(filled_ellipse), GFX_METHOD(pie),          GFX_METHOD(polygon),
        GFX_METHOD(rotozoom),       GFX_METHOD(rounded_rect), GFX_METHOD(shrink),
        GFX_METHOD(thick_line),     GFX_METHOD(zoom),         {NULL, NULL, 0, NULL}};
#undef GFX_METHOD
    if (PyModule_AddFunctions(m, gfx_methods) < 0) {
        return -1;
    }
    return PyModule_AddObjectRef(m, "_gfx_available", Py_True);
#else
    (void)m;
    return 0;
#endif
}
