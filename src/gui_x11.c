#include "player.h"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#define WINDOW_WIDTH 420
#define WINDOW_HEIGHT 150
#define BAR_LEFT 16
#define BAR_RIGHT (WINDOW_WIDTH - 16)
#define BAR_Y 112

static int dragging;
static int drag_x;
static int running = 1;

static int bar_value_from_x(int x, double duration)
{
    int left = BAR_LEFT;
    int right = BAR_RIGHT;
    if (x < left) x = left;
    if (x > right) x = right;
    if (duration <= 0.0) return 0;
    return (int)((double)(x - left) * 1000.0 / (right - left));
}

static void draw_interface(Display *display, Window window, GC gc,
                           const char *filename)
{
    char position_text[80];
    double duration = player_get_duration();
    double position = player_get_position();
    int progress = 0;
    int fill;

    XClearWindow(display, window);
    XDrawString(display, window, gc, 16, 28,
                "1oplayer - Ogg Opus", 20);
    XDrawString(display, window, gc, 16, 54,
                "Space: play/pause   S: stop   Q: quit", 39);
    XDrawString(display, window, gc, 16, 78,
                filename ? filename : "Open files from the command line",
                (int)strlen(filename ? filename : "Open files from the command line"));

    if (dragging && duration > 0.0) {
        progress = bar_value_from_x(drag_x, duration);
    } else if (duration > 0.0) {
        progress = (int)(position * 1000.0 / duration);
        if (progress < 0) progress = 0;
        if (progress > 1000) progress = 1000;
    }
    fill = BAR_LEFT + (BAR_RIGHT - BAR_LEFT) * progress / 1000;
    XDrawRectangle(display, window, gc, BAR_LEFT, BAR_Y - 5,
                   BAR_RIGHT - BAR_LEFT, 10);
    if (fill > BAR_LEFT)
        XFillRectangle(display, window, gc, BAR_LEFT + 1, BAR_Y - 4,
                       (unsigned int)(fill - BAR_LEFT), 8);

    if (duration > 0.0)
        snprintf(position_text, sizeof(position_text), "%.1f / %.1f sec",
                 dragging ? duration * progress / 1000.0 : position,
                 duration);
    else
        strcpy(position_text, "0.0 / 0.0 sec");
    XDrawString(display, window, gc, BAR_LEFT, 140,
                position_text, (int)strlen(position_text));
}

int main(int argc, char **argv)
{
    Display *display;
    Window window;
    GC gc;
    XEvent event;
    const char *filename = argc > 1 ? argv[1] : NULL;
    int screen;

    display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "1oplayer: cannot open X display\n");
        return 1;
    }

    screen = DefaultScreen(display);
    window = XCreateSimpleWindow(display, RootWindow(display, screen),
                                 100, 100, WINDOW_WIDTH, WINDOW_HEIGHT, 1,
                                 BlackPixel(display, screen),
                                 WhitePixel(display, screen));
    XStoreName(display, window, "1oplayer");
    XSelectInput(display, window, ExposureMask | KeyPressMask |
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                 StructureNotifyMask);
    XMapWindow(display, window);
    gc = XCreateGC(display, window, 0, NULL);

    if (filename && player_open(filename) == 0)
        player_play();

    while (running) {
        fd_set readfds;
        struct timeval timeout;
        int xfd = ConnectionNumber(display);
        int ready;

        FD_ZERO(&readfds);
        FD_SET(xfd, &readfds);
        timeout.tv_sec = 0;
        timeout.tv_usec = 100000;
        ready = select(xfd + 1, &readfds, NULL, NULL, &timeout);

        if (ready > 0 && FD_ISSET(xfd, &readfds)) {
            while (XPending(display)) {
                XNextEvent(display, &event);
                if (event.type == Expose) {
                    draw_interface(display, window, gc, filename);
                } else if (event.type == ButtonPress &&
                           event.xbutton.y >= BAR_Y - 12 &&
                           event.xbutton.y <= BAR_Y + 12) {
                    dragging = 1;
                    drag_x = event.xbutton.x;
                    draw_interface(display, window, gc, filename);
                } else if (event.type == MotionNotify && dragging) {
                    drag_x = event.xmotion.x;
                    draw_interface(display, window, gc, filename);
                } else if (event.type == ButtonRelease && dragging) {
                    double duration = player_get_duration();
                    int value = bar_value_from_x(event.xbutton.x, duration);
                    dragging = 0;
                    if (duration > 0.0)
                        player_seek(duration * value / 1000.0);
                    draw_interface(display, window, gc, filename);
                } else if (event.type == KeyPress) {
                    KeySym key = XLookupKeysym(&event.xkey, 0);
                    if (key == XK_q || key == XK_Escape)
                        running = 0;
                    else if (key == XK_space) {
                        if (player_get_state() == PLAYER_PLAYING)
                            player_pause();
                        else
                            player_play();
                    } else if (key == XK_s) {
                        player_stop();
                    }
                }
            }
        } else {
            draw_interface(display, window, gc, filename);
        }
    }

    player_close();
    XFreeGC(display, gc);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return 0;
}
