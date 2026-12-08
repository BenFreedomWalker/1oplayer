#include "player.h"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    Display *display;
    Window window;
    GC gc;
    XEvent event;
    int running = 1;
    const char *filename = argc > 1 ? argv[1] : NULL;

    display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "1oplayer: cannot open X display\n");
        return 1;
    }

    window = XCreateSimpleWindow(display, DefaultRootWindow(display),
                                 100, 100, 420, 120, 1,
                                 BlackPixel(display, DefaultScreen(display)),
                                 WhitePixel(display, DefaultScreen(display)));
    XStoreName(display, window, "1oplayer");
    XSelectInput(display, window, ExposureMask | KeyPressMask | StructureNotifyMask);
    XMapWindow(display, window);
    gc = XCreateGC(display, window, 0, NULL);

    if (filename && player_open(filename) == 0)
        player_play();

    while (running) {
        XNextEvent(display, &event);
        if (event.type == Expose) {
            XDrawString(display, window, gc, 16, 28,
                        "1oplayer - Ogg Opus",
                        (int)strlen("1oplayer - Ogg Opus"));
            XDrawString(display, window, gc, 16, 58,
                        "Space: play/pause   S: stop   Q: quit",
                        (int)strlen("Space: play/pause   S: stop   Q: quit"));
            XDrawString(display, window, gc, 16, 88,
                        filename ? filename : "Open files from the command line",
                        (int)strlen(filename ? filename : "Open files from the command line"));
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

    player_close();
    XFreeGC(display, gc);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return 0;
}
