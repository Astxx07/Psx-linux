/* ----------------------------------------------------------------
 * arch_psx.c — хоумбрю-демо "Arch Linux Desktop" для PlayStation 1
 *
 * Стартовый каркас под PSn00bSDK (github.com/Lameguy64/PSn00bSDK).
 * Реализовано: рабочий стол, верхняя панель с фейковым CPU,
 * три окна (терминал, калькулятор, блокнот), курсор на крестовине,
 * клик крестиком, калькулятор с разбором выражений (включая скобки).
 *
 * Управление:
 *   Крестовина  — двигать курсор
 *   X           — клик (фокус окна / кнопка калькулятора)
 *   Треугольник — терминал вкл/выкл
 *   Квадрат     — блокнот вкл/выкл
 *   Круг        — калькулятор вкл/выкл
 *   L1/R1       — переключение фокуса окна
 *
 * Сборка: взять шаблон проекта PSn00bSDK (пример hello), заменить
 * main.c этим файлом, выполнить make, затем собрать образ:
 *   mkpsxiso -y iso.xml
 * Полученный .bin/.cue — в roms/psx на карте гейм-стика.
 * ---------------------------------------------------------------- */

#include <sys/types.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <psxgpu.h>
#include <psxapi.h>
#include <psxpad.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define OTSIZE   4096

/* Палитра — перенесена из вашего HTML (тёмная тема) */
#define RGB_BG      13, 17, 23
#define RGB_WIN     24, 24, 37
#define RGB_HEADER  17, 17, 27
#define RGB_BORDER  49, 50, 68
#define RGB_BLUE    23, 147, 209
#define RGB_TEXT    205, 214, 244
#define RGB_MUTED   127, 132, 156
#define RGB_GREEN   166, 227, 161
#define RGB_WHITE   255, 255, 255

enum { W_TERMINAL, W_CALC, W_NOTEPAD, W_COUNT };

typedef struct {
    short x, y, w, h;
    const char *title;
    int open;
} Win;

static Win wins[W_COUNT] = {
    /*  x    y    w    h    title      */
    {   6,  20, 150, 114, "TERMINAL" },
    { 210,  26, 104, 148, "CALC"     },
    {   6, 138, 150,  90, "NOTEPAD"  },
};
static int focused = W_CALC;

static DISPENV disp[2];
static DRAWENV draw[2];
static u_long ot[2][OTSIZE] __attribute__((aligned(4)));
static unsigned char primbuff[2][65536] __attribute__((aligned(4)));
static unsigned char *nextprim;
static int cdb = 0;

static unsigned char padbuf[2][34];
static unsigned short prev_held = 0;

static int cx = 150, cy = 120;
static int frame = 0;

/* ------------------- самодельный шрифт 3x5 ------------------- */

typedef struct { char ch; unsigned char r[5]; } Glyph;

static const Glyph FONT[] = {
    {' ', {0, 0, 0, 0, 0}},
    {'0', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'1', {0b010, 0b110, 0b010, 0b010, 0b111}},
    {'2', {0b111, 0b001, 0b111, 0b100, 0b111}},
    {'3', {0b111, 0b001, 0b011, 0b001, 0b111}},
    {'4', {0b101, 0b101, 0b111, 0b001, 0b001}},
    {'5', {0b111, 0b100, 0b111, 0b001, 0b111}},
    {'6', {0b111, 0b100, 0b111, 0b101, 0b111}},
    {'7', {0b111, 0b001, 0b001, 0b010, 0b010}},
    {'8', {0b111, 0b101, 0b111, 0b101, 0b111}},
    {'9', {0b111, 0b101, 0b111, 0b001, 0b111}},
    {'A', {0b010, 0b101, 0b111, 0b101, 0b101}},
    {'C', {0b111, 0b100, 0b100, 0b100, 0b111}},
    {'D', {0b110, 0b101, 0b101, 0b101, 0b110}},
    {'E', {0b111, 0b100, 0b111, 0b100, 0b111}},
    {'F', {0b111, 0b100, 0b111, 0b100, 0b100}},
    {'H', {0b101, 0b101, 0b111, 0b101, 0b101}},
    {'I', {0b111, 0b010, 0b010, 0b010, 0b111}},
    {'K', {0b101, 0b110, 0b110, 0b101, 0b101}},
    {'L', {0b100, 0b100, 0b100, 0b100, 0b111}},
    {'M', {0b101, 0b111, 0b111, 0b101, 0b101}},
    {'N', {0b110, 0b101, 0b101, 0b101, 0b101}},
    {'O', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'P', {0b111, 0b101, 0b111, 0b100, 0b100}},
    {'R', {0b111, 0b101, 0b111, 0b110, 0b101}},
    {'S', {0b111, 0b100, 0b111, 0b001, 0b111}},
    {'T', {0b111, 0b010, 0b010, 0b010, 0b010}},
    {'U', {0b101, 0b101, 0b101, 0b101, 0b111}},
    {'X', {0b101, 0b101, 0b010, 0b101, 0b101}},
    {'Y', {0b101, 0b101, 0b010, 0b010, 0b010}},
    {'+', {0b000, 0b010, 0b111, 0b010, 0b000}},
    {'-', {0b000, 0b000, 0b111, 0b000, 0b000}},
    {'*', {0b101, 0b010, 0b111, 0b010, 0b101}},
    {'/', {0b001, 0b001, 0b010, 0b100, 0b100}},
    {'=', {0b000, 0b111, 0b000, 0b111, 0b000}},
    {'(', {0b010, 0b100, 0b100, 0b100, 0b010}},
    {')', {0b010, 0b001, 0b001, 0b001, 0b010}},
    {'.', {0b000, 0b000, 0b000, 0b000, 0b010}},
    {'<', {0b001, 0b010, 0b100, 0b010, 0b001}},
    {'>', {0b100, 0b010, 0b001, 0b010, 0b100}},
    {'_', {0b000, 0b000, 0b000, 0b000, 0b111}},
    {'%', {0b101, 0b001, 0b010, 0b100, 0b101}},
    {':', {0b000, 0b010, 0b000, 0b010, 0b000}},
    {'!', {0b010, 0b010, 0b010, 0b000, 0b010}},
};

static const Glyph *find_glyph(char c) {
    int n = sizeof(FONT) / sizeof(FONT[0]);
    for (int i = 0; i < n; i++)
        if (FONT[i].ch == c)
            return &FONT[i];
    return 0;
}

/* ------------------- вывод примитивов ------------------- */

static void put_tile(int x, int y, int w, int h, int r, int g, int b) {
    TILE *t = (TILE *)nextprim;
    setTile(t);
    setRGB0(t, r, g, b);
    setXY0(t, (short)x, (short)y);
    setWH(t, (unsigned short)w, (unsigned short)h);
    addPrim(ot[cdb], t);
    nextprim += sizeof(TILE);
}

static void draw_text(int x, int y, const char *s, int r, int g, int b) {
    while (*s) {
        const Glyph *gp = find_glyph(*s);
        if (gp) {
            for (int row = 0; row < 5; row++) {
                unsigned char bits = gp->r[row];
                int col = 0;
                while (col < 3) {
                    if (bits & (0x4 >> col)) {
                        int run = 1;
                        while (col + run < 3 && (bits & (0x4 >> (col + run))))
                            run++;
                        put_tile(x + col, y + row, run, 1, r, g, b);
                        col += run;
                    } else {
                        col++;
                    }
                }
            }
        }
        x += 4;
        s++;
    }
}

/* ------------------- калькулятор ------------------- */

static char expr[40] = "";
static char calc_disp[16] = "0";
static int show_result = 0;
static int calc_err = 0;

static const char *CALC_KEYS[5][4] = {
    {"C", "<", "(", ")"},
    {"7", "8", "9", "/"},
    {"4", "5", "6", "*"},
    {"1", "2", "3", "-"},
    {"0", ".", "=", "+"},
};

static void num_to_str(double v, char *out) {
    if (v != v) {                      /* NaN */
        strcpy(out, "ERR");
        return;
    }
    if (v < -99999999.0 || v > 99999999.0) {
        strcpy(out, "TOO BIG");
        return;
    }
    if (v < 0) { *out++ = '-'; v = -v; }
    long ip = (long)v;
    char tmp[12];
    int t = 0;
    if (ip == 0) *out++ = '0';
    while (ip > 0) { tmp[t++] = (char)('0' + ip % 10); ip /= 10; }
    while (t > 0) *out++ = tmp[--t];
    double frac = v - (double)(long)v;
    if (frac > 1e-7) {
        *out++ = '.';
        for (int i = 0; i < 6; i++) {
            frac *= 10.0;
            int d = (int)frac;
            *out++ = (char)('0' + d);
            frac -= d;
        }
        while (out[-1] == '0' && out[-2] != '.') out--;
        if (out[-1] == '.') out--;
    }
    *out = 0;
}

static void sync_disp(void) {
    int l = strlen(expr);
    if (!l) {
        strcpy(calc_disp, "0");
        return;
    }
    strcpy(calc_disp, expr + (l > 14 ? l - 14 : 0));
}

static double expr_factor(const char **s, int depth) {
    double v = 0;
    while (**s == ' ') (*s)++;
    if (depth > 8) { calc_err = 1; return 0; }
    if (**s == '(') {
        (*s)++;
        v = expr_full(s, depth + 1);
        while (**s == ' ') (*s)++;
        if (**s != ')') calc_err = 1;
        else (*s)++;
    } else if (**s == '-') {
        (*s)++;
        v = -expr_factor(s, depth + 1);
    } else if (**s >= '0' && **s <= '9') {
        char *end;
        v = strtod(*s, &end);
        if (end == *s) calc_err = 1;
        else *s = end;
    } else {
        calc_err = 1;
    }
    return v;
}

static double expr_term(const char **s, int depth) {
    double v = expr_factor(s, depth);
    for (;;) {
        while (**s == ' ') (*s)++;
        if (**s == '*') {
            (*s)++;
            v *= expr_factor(s, depth);
        } else if (**s == '/') {
            (*s)++;
            double d = expr_factor(s, depth);
            if (d == 0) calc_err = 1;
            else v /= d;
        } else {
            return v;
        }
    }
}

static double expr_full(const char **s, int depth) {
    double v = expr_term(s, depth);
    for (;;) {
        while (**s == ' ') (*s)++;
        if (**s == '+') { (*s)++; v += expr_term(s, depth); }
        else if (**s == '-') { (*s)++; v -= expr_term(s, depth); }
        else return v;
    }
}

static double eval_calc(void) {
    calc_err = 0;
    const char *p = expr;
    double v = expr_full(&p, 0);
    while (*p == ' ') p++;
    if (*p) calc_err = 1;
    return v;
}

static void calc_key(const char *k) {
    char c = k[0];

    if (c == 'C') {
        expr[0] = 0;
        sync_disp();
        show_result = 0;
        return;
    }
    if (c == '<') {                       /* "backspace" */
        show_result = 0;
        int l = strlen(expr);
        if (l) expr[l - 1] = 0;
        sync_disp();
        return;
    }
    if (c == '=') {
        if (!expr[0]) return;
        double v = eval_calc();
        if (calc_err) {
            strcpy(calc_disp, "ERR");
            expr[0] = 0;
        } else {
            num_to_str(v, calc_disp);
            strcpy(expr, calc_disp);
        }
        show_result = 1;
        return;
    }

    /* цифра / оператор / скобка / точка */
    if (show_result && ((c >= '0' && c <= '9') || c == '.' || c == '('))
        expr[0] = 0;                      /* после "=" цифра начинает заново */
    show_result = 0;
    int l = strlen(expr);
    if (l < 34) {
        expr[l] = c;
        expr[l + 1] = 0;
    }
    sync_disp();
}

/* ------------------- окна и управление ------------------- */

static void cycle_focus(int dir) {
    for (int k = 1; k <= W_COUNT; k++) {
        int i = (focused + dir * k + W_COUNT * 4) % W_COUNT;
        if (wins[i].open) { focused = i; return; }
    }
}

static void toggle_window(int i) {
    wins[i].open ^= 1;
    if (!wins[i].open && focused == i)
        cycle_focus(1);
}

static void calc_btn_rect(int i, int j, int wx, int wy,
                          int *bx, int *by, int *bw, int *bh) {
    *bx = wx + 4 + j * 24;
    *by = wy + 32 + i * 21;
    *bw = 22;
    *bh = 18;
}

static int try_click_on(int i) {
    Win *w = &wins[i];
    if (!w->open) return 0;
    if (cx < w->x || cx >= w->x + w->w || cy < w->y || cy >= w->y + w->h)
        return 0;

    if (cy < w->y + 12) {                 /* шапка окна — фокус на него */
        focused = i;
        return 1;
    }
    if (i == W_CALC) {                    /* кнопки калькулятора */
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 4; c++) {
                int bx, by, bw, bh;
                calc_btn_rect(r, c, w->x, w->y, &bx, &by, &bw, &bh);
                if (cx >= bx && cx < bx + bw && cy >= by && cy < by + bh) {
                    calc_key(CALC_KEYS[r][c]);
                    return 1;
                }
            }
        }
    }
    return 1;                             /* клик по телу окна — просто фокус */
}

static void do_click(void) {
    if (try_click_on(focused)) return;
    for (int i = 0; i < W_COUNT; i++)
        if (i != focused && try_click_on(i)) return;
}

static void poll_and_logic(void) {
    PADTYPE *pad = (PADTYPE *)padbuf[0];
    unsigned short btn = 0xFFFF;
    if (pad->stat == 0 && (pad->type & 0xf0) == 0x40)
        btn = pad->btn;

    unsigned short held = (unsigned short)(~btn);
    unsigned short pressed = held & (unsigned short)(~prev_held);
    prev_held = held;
    frame++;

    if (held & PAD_UP)    cy -= 2;
    if (held & PAD_DOWN)  cy += 2;
    if (held & PAD_LEFT)  cx -= 2;
    if (held & PAD_RIGHT) cx += 2;
    if (cx < 0) cx = 0;
    if (cx > SCREEN_W - 8) cx = SCREEN_W - 8;
    if (cy < 0) cy = 0;
    if (cy > SCREEN_H - 11) cy = SCREEN_H - 11;

    if (pressed & PAD_TRIANGLE) toggle_window(W_TERMINAL);
    if (pressed & PAD_SQUARE)   toggle_window(W_NOTEPAD);
    if (pressed & PAD_CIRCLE)   toggle_window(W_CALC);
    if (pressed & PAD_L1) cycle_focus(-1);
    if (pressed & PAD_R1) cycle_focus(1);
    if (pressed & PAD_CROSS) do_click();
}

/* ------------------- отрисовка ------------------- */

static const char *term_lines[] = {
    "USER>NEOFETCH",
    "",
    "OS:     ARCH LINUX PSX",
    "KERNEL: MIPS R3000",
    "SHELL:  SH",
    "RES:    320X240",
    "RAM:    2MB",
    "",
    "USER>_",
};

static const char *note_lines[] = {
    "NOTES.TXT",
    "",
    "HELLO FROM",
    "PLAYSTATION 1 !",
};

static void render_topbar(void) {
    put_tile(0, 0, SCREEN_W, 14, RGB_HEADER);
    put_tile(0, 14, SCREEN_W, 1, RGB_BORDER);
    draw_text(4, 4, "ARCH", RGB_BLUE);

    static const int cpu_wave[16] = {12, 15, 18, 21, 23, 21, 18, 15,
                                     12,  9,  6,  4,  3,  4,  6,  9};
    int cpu = cpu_wave[(frame >> 3) & 15];
    char buf[16];
    strcpy(buf, "CPU ");
    int v = cpu;
    char tmp[8];
    int t = 0;
    if (v == 0) { buf[4] = '0'; buf[5] = 0; }
    else {
        while (v > 0) { tmp[t++] = (char)('0' + v % 10); v /= 10; }
        int i = 4;
        while (t > 0) buf[i++] = tmp[--t];
        buf[i++] = '%';
        buf[i] = 0;
    }
    draw_text(SCREEN_W - 4 - (int)strlen(buf) * 4, 4, buf, RGB_MUTED);
}

static void render_hintbar(void) {
    put_tile(0, 229, SCREEN_W, 1, RGB_BORDER);
    put_tile(0, 230, SCREEN_W, 10, RGB_HEADER);
    draw_text(4, 232, "X:CLICK  L1R1:FOCUS  TRI:TERM  SQR:NOTE  O:CALC",
              RGB_MUTED);
}

static void render_window(int idx) {
    Win *w = &wins[idx];
    int f = (idx == focused);

    /* рамка окна: у активного — фирменный синий */
    put_tile(w->x, w->y, w->w, w->h,
             f ? 23 : 49, f ? 147 : 50, f ? 209 : 68);
    /* тело */
    put_tile(w->x + 1, w->y + 12, w->w - 2, w->h - 13, RGB_WIN);
    /* шапка */
    put_tile(w->x + 1, w->y + 1, w->w - 2, 11, RGB_HEADER);
    draw_text(w->x + 4, w->y + 3, w->title,
              f ? 205 : 127, f ? 214 : 132, f ? 244 : 156);

    if (idx == W_TERMINAL) {
        int n = sizeof(term_lines) / sizeof(*term_lines);
        for (int i = 0; i < n; i++) {
            int prompt = (i == 0 || i == n - 1);
            if (prompt) draw_text(w->x + 6, w->y + 16 + i * 7,
                                  term_lines[i], RGB_GREEN);
            else        draw_text(w->x + 6, w->y + 16 + i * 7,
                                  term_lines[i], RGB_MUTED);
        }
    } else if (idx == W_NOTEPAD) {
        int n = sizeof(note_lines) / sizeof(*note_lines);
        for (int i = 0; i < n; i++) {
            if (i == 0) draw_text(w->x + 6, w->y + 16 + i * 7,
                                  note_lines[i], RGB_MUTED);
            else        draw_text(w->x + 6, w->y + 16 + i * 7,
                                  note_lines[i], RGB_TEXT);
        }
    } else {                              /* W_CALC */
        /* дисплей */
        put_tile(w->x + 3, w->y + 14, w->w - 6, 14, RGB_HEADER);
        draw_text(w->x + w->w - 5 - (int)strlen(calc_disp) * 4,
                  w->y + 17, calc_disp, RGB_TEXT);
        /* кнопки */
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 4; c++) {
                int bx, by, bw, bh;
                calc_btn_rect(r, c, w->x, w->y, &bx, &by, &bw, &bh);
                int hov = (cx >= bx && cx < bx + bw &&
                           cy >= by && cy < by + bh);
                put_tile(bx, by, bw, bh,
                         hov ? 23 : 49, hov ? 147 : 50, hov ? 209 : 68);
                put_tile(bx + 1, by + 1, bw - 2, bh - 2,
                         hov ? 38 : 34, hov ? 42 : 34, hov ? 60 : 52);
                const char *key = CALC_KEYS[r][c];
                draw_text(bx + (bw - (int)strlen(key) * 4) / 2, by + 6,
                          key, RGB_TEXT);
            }
        }
    }
}

static void render_all(void) {
    render_topbar();
    render_hintbar();
    for (int i = 0; i < W_COUNT; i++)
        if (i != focused && wins[i].open)
            render_window(i);
    if (wins[focused].open)
        render_window(focused);

    /* курсор */
    put_tile(cx - 1, cy - 1, 8, 11, 0, 0, 0);
    put_tile(cx, cy, 6, 9, RGB_WHITE);
    put_tile(cx, cy, 4, 6, RGB_BLUE);
}

/* ------------------- главная ------------------- */

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    ResetGraph(0);
    SetVideoMode(MODE_NTSC);              /* для PAL-региона: MODE_PAL */

    SetDefDispEnv(&disp[0], 0, 0, SCREEN_W, SCREEN_H);
    SetDefDispEnv(&disp[1], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[0], 0, 0, SCREEN_W, SCREEN_H);
    SetDefDrawEnv(&draw[1], 0, SCREEN_H, SCREEN_W, SCREEN_H);
    setRGB0(&draw[0], RGB_BG);
    setRGB0(&draw[1], RGB_BG);
    draw[0].isbg = 1;
    draw[1].isbg = 1;
    PutDispEnv(&disp[0]);
    PutDrawEnv(&draw[0]);

    InitPAD((char *)padbuf[0], 34, (char *)padbuf[1], 34);
    StartPAD();
    ChangeClearPAD(1);

    for (;;) {
        cdb ^= 1;
        ClearOTagR(ot[cdb], OTSIZE);
        nextprim = primbuff[cdb];

        poll_and_logic();
        render_all();

        DrawSync(0);
        VSync(0);
        PutDispEnv(&disp[cdb]);
        PutDrawEnv(&draw[cdb]);
        DrawOTag(ot[cdb] + OTSIZE - 1);
    }
    return 0;
}
