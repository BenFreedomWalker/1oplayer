#include "player.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

#define WINDOW_WIDTH 480
#define WINDOW_HEIGHT 170
#define BAR_LEFT 16
#define BAR_RIGHT (WINDOW_WIDTH - 16)
#define BAR_Y 132
#define NAME_LEFT 16
#define NAME_RIGHT (WINDOW_WIDTH - 16)
#define NAME_Y 88

static int dragging;
static int drag_x;
static int running = 1;
static int marquee_offset;
static XFontStruct *font_info;

static int bar_value_from_x(int x, double duration)
{
    if (x < BAR_LEFT) x = BAR_LEFT;
    if (x > BAR_RIGHT) x = BAR_RIGHT;
    if (duration <= 0.0) return 0;
    return (int)((double)(x - BAR_LEFT) * 1000.0 /
                 (BAR_RIGHT - BAR_LEFT));
}

static void draw_interface(Display *display, Window window, GC gc)
{
    char position_text[80];
    char mode_text[100];
    const char *name = player_get_track_name();
    double duration = player_get_duration();
    double position = player_get_position();
    int progress = 0;
    int fill;
    int name_width;
    int clip_width = NAME_RIGHT - NAME_LEFT;
    XRectangle clip;

    if (!name)
        name = "No file loaded";

    XClearWindow(display, window);
    XDrawString(display, window, gc, 16, 28,
                "1oplayer - Ogg Opus", 20);
    snprintf(mode_text, sizeof(mode_text), "Space: play/pause   S: stop   H: shuffle %s   R: repeat %s",
             player_get_shuffle() ? "on" : "off",
             player_get_repeat_mode() == PLAYER_REPEAT_ALL ? "folder" :
             player_get_repeat_mode() == PLAYER_REPEAT_ONE ? "song" : "off");
    XDrawString(display, window, gc, 16, 54,
                mode_text, (int)strlen(mode_text));

    name_width = font_info
        ? XTextWidth(font_info, name, (int)strlen(name))
        : (int)strlen(name) * 8;
    clip.x = (short)NAME_LEFT;
    clip.y = (short)(NAME_Y - 18);
    clip.width = (unsigned short)clip_width;
    clip.height = 24;
    XSetClipRectangles(display, gc, 0, 0, &clip, 1, Unsorted);
    if (name_width > clip_width) {
        XDrawString(display, window, gc, NAME_LEFT - marquee_offset,
                    NAME_Y, name, (int)strlen(name));
        XDrawString(display, window, gc, NAME_LEFT - marquee_offset +
                    name_width + 48, NAME_Y, name, (int)strlen(name));
        marquee_offset += 2;
        if (marquee_offset > name_width + 48)
            marquee_offset = 0;
    } else {
        marquee_offset = 0;
        XDrawString(display, window, gc, NAME_LEFT, NAME_Y,
                    name, (int)strlen(name));
    }
    XSetClipMask(display, gc, None);

    if (dragging && duration > 0.0)
        progress = bar_value_from_x(drag_x, duration);
    else if (duration > 0.0) {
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
    XDrawString(display, window, gc, BAR_LEFT, 158,
                position_text, (int)strlen(position_text));
}

int main(int argc, char **argv)
{
    Display *display;
    Window window;
    GC gc;
    XEvent event;
    const char *path = argc > 1 ? argv[1] : NULL;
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
    font_info = XQueryFont(display, XGContextFromGC(gc));

    if (path) {
        struct stat info;
        if (stat(path, &info) == 0 && S_ISDIR(info.st_mode)) {
            if (player_open_folder(path) == 0)
                player_play();
        } else if (player_open(path) == 0) {
            player_play();
        }
    }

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
                    draw_interface(display, window, gc);
                } else if (event.type == ButtonPress &&
                           event.xbutton.y >= BAR_Y - 12 &&
                           event.xbutton.y <= BAR_Y + 12) {
                    dragging = 1;
                    drag_x = event.xbutton.x;
                    draw_interface(display, window, gc);
                } else if (event.type == MotionNotify && dragging) {
                    drag_x = event.xmotion.x;
                    draw_interface(display, window, gc);
                } else if (event.type == ButtonRelease && dragging) {
                    double duration = player_get_duration();
                    int value = bar_value_from_x(event.xbutton.x, duration);
                    dragging = 0;
                    if (duration > 0.0)
                        player_seek(duration * value / 1000.0);
                    draw_interface(display, window, gc);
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
                    } else if (key == XK_h) {
                        player_set_shuffle(!player_get_shuffle());
                    } else if (key == XK_r) {
                        player_set_repeat_mode((player_repeat_mode)
                            ((player_get_repeat_mode() + 1) % 3));
                    }
                }
            }
        }
        draw_interface(display, window, gc);
    }

    player_close();
    if (font_info)
        XFreeFontInfo(NULL, font_info, 1);
    XFreeGC(display, gc);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return 0;
}
