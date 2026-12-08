#include "player.h"

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <string.h>

#define ID_OPEN    1001
#define ID_PLAY    1002
#define ID_PAUSE   1003
#define ID_STOP    1004
#define ID_SEEK    1005
#define ID_FOLDER  1006
#define ID_SHUFFLE 1007
#define ID_REPEAT  1008
#define TIMER_REFRESH 1
#define LABEL_CHARS 48

static HWND status_text;
static HWND seek_bar;
static HWND shuffle_button;
static HWND repeat_button;
static int dragging_seek;
static char last_track[MAX_PATH];
static unsigned int marquee_tick;
static unsigned int marquee_offset;

static void update_track_label(void)
{
    const char *name = player_get_track_name();
    char display[LABEL_CHARS + 2];
    size_t length;
    size_t i;

    if (!name)
        name = "No file loaded";
    if (strcmp(last_track, name) != 0) {
        strncpy(last_track, name, sizeof(last_track) - 1);
        last_track[sizeof(last_track) - 1] = '\0';
        marquee_offset = 0;
        marquee_tick = 0;
    }

    length = strlen(name);
    if (length <= LABEL_CHARS) {
        SetWindowTextA(status_text, name);
        return;
    }

    ++marquee_tick;
    if (marquee_tick >= 2) {
        marquee_tick = 0;
        marquee_offset = (marquee_offset + 1) % (unsigned int)(length + 4);
    }
    for (i = 0; i < LABEL_CHARS; ++i) {
        unsigned int at = (marquee_offset + (unsigned int)i) %
                          (unsigned int)(length + 4);
        display[i] = at < length ? name[at] : ' ';
    }
    display[LABEL_CHARS] = '\0';
    SetWindowTextA(status_text, display);
}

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

static void update_mode_buttons(void)
{
    char label[32];
    SetWindowTextA(shuffle_button,
                   player_get_shuffle() ? "Shuffle: On" : "Shuffle: Off");
    switch (player_get_repeat_mode()) {
    case PLAYER_REPEAT_ALL: strcpy(label, "Repeat: Folder"); break;
    case PLAYER_REPEAT_ONE: strcpy(label, "Repeat: Song"); break;
    default: strcpy(label, "Repeat: Off"); break;
    }
    SetWindowTextA(repeat_button, label);
}

static void open_file(HWND window)
{
    OPENFILENAMEA ofn;
    char filename[MAX_PATH];

    ZeroMemory(&ofn, sizeof(ofn));
    ZeroMemory(filename, sizeof(filename));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window;
    ofn.lpstrFilter = "Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameA(&ofn)) {
        if (player_open(filename) == 0)
            update_track_label();
        else
            SetWindowTextA(status_text, "Unable to open Opus file");
        update_progress();
    }
}

static void open_folder(HWND window)
{
    BROWSEINFOA browse;
    LPITEMIDLIST item;
    char directory[MAX_PATH];

    ZeroMemory(&browse, sizeof(browse));
    browse.hwndOwner = window;
    browse.lpszTitle = "Select a folder containing Ogg Opus files";
    browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    item = SHBrowseForFolderA(&browse);
    if (!item)
        return;

    if (SHGetPathFromIDListA(item, directory)) {
        if (player_open_folder(directory) == 0) {
            update_track_label();
            player_play();
        } else {
            SetWindowTextA(status_text, "No playable Opus files in folder");
        }
        update_progress();
    }
    CoTaskMemFree(item);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message,
                                    WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_CREATE:
        CreateWindowA("BUTTON", "Open", WS_CHILD | WS_VISIBLE,
                      10, 10, 65, 28, window, (HMENU)ID_OPEN, NULL, NULL);
        CreateWindowA("BUTTON", "Folder", WS_CHILD | WS_VISIBLE,
                      80, 10, 65, 28, window, (HMENU)ID_FOLDER, NULL, NULL);
        CreateWindowA("BUTTON", "Play", WS_CHILD | WS_VISIBLE,
                      150, 10, 65, 28, window, (HMENU)ID_PLAY, NULL, NULL);
        CreateWindowA("BUTTON", "Pause", WS_CHILD | WS_VISIBLE,
                      220, 10, 65, 28, window, (HMENU)ID_PAUSE, NULL, NULL);
        CreateWindowA("BUTTON", "Stop", WS_CHILD | WS_VISIBLE,
                      290, 10, 65, 28, window, (HMENU)ID_STOP, NULL, NULL);
        shuffle_button = CreateWindowA("BUTTON", "Shuffle: Off",
                      WS_CHILD | WS_VISIBLE, 10, 45, 115, 28,
                      window, (HMENU)ID_SHUFFLE, NULL, NULL);
        repeat_button = CreateWindowA("BUTTON", "Repeat: Off",
                      WS_CHILD | WS_VISIBLE, 135, 45, 130, 28,
                      window, (HMENU)ID_REPEAT, NULL, NULL);
        status_text = CreateWindowA("STATIC", "No file loaded",
                      WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 82, 440, 22,
                      window, NULL, NULL, NULL);
        seek_bar = CreateWindowExA(0, TRACKBAR_CLASSA, "",
                      WS_CHILD | WS_VISIBLE | TBS_NOTICKS,
                      10, 108, 440, 32, window, (HMENU)ID_SEEK,
                      ((LPCREATESTRUCT)lparam)->hInstance, NULL);
        SendMessage(seek_bar, TBM_SETRANGE, TRUE, MAKELONG(0, 1000));
        SendMessage(seek_bar, TBM_SETPOS, TRUE, 0);
        SetTimer(window, TIMER_REFRESH, 200, NULL);
        return 0;
    case WM_TIMER:
        update_progress();
        update_track_label();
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
        case ID_FOLDER: open_folder(window); break;
        case ID_PLAY: player_play(); break;
        case ID_PAUSE: player_pause(); break;
        case ID_STOP: player_stop(); update_progress(); break;
        case ID_SHUFFLE:
            player_set_shuffle(!player_get_shuffle());
            update_mode_buttons();
            break;
        case ID_REPEAT:
            player_set_repeat_mode((player_repeat_mode)
                ((player_get_repeat_mode() + 1) % 3));
            update_mode_buttons();
            break;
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
    WNDCLASSA wc;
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

    if (!RegisterClassA(&wc))
        return 1;

    window = CreateWindowA("1oplayerWindow", "1oplayer",
                           WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                           480, 190, NULL, NULL, instance, NULL);
    if (!window)
        return 1;

    ShowWindow(window, show);
    update_mode_buttons();
    while (GetMessage(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return (int)message.wParam;
}
