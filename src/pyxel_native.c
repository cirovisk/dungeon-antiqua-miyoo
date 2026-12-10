#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <time.h>
#include <pthread.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#include "../third_party/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"

#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"

#ifdef MIYOO_DEVICE
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/soundcard.h>
#else
#include <SDL.h>
#endif

/* ============================================================================
 * Constants (matching Pyxel 2.x key / gamepad codes)
 * ============================================================================ */
#define MAX_KEYS 65536
#define KEY_NONE 0
#define KEY_BACKSPACE 8
#define KEY_TAB 9
#define KEY_RETURN 13
#define KEY_ESCAPE 27
#define KEY_SPACE 32
#define KEY_0 48
#define KEY_1 49
#define KEY_2 50
#define KEY_3 51
#define KEY_4 52
#define KEY_5 53
#define KEY_6 54
#define KEY_7 55
#define KEY_8 56
#define KEY_9 57
#define KEY_A 97
#define KEY_D 100
#define KEY_H 104
#define KEY_I 105
#define KEY_J 106
#define KEY_K 107
#define KEY_L 108
#define KEY_S 115
#define KEY_W 119
#define KEY_X 120
#define KEY_Z 122

#define KEY_RIGHT 0x4000004f
#define KEY_LEFT  0x40000050
#define KEY_DOWN  0x40000051
#define KEY_UP    0x40000052
#define KEY_LCTRL  0x400000e0
#define KEY_LSHIFT 0x400000e1
#define KEY_LALT   0x400000e2
#define KEY_RCTRL  0x400000e4
#define KEY_RSHIFT 0x400000e5
#define KEY_RALT   0x400000e6
#define KEY_SHIFT  0x40000100

#define MOUSE_BUTTON_LEFT   0x20000001
#define MOUSE_BUTTON_MIDDLE 0x20000002
#define MOUSE_BUTTON_RIGHT  0x20000003

#define GAMEPAD1_AXIS_LEFTX  0x30000000
#define GAMEPAD1_AXIS_LEFTY  0x30000001
#define GAMEPAD1_AXIS_RIGHTX 0x30000002
#define GAMEPAD1_AXIS_RIGHTY 0x30000003
#define GAMEPAD1_BUTTON_A             0x30000010
#define GAMEPAD1_BUTTON_B             0x30000011
#define GAMEPAD1_BUTTON_X             0x30000012
#define GAMEPAD1_BUTTON_Y             0x30000013
#define GAMEPAD1_BUTTON_BACK          0x30000014
#define GAMEPAD1_BUTTON_GUIDE         0x30000015
#define GAMEPAD1_BUTTON_START         0x30000016
#define GAMEPAD1_BUTTON_LEFTSTICK     0x30000017
#define GAMEPAD1_BUTTON_RIGHTSTICK    0x30000018
#define GAMEPAD1_BUTTON_LEFTSHOULDER  0x30000019
#define GAMEPAD1_BUTTON_RIGHTSHOULDER 0x3000001a
#define GAMEPAD1_BUTTON_DPAD_UP       0x3000001b
#define GAMEPAD1_BUTTON_DPAD_DOWN     0x3000001c
#define GAMEPAD1_BUTTON_DPAD_LEFT     0x3000001d
#define GAMEPAD1_BUTTON_DPAD_RIGHT    0x3000001e

/* Map arbitrary Pyxel keycode to compact slot 0..255 */
static int key_to_slot(uint32_t k) {
    if (k < 128) return (int)k;
    if (k >= 0x4000004f && k <= 0x40000052) return 128 + (int)(k - 0x4000004f);
    if (k >= 0x400000e0 && k <= 0x400000e6) return 136 + (int)(k - 0x400000e0);
    if (k == KEY_SHIFT) return 144;
    if (k >= 0x20000001 && k <= 0x20000003) return 150 + (int)(k - 0x20000001);
    if (k >= 0x30000000 && k <= 0x3000001e) return 160 + (int)(k - 0x30000000);
    return -1;
}

/* ============================================================================
 * Default Pyxel 16-color palette + 4x4 Bayer dither + 4x6 builtin font
 * ============================================================================ */
static const uint32_t DEFAULT_PALETTE[16] = {
    0x000000, 0x2B335F, 0x7E2072, 0x19959C,
    0x8B4852, 0x395C98, 0xA9C1FF, 0xEEEEEE,
    0xD4186C, 0xD38441, 0xE9C35B, 0x70C6A9,
    0x7696DE, 0xA3A3A3, 0xFF9798, 0xEDC7B0
};

static const uint8_t BAYER4[4][4] = {
    { 0,  8,  2, 10},
    {12,  4, 14,  6},
    { 3, 11,  1,  9},
    {15,  7, 13,  5}
};

/* Minimal 4x6 ASCII bitmap font (chars 32..126, 3px wide + 1px gap, 5px tall + 1px gap) */
static const uint16_t BUILTIN_FONT_4X6[96] = {
    0x0000, 0x2220, 0x5500, 0x5F5F, 0x2762, 0x5145, 0x2525, 0x2200,
    0x2442, 0x4224, 0x5250, 0x0272, 0x0002, 0x0070, 0x0000, 0x1240,
    0x7557, 0x2627, 0x7174, 0x7171, 0x5571, 0x7471, 0x7475, 0x7124,
    0x7575, 0x7571, 0x0202, 0x0202, 0x1242, 0x0707, 0x4212, 0x7120,
    0x7574, 0x2575, 0x6565, 0x7447, 0x6556, 0x7464, 0x7464, 0x7457,
    0x5575, 0x7227, 0x1157, 0x5655, 0x4447, 0x5755, 0x7555, 0x7557,
    0x7574, 0x7571, 0x6565, 0x7471, 0x7222, 0x5557, 0x5552, 0x5575,
    0x5225, 0x5522, 0x7124, 0x6446, 0x4210, 0x6226, 0x2500, 0x0007,
    0x4200, 0x0757, 0x4656, 0x0747, 0x1353, 0x0774, 0x2474, 0x0753,
    0x4655, 0x2022, 0x1015, 0x4565, 0x2222, 0x0775, 0x0655, 0x0757,
    0x0656, 0x0353, 0x0644, 0x0326, 0x2721, 0x0557, 0x0552, 0x0575,
    0x0525, 0x0531, 0x0727, 0x2464, 0x2222, 0x4232, 0x5200, 0x0000
};

/* ============================================================================
 * Global graphics & input state
 * ============================================================================ */
static int g_width = 256;
static int g_height = 240;
static int g_fps = 30;
static int g_frame_count = 0;
static int g_quit_requested = 0;
static int g_reset_requested = 0;
static int g_screen_mode = 0;

static uint32_t g_palette[256];
static int g_palette_len = 16;
static uint8_t g_pal_map[256];
static int g_dither_thresh = 16; /* 0..16; 16 = opaque */
static int g_cam_x = 0, g_cam_y = 0;
static int g_clip_x = 0, g_clip_y = 0, g_clip_w = 256, g_clip_h = 240;

static uint8_t g_key_curr[256];
static int32_t g_key_hold[256]; /* frames held; 0 = not held, 1 = just pressed */
static int32_t g_axis_val[4];
static int g_mouse_x = 0, g_mouse_y = 0, g_mouse_wheel = 0;

static inline int dither_pass(int x, int y) {
    if (g_dither_thresh >= 16) return 1;
    if (g_dither_thresh <= 0) return 0;
    return BAYER4[y & 3][x & 3] < g_dither_thresh;
}

/* ============================================================================
 * Image Type (with Python Buffer Protocol for zero-copy data_ptr())
 * ============================================================================ */
typedef struct {
    PyObject_HEAD
    int width;
    int height;
    uint8_t *data;
} PyxelImage;

static PyxelImage *g_screen = NULL;

static void Image_dealloc(PyxelImage *self) {
    free(self->data);
    self->data = NULL;
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Image_new(PyTypeObject *type, PyObject *args, PyObject *kwds) {
    PyxelImage *self = (PyxelImage *)type->tp_alloc(type, 0);
    if (self) {
        self->width = 0;
        self->height = 0;
        self->data = NULL;
    }
    return (PyObject *)self;
}

static int Image_init(PyxelImage *self, PyObject *args, PyObject *kwds) {
    int w = 256, h = 256;
    if (!PyArg_ParseTuple(args, "ii", &w, &h)) return -1;
    if (w <= 0 || h <= 0) {
        PyErr_SetString(PyExc_ValueError, "Image dimensions must be positive");
        return -1;
    }
    free(self->data);
    self->width = w;
    self->height = h;
    self->data = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (!self->data) {
        PyErr_NoMemory();
        return -1;
    }
    return 0;
}

static int Image_getbuffer(PyObject *exporter, Py_buffer *view, int flags) {
    PyxelImage *self = (PyxelImage *)exporter;
    return PyBuffer_FillInfo(view, exporter, self->data,
                             (Py_ssize_t)self->width * (Py_ssize_t)self->height,
                             0, flags);
}

static PyBufferProcs Image_as_buffer = {
    .bf_getbuffer = Image_getbuffer,
    .bf_releasebuffer = NULL,
};

static PyObject *Image_data_ptr(PyxelImage *self, PyObject *Py_UNUSED(ignored)) {
    return PyMemoryView_FromObject((PyObject *)self);
}

static PyObject *Image_pget(PyxelImage *self, PyObject *args) {
    double fx, fy;
    if (!PyArg_ParseTuple(args, "dd", &fx, &fy)) return NULL;
    int x = (int)floor(fx), y = (int)floor(fy);
    if (x < 0 || x >= self->width || y < 0 || y >= self->height)
        return PyLong_FromLong(0);
    return PyLong_FromLong(self->data[y * self->width + x]);
}

static PyObject *Image_pset(PyxelImage *self, PyObject *args) {
    double fx, fy;
    int col;
    if (!PyArg_ParseTuple(args, "ddi", &fx, &fy, &col)) return NULL;
    int x = (int)floor(fx), y = (int)floor(fy);
    if (x >= 0 && x < self->width && y >= 0 && y < self->height) {
        self->data[y * self->width + x] = (uint8_t)(col & 0xFF);
    }
    Py_RETURN_NONE;
}

static PyObject *Image_cls(PyxelImage *self, PyObject *args) {
    int col;
    if (!PyArg_ParseTuple(args, "i", &col)) return NULL;
    memset(self->data, (uint8_t)(col & 0xFF), (size_t)self->width * (size_t)self->height);
    Py_RETURN_NONE;
}

static PyObject *Image_set(PyxelImage *self, PyObject *args) {
    int x, y;
    PyObject *data_list;
    if (!PyArg_ParseTuple(args, "iiO", &x, &y, &data_list)) return NULL;
    PyObject *seq = PySequence_Fast(data_list, "data must be a sequence of strings");
    if (!seq) return NULL;
    Py_ssize_t rows = PySequence_Fast_GET_SIZE(seq);
    for (Py_ssize_t r = 0; r < rows; r++) {
        int dy = y + (int)r;
        if (dy < 0 || dy >= self->height) continue;
        PyObject *item = PySequence_Fast_GET_ITEM(seq, r);
        const char *s = PyUnicode_AsUTF8(item);
        if (!s) { Py_DECREF(seq); return NULL; }
        int dx = x;
        for (const char *p = s; *p; p++) {
            char c = *p;
            if (c == ' ' || c == '\t') continue;
            int val = -1;
            if (c >= '0' && c <= '9') val = c - '0';
            else if (c >= 'a' && c <= 'f') val = 10 + (c - 'a');
            else if (c >= 'A' && c <= 'F') val = 10 + (c - 'A');
            if (val >= 0) {
                if (dx >= 0 && dx < self->width)
                    self->data[dy * self->width + dx] = (uint8_t)val;
                dx++;
            }
        }
    }
    Py_DECREF(seq);
    Py_RETURN_NONE;
}

static uint8_t find_nearest_color(uint8_t r, uint8_t g, uint8_t b) {
    int best = 0;
    int best_dist = 0x7FFFFFFF;
    int n = g_palette_len > 0 ? g_palette_len : 16;
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) {
        uint32_t c = g_palette[i];
        int pr = (c >> 16) & 0xFF;
        int pg = (c >> 8) & 0xFF;
        int pb = c & 0xFF;
        int dr = (int)r - pr;
        int dg = (int)g - pg;
        int db = (int)b - pb;
        int d = dr * dr + dg * dg + db * db;
        if (d < best_dist) {
            best_dist = d;
            best = i;
            if (d == 0) break;
        }
    }
    return (uint8_t)best;
}

static PyTypeObject PyxelImageType;

static PyObject *Image_from_image(PyObject *cls, PyObject *args, PyObject *kwds) {
    const char *filename;
    int include_colors = 0;
    static char *kwlist[] = {"filename", "include_colors", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|p", kwlist, &filename, &include_colors))
        return NULL;
    int w, h, comp;
    unsigned char *pixels = stbi_load(filename, &w, &h, &comp, 4);
    if (!pixels) {
        PyErr_Format(PyExc_FileNotFoundError, "Failed to load image: %s", filename);
        return NULL;
    }
    PyxelImage *img = (PyxelImage *)PyxelImageType.tp_alloc(&PyxelImageType, 0);
    if (!img) { stbi_image_free(pixels); return NULL; }
    img->width = w;
    img->height = h;
    img->data = (uint8_t *)malloc((size_t)w * (size_t)h);
    if (!img->data) { stbi_image_free(pixels); Py_DECREF(img); return PyErr_NoMemory(); }
    for (int i = 0; i < w * h; i++) {
        uint8_t r = pixels[i * 4 + 0];
        uint8_t g = pixels[i * 4 + 1];
        uint8_t b = pixels[i * 4 + 2];
        uint8_t a = pixels[i * 4 + 3];
        if (a < 128) img->data[i] = 0;
        else img->data[i] = find_nearest_color(r, g, b);
    }
    stbi_image_free(pixels);
    return (PyObject *)img;
}

static PyObject *Image_get_width(PyxelImage *self, void *closure) { return PyLong_FromLong(self->width); }
static PyObject *Image_get_height(PyxelImage *self, void *closure) { return PyLong_FromLong(self->height); }

static PyGetSetDef Image_getset[] = {
    {"width", (getter)Image_get_width, NULL, NULL, NULL},
    {"height", (getter)Image_get_height, NULL, NULL, NULL},
    {NULL}
};

static PyMethodDef Image_methods[] = {
    {"data_ptr", (PyCFunction)Image_data_ptr, METH_NOARGS, NULL},
    {"pget", (PyCFunction)Image_pget, METH_VARARGS, NULL},
    {"pset", (PyCFunction)Image_pset, METH_VARARGS, NULL},
    {"cls", (PyCFunction)Image_cls, METH_VARARGS, NULL},
    {"set", (PyCFunction)Image_set, METH_VARARGS, NULL},
    {"from_image", (PyCFunction)Image_from_image, METH_VARARGS | METH_KEYWORDS | METH_CLASS, NULL},
    {NULL}
};

static PyTypeObject PyxelImageType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "_pyxel_native.Image",
    .tp_basicsize = sizeof(PyxelImage),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_dealloc = (destructor)Image_dealloc,
    .tp_new = Image_new,
    .tp_init = (initproc)Image_init,
    .tp_as_buffer = &Image_as_buffer,
    .tp_methods = Image_methods,
    .tp_getset = Image_getset,
};

/* ============================================================================
 * BDF Font Type (fast C parser + compact hash table for ASCII/JIS/CJK)
 * ============================================================================ */
typedef struct {
    uint32_t codepoint;
    int16_t dwidth;
    int8_t bbx_w, bbx_h, bbx_x, bbx_y;
    uint32_t bitmap_off;
    uint8_t row_bytes;
    uint8_t used;
} BdfGlyph;

typedef struct {
    PyObject_HEAD
    int font_ascent;
    int font_descent;
    int default_h;
    int table_cap; /* power of 2 */
    BdfGlyph *table;
    uint8_t *bitmap_arena;
    size_t bitmap_len;
    size_t bitmap_cap;
} PyxelFont;

static uint32_t hash_u32(uint32_t x) {
    x = ((x >> 16) ^ x) * 0x45d9f3bU;
    x = ((x >> 16) ^ x) * 0x45d9f3bU;
    x = (x >> 16) ^ x;
    return x;
}

static const BdfGlyph *font_lookup(const PyxelFont *f, uint32_t cp) {
    if (!f || !f->table || f->table_cap == 0) return NULL;
    uint32_t mask = (uint32_t)(f->table_cap - 1);
    uint32_t idx = hash_u32(cp) & mask;
    for (int probe = 0; probe < f->table_cap; probe++) {
        const BdfGlyph *g = &f->table[idx];
        if (!g->used) return NULL;
        if (g->codepoint == cp) return g;
        idx = (idx + 1) & mask;
    }
    return NULL;
}

static void font_insert(PyxelFont *f, BdfGlyph g) {
    uint32_t mask = (uint32_t)(f->table_cap - 1);
    uint32_t idx = hash_u32(g.codepoint) & mask;
    while (f->table[idx].used && f->table[idx].codepoint != g.codepoint) {
        idx = (idx + 1) & mask;
    }
    g.used = 1;
    f->table[idx] = g;
}

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void Font_dealloc(PyxelFont *self) {
    free(self->table);
    free(self->bitmap_arena);
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Font_new(PyTypeObject *type, PyObject *args, PyObject *kwds) {
    PyxelFont *self = (PyxelFont *)type->tp_alloc(type, 0);
    if (self) {
        self->font_ascent = 10;
        self->font_descent = 2;
        self->default_h = 12;
        self->table_cap = 0;
        self->table = NULL;
        self->bitmap_arena = NULL;
        self->bitmap_len = 0;
        self->bitmap_cap = 0;
    }
    return (PyObject *)self;
}

static int Font_init(PyxelFont *self, PyObject *args, PyObject *kwds) {
    const char *filename;
    int font_size = 0;
    static char *kwlist[] = {"filename", "font_size", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "s|i", kwlist, &filename, &font_size))
        return -1;

    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        PyErr_Format(PyExc_FileNotFoundError, "Font not found: %s", filename);
        return -1;
    }

    /* Count CHARS to size hash table cleanly */
    int num_chars = 256;
    char line[512];
    int bbx_fh = 12, bbx_fy = 0;
    int has_ascent = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "FONTBOUNDINGBOX ", 16) == 0) {
            int fw, fh, fx, fy;
            if (sscanf(line + 16, "%d %d %d %d", &fw, &fh, &fx, &fy) == 4) {
                bbx_fh = fh;
                bbx_fy = fy;
            }
        } else if (strncmp(line, "FONT_ASCENT ", 12) == 0) {
            self->font_ascent = atoi(line + 12);
            has_ascent = 1;
        } else if (strncmp(line, "FONT_DESCENT ", 13) == 0) {
            self->font_descent = atoi(line + 13);
        } else if (strncmp(line, "CHARS ", 6) == 0) {
            num_chars = atoi(line + 6);
            break;
        }
    }
    if (!has_ascent) {
        self->font_ascent = bbx_fh + bbx_fy;
        self->font_descent = -bbx_fy;
    }
    self->default_h = self->font_ascent + self->font_descent;

    int cap = 256;
    while (cap < num_chars * 2) cap <<= 1;
    self->table_cap = cap;
    self->table = (BdfGlyph *)calloc((size_t)cap, sizeof(BdfGlyph));
    self->bitmap_cap = (size_t)num_chars * 24 + 4096;
    self->bitmap_arena = (uint8_t *)malloc(self->bitmap_cap);
    self->bitmap_len = 0;
    if (!self->table || !self->bitmap_arena) {
        fclose(fp);
        PyErr_NoMemory();
        return -1;
    }

    BdfGlyph cur;
    memset(&cur, 0, sizeof(cur));
    int in_char = 0, in_bitmap = 0;
    int row_idx = 0;

    while (fgets(line, sizeof(line), fp)) {
        if (in_bitmap) {
            if (strncmp(line, "ENDCHAR", 7) == 0) {
                if (in_char && cur.codepoint != 0xFFFFFFFFU) {
                    font_insert(self, cur);
                }
                in_char = 0;
                in_bitmap = 0;
            } else if (row_idx < cur.bbx_h) {
                int rb = cur.row_bytes;
                if (self->bitmap_len + (size_t)rb > self->bitmap_cap) {
                    self->bitmap_cap *= 2;
                    uint8_t *nb = (uint8_t *)realloc(self->bitmap_arena, self->bitmap_cap);
                    if (!nb) { fclose(fp); PyErr_NoMemory(); return -1; }
                    self->bitmap_arena = nb;
                }
                const char *p = line;
                for (int b = 0; b < rb; b++) {
                    int hi = hex_nibble(p[0]);
                    int lo = (hi >= 0) ? hex_nibble(p[1]) : -1;
                    if (hi >= 0 && lo >= 0) {
                        self->bitmap_arena[self->bitmap_len++] = (uint8_t)((hi << 4) | lo);
                        p += 2;
                    } else {
                        self->bitmap_arena[self->bitmap_len++] = 0;
                    }
                }
                row_idx++;
            }
            continue;
        }
        if (strncmp(line, "STARTCHAR", 9) == 0) {
            memset(&cur, 0, sizeof(cur));
            cur.codepoint = 0xFFFFFFFFU;
            in_char = 1;
        } else if (in_char && strncmp(line, "ENCODING ", 9) == 0) {
            int enc = atoi(line + 9);
            if (enc >= 0) cur.codepoint = (uint32_t)enc;
        } else if (in_char && strncmp(line, "DWIDTH ", 7) == 0) {
            cur.dwidth = (int16_t)atoi(line + 7);
        } else if (in_char && strncmp(line, "BBX ", 4) == 0) {
            int w, h, x, y;
            if (sscanf(line + 4, "%d %d %d %d", &w, &h, &x, &y) == 4) {
                cur.bbx_w = (int8_t)w;
                cur.bbx_h = (int8_t)h;
                cur.bbx_x = (int8_t)x;
                cur.bbx_y = (int8_t)y;
                cur.row_bytes = (uint8_t)((w + 7) / 8);
            }
        } else if (in_char && strncmp(line, "BITMAP", 6) == 0) {
            cur.bitmap_off = (uint32_t)self->bitmap_len;
            row_idx = 0;
            in_bitmap = 1;
        }
    }
    fclose(fp);
    return 0;
}

static PyObject *Font_text_width(PyxelFont *self, PyObject *args) {
    PyObject *s;
    if (!PyArg_ParseTuple(args, "U", &s)) return NULL;
    Py_ssize_t len = PyUnicode_GET_LENGTH(s);
    int w = 0, max_w = 0;
    for (Py_ssize_t i = 0; i < len; i++) {
        Py_UCS4 cp = PyUnicode_READ_CHAR(s, i);
        if (cp == '\n') {
            if (w > max_w) max_w = w;
            w = 0;
            continue;
        }
        const BdfGlyph *g = font_lookup(self, (uint32_t)cp);
        if (g) w += g->dwidth;
        else w += 4;
    }
    if (w > max_w) max_w = w;
    return PyLong_FromLong(max_w);
}

static PyMethodDef Font_methods[] = {
    {"text_width", (PyCFunction)Font_text_width, METH_VARARGS, NULL},
    {NULL}
};

static PyTypeObject PyxelFontType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "_pyxel_native.Font",
    .tp_basicsize = sizeof(PyxelFont),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_dealloc = (destructor)Font_dealloc,
    .tp_new = Font_new,
    .tp_init = (initproc)Font_init,
    .tp_methods = Font_methods,
};

/* ============================================================================
 * Fast 2D Rasterizer
 * ============================================================================ */
static inline void put_pixel_screen(int x, int y, uint8_t col) {
    if (x < g_clip_x || x >= g_clip_x + g_clip_w ||
        y < g_clip_y || y >= g_clip_y + g_clip_h) return;
    if (x < 0 || x >= g_screen->width || y < 0 || y >= g_screen->height) return;
    if (!dither_pass(x, y)) return;
    g_screen->data[y * g_screen->width + x] = g_pal_map[col];
}

static PyObject *py_cls(PyObject *self, PyObject *args) {
    int col;
    if (!PyArg_ParseTuple(args, "i", &col)) return NULL;
    if (g_screen) {
        memset(g_screen->data, g_pal_map[col & 0xFF],
               (size_t)g_screen->width * (size_t)g_screen->height);
    }
    Py_RETURN_NONE;
}

static PyObject *py_pset(PyObject *self, PyObject *args) {
    double fx, fy;
    int col;
    if (!PyArg_ParseTuple(args, "ddi", &fx, &fy, &col)) return NULL;
    if (g_screen) {
        put_pixel_screen((int)floor(fx) - g_cam_x, (int)floor(fy) - g_cam_y, (uint8_t)(col & 0xFF));
    }
    Py_RETURN_NONE;
}

static PyObject *py_pget(PyObject *self, PyObject *args) {
    double fx, fy;
    if (!PyArg_ParseTuple(args, "dd", &fx, &fy)) return NULL;
    if (!g_screen) return PyLong_FromLong(0);
    int x = (int)floor(fx) - g_cam_x;
    int y = (int)floor(fy) - g_cam_y;
    if (x < 0 || x >= g_screen->width || y < 0 || y >= g_screen->height)
        return PyLong_FromLong(0);
    return PyLong_FromLong(g_screen->data[y * g_screen->width + x]);
}

static PyObject *py_rect(PyObject *self, PyObject *args) {
    double fx, fy, fw, fh;
    int col;
    if (!PyArg_ParseTuple(args, "ddddi", &fx, &fy, &fw, &fh, &col)) return NULL;
    if (!g_screen) Py_RETURN_NONE;
    int x = (int)floor(fx) - g_cam_x;
    int y = (int)floor(fy) - g_cam_y;
    int w = (int)floor(fw);
    int h = (int)floor(fh);
    if (w <= 0 || h <= 0) Py_RETURN_NONE;
    int x0 = x < g_clip_x ? g_clip_x : x;
    int y0 = y < g_clip_y ? g_clip_y : y;
    int x1 = (x + w) > (g_clip_x + g_clip_w) ? (g_clip_x + g_clip_w) : (x + w);
    int y1 = (y + h) > (g_clip_y + g_clip_h) ? (g_clip_y + g_clip_h) : (y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_screen->width) x1 = g_screen->width;
    if (y1 > g_screen->height) y1 = g_screen->height;
    if (x0 >= x1 || y0 >= y1) Py_RETURN_NONE;
    uint8_t c = g_pal_map[col & 0xFF];
    int sw = g_screen->width;
    if (g_dither_thresh >= 16) {
        for (int py = y0; py < y1; py++) {
            memset(g_screen->data + py * sw + x0, c, (size_t)(x1 - x0));
        }
    } else if (g_dither_thresh > 0) {
        for (int py = y0; py < y1; py++) {
            uint8_t *row = g_screen->data + py * sw;
            const uint8_t *b = BAYER4[py & 3];
            for (int px = x0; px < x1; px++) {
                if (b[px & 3] < g_dither_thresh) row[px] = c;
            }
        }
    }
    Py_RETURN_NONE;
}

static PyObject *py_rectb(PyObject *self, PyObject *args) {
    double fx, fy, fw, fh;
    int col;
    if (!PyArg_ParseTuple(args, "ddddi", &fx, &fy, &fw, &fh, &col)) return NULL;
    if (!g_screen) Py_RETURN_NONE;
    int x = (int)floor(fx) - g_cam_x;
    int y = (int)floor(fy) - g_cam_y;
    int w = (int)floor(fw);
    int h = (int)floor(fh);
    if (w <= 0 || h <= 0) Py_RETURN_NONE;
    uint8_t c = (uint8_t)(col & 0xFF);
    for (int px = x; px < x + w; px++) {
        put_pixel_screen(px, y, c);
        put_pixel_screen(px, y + h - 1, c);
    }
    for (int py = y + 1; py < y + h - 1; py++) {
        put_pixel_screen(x, py, c);
        put_pixel_screen(x + w - 1, py, c);
    }
    Py_RETURN_NONE;
}

static PyObject *py_line(PyObject *self, PyObject *args) {
    double fx1, fy1, fx2, fy2;
    int col;
    if (!PyArg_ParseTuple(args, "ddddi", &fx1, &fy1, &fx2, &fy2, &col)) return NULL;
    if (!g_screen) Py_RETURN_NONE;
    int x0 = (int)floor(fx1) - g_cam_x;
    int y0 = (int)floor(fy1) - g_cam_y;
    int x1 = (int)floor(fx2) - g_cam_x;
    int y1 = (int)floor(fy2) - g_cam_y;
    uint8_t c = (uint8_t)(col & 0xFF);
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_pixel_screen(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    Py_RETURN_NONE;
}

static PyObject *py_blt(PyObject *self, PyObject *args, PyObject *kwds) {
    double fx, fy, fu, fv, fw, fh;
    PyObject *img_obj;
    PyObject *colkey_obj = Py_None;
    PyObject *rotate_obj = Py_None;
    PyObject *scale_obj = Py_None;
    static char *kwlist[] = {"x", "y", "img", "u", "v", "w", "h", "colkey", "rotate", "scale", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ddOdddd|OOO", kwlist,
                                     &fx, &fy, &img_obj, &fu, &fv, &fw, &fh,
                                     &colkey_obj, &rotate_obj, &scale_obj))
        return NULL;
    if (!g_screen || !PyObject_TypeCheck(img_obj, &PyxelImageType)) {
        PyErr_SetString(PyExc_TypeError, "img must be a native Image");
        return NULL;
    }
    PyxelImage *src = (PyxelImage *)img_obj;
    int dst_x = (int)floor(fx) - g_cam_x;
    int dst_y = (int)floor(fy) - g_cam_y;
    int u = (int)floor(fu);
    int v = (int)floor(fv);
    int w = (int)floor(fw);
    int h = (int)floor(fh);
    int flip_x = 0, flip_y = 0;
    if (w < 0) { flip_x = 1; w = -w; }
    if (h < 0) { flip_y = 1; h = -h; }
    if (w == 0 || h == 0) Py_RETURN_NONE;

    int has_colkey = (colkey_obj != Py_None);
    int colkey = has_colkey ? (int)PyLong_AsLong(colkey_obj) : -1;
    if (has_colkey && PyErr_Occurred()) return NULL;

    double rotate = (rotate_obj != Py_None) ? PyFloat_AsDouble(rotate_obj) : 0.0;
    double scale = (scale_obj != Py_None) ? PyFloat_AsDouble(scale_obj) : 1.0;
    if (PyErr_Occurred()) return NULL;

    int sw = g_screen->width, sh = g_screen->height;
    int src_w = src->width, src_h = src->height;

    if (rotate == 0.0 && scale == 1.0) {
        for (int dy = 0; dy < h; dy++) {
            int py = dst_y + dy;
            if (py < g_clip_y || py >= g_clip_y + g_clip_h || py < 0 || py >= sh) continue;
            int sy = v + (flip_y ? (h - 1 - dy) : dy);
            if (sy < 0 || sy >= src_h) continue;
            const uint8_t *srow = src->data + sy * src_w;
            uint8_t *drow = g_screen->data + py * sw;
            const uint8_t *b = BAYER4[py & 3];
            for (int dx = 0; dx < w; dx++) {
                int px = dst_x + dx;
                if (px < g_clip_x || px >= g_clip_x + g_clip_w || px < 0 || px >= sw) continue;
                int sx = u + (flip_x ? (w - 1 - dx) : dx);
                if (sx < 0 || sx >= src_w) continue;
                uint8_t c = srow[sx];
                if (has_colkey && c == colkey) continue;
                if (g_dither_thresh < 16 && b[px & 3] >= g_dither_thresh) continue;
                drow[px] = g_pal_map[c];
            }
        }
    } else {
        /* Scaled / rotated blt */
        double rad = rotate * (3.14159265358979323846 / 180.0);
        double cs = cos(rad), sn = sin(rad);
        double inv_s = (scale != 0.0) ? (1.0 / scale) : 1.0;
        double cx = dst_x + w * 0.5;
        double cy = dst_y + h * 0.5;
        double bw = (fabs(w * cs) + fabs(h * sn)) * fabs(scale) * 0.5 + 1.0;
        double bh = (fabs(w * sn) + fabs(h * cs)) * fabs(scale) * 0.5 + 1.0;
        int x0 = (int)floor(cx - bw), x1 = (int)ceil(cx + bw);
        int y0 = (int)floor(cy - bh), y1 = (int)ceil(cy + bh);
        for (int py = y0; py <= y1; py++) {
            if (py < g_clip_y || py >= g_clip_y + g_clip_h || py < 0 || py >= sh) continue;
            for (int px = x0; px <= x1; px++) {
                if (px < g_clip_x || px >= g_clip_x + g_clip_w || px < 0 || px >= sw) continue;
                double rx = (px + 0.5 - cx) * inv_s;
                double ry = (py + 0.5 - cy) * inv_s;
                double lx = rx * cs + ry * sn + w * 0.5;
                double ly = -rx * sn + ry * cs + h * 0.5;
                int ix = (int)floor(lx), iy = (int)floor(ly);
                if (ix < 0 || ix >= w || iy < 0 || iy >= h) continue;
                int sx = u + (flip_x ? (w - 1 - ix) : ix);
                int sy = v + (flip_y ? (h - 1 - iy) : iy);
                if (sx < 0 || sx >= src_w || sy < 0 || sy >= src_h) continue;
                uint8_t c = src->data[sy * src_w + sx];
                if (has_colkey && c == colkey) continue;
                if (!dither_pass(px, py)) continue;
                g_screen->data[py * sw + px] = g_pal_map[c];
            }
        }
    }
    Py_RETURN_NONE;
}

static PyObject *py_text(PyObject *self, PyObject *args, PyObject *kwds) {
    double fx, fy;
    PyObject *s;
    int col;
    PyObject *font_obj = Py_None;
    static char *kwlist[] = {"x", "y", "s", "col", "font", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ddUi|O", kwlist, &fx, &fy, &s, &col, &font_obj))
        return NULL;
    if (!g_screen) Py_RETURN_NONE;
    int start_x = (int)floor(fx) - g_cam_x;
    int x = start_x;
    int y = (int)floor(fy) - g_cam_y;
    uint8_t c = (uint8_t)(col & 0xFF);
    Py_ssize_t len = PyUnicode_GET_LENGTH(s);

    if (font_obj != Py_None && PyObject_TypeCheck(font_obj, &PyxelFontType)) {
        PyxelFont *f = (PyxelFont *)font_obj;
        for (Py_ssize_t i = 0; i < len; i++) {
            Py_UCS4 cp = PyUnicode_READ_CHAR(s, i);
            if (cp == '\n') {
                x = start_x;
                y += f->default_h;
                continue;
            }
            const BdfGlyph *g = font_lookup(f, (uint32_t)cp);
            if (!g) {
                x += 4;
                continue;
            }
            int gx0 = x + g->bbx_x;
            int gy0 = y + f->font_ascent - g->bbx_h - g->bbx_y;
            const uint8_t *bm = f->bitmap_arena + g->bitmap_off;
            for (int r = 0; r < g->bbx_h; r++) {
                int py = gy0 + r;
                const uint8_t *row = bm + r * g->row_bytes;
                for (int cx = 0; cx < g->bbx_w; cx++) {
                    if (row[cx >> 3] & (0x80 >> (cx & 7))) {
                        put_pixel_screen(gx0 + cx, py, c);
                    }
                }
            }
            x += g->dwidth;
        }
    } else {
        /* Built-in 4x6 ASCII font */
        for (Py_ssize_t i = 0; i < len; i++) {
            Py_UCS4 cp = PyUnicode_READ_CHAR(s, i);
            if (cp == '\n') {
                x = start_x;
                y += 6;
                continue;
            }
            if (cp >= 32 && cp < 127) {
                uint16_t bits = BUILTIN_FONT_4X6[cp - 32];
                for (int r = 0; r < 4; r++) {
                    uint8_t nibble = (bits >> ((3 - r) * 4)) & 0xF;
                    for (int cx = 0; cx < 3; cx++) {
                        if (nibble & (4 >> cx)) put_pixel_screen(x + cx, y + r, c);
                    }
                }
            }
            x += 4;
        }
    }
    Py_RETURN_NONE;
}

/* ============================================================================
 * Audio Engine (44.1 kHz Stereo S16LE: Chiptune Synth + Streaming OGG Vorbis)
 * ============================================================================ */
#define AUDIO_SR 44100
#define MAX_SOUNDS 128
#define MAX_CHANNELS 16

typedef struct {
    int is_pcm;
    char pcm_path[512];
    int note_count;
    int note_cap;
    int8_t *notes;    /* -1 = rest, 0..59 = C0..B4 */
    uint8_t *tones;   /* 0=T, 1=S, 2=P, 3=N */
    uint8_t *vols;    /* 0..7 */
    uint8_t *effects; /* 0=N, 1=S, 2=V, 3=F, 4=H, 5=Q */
    int speed;        /* ticks per note (1 tick = 1/120 s) */
} SynthSound;

typedef struct {
    float gain;
    int active;
    int sound_idx;
    int loop;
    double sample_pos;
    double phase;
    uint32_t lfsr;
    stb_vorbis *vorbis;
    int vorbis_sr;
    int vorbis_ch;
    /* Resume state (for DA1 resume=True) */
    int has_resume;
    int resume_sound;
    int resume_loop;
    double resume_pos;
} AudioChannel;

static SynthSound g_sounds[MAX_SOUNDS];
static AudioChannel g_channels[MAX_CHANNELS];
static int g_num_channels = 4;
static pthread_mutex_t g_audio_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_audio_running = 0;

static void close_channel_vorbis(AudioChannel *ch) {
    if (ch->vorbis) {
        stb_vorbis_close(ch->vorbis);
        ch->vorbis = NULL;
    }
}

static void mix_audio_s16(int16_t *out_stereo, int num_frames) {
    memset(out_stereo, 0, (size_t)num_frames * 2 * sizeof(int16_t));
    pthread_mutex_lock(&g_audio_mutex);

    float mix_l[2048];
    float mix_r[2048];
    int n = num_frames > 2048 ? 2048 : num_frames;
    memset(mix_l, 0, (size_t)n * sizeof(float));
    memset(mix_r, 0, (size_t)n * sizeof(float));

    for (int ci = 0; ci < g_num_channels && ci < MAX_CHANNELS; ci++) {
        AudioChannel *ch = &g_channels[ci];
        if (!ch->active || ch->sound_idx < 0 || ch->sound_idx >= MAX_SOUNDS) continue;
        SynthSound *snd = &g_sounds[ch->sound_idx];
        float gain = ch->gain;

        if (snd->is_pcm) {
            if (!ch->vorbis) { ch->active = 0; continue; }
            int16_t pcm_buf[4096];
            int filled = 0;
            while (filled < n) {
                int want = n - filled;
                int got = stb_vorbis_get_samples_short_interleaved(
                    ch->vorbis, 2, pcm_buf, want * 2);
                if (got > 0) {
                    for (int i = 0; i < got; i++) {
                        mix_l[filled + i] += (pcm_buf[i * 2] / 32768.0f) * gain;
                        mix_r[filled + i] += (pcm_buf[i * 2 + 1] / 32768.0f) * gain;
                    }
                    filled += got;
                    ch->sample_pos += got;
                } else {
                    if (ch->loop) {
                        stb_vorbis_seek_start(ch->vorbis);
                        ch->sample_pos = 0;
                        int retry = stb_vorbis_get_samples_short_interleaved(
                            ch->vorbis, 2, pcm_buf, (n - filled) * 2);
                        if (retry <= 0) { ch->active = 0; break; }
                        for (int i = 0; i < retry; i++) {
                            mix_l[filled + i] += (pcm_buf[i * 2] / 32768.0f) * gain;
                            mix_r[filled + i] += (pcm_buf[i * 2 + 1] / 32768.0f) * gain;
                        }
                        filled += retry;
                        ch->sample_pos += retry;
                    } else {
                        close_channel_vorbis(ch);
                        ch->active = 0;
                        break;
                    }
                }
            }
        } else {
            if (!snd->notes || snd->note_count <= 0) { ch->active = 0; continue; }
            double samples_per_note = (double)AUDIO_SR * ((double)(snd->speed > 0 ? snd->speed : 30) / 120.0);
            double total_samples = samples_per_note * snd->note_count;

            for (int i = 0; i < n; i++) {
                if (ch->sample_pos >= total_samples) {
                    if (ch->loop) {
                        ch->sample_pos = fmod(ch->sample_pos, total_samples);
                    } else if (ch->has_resume) {
                        ch->sound_idx = ch->resume_sound;
                        ch->loop = ch->resume_loop;
                        ch->sample_pos = ch->resume_pos;
                        ch->has_resume = 0;
                        snd = &g_sounds[ch->sound_idx];
                        if (snd->is_pcm || snd->note_count <= 0) { ch->active = 0; break; }
                        samples_per_note = (double)AUDIO_SR * ((double)(snd->speed > 0 ? snd->speed : 30) / 120.0);
                        total_samples = samples_per_note * snd->note_count;
                    } else {
                        ch->active = 0;
                        break;
                    }
                }
                int note_idx = (int)(ch->sample_pos / samples_per_note);
                if (note_idx >= snd->note_count) note_idx = snd->note_count - 1;
                int8_t note = snd->notes[note_idx];
                if (note >= 0) {
                    double note_frac = fmod(ch->sample_pos, samples_per_note) / samples_per_note;
                    double pitch = (double)note;
                    uint8_t eff = snd->effects[note_idx];
                    if (eff == 1 && note_idx > 0 && snd->notes[note_idx - 1] >= 0) {
                        pitch = snd->notes[note_idx - 1] + (pitch - snd->notes[note_idx - 1]) * note_frac;
                    } else if (eff == 2) {
                        pitch += sin(ch->sample_pos * (2.0 * 3.14159265 * 6.0 / AUDIO_SR)) * 0.35;
                    }
                    double freq = 440.0 * pow(2.0, (pitch - 33.0) / 12.0);
                    float vol = (snd->vols[note_idx] / 7.0f) * gain;
                    if (eff == 3) vol *= (float)(1.0 - note_frac);
                    else if (eff == 4 && note_frac > 0.5) vol *= (float)(1.0 - (note_frac - 0.5) * 2.0);
                    else if (eff == 5 && note_frac > 0.75) vol *= (float)(1.0 - (note_frac - 0.75) * 4.0);

                    uint8_t tone = snd->tones[note_idx];
                    float sample = 0.0f;
                    ch->phase += freq / (double)AUDIO_SR;
                    if (ch->phase >= 1.0) ch->phase -= floor(ch->phase);
                    if (tone == 0) { /* Triangle */
                        sample = (float)(ch->phase < 0.5 ? (4.0 * ch->phase - 1.0) : (3.0 - 4.0 * ch->phase));
                    } else if (tone == 1) { /* Square */
                        sample = ch->phase < 0.5 ? 0.8f : -0.8f;
                    } else if (tone == 2) { /* Pulse 25% */
                        sample = ch->phase < 0.25 ? 0.8f : -0.8f;
                    } else { /* Noise */
                        if (ch->lfsr == 0) ch->lfsr = 0xACE1U;
                        if (ch->phase < (freq / AUDIO_SR) * 8.0) {
                            uint32_t bit = ((ch->lfsr >> 0) ^ (ch->lfsr >> 2) ^ (ch->lfsr >> 3) ^ (ch->lfsr >> 5)) & 1;
                            ch->lfsr = (ch->lfsr >> 1) | (bit << 15);
                        }
                        sample = (ch->lfsr & 1) ? 0.6f : -0.6f;
                    }
                    float s = sample * vol;
                    mix_l[i] += s;
                    mix_r[i] += s;
                }
                ch->sample_pos += 1.0;
            }
        }
    }

    pthread_mutex_unlock(&g_audio_mutex);

    for (int i = 0; i < n; i++) {
        float l = mix_l[i], r = mix_r[i];
        if (l > 1.0f) l = 1.0f; else if (l < -1.0f) l = -1.0f;
        if (r > 1.0f) r = 1.0f; else if (r < -1.0f) r = -1.0f;
        out_stereo[i * 2 + 0] = (int16_t)(l * 32767.0f);
        out_stereo[i * 2 + 1] = (int16_t)(r * 32767.0f);
    }
}

/* ============================================================================
 * Platform Backend: Desktop SDL2 vs Miyoo Mini (/dev/fb0 + evdev + FIFO audio)
 * ============================================================================ */
#ifdef MIYOO_DEVICE
static int g_fb_fd = -1;
static uint8_t *g_fb_mem = NULL;
static size_t g_fb_len = 0;
static struct fb_fix_screeninfo g_finfo;
static struct fb_var_screeninfo g_vinfo;
static int g_ev_fd = -1;
static pthread_t g_audio_thread;
static int g_stretch_mode = 0;

static void *miyoo_audio_thread(void *arg) {
    (void)arg;
    int fd = open("/dev/dsp", O_WRONLY);
    if (fd >= 0) {
        int fmt = AFMT_S16_LE;
        int ch = 2;
        int sr = AUDIO_SR;
        ioctl(fd, SNDCTL_DSP_SETFMT, &fmt);
        ioctl(fd, SNDCTL_DSP_CHANNELS, &ch);
        ioctl(fd, SNDCTL_DSP_SPEED, &sr);
        fprintf(stderr, "[pyxel_audio] opened /dev/dsp fmt=%d ch=%d sr=%d\n", fmt, ch, sr);
    } else {
        fprintf(stderr, "[pyxel_audio] /dev/dsp failed (%s), trying fifo\n", strerror(errno));
        fd = open("/tmp/onion_audioserver_fifo", O_WRONLY | O_NONBLOCK);
    }
    int16_t buf[1024 * 2];
    struct timespec ts = {0, 23219954}; /* 1024 / 44100 s */
    while (g_audio_running) {
        mix_audio_s16(buf, 1024);
        if (fd >= 0) {
            ssize_t w = write(fd, buf, sizeof(buf));
            if (w < 0 && (errno == EAGAIN || errno == EPIPE)) {
                nanosleep(&ts, NULL);
            }
        } else {
            nanosleep(&ts, NULL);
        }
    }
    if (fd >= 0) close(fd);
    return NULL;
}

static int platform_init(const char *title, int scale) {
    (void)title; (void)scale;
    g_fb_fd = open("/dev/fb0", O_RDWR);
    if (g_fb_fd >= 0) {
        ioctl(g_fb_fd, FBIOGET_FSCREENINFO, &g_finfo);
        ioctl(g_fb_fd, FBIOGET_VSCREENINFO, &g_vinfo);
        g_fb_len = g_finfo.smem_len;
        g_fb_mem = (uint8_t *)mmap(NULL, g_fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, g_fb_fd, 0);
        if (g_fb_mem == MAP_FAILED) g_fb_mem = NULL;
    }
    g_ev_fd = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
    g_audio_running = 1;
    pthread_create(&g_audio_thread, NULL, miyoo_audio_thread, NULL);
    return 0;
}

static void platform_poll_events(void) {
    if (g_ev_fd < 0) return;
    struct input_event ev;
    while (read(g_ev_fd, &ev, sizeof(ev)) == sizeof(ev)) {
        if (ev.type != EV_KEY) continue;
        uint8_t pressed = (ev.value != 0) ? 1 : 0;
        uint32_t pk = 0;
        switch (ev.code) {
            case 103: pk = GAMEPAD1_BUTTON_DPAD_UP; break;
            case 108: pk = GAMEPAD1_BUTTON_DPAD_DOWN; break;
            case 105: pk = GAMEPAD1_BUTTON_DPAD_LEFT; break;
            case 106: pk = GAMEPAD1_BUTTON_DPAD_RIGHT; break;
            case 57:  pk = GAMEPAD1_BUTTON_B; break;      /* Miyoo A -> Nintendo East (B in Xbox) */
            case 29:  pk = GAMEPAD1_BUTTON_A; break;      /* Miyoo B -> Nintendo South (A in Xbox) */
            case 42:  pk = GAMEPAD1_BUTTON_X; break;      /* Miyoo X */
            case 56:  pk = GAMEPAD1_BUTTON_Y; break;      /* Miyoo Y */
            case 18:  pk = GAMEPAD1_BUTTON_LEFTSHOULDER; break;
            case 20:  pk = GAMEPAD1_BUTTON_RIGHTSHOULDER; break;
            case 28:  pk = GAMEPAD1_BUTTON_START; break;
            case 97:  pk = GAMEPAD1_BUTTON_GUIDE; break;  /* Select */
            case 1:   pk = KEY_ESCAPE; break;             /* Menu */
            default: break;
        }
        if (pk) {
            int slot = key_to_slot(pk);
            if (slot >= 0) g_key_curr[slot] = pressed;
        }
        /* Menu + Select exits cleanly */
        int s_menu = key_to_slot(KEY_ESCAPE);
        int s_sel = key_to_slot(GAMEPAD1_BUTTON_GUIDE);
        if (g_key_curr[s_menu] && g_key_curr[s_sel]) {
            g_quit_requested = 1;
        }
    }
}

static void platform_present(void) {
    if (!g_fb_mem || !g_screen) return;
    ioctl(g_fb_fd, FBIOGET_VSCREENINFO, &g_vinfo);
    uint32_t *fb = (uint32_t *)(g_fb_mem + (size_t)g_vinfo.yoffset * g_finfo.line_length);
    int stride32 = (int)(g_finfo.line_length / 4);
    int fb_w = (int)g_vinfo.xres; /* 640 */
    int fb_h = (int)g_vinfo.yres; /* 480 */

    /* Build BGRA lookup table for 256 palette entries */
    uint32_t bgra[256];
    for (int i = 0; i < 256; i++) {
        uint32_t c = g_palette[i];
        bgra[i] = 0xFF000000U | c; /* 0xAARRGGBB = BGRA in little-endian */
    }

    int sw = g_screen->width;  /* 256 */
    int sh = g_screen->height; /* 240 */
    int x_off = (fb_w - sw * 2) / 2; /* 64 */
    uint32_t row_buf[640];

    /* Miyoo Mini framebuffer is rotated 180 degrees */
    for (int sy = 0; sy < sh; sy++) {
        const uint8_t *srow = g_screen->data + sy * sw;
        memset(row_buf, 0, sizeof(row_buf));
        for (int sx = 0; sx < sw; sx++) {
            uint32_t px = bgra[srow[sx]];
            int dx = fb_w - 1 - (x_off + sx * 2);
            row_buf[dx] = px;
            row_buf[dx - 1] = px;
        }
        int dy0 = fb_h - 1 - (sy * 2);
        int dy1 = dy0 - 1;
        if (dy0 >= 0 && dy0 < fb_h) memcpy(fb + dy0 * stride32, row_buf, (size_t)fb_w * 4);
        if (dy1 >= 0 && dy1 < fb_h) memcpy(fb + dy1 * stride32, row_buf, (size_t)fb_w * 4);
    }
}

static void platform_shutdown(void) {
    g_audio_running = 0;
    pthread_join(g_audio_thread, NULL);
    if (g_ev_fd >= 0) { close(g_ev_fd); g_ev_fd = -1; }
    if (g_fb_mem) { munmap(g_fb_mem, g_fb_len); g_fb_mem = NULL; }
    if (g_fb_fd >= 0) { close(g_fb_fd); g_fb_fd = -1; }
}

#else /* DESKTOP SDL2 */
static SDL_Window *g_win = NULL;
static SDL_Renderer *g_ren = NULL;
static SDL_Texture *g_tex = NULL;
static SDL_AudioDeviceID g_audio_dev = 0;
static SDL_GameController *g_pad = NULL;
static int g_headless = 0;
static int g_headless_max_frames = 0;
static char g_screenshot_path[512] = {0};

static void sdl_audio_cb(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int frames = len / 4;
    mix_audio_s16((int16_t *)stream, frames);
}

static int platform_init(const char *title, int scale) {
    const char *hf = getenv("PYXEL_HEADLESS_FRAMES");
    if (hf && atoi(hf) > 0) {
        g_headless = 1;
        g_headless_max_frames = atoi(hf);
    }
    const char *sp = getenv("PYXEL_SCREENSHOT");
    if (sp && sp[0]) {
        strncpy(g_screenshot_path, sp, sizeof(g_screenshot_path) - 1);
    }
    if (g_headless) return 0;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return -1;
    }
    if (scale < 1) scale = 3;
    g_win = SDL_CreateWindow(title ? title : "Pyxel",
                             SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             g_width * scale, g_height * scale,
                             SDL_WINDOW_RESIZABLE);
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(g_ren, g_width, g_height);
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING, g_width, g_height);

    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) {
            g_pad = SDL_GameControllerOpen(i);
            if (g_pad) break;
        }
    }

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq = AUDIO_SR;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = sdl_audio_cb;
    g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_audio_dev) SDL_PauseAudioDevice(g_audio_dev, 0);
    return 0;
}

static uint32_t sdl_key_to_pyxel(SDL_Keycode sym) {
    if (sym >= 32 && sym < 127) return (uint32_t)sym;
    switch (sym) {
        case SDLK_BACKSPACE: return KEY_BACKSPACE;
        case SDLK_TAB: return KEY_TAB;
        case SDLK_RETURN: return KEY_RETURN;
        case SDLK_ESCAPE: return KEY_ESCAPE;
        case SDLK_RIGHT: return KEY_RIGHT;
        case SDLK_LEFT: return KEY_LEFT;
        case SDLK_DOWN: return KEY_DOWN;
        case SDLK_UP: return KEY_UP;
        case SDLK_LSHIFT: return KEY_LSHIFT;
        case SDLK_RSHIFT: return KEY_RSHIFT;
        case SDLK_LCTRL: return KEY_LCTRL;
        case SDLK_RCTRL: return KEY_RCTRL;
        case SDLK_LALT: return KEY_LALT;
        case SDLK_RALT: return KEY_RALT;
        default: return 0;
    }
}

static void platform_poll_events(void) {
    g_mouse_wheel = 0;
    if (g_headless) return;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            g_quit_requested = 1;
        } else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
            uint8_t p = (ev.type == SDL_KEYDOWN) ? 1 : 0;
            uint32_t pk = sdl_key_to_pyxel(ev.key.keysym.sym);
            int slot = key_to_slot(pk);
            if (slot >= 0) g_key_curr[slot] = p;
            if (pk == KEY_LSHIFT || pk == KEY_RSHIFT) {
                g_key_curr[key_to_slot(KEY_SHIFT)] =
                    g_key_curr[key_to_slot(KEY_LSHIFT)] | g_key_curr[key_to_slot(KEY_RSHIFT)];
            }
        } else if (ev.type == SDL_MOUSEMOTION) {
            g_mouse_x = ev.motion.x;
            g_mouse_y = ev.motion.y;
        } else if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP) {
            uint8_t p = (ev.type == SDL_MOUSEBUTTONDOWN) ? 1 : 0;
            uint32_t pk = 0;
            if (ev.button.button == SDL_BUTTON_LEFT) pk = MOUSE_BUTTON_LEFT;
            else if (ev.button.button == SDL_BUTTON_RIGHT) pk = MOUSE_BUTTON_RIGHT;
            else if (ev.button.button == SDL_BUTTON_MIDDLE) pk = MOUSE_BUTTON_MIDDLE;
            int slot = key_to_slot(pk);
            if (slot >= 0) g_key_curr[slot] = p;
        } else if (ev.type == SDL_MOUSEWHEEL) {
            g_mouse_wheel += ev.wheel.y;
        } else if (ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) {
            uint8_t p = (ev.type == SDL_CONTROLLERBUTTONDOWN) ? 1 : 0;
            uint32_t pk = 0;
            switch (ev.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_A: pk = GAMEPAD1_BUTTON_A; break;
                case SDL_CONTROLLER_BUTTON_B: pk = GAMEPAD1_BUTTON_B; break;
                case SDL_CONTROLLER_BUTTON_X: pk = GAMEPAD1_BUTTON_X; break;
                case SDL_CONTROLLER_BUTTON_Y: pk = GAMEPAD1_BUTTON_Y; break;
                case SDL_CONTROLLER_BUTTON_BACK: pk = GAMEPAD1_BUTTON_BACK; break;
                case SDL_CONTROLLER_BUTTON_GUIDE: pk = GAMEPAD1_BUTTON_GUIDE; break;
                case SDL_CONTROLLER_BUTTON_START: pk = GAMEPAD1_BUTTON_START; break;
                case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: pk = GAMEPAD1_BUTTON_LEFTSHOULDER; break;
                case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: pk = GAMEPAD1_BUTTON_RIGHTSHOULDER; break;
                case SDL_CONTROLLER_BUTTON_DPAD_UP: pk = GAMEPAD1_BUTTON_DPAD_UP; break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN: pk = GAMEPAD1_BUTTON_DPAD_DOWN; break;
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT: pk = GAMEPAD1_BUTTON_DPAD_LEFT; break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: pk = GAMEPAD1_BUTTON_DPAD_RIGHT; break;
                default: break;
            }
            int slot = key_to_slot(pk);
            if (slot >= 0) g_key_curr[slot] = p;
        } else if (ev.type == SDL_CONTROLLERAXISMOTION) {
            if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) g_axis_val[0] = ev.caxis.value;
            else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) g_axis_val[1] = ev.caxis.value;
        }
    }
}

static void save_screen_png(const char *path) {
    if (!g_screen || !path || !path[0]) return;
    int w = g_screen->width, h = g_screen->height;
    uint8_t *rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3);
    if (!rgb) return;
    for (int i = 0; i < w * h; i++) {
        uint32_t c = g_palette[g_screen->data[i]];
        rgb[i * 3 + 0] = (uint8_t)((c >> 16) & 0xFF);
        rgb[i * 3 + 1] = (uint8_t)((c >> 8) & 0xFF);
        rgb[i * 3 + 2] = (uint8_t)(c & 0xFF);
    }
    stbi_write_png(path, w, h, 3, rgb, w * 3);
    free(rgb);
}

static void platform_present(void) {
    if (g_headless) return;
    if (!g_tex || !g_screen) return;
    void *pixels;
    int pitch;
    if (SDL_LockTexture(g_tex, NULL, &pixels, &pitch) == 0) {
        int w = g_screen->width, h = g_screen->height;
        for (int y = 0; y < h; y++) {
            uint32_t *dst = (uint32_t *)((uint8_t *)pixels + y * pitch);
            const uint8_t *src = g_screen->data + y * w;
            for (int x = 0; x < w; x++) {
                dst[x] = 0xFF000000U | g_palette[src[x]];
            }
        }
        SDL_UnlockTexture(g_tex);
    }
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    SDL_RenderPresent(g_ren);
}

static void platform_shutdown(void) {
    if (g_screenshot_path[0]) save_screen_png(g_screenshot_path);
    if (g_headless) return;
    if (g_audio_dev) { SDL_CloseAudioDevice(g_audio_dev); g_audio_dev = 0; }
    if (g_pad) { SDL_GameControllerClose(g_pad); g_pad = NULL; }
    if (g_tex) { SDL_DestroyTexture(g_tex); g_tex = NULL; }
    if (g_ren) { SDL_DestroyRenderer(g_ren); g_ren = NULL; }
    if (g_win) { SDL_DestroyWindow(g_win); g_win = NULL; }
    SDL_Quit();
}
#endif

/* ============================================================================
 * Python Module API Functions
 * ============================================================================ */
static PyObject *py_init(PyObject *self, PyObject *args, PyObject *kwds) {
    int w, h;
    const char *title = "Pyxel";
    int fps = 30;
    int quit_key = KEY_ESCAPE;
    int display_scale = 3;
    int capture_scale = 2, capture_sec = 10;
    static char *kwlist[] = {"width", "height", "title", "fps", "quit_key",
                             "display_scale", "capture_scale", "capture_sec", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii|siiiii", kwlist,
                                     &w, &h, &title, &fps, &quit_key,
                                     &display_scale, &capture_scale, &capture_sec))
        return NULL;

    g_width = w;
    g_height = h;
    g_fps = fps > 0 ? fps : 30;
    g_frame_count = 0;
    g_quit_requested = 0;
    g_reset_requested = 0;
    g_clip_x = 0; g_clip_y = 0; g_clip_w = w; g_clip_h = h;
    g_cam_x = 0; g_cam_y = 0;
    g_dither_thresh = 16;

    for (int i = 0; i < 256; i++) {
        g_palette[i] = (i < 16) ? DEFAULT_PALETTE[i] : 0;
        g_pal_map[i] = (uint8_t)i;
    }
    g_palette_len = 16;

    for (int i = 0; i < MAX_CHANNELS; i++) {
        g_channels[i].gain = 0.125f;
        g_channels[i].active = 0;
        g_channels[i].lfsr = 0xACE1U;
    }

    Py_XDECREF(g_screen);
    g_screen = (PyxelImage *)PyxelImageType.tp_alloc(&PyxelImageType, 0);
    g_screen->width = w;
    g_screen->height = h;
    g_screen->data = (uint8_t *)calloc((size_t)w * (size_t)h, 1);

    if (platform_init(title, display_scale) != 0) {
        PyErr_SetString(PyExc_RuntimeError, "Platform init failed");
        return NULL;
    }
    Py_INCREF(g_screen);
    return (PyObject *)g_screen;
}

static PyObject *py_get_screen(PyObject *self, PyObject *Py_UNUSED(ignored)) {
    if (!g_screen) Py_RETURN_NONE;
    Py_INCREF(g_screen);
    return (PyObject *)g_screen;
}

static PyObject *py_set_palette(PyObject *self, PyObject *args) {
    PyObject *seq;
    if (!PyArg_ParseTuple(args, "O", &seq)) return NULL;
    PyObject *fast = PySequence_Fast(seq, "palette must be sequence");
    if (!fast) return NULL;
    Py_ssize_t n = PySequence_Fast_GET_SIZE(fast);
    if (n > 256) n = 256;
    g_palette_len = (int)n;
    for (Py_ssize_t i = 0; i < n; i++) {
        g_palette[i] = (uint32_t)PyLong_AsUnsignedLong(PySequence_Fast_GET_ITEM(fast, i));
    }
    Py_DECREF(fast);
    Py_RETURN_NONE;
}

static PyObject *py_set_palette_entry(PyObject *self, PyObject *args) {
    int idx;
    unsigned long val;
    if (!PyArg_ParseTuple(args, "ik", &idx, &val)) return NULL;
    if (idx >= 0 && idx < 256) {
        g_palette[idx] = (uint32_t)val;
        if (idx + 1 > g_palette_len) g_palette_len = idx + 1;
    }
    Py_RETURN_NONE;
}

static PyObject *py_pal(PyObject *self, PyObject *args) {
    PyObject *c1 = Py_None, *c2 = Py_None;
    if (!PyArg_ParseTuple(args, "|OO", &c1, &c2)) return NULL;
    if (c1 == Py_None) {
        for (int i = 0; i < 256; i++) g_pal_map[i] = (uint8_t)i;
    } else if (c2 != Py_None) {
        int i1 = (int)PyLong_AsLong(c1);
        int i2 = (int)PyLong_AsLong(c2);
        if (i1 >= 0 && i1 < 256) g_pal_map[i1] = (uint8_t)(i2 & 0xFF);
    }
    Py_RETURN_NONE;
}

static PyObject *py_dither(PyObject *self, PyObject *args) {
    double alpha;
    if (!PyArg_ParseTuple(args, "d", &alpha)) return NULL;
    if (alpha <= 0.0) g_dither_thresh = 0;
    else if (alpha >= 1.0) g_dither_thresh = 16;
    else g_dither_thresh = (int)floor(alpha * 16.0 + 0.5);
    Py_RETURN_NONE;
}

static PyObject *py_camera(PyObject *self, PyObject *args) {
    PyObject *ox = Py_None, *oy = Py_None;
    if (!PyArg_ParseTuple(args, "|OO", &ox, &oy)) return NULL;
    if (ox == Py_None) { g_cam_x = 0; g_cam_y = 0; }
    else {
        g_cam_x = (int)floor(PyFloat_AsDouble(ox));
        g_cam_y = (oy != Py_None) ? (int)floor(PyFloat_AsDouble(oy)) : 0;
    }
    Py_RETURN_NONE;
}

static PyObject *py_clip(PyObject *self, PyObject *args) {
    PyObject *ox = Py_None, *oy = Py_None, *ow = Py_None, *oh = Py_None;
    if (!PyArg_ParseTuple(args, "|OOOO", &ox, &oy, &ow, &oh)) return NULL;
    if (ox == Py_None) {
        g_clip_x = 0; g_clip_y = 0; g_clip_w = g_width; g_clip_h = g_height;
    } else {
        g_clip_x = (int)floor(PyFloat_AsDouble(ox));
        g_clip_y = (int)floor(PyFloat_AsDouble(oy));
        g_clip_w = (int)floor(PyFloat_AsDouble(ow));
        g_clip_h = (int)floor(PyFloat_AsDouble(oh));
    }
    Py_RETURN_NONE;
}

static PyObject *py_btn(PyObject *self, PyObject *args) {
    unsigned long key;
    if (!PyArg_ParseTuple(args, "k", &key)) return NULL;
    int slot = key_to_slot((uint32_t)key);
    if (slot >= 0 && g_key_hold[slot] > 0) Py_RETURN_TRUE;
    Py_RETURN_FALSE;
}

static PyObject *py_btnp(PyObject *self, PyObject *args, PyObject *kwds) {
    unsigned long key;
    PyObject *hold_obj = Py_None, *repeat_obj = Py_None;
    static char *kwlist[] = {"key", "hold", "repeat", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "k|OO", kwlist, &key, &hold_obj, &repeat_obj))
        return NULL;
    int slot = key_to_slot((uint32_t)key);
    if (slot < 0) Py_RETURN_FALSE;
    int h = g_key_hold[slot];
    if (h == 1) Py_RETURN_TRUE;
    if (hold_obj != Py_None && h > 1) {
        int hold = (int)PyLong_AsLong(hold_obj);
        int repeat = (repeat_obj != Py_None) ? (int)PyLong_AsLong(repeat_obj) : 1;
        if (repeat <= 0) repeat = 1;
        if (h >= hold + 1 && ((h - hold - 1) % repeat) == 0) Py_RETURN_TRUE;
    }
    Py_RETURN_FALSE;
}

static PyObject *py_btnv(PyObject *self, PyObject *args) {
    unsigned long key;
    if (!PyArg_ParseTuple(args, "k", &key)) return NULL;
    if (key == GAMEPAD1_AXIS_LEFTX) return PyLong_FromLong(g_axis_val[0]);
    if (key == GAMEPAD1_AXIS_LEFTY) return PyLong_FromLong(g_axis_val[1]);
    return PyLong_FromLong(0);
}

static PyObject *py_set_sound_synth(PyObject *self, PyObject *args) {
    int idx, speed;
    PyObject *notes_o, *tones_o, *vols_o, *effs_o;
    if (!PyArg_ParseTuple(args, "iOOOOi", &idx, &notes_o, &tones_o, &vols_o, &effs_o, &speed))
        return NULL;
    if (idx < 0 || idx >= MAX_SOUNDS) Py_RETURN_NONE;
    Py_ssize_t n = PySequence_Size(notes_o);
    if (n < 0) return NULL;
    Py_ssize_t tn = PySequence_Size(tones_o);
    Py_ssize_t vn = PySequence_Size(vols_o);
    Py_ssize_t en = PySequence_Size(effs_o);

    int8_t *new_notes = n > 0 ? (int8_t *)malloc((size_t)n) : NULL;
    uint8_t *new_tones = n > 0 ? (uint8_t *)malloc((size_t)n) : NULL;
    uint8_t *new_vols = n > 0 ? (uint8_t *)malloc((size_t)n) : NULL;
    uint8_t *new_effs = n > 0 ? (uint8_t *)malloc((size_t)n) : NULL;
    if (n > 0 && (!new_notes || !new_tones || !new_vols || !new_effs)) {
        free(new_notes); free(new_tones); free(new_vols); free(new_effs);
        return PyErr_NoMemory();
    }
    for (Py_ssize_t i = 0; i < n; i++) {
        PyObject *o = PySequence_GetItem(notes_o, i);
        new_notes[i] = (int8_t)PyLong_AsLong(o); Py_DECREF(o);
        if (tn > 0) { o = PySequence_GetItem(tones_o, i % tn); new_tones[i] = (uint8_t)PyLong_AsLong(o); Py_DECREF(o); }
        else new_tones[i] = 0;
        if (vn > 0) { o = PySequence_GetItem(vols_o, i % vn); new_vols[i] = (uint8_t)PyLong_AsLong(o); Py_DECREF(o); }
        else new_vols[i] = 7;
        if (en > 0) { o = PySequence_GetItem(effs_o, i % en); new_effs[i] = (uint8_t)PyLong_AsLong(o); Py_DECREF(o); }
        else new_effs[i] = 0;
    }

    pthread_mutex_lock(&g_audio_mutex);
    SynthSound *s = &g_sounds[idx];
    free(s->notes); free(s->tones); free(s->vols); free(s->effects);
    s->is_pcm = 0;
    s->speed = speed > 0 ? speed : 30;
    s->note_count = (int)n;
    s->note_cap = (int)n;
    s->notes = new_notes;
    s->tones = new_tones;
    s->vols = new_vols;
    s->effects = new_effs;
    pthread_mutex_unlock(&g_audio_mutex);
    Py_RETURN_NONE;
}

static PyObject *py_set_sound_pcm(PyObject *self, PyObject *args) {
    int idx;
    const char *path;
    if (!PyArg_ParseTuple(args, "is", &idx, &path)) return NULL;
    if (idx < 0 || idx >= MAX_SOUNDS) Py_RETURN_NONE;
    pthread_mutex_lock(&g_audio_mutex);
    SynthSound *s = &g_sounds[idx];
    s->is_pcm = 1;
    strncpy(s->pcm_path, path, sizeof(s->pcm_path) - 1);
    s->pcm_path[sizeof(s->pcm_path) - 1] = '\0';
    pthread_mutex_unlock(&g_audio_mutex);
    Py_RETURN_NONE;
}

static PyObject *py_set_channel_gain(PyObject *self, PyObject *args) {
    int ch;
    double gain;
    if (!PyArg_ParseTuple(args, "id", &ch, &gain)) return NULL;
    if (ch >= 0 && ch < MAX_CHANNELS) {
        pthread_mutex_lock(&g_audio_mutex);
        g_channels[ch].gain = (float)gain;
        if (ch + 1 > g_num_channels) g_num_channels = ch + 1;
        pthread_mutex_unlock(&g_audio_mutex);
    }
    Py_RETURN_NONE;
}

static PyObject *py_play(PyObject *self, PyObject *args, PyObject *kwds) {
    int ch_idx, snd_idx;
    double sec = 0.0;
    int loop = 0, resume = 0;
    static char *kwlist[] = {"ch", "snd", "sec", "loop", "resume", NULL};
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "ii|dpp", kwlist, &ch_idx, &snd_idx, &sec, &loop, &resume))
        return NULL;
    if (ch_idx < 0 || ch_idx >= MAX_CHANNELS || snd_idx < 0 || snd_idx >= MAX_SOUNDS)
        Py_RETURN_NONE;

    pthread_mutex_lock(&g_audio_mutex);
    AudioChannel *ch = &g_channels[ch_idx];
    if (ch_idx + 1 > g_num_channels) g_num_channels = ch_idx + 1;
    if (resume && ch->active && !g_sounds[ch->sound_idx].is_pcm) {
        ch->has_resume = 1;
        ch->resume_sound = ch->sound_idx;
        ch->resume_loop = ch->loop;
        ch->resume_pos = ch->sample_pos;
    } else {
        ch->has_resume = 0;
    }
    close_channel_vorbis(ch);
    ch->sound_idx = snd_idx;
    ch->loop = loop;
    ch->phase = 0.0;

    SynthSound *snd = &g_sounds[snd_idx];
    if (snd->is_pcm) {
        int err = 0;
        ch->vorbis = stb_vorbis_open_filename(snd->pcm_path, &err, NULL);
        if (ch->vorbis) {
            stb_vorbis_info info = stb_vorbis_get_info(ch->vorbis);
            ch->vorbis_sr = info.sample_rate;
            ch->vorbis_ch = info.channels;
            if (sec > 0.0) {
                unsigned int sample_off = (unsigned int)(sec * info.sample_rate);
                stb_vorbis_seek(ch->vorbis, sample_off);
                ch->sample_pos = (double)sample_off;
            } else {
                ch->sample_pos = 0.0;
            }
            ch->active = 1;
        } else {
            ch->active = 0;
        }
    } else {
        ch->sample_pos = sec * (double)AUDIO_SR;
        ch->active = 1;
    }
    pthread_mutex_unlock(&g_audio_mutex);
    Py_RETURN_NONE;
}

static PyObject *py_stop(PyObject *self, PyObject *args) {
    PyObject *ch_obj = Py_None;
    if (!PyArg_ParseTuple(args, "|O", &ch_obj)) return NULL;
    pthread_mutex_lock(&g_audio_mutex);
    if (ch_obj == Py_None) {
        for (int i = 0; i < MAX_CHANNELS; i++) {
            close_channel_vorbis(&g_channels[i]);
            g_channels[i].active = 0;
            g_channels[i].has_resume = 0;
        }
    } else {
        int ch = (int)PyLong_AsLong(ch_obj);
        if (ch >= 0 && ch < MAX_CHANNELS) {
            close_channel_vorbis(&g_channels[ch]);
            g_channels[ch].active = 0;
            g_channels[ch].has_resume = 0;
        }
    }
    pthread_mutex_unlock(&g_audio_mutex);
    Py_RETURN_NONE;
}

static PyObject *py_play_pos(PyObject *self, PyObject *args) {
    int ch_idx;
    if (!PyArg_ParseTuple(args, "i", &ch_idx)) return NULL;
    if (ch_idx < 0 || ch_idx >= MAX_CHANNELS) Py_RETURN_NONE;
    pthread_mutex_lock(&g_audio_mutex);
    AudioChannel *ch = &g_channels[ch_idx];
    if (!ch->active) {
        pthread_mutex_unlock(&g_audio_mutex);
        Py_RETURN_NONE;
    }
    int snd_idx = ch->sound_idx;
    double sr = (g_sounds[snd_idx].is_pcm && ch->vorbis_sr > 0) ? (double)ch->vorbis_sr : (double)AUDIO_SR;
    double sec = ch->sample_pos / sr;
    pthread_mutex_unlock(&g_audio_mutex);
    return Py_BuildValue("(id)", snd_idx, sec);
}

static PyObject *py_quit(PyObject *self, PyObject *Py_UNUSED(ignored)) {
    g_quit_requested = 1;
    Py_RETURN_NONE;
}

static PyObject *py_reset(PyObject *self, PyObject *Py_UNUSED(ignored)) {
    g_reset_requested = 1;
    g_quit_requested = 1;
    Py_RETURN_NONE;
}

static PyObject *py_screen_mode(PyObject *self, PyObject *args) {
    int m = 0;
    if (!PyArg_ParseTuple(args, "|i", &m)) return NULL;
    g_screen_mode = m;
    Py_RETURN_NONE;
}

static PyObject *py_get_state(PyObject *self, PyObject *Py_UNUSED(ignored)) {
    return Py_BuildValue("(iiii)", g_frame_count, g_mouse_x, g_mouse_y, g_mouse_wheel);
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static PyObject *py_run(PyObject *self, PyObject *args) {
    PyObject *update_cb, *draw_cb, *sync_cb = Py_None;
    if (!PyArg_ParseTuple(args, "OO|O", &update_cb, &draw_cb, &sync_cb)) return NULL;

    double frame_dt = 1.0 / (double)g_fps;
    double next_t = now_sec();

    while (!g_quit_requested) {
        platform_poll_events();
        for (int i = 0; i < 256; i++) {
            if (g_key_curr[i]) g_key_hold[i]++;
            else g_key_hold[i] = 0;
        }
        if (sync_cb != Py_None) {
            PyObject *r = PyObject_CallNoArgs(sync_cb);
            if (!r) { platform_shutdown(); return NULL; }
            Py_DECREF(r);
        }
        PyObject *ru = PyObject_CallNoArgs(update_cb);
        if (!ru) { platform_shutdown(); return NULL; }
        Py_DECREF(ru);

        if (g_quit_requested) break;

        PyObject *rd = PyObject_CallNoArgs(draw_cb);
        if (!rd) { platform_shutdown(); return NULL; }
        Py_DECREF(rd);

        platform_present();
        g_frame_count++;

#ifndef MIYOO_DEVICE
        if (g_headless || !g_audio_dev) {
            int16_t dummy_buf[2048 * 2];
            int spf = AUDIO_SR / (g_fps > 0 ? g_fps : 30);
            if (spf > 2048) spf = 2048;
            mix_audio_s16(dummy_buf, spf);
        }
        if (g_headless && g_frame_count >= g_headless_max_frames) {
            break;
        }
        if (!g_headless) {
            next_t += frame_dt;
            double rem = next_t - now_sec();
            if (rem > 0.001) {
                struct timespec ts;
                ts.tv_sec = (time_t)rem;
                ts.tv_nsec = (long)((rem - (double)ts.tv_sec) * 1e9);
                nanosleep(&ts, NULL);
            } else if (rem < -0.1) {
                next_t = now_sec();
            }
        }
#else
        next_t += frame_dt;
        double rem = next_t - now_sec();
        if (rem > 0.001) {
            struct timespec ts;
            ts.tv_sec = (time_t)rem;
            ts.tv_nsec = (long)((rem - (double)ts.tv_sec) * 1e9);
            nanosleep(&ts, NULL);
        } else if (rem < -0.1) {
            next_t = now_sec();
        }
#endif
    }

    platform_shutdown();
    return PyLong_FromLong(g_reset_requested);
}

static PyMethodDef module_methods[] = {
    {"init", (PyCFunction)py_init, METH_VARARGS | METH_KEYWORDS, NULL},
    {"get_screen", py_get_screen, METH_NOARGS, NULL},
    {"set_palette", py_set_palette, METH_VARARGS, NULL},
    {"set_palette_entry", py_set_palette_entry, METH_VARARGS, NULL},
    {"cls", py_cls, METH_VARARGS, NULL},
    {"pset", py_pset, METH_VARARGS, NULL},
    {"pget", py_pget, METH_VARARGS, NULL},
    {"rect", py_rect, METH_VARARGS, NULL},
    {"rectb", py_rectb, METH_VARARGS, NULL},
    {"line", py_line, METH_VARARGS, NULL},
    {"blt", (PyCFunction)py_blt, METH_VARARGS | METH_KEYWORDS, NULL},
    {"text", (PyCFunction)py_text, METH_VARARGS | METH_KEYWORDS, NULL},
    {"pal", py_pal, METH_VARARGS, NULL},
    {"dither", py_dither, METH_VARARGS, NULL},
    {"camera", py_camera, METH_VARARGS, NULL},
    {"clip", py_clip, METH_VARARGS, NULL},
    {"btn", py_btn, METH_VARARGS, NULL},
    {"btnp", (PyCFunction)py_btnp, METH_VARARGS | METH_KEYWORDS, NULL},
    {"btnv", py_btnv, METH_VARARGS, NULL},
    {"set_sound_synth", py_set_sound_synth, METH_VARARGS, NULL},
    {"set_sound_pcm", py_set_sound_pcm, METH_VARARGS, NULL},
    {"set_channel_gain", py_set_channel_gain, METH_VARARGS, NULL},
    {"play", (PyCFunction)py_play, METH_VARARGS | METH_KEYWORDS, NULL},
    {"stop", py_stop, METH_VARARGS, NULL},
    {"play_pos", py_play_pos, METH_VARARGS, NULL},
    {"quit", py_quit, METH_NOARGS, NULL},
    {"reset", py_reset, METH_NOARGS, NULL},
    {"screen_mode", py_screen_mode, METH_VARARGS, NULL},
    {"get_state", py_get_state, METH_NOARGS, NULL},
    {"run", py_run, METH_VARARGS, NULL},
    {NULL}
};

static struct PyModuleDef pyxel_native_module = {
    PyModuleDef_HEAD_INIT,
    "_pyxel_native",
    "Lightweight native Pyxel engine for Desktop and Miyoo Mini",
    -1,
    module_methods
};

PyMODINIT_FUNC PyInit__pyxel_native(void) {
    if (PyType_Ready(&PyxelImageType) < 0) return NULL;
    if (PyType_Ready(&PyxelFontType) < 0) return NULL;
    PyObject *m = PyModule_Create(&pyxel_native_module);
    if (!m) return NULL;
    Py_INCREF(&PyxelImageType);
    PyModule_AddObject(m, "Image", (PyObject *)&PyxelImageType);
    Py_INCREF(&PyxelFontType);
    PyModule_AddObject(m, "Font", (PyObject *)&PyxelFontType);
    return m;
}
