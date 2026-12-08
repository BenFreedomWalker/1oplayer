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
    const char *name=player_get_track_name();
    char display[LABEL_CHARS+1];
    size_t length,i;
    if(!name)name="No file loaded";
    if(strcmp(last_track,name)!=0) {
        strncpy(last_track,name,sizeof(last_track)-1);
        last_track[sizeof(last_track)-1]='\0';
        marquee_offset=marquee_tick=0;
    }
    length=strlen(name);
    if(length<=LABEL_CHARS) { SetWindowTextA(status_text,name); return; }
    if(++marquee_tick>=2) {
        marquee_tick=0;
        marquee_offset=(marquee_offset+1)%(unsigned int)(length+4);
    }
    for(i=0;i<LABEL_CHARS;++i) {
        unsigned int at=(marquee_offset+(unsigned int)i)%(unsigned int)(length+4);
        display[i]=at<length?name[at]:' ';
    }
    display[LABEL_CHARS]='\0';
    SetWindowTextA(status_text,display);
}

static void update_progress(void)
{
    double duration=player_get_duration();
    int value=0;
    if(!dragging_seek && duration>0.0) {
        value=(int)(player_get_position()*1000.0/duration);
        if(value<0)value=0;
        if(value>1000)value=1000;
        SendMessage(seek_bar,TBM_SETPOS,TRUE,value);
    }
}

static void update_modes(void)
{
    if(player_get_shuffle()) SetWindowTextW(shuffle_button,L"\x21C4\x25CF");
    else SetWindowTextW(shuffle_button,L"\x21C4");
    switch(player_get_repeat_mode()) {
    case PLAYER_REPEAT_ALL: SetWindowTextW(repeat_button,L"\x27F3"); break;
    case PLAYER_REPEAT_ONE: SetWindowTextW(repeat_button,L"\x21BB\x2081"); break;
    default: SetWindowTextW(repeat_button,L"\x21BB"); break;
    }
}

static void open_file(HWND window)
{
    OPENFILENAMEA ofn;
    char filename[MAX_PATH]="";
    ZeroMemory(&ofn,sizeof(ofn));
    ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=window;
    ofn.lpstrFilter="Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    ofn.lpstrFile=filename; ofn.nMaxFile=MAX_PATH;
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
    if(GetOpenFileNameA(&ofn)) {
        if(player_open(filename)==0)update_track_label();
        else SetWindowTextA(status_text,"Unable to open Opus file");
        update_progress();
    }
}

static void open_folder(HWND window)
{
    BROWSEINFOA browse;
    LPITEMIDLIST item;
    char directory[MAX_PATH];
    ZeroMemory(&browse,sizeof(browse));
    browse.hwndOwner=window;
    browse.lpszTitle="Select a folder containing Ogg Opus files";
    browse.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
    item=SHBrowseForFolderA(&browse);
    if(!item)return;
    if(SHGetPathFromIDListA(item,directory)) {
        if(player_open_folder(directory)==0) {
            update_track_label(); player_play();
        } else SetWindowTextA(status_text,"No playable Opus files in folder");
        update_progress();
    }
    CoTaskMemFree(item);
}

static LRESULT CALLBACK seek_button_proc(HWND button,UINT message,WPARAM wp,LPARAM lp)
{
    WNDPROC oldproc=button==previous_button?previous_proc:next_proc;
    if(message==WM_LBUTTONDOWN) {
        held_direction=button==previous_button?-1:1;
        hold_ticks=0;
        SetTimer(GetParent(button),TIMER_HOLD,250,NULL);
        return CallWindowProc(oldproc,button,message,wp,lp);
    }
    if(message==WM_LBUTTONUP) {
        KillTimer(GetParent(button),TIMER_HOLD);
        held_direction=0;
        return CallWindowProc(oldproc,button,message,wp,lp);
    }
    if(message==WM_CAPTURECHANGED) {
        KillTimer(GetParent(button),TIMER_HOLD);
        held_direction=0;
    }
    return CallWindowProc(oldproc,button,message,wp,lp);
}

static HWND make_button(HWND parent,HINSTANCE instance,int id,const wchar_t *glyph,int x,int width)
{
    return CreateWindowW(L"BUTTON",glyph,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
        x,151,width,34,parent,(HMENU)(INT_PTR)id,instance,NULL);
}

static LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    switch(message) {
    case WM_CREATE: {
        HINSTANCE instance=((LPCREATESTRUCT)lp)->hInstance;
        make_button(window,instance,ID_OPEN,L"\x25A3",8,44);
        make_button(window,instance,ID_FOLDER,L"\x25A4",56,44);
        shuffle_button=make_button(window,instance,ID_SHUFFLE,L"\x21C4",104,44);
        repeat_button=make_button(window,instance,ID_REPEAT,L"\x21BB",152,44);
        previous_button=make_button(window,instance,ID_PREVIOUS,L"\x25C0\x2502",200,44);
        make_button(window,instance,ID_PLAY,L"\x25B6",248,44);
        make_button(window,instance,ID_PAUSE,L"\x2016",296,44);
        make_button(window,instance,ID_STOP,L"\x25A0",344,44);
        next_button=make_button(window,instance,ID_NEXT,L"\x2502\x25B6",392,44);
        previous_proc=(WNDPROC)SetWindowLongPtr(previous_button,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
        next_proc=(WNDPROC)SetWindowLongPtr(next_button,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
        status_text=CreateWindowA("STATIC","No file loaded",WS_CHILD|WS_VISIBLE|SS_CENTER,
            12,20,456,26,window,NULL,instance,NULL);
        seek_bar=CreateWindowExA(0,TRACKBAR_CLASSA,"",WS_CHILD|WS_VISIBLE|TBS_NOTICKS,
            12,79,456,34,window,(HMENU)ID_SEEK,instance,NULL);
        SendMessage(seek_bar,TBM_SETRANGE,TRUE,MAKELONG(0,1000));
        SetTimer(window,TIMER_REFRESH,200,NULL);
        return 0;
    }
    case WM_TIMER:
        if(wp==TIMER_REFRESH) { update_progress(); update_track_label(); }
        else if(wp==TIMER_HOLD && held_direction) {
            ++hold_ticks;
            player_seek_relative((double)held_direction*1.5);
            update_progress();
        }
        return 0;
    case WM_HSCROLL:
        if((HWND)lp==seek_bar) {
            if(LOWORD(wp)==TB_THUMBTRACK)dragging_seek=1;
            else if(LOWORD(wp)==TB_ENDTRACK) {
                double d=player_get_duration();
                int v=(int)SendMessage(seek_bar,TBM_GETPOS,0,0);
                dragging_seek=0;
                if(d>0.0)player_seek(d*v/1000.0);
                update_progress();
            }
        }
        return 0;
    case WM_COMMAND:
        if(HIWORD(wp)==BN_CLICKED) {
            switch(LOWORD(wp)) {
            case ID_OPEN: open_file(window); break;
            case ID_FOLDER: open_folder(window); break;
            case ID_SHUFFLE: player_set_shuffle(!player_get_shuffle()); update_modes(); break;
            case ID_REPEAT: player_set_repeat_mode((player_repeat_mode)((player_get_repeat_mode()+1)%3)); update_modes(); break;
            case ID_PREVIOUS: if(hold_ticks==0)player_previous(); break;
            case ID_NEXT: if(hold_ticks==0)player_next(); break;
            case ID_PLAY: player_play(); break;
            case ID_PAUSE: player_pause(); break;
            case ID_STOP: player_stop(); update_progress(); break;
            }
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
    if(!RegisterClassA(&wc))return 1;
    window=CreateWindowA("1oplayerWindow","1oplayer",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,500,235,NULL,NULL,instance,NULL);
    if(!window)return 1;
    ShowWindow(window,show); update_modes();
    while(GetMessage(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return (int)msg.wParam;
}
