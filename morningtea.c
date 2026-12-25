/*
 * Keep the system from starting the screen saver or locking by
 * pressing a fake function key at a fixed interval. 
 * 
 * Currently supports macOS, linux X11 only, and Windows.
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEFAULT_INTERVAL_SEC 500UL

/* Silent by default (so scheduled runs produce no output); -v enables all messages. */
static int verbose;
#define errf(...) do { if (verbose) fprintf(stderr, __VA_ARGS__); } while (0)

/* ---------------------------------------------------------------- helpers */

#ifdef _WIN32
#include <windows.h>

static void sleep_ms(unsigned ms)
{
    Sleep(ms);
}

static void sleep_sec(unsigned long sec)
{
    while (sec--)
        Sleep(1000);
}
#else
#include <unistd.h>

static void sleep_ms(unsigned ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
        ;
}

static void sleep_sec(unsigned long sec)
{
    struct timespec ts = { (time_t)sec, 0 };
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
        ;
}
#endif

/* ---------------------------------------------------------------- backends
 *
 * Each backend provides:
 *   backend_init()  - check the environment, return 0 on success
 *   send_key()      - press and release the keep-alive key, return 0 on success
 *   send_move()     - move the cursor 1px and back, return 0 on success
 */

#if defined(__APPLE__)

#include <ApplicationServices/ApplicationServices.h>

#define KEY_F19 0x50

static int backend_init(void)
{
    if (!AXIsProcessTrusted()) {
        errf("jiggle: Accessibility permission is required to post input events.\n"
             "Enable your terminal app under System Settings > Privacy & Security >\n"
             "Accessibility, then run jiggle again.\n");
        return -1;
    }
    return 0;
}

static int send_key(void)
{
    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    CGEventRef down = CGEventCreateKeyboardEvent(src, KEY_F19, true);
    CGEventRef up = CGEventCreateKeyboardEvent(src, KEY_F19, false);
    int rc = -1;

    if (down && up) {
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
        rc = 0;
    }
    if (down)
        CFRelease(down);
    if (up)
        CFRelease(up);
    if (src)
        CFRelease(src);
    return rc;
}

static void post_move(CGPoint p)
{
    CGEventRef e = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved, p, kCGMouseButtonLeft);
    if (e) {
        CGEventPost(kCGHIDEventTap, e);
        CFRelease(e);
    }
}

static int send_move(void)
{
    CGEventRef cur = CGEventCreate(NULL);
    if (!cur)
        return -1;
    CGPoint orig = CGEventGetLocation(cur);
    CFRelease(cur);

    /* Move away from the right edge of the current display, else the move is clamped. */
    CGDirectDisplayID id;
    uint32_t n = 0;
    if (CGGetDisplaysWithPoint(orig, 1, &id, &n) != kCGErrorSuccess || n == 0)
        id = CGMainDisplayID();
    CGRect b = CGDisplayBounds(id);
    double dx = (orig.x + 1 >= b.origin.x + b.size.width) ? -1 : 1;

    CGPoint moved = CGPointMake(orig.x + dx, orig.y);
    post_move(moved);
    sleep_ms(20);
    post_move(orig);
    return 0;
}

#elif defined(__linux__)

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

static Display *dpy;
static KeyCode keycode;

static int backend_init(void)
{
    const char *session = getenv("XDG_SESSION_TYPE");
    if (getenv("WAYLAND_DISPLAY") || (session && strcmp(session, "wayland") == 0)) {
        errf("jiggle: Wayland is not supported (X11 only). Fake input through XWayland\n"
             "does not reset the compositor's idle timer.\n");
        return -1;
    }
    if (!getenv("DISPLAY")) {
        errf("jiggle: DISPLAY is not set; is an X11 session running?\n");
        return -1;
    }
    dpy = XOpenDisplay(NULL);
    if (!dpy) {
        errf("jiggle: cannot open X display '%s'\n", getenv("DISPLAY"));
        return -1;
    }
    int ev, err, major, minor;
    if (!XTestQueryExtension(dpy, &ev, &err, &major, &minor)) {
        errf("jiggle: the X server does not provide the XTEST extension\n");
        return -1;
    }
    keycode = XKeysymToKeycode(dpy, XK_F24);
    if (keycode == 0) {
        errf("jiggle: the keyboard map has no F24 key; use -m to move the cursor instead\n");
        return -1;
    }
    return 0;
}

static int send_key(void)
{
    if (!XTestFakeKeyEvent(dpy, keycode, True, CurrentTime) ||
        !XTestFakeKeyEvent(dpy, keycode, False, CurrentTime))
        return -1;
    XFlush(dpy);
    return 0;
}

static int send_move(void)
{
    Window root, child;
    int rx, ry, wx, wy;
    unsigned mask;
    int screen = DefaultScreen(dpy);

    if (!XQueryPointer(dpy, RootWindow(dpy, screen), &root, &child, &rx, &ry, &wx, &wy, &mask))
        return -1;
    int dx = (rx + 1 >= DisplayWidth(dpy, screen)) ? -1 : 1;

    XTestFakeRelativeMotionEvent(dpy, dx, 0, CurrentTime);
    XFlush(dpy);
    sleep_ms(20);
    XTestFakeRelativeMotionEvent(dpy, -dx, 0, CurrentTime);
    XFlush(dpy);
    return 0;
}

#elif defined(_WIN32)

static int backend_init(void)
{
    return 0;
}

static int send_key(void)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_F24;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = VK_F24;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    return SendInput(2, in, sizeof(INPUT)) == 2 ? 0 : -1;
}

static int send_rel_move(LONG dx)
{
    INPUT in;
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    return SendInput(1, &in, sizeof in) == 1 ? 0 : -1;
}

static int send_move(void)
{
    POINT orig;
    if (!GetCursorPos(&orig))
        return -1;
    LONG dx = (orig.x + 1 >= GetSystemMetrics(SM_XVIRTUALSCREEN) +
                                 GetSystemMetrics(SM_CXVIRTUALSCREEN)) ? -1 : 1;

    int rc = send_rel_move(dx);
    sleep_ms(20);
    rc |= send_rel_move(-dx);
    /* Relative moves go through pointer acceleration; put the cursor back exactly. */
    SetCursorPos(orig.x, orig.y);
    return rc ? -1 : 0;
}

#else
#error "unsupported platform: jiggle supports macOS, Linux (X11) and Windows"
#endif

/* -------------------------------------------------------------------- CLI */

static void usage(FILE *out)
{
    fprintf(out,
            "usage: jiggle [-t INTERVAL] [-m] [-n COUNT] [-v] [-h]\n"
            "  -t INTERVAL  time between actions: <int><unit>, unit is s, m or h\n"
            "               (5s, 10m, 1h); a bare integer means seconds; default %lus\n"
            "  -m           move the cursor 1px and back instead of pressing a key\n"
            "  -n COUNT     stop after COUNT actions (default: run until interrupted)\n"
            "  -v           verbose: print each action and any error (default: print nothing)\n"
            "  -h           show this help\n",
            DEFAULT_INTERVAL_SEC);
}

/* Parse "<digits>[s|m|h]" into seconds. Returns 0 on success. */
static int parse_interval(const char *s, unsigned long *out)
{
    char *end;
    unsigned long mult = 1;

    if (*s < '0' || *s > '9')
        return -1;
    errno = 0;
    unsigned long v = strtoul(s, &end, 10);
    if (errno == ERANGE)
        return -1;
    switch (*end) {
    case '\0':
        break;
    case 's':
        end++;
        break;
    case 'm':
        mult = 60;
        end++;
        break;
    case 'h':
        mult = 3600;
        end++;
        break;
    default:
        return -1;
    }
    if (*end != '\0' || v == 0 || v > ULONG_MAX / mult)
        return -1;
    *out = v * mult;
    return 0;
}

static int parse_count(const char *s, unsigned long *out)
{
    char *end;

    if (*s < '0' || *s > '9')
        return -1;
    errno = 0;
    unsigned long v = strtoul(s, &end, 10);
    if (errno == ERANGE || *end != '\0' || v == 0)
        return -1;
    *out = v;
    return 0;
}

/* Value of option argv[*i]: either attached ("-t5s") or the next argument. */
static const char *option_value(int argc, char **argv, int *i)
{
    if (argv[*i][2] != '\0')
        return argv[*i] + 2;
    if (*i + 1 < argc)
        return argv[++*i];
    return NULL;
}

int main(int argc, char **argv)
{
    unsigned long interval = DEFAULT_INTERVAL_SEC;
    unsigned long count = 0; /* 0 = forever */
    int use_move = 0;

    /* Find -v first so that argument errors are reported regardless of option order. */
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "-v") == 0)
            verbose = 1;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *val;

        if (a[0] != '-' || a[1] == '\0') {
            errf("jiggle: unexpected argument '%s'\n", a);
            if (verbose)
                usage(stderr);
            return 2;
        }
        switch (a[1]) {
        case 't':
            val = option_value(argc, argv, &i);
            if (!val || parse_interval(val, &interval) != 0) {
                errf("jiggle: invalid interval '%s' (expected e.g. 5s, 10m, 1h)\n",
                     val ? val : "");
                return 2;
            }
            break;
        case 'n':
            val = option_value(argc, argv, &i);
            if (!val || parse_count(val, &count) != 0) {
                errf("jiggle: invalid count '%s' (expected a positive integer)\n",
                     val ? val : "");
                return 2;
            }
            break;
        case 'm':
            if (a[2] != '\0')
                goto bad_option;
            use_move = 1;
            break;
        case 'v':
            if (a[2] != '\0')
                goto bad_option;
            break; /* already handled above */
        case 'h':
            usage(stdout);
            return 0;
        default:
        bad_option:
            errf("jiggle: unknown option '%s'\n", a);
            if (verbose)
                usage(stderr);
            return 2;
        }
    }

    if (backend_init() != 0)
        return 1;

    for (unsigned long done = 0; count == 0 || done < count;) {
        if ((use_move ? send_move() : send_key()) != 0) {
            errf("jiggle: failed to send %s event\n", use_move ? "mouse" : "key");
            return 1;
        }
        done++;

        if (verbose) {
            char buf[32];
            time_t now = time(NULL);
            strftime(buf, sizeof buf, "%I:%M:%S %p", localtime(&now));
            printf("Activity at %s (%s)\n", buf, use_move ? "move" : "key");
            fflush(stdout);
        }
        if (count != 0 && done >= count)
            break;
        sleep_sec(interval);
    }
    return 0;
}
