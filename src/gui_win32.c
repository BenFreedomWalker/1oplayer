#include "player.h"

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>

#define ID_OPEN  1001
#define ID_PLAY  1002
#define ID_PAUSE 1003
#define ID_STOP  1004
#define ID_SEEK  1005
#define TIMER_REFRESH 1

static HWND status_text;
static HWND seek_bar;
static int dragging_seek;

static void update_progress(void)
{
    double duration = player_get_duration();
    double position = player_get_position();
    int value = 0;

    if (!dragging_seek && duration > 0.0) {
        value = (int)(position * 1000.0 / duration);
        if (value < 0) value = 0;
        if (value > 1000) value = 1000;
        SendMessage(seek_bar, TBM_SETPOS, TRUE, value);
    }
}

static void open_file(HWND window)
{
    OPENFILENAME ofn;
    char filename[MAX_PATH];

    ZeroMemory(&ofn, sizeof(ofn));
    ZeroMemory(filename, sizeof(filename));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window;
    ofn.lpstrFilter = "Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileName(&ofn)) {
        if (player_open(filename) == 0)
            SetWindowText(status_text, filename);
        else
            SetWindowText(status_text, "Unable to open Opus file");
        update_progress();
    }
}

static LRESULT CALLBACK window_proc(HWND window, UINT message,
                                    WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_CREATE:
        CreateWindow("BUTTON", "Open", WS_CHILD | WS_VISIBLE,
                     10, 10, 70, 28, window, (HMENU)ID_OPEN, NULL, NULL);
        CreateWindow("BUTTON", "Play", WS_CHILD | WS_VISIBLE,
                     90, 10, 70, 28, window, (HMENU)ID_PLAY, NULL, NULL);
        CreateWindow("BUTTON", "Pause", WS_CHILD | WS_VISIBLE,
                     170, 10, 70, 28, window, (HMENU)ID_PAUSE, NULL, NULL);
        CreateWindow("BUTTON", "Stop", WS_CHILD | WS_VISIBLE,
                     250, 10, 70, 28, window, (HMENU)ID_STOP, NULL, NULL);
        status_text = CreateWindow("STATIC", "No file loaded",
                     WS_CHILD | WS_VISIBLE, 10, 50, 390, 24,
                     window, NULL, NULL, NULL);
        seek_bar = CreateWindowEx(0, TRACKBAR_CLASS, "",
                     WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS,
                     10, 78, 390, 32, window, (HMENU)ID_SEEK,
                     ((LPCREATESTRUCT)lparam)->hInstance, NULL);
        SendMessage(seek_bar, TBM_SETRANGE, TRUE, MAKELONG(0, 1000));
        SendMessage(seek_bar, TBM_SETPOS, TRUE, 0);
        SetTimer(window, TIMER_REFRESH, 200, NULL);
        return 0;
    case WM_TIMER:
        update_progress();
        return 0;
    case WM_HSCROLL:
        if ((HWND)lparam == seek_bar) {
            if (LOWORD(wparam) == TB_THUMBTRACK)
                dragging_seek = 1;
            else if (LOWORD(wparam) == TB_ENDTRACK) {
                double duration = player_get_duration();
                int value = (int)SendMessage(seek_bar, TBM_GETPOS, 0, 0);
                dragging_seek = 0;
                if (duration > 0.0)
                    player_seek(duration * value / 1000.0);
                update_progress();
            }
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_OPEN: open_file(window); break;
        case ID_PLAY: player_play(); break;
        case ID_PAUSE: player_pause(); break;
        case ID_STOP: player_stop(); update_progress(); break;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(window, TIMER_REFRESH);
        player_close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(window, message, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous,
                   LPSTR command_line, int show)
{
    WNDCLASS wc;
    HWND window;
    MSG message;
    INITCOMMONCONTROLSEX controls;
    (void)previous;
    (void)command_line;

    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_BAR_CLASSES;
    InitCommonControlsEx(&controls);

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.lpszClassName = "1oplayerWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClass(&wc))
        return 1;

    window = CreateWindow("1oplayerWindow", "1oplayer",
                          WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                          430, 155, NULL, NULL, instance, NULL);
    if (!window)
        return 1;

    ShowWindow(window, show);
    while (GetMessage(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return (int)message.wParam;
}
