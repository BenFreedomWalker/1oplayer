#include "player.h"

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

#define WIN95_ID_OPEN       1001
#define WIN95_ID_OPEN_FOLDER 1009
#define WIN95_ID_PREVIOUS   1002
#define WIN95_ID_PLAY       1003
#define WIN95_ID_STOP       1004
#define WIN95_ID_NEXT       1005
#define WIN95_ID_MUTE       1006
#define WIN95_ID_VOL_DOWN   1007
#define WIN95_ID_VOL_UP     1008
#define WIN95_TIMER_REFRESH 1

static HWND win95_track_label;
static HWND win95_status_label;
static HWND win95_play_button;
static HWND win95_mute_button;
static HWND win95_volume_label;

static void win95_update_controls(void)
{
    char text[96];
    const char *name = player_get_track_name();
    double position = player_get_position();
    double duration = player_get_duration();

    if (win95_track_label)
        SetWindowTextA(win95_track_label, name ? name : "No file loaded");

    if (win95_status_label) {
        sprintf(text, "%.1f / %.1f seconds", position, duration);
        SetWindowTextA(win95_status_label, text);
    }

    if (win95_play_button)
        SetWindowTextA(win95_play_button,
                       player_get_state() == PLAYER_PLAYING ? "Pause" : "Play");

    if (win95_mute_button)
        SetWindowTextA(win95_mute_button,
                       player_get_muted() ? "Unmute" : "Mute");

    if (win95_volume_label) {
        sprintf(text, "Volume: %d%%", player_get_volume());
        SetWindowTextA(win95_volume_label, text);
    }
}

static void win95_open_file(HWND owner)
{
    OPENFILENAMEA dialog;
    char filename[MAX_PATH];

    memset(&dialog, 0, sizeof(dialog));
    filename[0] = '\0';
    dialog.lStructSize = OPENFILENAME_SIZE_VERSION_400;
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = "Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = filename;
    dialog.nMaxFile = sizeof(filename);
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameA(&dialog)) {
        if (player_open(filename) == 0)
            player_play();
        else
            MessageBoxA(owner, "Unable to open this Opus file.",
                        "1oplayer", MB_OK | MB_ICONEXCLAMATION);
        win95_update_controls();
    }
}

static void win95_open_folder(HWND owner)
{
    BROWSEINFOA dialog;
    LPITEMIDLIST folder;
    char directory[MAX_PATH];

    memset(&dialog, 0, sizeof(dialog));
    dialog.hwndOwner = owner;
    dialog.lpszTitle = "Select a folder containing Opus files";
    dialog.ulFlags = BIF_RETURNONLYFSDIRS;

    folder = SHBrowseForFolderA(&dialog);
    if (!folder)
        return;

    directory[0] = '\0';
    if (SHGetPathFromIDListA(folder, directory) &&
        player_open_folder(directory) == 0) {
        player_play();
    } else {
        MessageBoxA(owner, "No playable Opus files were found in this folder.",
                    "1oplayer", MB_OK | MB_ICONEXCLAMATION);
    }

    CoTaskMemFree(folder);
    win95_update_controls();
}
static void win95_create_control(HWND parent, const char *kind,
                                 const char *label, DWORD style,
                                 int x, int y, int width, int height,
                                 int identifier)
{
    CreateWindowA(kind, label, WS_CHILD | WS_VISIBLE | style,
                  x, y, width, height, parent,
                  (HMENU)(UINT)identifier,
                  (HINSTANCE)GetWindowLong(parent, GWL_HINSTANCE), NULL);
}

static LRESULT CALLBACK win95_window_proc(HWND window, UINT message,
                                          WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_CREATE:
        win95_create_control(window, "BUTTON", "Open File...",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              10, 10, 78, 24, WIN95_ID_OPEN);
        win95_create_control(window, "BUTTON", "Open Folder...",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              94, 10, 92, 24, WIN95_ID_OPEN_FOLDER);
        win95_track_label = CreateWindowA("STATIC", "No file loaded",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 43, 330, 22,
            window, NULL, (HINSTANCE)GetWindowLong(window, GWL_HINSTANCE), NULL);
        win95_status_label = CreateWindowA("STATIC", "0.0 / 0.0 seconds",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 68, 330, 20,
            window, NULL, (HINSTANCE)GetWindowLong(window, GWL_HINSTANCE), NULL);

        win95_create_control(window, "BUTTON", "Previous",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              10, 101, 65, 26, WIN95_ID_PREVIOUS);
        win95_play_button = CreateWindowA("BUTTON", "Play",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            81, 101, 55, 26, window, (HMENU)WIN95_ID_PLAY,
            (HINSTANCE)GetWindowLong(window, GWL_HINSTANCE), NULL);
        win95_create_control(window, "BUTTON", "Stop",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              142, 101, 48, 26, WIN95_ID_STOP);
        win95_create_control(window, "BUTTON", "Next",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              196, 101, 48, 26, WIN95_ID_NEXT);
        win95_mute_button = CreateWindowA("BUTTON", "Mute",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            250, 101, 55, 26, window, (HMENU)WIN95_ID_MUTE,
            (HINSTANCE)GetWindowLong(window, GWL_HINSTANCE), NULL);
        win95_volume_label = CreateWindowA("STATIC", "Volume: 100%",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 137, 130, 20,
            window, NULL, (HINSTANCE)GetWindowLong(window, GWL_HINSTANCE), NULL);
        win95_create_control(window, "BUTTON", "-",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              150, 134, 32, 24, WIN95_ID_VOL_DOWN);
        win95_create_control(window, "BUTTON", "+",
                              BS_PUSHBUTTON | WS_TABSTOP,
                              188, 134, 32, 24, WIN95_ID_VOL_UP);
        SetTimer(window, WIN95_TIMER_REFRESH, 250, NULL);
        win95_update_controls();
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case WIN95_ID_OPEN:
            win95_open_file(window);
            break;
        case WIN95_ID_OPEN_FOLDER:
            win95_open_folder(window);
            break;
        case WIN95_ID_PREVIOUS:
            player_previous();
            break;
        case WIN95_ID_PLAY:
            if (player_get_state() == PLAYER_PLAYING)
                player_pause();
            else
                player_play();
            break;
        case WIN95_ID_STOP:
            player_stop();
            break;
        case WIN95_ID_NEXT:
            player_next();
            break;
        case WIN95_ID_MUTE:
            player_set_muted(!player_get_muted());
            break;
        case WIN95_ID_VOL_DOWN:
            player_set_volume(player_get_volume() - 5);
            break;
        case WIN95_ID_VOL_UP:
            player_set_volume(player_get_volume() + 5);
            break;
        default:
            return DefWindowProcA(window, message, wparam, lparam);
        }
        win95_update_controls();
        return 0;

    case WM_TIMER:
        if (wparam == WIN95_TIMER_REFRESH)
            win95_update_controls();
        return 0;

    case WM_DESTROY:
        KillTimer(window, WIN95_TIMER_REFRESH);
        player_close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous,
                   LPSTR command_line, int show_command)
{
    WNDCLASSA window_class;
    MSG message;
    HWND window;

    (void)previous;
    (void)command_line;

    memset(&window_class, 0, sizeof(window_class));
    window_class.lpfnWndProc = win95_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = "1oplayerWin95Window";
    window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    window_class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassA(&window_class))
        return 1;

    window = CreateWindowA("1oplayerWin95Window", "1oplayer",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 360, 205,
        NULL, NULL, instance, NULL);
    if (!window)
        return 1;

    ShowWindow(window, show_command);
    UpdateWindow(window);

    while (GetMessageA(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    return (int)message.wParam;
}
