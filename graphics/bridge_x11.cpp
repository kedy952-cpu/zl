// zgraphics penceresi: Linux ve Windows (WSL) için X11 + FreeType köprüsü
// install.sh derler: ~/.zl/graphics/bridge.so
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <algorithm>

struct Ev { int type; double x, y; int code; std::string text; };
static std::deque<Ev> evq;
static Display* dpy = nullptr;
static Window win = 0;
static GC gc;
static XImage* img = nullptr;
static std::vector<unsigned char> buf;
static Atom wmDelete, clipAtom, utf8Atom, propAtom;
static bool open_ = false;
static double sc = 1;
static Cursor curArrow = 0, curHand = 0, curText = 0;

static void push(int t, double x, double y, int c, const std::string& s = "") {
    if (evq.size() > 512) evq.pop_front();
    evq.push_back({t, x, y, c, s});
}

extern "C" double zg_scale() { return sc; }
extern "C" int zg_dark() { return 1; }

extern "C" int zg_open(int w, int h, const char* title) {
    if (!dpy) dpy = XOpenDisplay(nullptr);
    if (!dpy) { fprintf(stderr, "zgraphics: X11 ekranı bulunamadı (DISPLAY ayarlı mı? WSL'de WSLg gerekir)\n"); return 1; }
    if (const char* e = getenv("ZL_SCALE")) sc = atof(e);
    else if (const char* g = getenv("GDK_SCALE")) sc = atof(g);
    if (sc < 1) sc = 1;
    int s = DefaultScreen(dpy);
    int pw = (int)(w * sc), ph = (int)(h * sc);
    win = XCreateSimpleWindow(dpy, RootWindow(dpy, s), 0, 0, pw, ph, 0, BlackPixel(dpy, s), BlackPixel(dpy, s));
    XStoreName(dpy, win, title);
    Atom netName = XInternAtom(dpy, "_NET_WM_NAME", False);
    utf8Atom = XInternAtom(dpy, "UTF8_STRING", False);
    XChangeProperty(dpy, win, netName, utf8Atom, 8, PropModeReplace, (const unsigned char*)title, strlen(title));
    XSizeHints* hints = XAllocSizeHints();
    hints->flags = PMinSize | PMaxSize;
    hints->min_width = hints->max_width = pw;
    hints->min_height = hints->max_height = ph;
    XSetWMNormalHints(dpy, win, hints);
    XFree(hints);
    XSelectInput(dpy, win, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    wmDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wmDelete, 1);
    clipAtom = XInternAtom(dpy, "CLIPBOARD", False);
    propAtom = XInternAtom(dpy, "ZL_PASTE", False);
    gc = XCreateGC(dpy, win, 0, nullptr);
    curArrow = XCreateFontCursor(dpy, XC_left_ptr);
    curHand = XCreateFontCursor(dpy, XC_hand2);
    curText = XCreateFontCursor(dpy, XC_xterm);
    XMapRaised(dpy, win);
    XFlush(dpy);
    open_ = true;
    return 0;
}

static void key(XKeyEvent* k) {
    char txt[64] = {0};
    KeySym ks;
    int n = XLookupString(k, txt, sizeof(txt) - 1, &ks, nullptr);
    bool ctrl = k->state & ControlMask;
    if (ctrl) {
        if (ks == XK_q || ks == XK_w) { open_ = false; return; }
        if (ks == XK_v) { XConvertSelection(dpy, clipAtom, utf8Atom, propAtom, win, CurrentTime); return; }
        return;
    }
    int c = 0;
    switch (ks) {
        case XK_BackSpace: c = 1; break; case XK_Delete: c = 2; break;
        case XK_Left: c = 3; break; case XK_Right: c = 4; break;
        case XK_Home: c = 5; break; case XK_End: c = 6; break;
        case XK_Return: case XK_KP_Enter: c = 7; break; case XK_Tab: c = 8; break;
        case XK_Escape: c = 9; break; case XK_Up: c = 10; break; case XK_Down: c = 11; break;
    }
    if (c) { push(5, 0, 0, c); return; }
    // Türkçe ve diğer harfler için UTF-8
    if (ks >= 0x20 && ks <= 0x7e) { push(4, 0, 0, 0, std::string(1, (char)ks)); return; }
    unsigned cp = 0;
    if (ks >= 0x01000100 && ks <= 0x0110ffff) cp = ks - 0x01000000;
    else if (ks >= 0xa0 && ks <= 0xff) cp = ks;
    else {
        static const struct { unsigned ks, cp; } m[] = {
            {0x2a9, 0x130}, {0x2b9, 0x131}, {0x2ab, 0x11e}, {0x2bb, 0x11f}, {0x1aa, 0x15e}, {0x1ba, 0x15f}};
        for (auto& e : m) if (e.ks == ks) cp = e.cp;
    }
    if (!cp && n > 0 && (unsigned char)txt[0] >= 32) { push(4, 0, 0, 0, txt); return; }
    if (cp) {
        std::string s;
        if (cp < 0x80) s += (char)cp;
        else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 63)); }
        else { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 63)); s += (char)(0x80 | (cp & 63)); }
        push(4, 0, 0, 0, s);
    }
}

extern "C" int zg_running() {
    if (!dpy || !win) return 0;
    while (XPending(dpy)) {
        XEvent e;
        XNextEvent(dpy, &e);
        switch (e.type) {
            case ClientMessage:
                if ((Atom)e.xclient.data.l[0] == wmDelete) open_ = false;
                break;
            case MotionNotify: push(1, e.xmotion.x / sc, e.xmotion.y / sc, 0); break;
            case ButtonPress:
                if (e.xbutton.button == 1) { push(1, e.xbutton.x / sc, e.xbutton.y / sc, 0); push(2, e.xbutton.x / sc, e.xbutton.y / sc, 0); }
                else if (e.xbutton.button == 4) push(6, 0, 3, 0);
                else if (e.xbutton.button == 5) push(6, 0, -3, 0);
                break;
            case ButtonRelease:
                if (e.xbutton.button == 1) push(3, e.xbutton.x / sc, e.xbutton.y / sc, 0);
                break;
            case KeyPress: key(&e.xkey); break;
            case SelectionNotify:
                if (e.xselection.property != None) {
                    Atom type; int fmt; unsigned long n, rest; unsigned char* d = nullptr;
                    XGetWindowProperty(dpy, win, propAtom, 0, 1 << 20, True, AnyPropertyType, &type, &fmt, &n, &rest, &d);
                    if (d) { push(4, 0, 0, 0, std::string((char*)d, n)); XFree(d); }
                }
                break;
            case Expose:
                if (img) XPutImage(dpy, win, gc, img, 0, 0, 0, 0, img->width, img->height);
                break;
        }
    }
    return open_ ? 1 : 0;
}

extern "C" int zg_poll(int* type, double* x, double* y, int* code, char* text, int cap) {
    if (evq.empty()) return 0;
    Ev e = evq.front(); evq.pop_front();
    *type = e.type; *x = e.x; *y = e.y; *code = e.code;
    size_t n = std::min((size_t)cap - 1, e.text.size());
    memcpy(text, e.text.data(), n); text[n] = 0;
    return 1;
}

extern "C" int zg_present(void* p, int w, int h) {
    if (!dpy || !win) return 1;
    if (!img || img->width != w || img->height != h) {
        if (img) { img->data = nullptr; XDestroyImage(img); }
        buf.assign((size_t)w * h * 4, 0);
        Visual* v = DefaultVisual(dpy, DefaultScreen(dpy));
        img = XCreateImage(dpy, v, DefaultDepth(dpy, DefaultScreen(dpy)), ZPixmap, 0, (char*)buf.data(), w, h, 32, w * 4);
        if (!img) return 1;
    }
    const unsigned char* s = (const unsigned char*)p;
    unsigned char* d = buf.data();
    size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) { d[4 * i] = s[4 * i + 2]; d[4 * i + 1] = s[4 * i + 1]; d[4 * i + 2] = s[4 * i]; d[4 * i + 3] = 255; }
    XPutImage(dpy, win, gc, img, 0, 0, 0, 0, w, h);
    XFlush(dpy);
    zg_running();
    return 0;
}

extern "C" void zg_cursor(int c) {
    if (!dpy || !win) return;
    XDefineCursor(dpy, win, c == 2 ? curHand : c == 3 ? curText : curArrow);
}

extern "C" void zg_close() {
    if (dpy && win) { XDestroyWindow(dpy, win); XFlush(dpy); win = 0; }
    open_ = false;
}

// ---- yazı: FreeType ----
static std::string fontfile(bool bold) {
    std::string q = bold ? "sans:bold" : "sans";
    std::string cmd = "fc-match -f '%{file}' '" + q + "' 2>/dev/null";
    if (FILE* f = popen(cmd.c_str(), "r")) {
        char b[1024] = {0};
        size_t n = fread(b, 1, sizeof(b) - 1, f);
        pclose(f);
        if (n > 0) return std::string(b, n);
    }
    const char* reg[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                         "/usr/share/fonts/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                         "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf"};
    const char* bol[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
                         "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
                         "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "/usr/share/fonts/noto/NotoSans-Bold.ttf"};
    for (auto p : bold ? bol : reg) if (FILE* f = fopen(p, "rb")) { fclose(f); return p; }
    return "";
}

extern "C" int zg_text_mask(const char* t, double size, int bold, unsigned char** out, int* w, int* h, int* asc) {
    static FT_Library lib;
    static FT_Face face[2] = {nullptr, nullptr};
    static bool init = false;
    if (!init) {
        init = true;
        if (FT_Init_FreeType(&lib)) return 1;
        for (int i = 0; i < 2; i++) {
            std::string f = fontfile(i == 1);
            if (f.empty() || FT_New_Face(lib, f.c_str(), 0, &face[i])) face[i] = nullptr;
        }
        if (!face[1]) face[1] = face[0];
    }
    FT_Face f = face[bold ? 1 : 0];
    if (!f) return 1;
    FT_Set_Pixel_Sizes(f, 0, (unsigned)std::max(1.0, size * 0.92));
    std::vector<unsigned> cps;
    for (size_t i = 0, L = strlen(t); i < L;) {
        unsigned char c = t[i]; unsigned cp; int k;
        if (c < 0x80) { cp = c; k = 1; }
        else if ((c >> 5) == 6 && i + 1 < L) { cp = ((c & 31) << 6) | (t[i + 1] & 63); k = 2; }
        else if ((c >> 4) == 14 && i + 2 < L) { cp = ((c & 15) << 12) | ((t[i + 1] & 63) << 6) | (t[i + 2] & 63); k = 3; }
        else if ((c >> 3) == 30 && i + 3 < L) { cp = ((c & 7) << 18) | ((t[i + 1] & 63) << 12) | ((t[i + 2] & 63) << 6) | (t[i + 3] & 63); k = 4; }
        else { cp = '?'; k = 1; }
        if (cp != 0xFE0E && cp != 0xFE0F) cps.push_back(cp);
        i += k;
    }
    int A = f->size->metrics.ascender >> 6, D = -(f->size->metrics.descender >> 6);
    int W = 2;
    for (auto cp : cps) { if (!FT_Load_Char(f, cp, FT_LOAD_DEFAULT)) W += f->glyph->advance.x >> 6; }
    int H = A + D + 2;
    unsigned char* b = (unsigned char*)calloc((size_t)W * H, 1);
    int pen = 1;
    for (auto cp : cps) {
        if (FT_Load_Char(f, cp, FT_LOAD_RENDER)) continue;
        auto& g = f->glyph->bitmap;
        for (unsigned r = 0; r < g.rows; r++)
            for (unsigned c = 0; c < g.width; c++) {
                int X = pen + f->glyph->bitmap_left + c, Y = 1 + A - f->glyph->bitmap_top + r;
                if (X >= 0 && X < W && Y >= 0 && Y < H) b[Y * W + X] = std::max(b[Y * W + X], g.buffer[r * g.pitch + c]);
            }
        pen += f->glyph->advance.x >> 6;
    }
    *out = b; *w = W; *h = H; *asc = A + 1;
    return 0;
}
