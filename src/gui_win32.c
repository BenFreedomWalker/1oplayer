#include "player.h"

#include <windows.h>
#include <commdlg.h>

#define ID_OPEN  1001
#define ID_PLAY  1002
#define ID_PAUSE 1003
#define ID_STOP  1004

static HWND status_text;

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
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_OPEN: open_file(window); break;
        case ID_PLAY: player_play(); break;
        case ID_PAUSE: player_pause(); break;
        case ID_STOP: player_stop(); break;
        }
        return 0;
    case WM_DESTROY:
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
    (void)previous;
    (void)command_line;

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
                          430, 125, NULL, NULL, instance, NULL);
    if (!window)
        return 1;

    ShowWindow(window, show);
    while (GetMessage(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return (int)message.wParam;
}
