#include "player.h"

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <string.h>

#define ID_OPEN 1001
#define ID_FOLDER 1002
#define ID_SHUFFLE 1003
#define ID_REPEAT 1004
#define ID_PREVIOUS 1005
#define ID_PLAY 1006
#define ID_PAUSE 1007
#define ID_STOP 1008
#define ID_NEXT 1009
#define ID_SEEK 1010
#define TIMER_REFRESH 1
#define TIMER_HOLD 2
#define LABEL_CHARS 48

static HWND status_text, seek_bar, shuffle_button, repeat_button;
static HWND previous_button, next_button;
static int dragging_seek, held_direction, hold_ticks;
static char last_track[MAX_PATH];
static unsigned int marquee_tick, marquee_offset;
static WNDPROC previous_proc, next_proc;

static void update_track_label(void)
{
    const char *name = player_get_track_name();
    char display[LABEL_CHARS + 1];
    size_t length, i;
    if (!name) name = "No file loaded";
    if (strcmp(last_track, name) != 0) {
        strncpy(last_track, name, sizeof(last_track) - 1);
        last_track[sizeof(last_track) - 1] = '\0';
        marquee_offset = marquee_tick = 0;
    }
    length = strlen(name);
    if (length <= LABEL_CHARS) {
        SetWindowTextA(status_text, name);
        return;
    }
    if (++marquee_tick >= 2) {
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
    int value = 0;
    if (!dragging_seek && duration > 0.0) {
        value = (int)(player_get_position() * 1000.0 / duration);
        if (value < 0) value = 0;
        if (value > 1000) value = 1000;
        SendMessage(seek_bar, TBM_SETPOS, TRUE, value);
    }
}

static void update_modes(void)
{
    char label[32];
    SetWindowTextA(shuffle_button, player_get_shuffle() ? "Shuffle: On" : "Shuffle: Off");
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
    char filename[MAX_PATH] = "";
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window;
    ofn.lpstrFilter = "Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        if (player_open(filename) == 0) update_track_label();
        else SetWindowTextA(status_text, "Unable to open Opus file");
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
    if (!item) return;
    if (SHGetPathFromIDListA(item, directory)) {
        if (player_open_folder(directory) == 0) {
            update_track_label();
            player_play();
        } else SetWindowTextA(status_text, "No playable Opus files in folder");
        update_progress();
    }
    CoTaskMemFree(item);
}

static void draw_triangle(HDC dc, int cx, int cy, int direction)
{
    POINT p[3];
    if (direction > 0) {
        p[0].x=cx-7; p[0].y=cy-12; p[1].x=cx+7; p[1].y=cy; p[2].x=cx-7; p[2].y=cy+12;
    } else {
        p[0].x=cx+7; p[0].y=cy-12; p[1].x=cx-7; p[1].y=cy; p[2].x=cx+7; p[2].y=cy+12;
    }
    Polygon(dc,p,3);
}

static void draw_button(const DRAWITEMSTRUCT *item)
{
    HDC dc = item->hDC;
    RECT r = item->rcItem;
    int cx=(r.left+r.right)/2, cy=(r.top+r.bottom)/2;
    HBRUSH bg=CreateSolidBrush((item->itemState & ODS_SELECTED) ? RGB(205,215,230) : RGB(238,240,244));
    HPEN pen=CreatePen(PS_SOLID,2,RGB(35,45,58));
    HGDIOBJ oldb=SelectObject(dc,bg), oldp=SelectObject(dc,pen);
    FillRect(dc,&r,bg);
    SelectObject(dc,GetStockObject(NULL_BRUSH));
    if (item->CtlID==ID_PLAY) draw_triangle(dc,cx,cy,1);
    else if (item->CtlID==ID_NEXT || item->CtlID==ID_PREVIOUS) {
        draw_triangle(dc,cx+(item->CtlID==ID_NEXT?-4:4),cy,item->CtlID==ID_NEXT?1:-1);
        MoveToEx(dc,cx+(item->CtlID==ID_NEXT?8:-8),cy-12,NULL);
        LineTo(dc,cx+(item->CtlID==ID_NEXT?8:-8),cy+12);
    } else if (item->CtlID==ID_PAUSE) {
        Rectangle(dc,cx-8,cy-11,cx-2,cy+11);
        Rectangle(dc,cx+3,cy-11,cx+9,cy+11);
    } else if (item->CtlID==ID_STOP) {
        Rectangle(dc,cx-10,cy-10,cx+10,cy+10);
    }
    SelectObject(dc,oldp); SelectObject(dc,oldb);
    DeleteObject(pen); DeleteObject(bg);
}

static LRESULT CALLBACK seek_button_proc(HWND button, UINT message, WPARAM wp, LPARAM lp)
{
    WNDPROC oldproc = button==previous_button ? previous_proc : next_proc;
    if (message==WM_LBUTTONDOWN) {
        held_direction = button==previous_button ? -1 : 1;
        hold_ticks = 0;
        SetCapture(button);
        SetTimer(GetParent(button),TIMER_HOLD,250,NULL);
        return 0;
    }
    if (message==WM_LBUTTONUP) {
        KillTimer(GetParent(button),TIMER_HOLD);
        if (hold_ticks==0) {
            if (button==previous_button) player_previous();
            else player_next();
        }
        held_direction=0;
        if (GetCapture()==button) ReleaseCapture();
        return 0;
    }
    if (message==WM_CAPTURECHANGED) {
        KillTimer(GetParent(button),TIMER_HOLD);
        held_direction=0;
    }
    return CallWindowProc(oldproc,button,message,wp,lp);
}

static HWND make_icon_button(HWND parent, HINSTANCE instance, int id, int x, int w)
{
    HWND b=CreateWindowA("BUTTON","",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,
                         x,154,w,42,parent,(HMENU)(INT_PTR)id,instance,NULL);
    if (id==ID_PREVIOUS) previous_proc=(WNDPROC)SetWindowLongPtr(b,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
    if (id==ID_NEXT) next_proc=(WNDPROC)SetWindowLongPtr(b,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
    return b;
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    switch(message) {
    case WM_CREATE: {
        HINSTANCE instance=((LPCREATESTRUCT)lp)->hInstance;
        CreateWindowA("BUTTON","Open",WS_CHILD|WS_VISIBLE,10,10,62,26,window,(HMENU)ID_OPEN,instance,NULL);
        CreateWindowA("BUTTON","Folder",WS_CHILD|WS_VISIBLE,78,10,62,26,window,(HMENU)ID_FOLDER,instance,NULL);
        shuffle_button=CreateWindowA("BUTTON","Shuffle: Off",WS_CHILD|WS_VISIBLE,150,10,112,26,window,(HMENU)ID_SHUFFLE,instance,NULL);
        repeat_button=CreateWindowA("BUTTON","Repeat: Off",WS_CHILD|WS_VISIBLE,270,10,120,26,window,(HMENU)ID_REPEAT,instance,NULL);
        status_text=CreateWindowA("STATIC","No file loaded",WS_CHILD|WS_VISIBLE|SS_CENTER,10,48,440,24,window,NULL,instance,NULL);
        seek_bar=CreateWindowExA(0,TRACKBAR_CLASSA,"",WS_CHILD|WS_VISIBLE|TBS_NOTICKS,14,82,432,34,window,(HMENU)ID_SEEK,instance,NULL);
        SendMessage(seek_bar,TBM_SETRANGE,TRUE,MAKELONG(0,1000));
        make_icon_button(window,instance,ID_PREVIOUS,120,48);
        make_icon_button(window,instance,ID_PLAY,176,48);
        make_icon_button(window,instance,ID_PAUSE,232,48);
        make_icon_button(window,instance,ID_STOP,288,48);
        make_icon_button(window,instance,ID_NEXT,344,48);
        SetTimer(window,TIMER_REFRESH,200,NULL);
        return 0;
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_TIMER:
        if (wp==TIMER_REFRESH) { update_progress(); update_track_label(); }
        else if (wp==TIMER_HOLD && held_direction) {
            ++hold_ticks;
            player_seek_relative((double)held_direction*3.0);
            update_progress();
        }
        return 0;
    case WM_HSCROLL:
        if ((HWND)lp==seek_bar) {
            if (LOWORD(wp)==TB_THUMBTRACK) dragging_seek=1;
            else if (LOWORD(wp)==TB_ENDTRACK) {
                double d=player_get_duration();
                int v=(int)SendMessage(seek_bar,TBM_GETPOS,0,0);
                dragging_seek=0;
                if (d>0.0) player_seek(d*v/1000.0);
                update_progress();
            }
        }
        return 0;
    case WM_COMMAND:
        switch(LOWORD(wp)) {
        case ID_OPEN: open_file(window); break;
        case ID_FOLDER: open_folder(window); break;
        case ID_SHUFFLE: player_set_shuffle(!player_get_shuffle()); update_modes(); break;
        case ID_REPEAT: player_set_repeat_mode((player_repeat_mode)((player_get_repeat_mode()+1)%3)); update_modes(); break;
        case ID_PLAY: player_play(); break;
        case ID_PAUSE: player_pause(); break;
        case ID_STOP: player_stop(); update_progress(); break;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(window,TIMER_REFRESH); KillTimer(window,TIMER_HOLD);
        player_close(); PostQuitMessage(0); return 0;
    }
    return DefWindowProc(window,message,wp,lp);
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command_line,int show)
{
    WNDCLASSA wc;
    HWND window;
    MSG msg;
    INITCOMMONCONTROLSEX controls;
    (void)previous; (void)command_line;
    controls.dwSize=sizeof(controls); controls.dwICC=ICC_BAR_CLASSES;
    InitCommonControlsEx(&controls);
    ZeroMemory(&wc,sizeof(wc));
    wc.lpfnWndProc=window_proc; wc.hInstance=instance; wc.lpszClassName="1oplayerWindow";
    wc.hCursor=LoadCursor(NULL,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    if (!RegisterClassA(&wc)) return 1;
    window=CreateWindowA("1oplayerWindow","1oplayer",WS_OVERLAPPEDWINDOW,
                         CW_USEDEFAULT,CW_USEDEFAULT,480,245,NULL,NULL,instance,NULL);
    if (!window) return 1;
    ShowWindow(window,show); update_modes();
    while(GetMessage(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return (int)msg.wParam;
}
