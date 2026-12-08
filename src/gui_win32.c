#include "player.h"

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>
#include <objbase.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>

#define ID_OPEN 1001
#define ID_FOLDER 1002
#define ID_SHUFFLE 1003
#define ID_REPEAT_OFF 1011
#define ID_REPEAT_ALL 1012
#define ID_REPEAT_ONE 1013
#define ID_ABOUT 1014
#define ID_EXIT 1015
#define ID_VOLUME 1016
#define ID_MUTE 1017
#define ID_PREVIOUS 1005
#define ID_PLAY 1006
#define ID_PAUSE 1007
#define ID_STOP 1008
#define ID_NEXT 1009
#define ID_SEEK 1010
#define ID_LINK_PROFILE 1020
#define ID_LINK_REPO 1021
#define ID_LINK_ISSUES 1022
#define ID_LINK_LICENSE 1023
#define TIMER_REFRESH 1
#define TIMER_HOLD 2
#define LABEL_CHARS 64

static HWND status_text,seek_bar,volume_bar,volume_text,mute_button,previous_button,next_button,play_button,about_window;
static HMENU options_menu;
static int dragging_seek,held_direction,hold_ticks;
static char last_track[MAX_PATH];
static unsigned int marquee_tick;
static int marquee_offset,marquee_direction=1;
static WNDPROC previous_proc,next_proc,status_proc;

static void update_track_label(void)
{
    const char *name=player_get_track_name();
    if(!name)name="No file loaded";
    if(strcmp(last_track,name)!=0) {
        strncpy(last_track,name,sizeof(last_track)-1);
        last_track[sizeof(last_track)-1]='\0';
        marquee_offset=0;
        marquee_direction=1;
        InvalidateRect(status_text,NULL,TRUE);
    }
}

static LRESULT CALLBACK ticker_proc(HWND control,UINT message,WPARAM wp,LPARAM lp)
{
    if(message==WM_ERASEBKGND)
        return 1;
    if(message==WM_PAINT) {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc=BeginPaint(control,&ps);
        char text[MAX_PATH];
        SIZE extent;
        const char *name=player_get_track_name();
        int width,x,gap=36;
        if(!name)name="No file loaded";
        strncpy(text,name,sizeof(text)-1);
        text[sizeof(text)-1]='\0';
        GetClientRect(control,&rc);
        width=rc.right-rc.left;
        FillRect(dc,&rc,(HBRUSH)(COLOR_BTNFACE+1));
        {
            HFONT font=(HFONT)SendMessage(control,WM_GETFONT,0,0);
            if(font)SelectObject(dc,font);
        }
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,GetSysColor(COLOR_BTNTEXT));
        GetTextExtentPoint32A(dc,text,(int)strlen(text),&extent);
        if(extent.cx<=width) {
            ExtTextOutA(dc,0,1,ETO_CLIPPED,&rc,text,(UINT)strlen(text),NULL);
        } else {
            x=-marquee_offset;
            ExtTextOutA(dc,x,1,ETO_CLIPPED,&rc,text,(UINT)strlen(text),NULL);
        }
        EndPaint(control,&ps);
        return 0;
    }
    return CallWindowProc(status_proc,control,message,wp,lp);
}

static void draw_icon(HDC dc,const RECT *r,UINT id,BOOL active)
{
    int cx=(r->left+r->right)/2,cy=(r->top+r->bottom)/2;
    int x=cx-6,y=cy-7;
    POINT p[3];
    HPEN pen=(HPEN)GetStockObject(BLACK_PEN);
    HBRUSH brush=(HBRUSH)GetStockObject(BLACK_BRUSH);
    HGDIOBJ old_pen=SelectObject(dc,pen);
    HGDIOBJ old_brush=SelectObject(dc,brush);
    if(id==ID_PLAY) {
        if(active) {
            Rectangle(dc,cx-6,cy-7,cx-2,cy+7);
            Rectangle(dc,cx+2,cy-7,cx+6,cy+7);
        } else {
            p[0].x=cx-5;p[0].y=cy-8;
            p[1].x=cx+7;p[1].y=cy;
            p[2].x=cx-5;p[2].y=cy+8;
            Polygon(dc,p,3);
        }
    } else if(id==ID_STOP) {
        Rectangle(dc,cx-6,cy-6,cx+6,cy+6);
    } else if(id==ID_PREVIOUS || id==ID_NEXT) {
        if(id==ID_PREVIOUS) {
            MoveToEx(dc,cx-6,cy-8,NULL);LineTo(dc,cx-6,cy+8);
            p[0].x=cx+6;p[0].y=cy-7;p[1].x=cx-3;p[1].y=cy;p[2].x=cx+6;p[2].y=cy+7;
        } else {
            MoveToEx(dc,cx+6,cy-8,NULL);LineTo(dc,cx+6,cy+8);
            p[0].x=cx-6;p[0].y=cy-7;p[1].x=cx+3;p[1].y=cy;p[2].x=cx-6;p[2].y=cy+7;
        }
        Polygon(dc,p,3);
    } else if(id==ID_MUTE) {
        POINT speaker[6];
        speaker[0].x=cx-8;speaker[0].y=cy-3;
        speaker[1].x=cx-4;speaker[1].y=cy-3;
        speaker[2].x=cx+2;speaker[2].y=cy-8;
        speaker[3].x=cx+2;speaker[3].y=cy+8;
        speaker[4].x=cx-4;speaker[4].y=cy+3;
        speaker[5].x=cx-8;speaker[5].y=cy+3;
        Polygon(dc,speaker,6);
        if(player_get_muted()) {
            MoveToEx(dc,cx+4,cy-6,NULL);LineTo(dc,cx+11,cy+6);
            MoveToEx(dc,cx+11,cy-6,NULL);LineTo(dc,cx+4,cy+6);
        } else {
            Arc(dc,cx-1,cy-7,cx+13,cy+7,cx+5,cy-5,cx+5,cy+5);
            Arc(dc,cx+1,cy-10,cx+18,cy+10,cx+7,cy-8,cx+7,cy+8);
        }
    }
    SelectObject(dc,old_brush);
    SelectObject(dc,old_pen);
    (void)x;(void)y;
}

static void draw_button_item(const DRAWITEMSTRUCT *item)
{
    RECT r=item->rcItem;
    UINT state=DFCS_BUTTONPUSH;
    if(item->itemState&ODS_SELECTED)state|=DFCS_PUSHED;
    if(item->itemState&ODS_DISABLED)state|=DFCS_INACTIVE;
    DrawFrameControl(item->hDC,&r,DFC_BUTTON,state);
    InflateRect(&r,-2,-2);
    draw_icon(item->hDC,&r,item->CtlID,
              item->CtlID==ID_PLAY && player_get_state()==PLAYER_PLAYING);
    if(item->itemState&ODS_FOCUS) {
        InflateRect(&r,-2,-2);
        DrawFocusRect(item->hDC,&r);
    }
}

static void update_play_button(void)
{
    if (play_button)
        InvalidateRect(play_button,NULL,TRUE);
}

static void update_mute_button(void)
{
    if(mute_button)InvalidateRect(mute_button,NULL,TRUE);
}

static void update_progress(void)
{
    double duration=player_get_duration();
    int value=0;
    if(!dragging_seek&&duration>0.0) {
        value=(int)(player_get_position()*1000.0/duration);
        if(value<0)value=0;
        if(value>1000)value=1000;
        SendMessage(seek_bar,TBM_SETPOS,TRUE,value);
    }
}

static void update_modes(HWND window)
{
    CheckMenuItem(options_menu,ID_SHUFFLE,MF_BYCOMMAND|
        (player_get_shuffle()?MF_CHECKED:MF_UNCHECKED));
    CheckMenuRadioItem(options_menu,ID_REPEAT_OFF,ID_REPEAT_ONE,
        player_get_repeat_mode()==PLAYER_REPEAT_ALL?ID_REPEAT_ALL:
        player_get_repeat_mode()==PLAYER_REPEAT_ONE?ID_REPEAT_ONE:ID_REPEAT_OFF,MF_BYCOMMAND);
    DrawMenuBar(window);
}

static void open_file(HWND window)
{
    OPENFILENAMEA ofn;
    char filename[MAX_PATH]="";
    ZeroMemory(&ofn,sizeof(ofn));
    ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=window;
    ofn.lpstrFilter="Ogg Opus files (*.opus)\0*.opus\0All files (*.*)\0*.*\0";
    ofn.lpstrFile=filename;ofn.nMaxFile=MAX_PATH;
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
            update_track_label();player_play();
        } else SetWindowTextA(status_text,"No playable Opus files in folder");
        update_progress();
    }
    CoTaskMemFree(item);
}

static LRESULT CALLBACK about_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    if(message==WM_CREATE) {
        HINSTANCE instance=((LPCREATESTRUCT)lp)->hInstance;
        CreateWindowW(L"STATIC",L"1oplayer",WS_CHILD|WS_VISIBLE,12,12,300,18,window,NULL,instance,NULL);
        CreateWindowW(L"STATIC",L"Copyright (C) BenFreedomWalker",WS_CHILD|WS_VISIBLE,12,34,300,18,window,NULL,instance,NULL);
        CreateWindowW(L"STATIC",L"GNU General Public License, version 3",WS_CHILD|WS_VISIBLE,12,62,300,18,window,NULL,instance,NULL);
        CreateWindowW(L"BUTTON",L"View GPL-3.0 license",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,12,76,142,24,window,(HMENU)ID_LINK_LICENSE,instance,NULL);
        CreateWindowW(L"STATIC",L"GitHub: BenFreedomWalker",WS_CHILD|WS_VISIBLE|SS_NOTIFY,12,108,300,18,window,(HMENU)ID_LINK_PROFILE,instance,NULL);
        CreateWindowW(L"STATIC",L"1oplayer repository",WS_CHILD|WS_VISIBLE|SS_NOTIFY,12,130,300,18,window,(HMENU)ID_LINK_REPO,instance,NULL);
        CreateWindowW(L"BUTTON",L"Report an issue",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,12,154,124,24,window,(HMENU)ID_LINK_ISSUES,instance,NULL);
        return 0;
    }
    if(message==WM_COMMAND && (HIWORD(wp)==STN_CLICKED || HIWORD(wp)==BN_CLICKED)) {
        switch(LOWORD(wp)) {
        case ID_LINK_PROFILE: ShellExecuteW(window,L"open",L"https://github.com/BenFreedomWalker",NULL,NULL,SW_SHOWNORMAL);break;
        case ID_LINK_REPO: ShellExecuteW(window,L"open",L"https://github.com/BenFreedomWalker/1oplayer",NULL,NULL,SW_SHOWNORMAL);break;
        case ID_LINK_ISSUES: ShellExecuteW(window,L"open",L"https://github.com/BenFreedomWalker/1oplayer/issues",NULL,NULL,SW_SHOWNORMAL);break;
        case ID_LINK_LICENSE: ShellExecuteW(window,L"open",L"https://github.com/BenFreedomWalker/1oplayer/blob/main/LICENSE",NULL,NULL,SW_SHOWNORMAL);break;
        }
        return 0;
    }
    if(message==WM_CLOSE) { DestroyWindow(window);return 0; }
    if(message==WM_DESTROY) { about_window=NULL;return 0; }
    return DefWindowProc(window,message,wp,lp);
}

static void show_about(HWND owner)
{
    WNDCLASSW wc;
    HINSTANCE instance=(HINSTANCE)GetWindowLongPtr(owner,GWLP_HINSTANCE);
    if(about_window) { SetForegroundWindow(about_window);return; }
    ZeroMemory(&wc,sizeof(wc));
    wc.lpfnWndProc=about_proc;wc.hInstance=instance;wc.lpszClassName=L"1oplayerAbout";
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    RegisterClassW(&wc);
    about_window=CreateWindowExW(WS_EX_DLGMODALFRAME,L"1oplayerAbout",L"About",
        WS_CAPTION|WS_SYSMENU|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,340,235,
        owner,NULL,instance,NULL);
    if(about_window) { SetWindowTextW(about_window,L"About");ShowWindow(about_window,SW_SHOW);UpdateWindow(about_window); }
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

static HWND make_transport_button(HWND parent,HINSTANCE instance,int id,const wchar_t *glyph,int x)
{
    (void)glyph;
    return CreateWindowW(L"BUTTON",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
        x,98,26,22,parent,(HMENU)(INT_PTR)id,instance,NULL);
}

static HMENU create_menu(void)
{
    HMENU bar=CreateMenu(),file=CreatePopupMenu(),options=CreatePopupMenu(),help=CreatePopupMenu();
    AppendMenuW(file,MF_STRING,ID_OPEN,L"&Open...");
    AppendMenuW(file,MF_STRING,ID_FOLDER,L"Open &Folder...");
    AppendMenuW(file,MF_SEPARATOR,0,NULL);
    AppendMenuW(file,MF_STRING,ID_EXIT,L"E&xit");
    AppendMenuW(options,MF_STRING|MF_UNCHECKED,ID_SHUFFLE,L"&Shuffle");
    AppendMenuW(options,MF_SEPARATOR,0,NULL);
    AppendMenuW(options,MF_STRING|MF_CHECKED,ID_REPEAT_OFF,L"Repeat &Off");
    AppendMenuW(options,MF_STRING,ID_REPEAT_ALL,L"Repeat &Folder");
    AppendMenuW(options,MF_STRING,ID_REPEAT_ONE,L"Repeat &One");
    AppendMenuW(help,MF_STRING,ID_ABOUT,L"&About");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)file,L"&File");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)options,L"&Options");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)help,L"&Help");
    return bar;
}

static LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    switch(message) {
    case WM_DRAWITEM:
        draw_button_item((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_CREATE: {
        HINSTANCE instance=((LPCREATESTRUCT)lp)->hInstance;
        SetMenu(window,create_menu());
        options_menu=GetSubMenu(GetMenu(window),1);
        status_text=CreateWindowA("STATIC","No file loaded",WS_CHILD|WS_VISIBLE|SS_LEFT,
            10,8,270,18,window,NULL,instance,NULL);
        seek_bar=CreateWindowExA(0,TRACKBAR_CLASSA,"",WS_CHILD|WS_VISIBLE|TBS_NOTICKS,
            10,32,270,22,window,(HMENU)ID_SEEK,instance,NULL);
        SendMessage(seek_bar,TBM_SETRANGE,TRUE,MAKELONG(0,1000));
        previous_button=make_transport_button(window,instance,ID_PREVIOUS,L"\x25C0\x2502",10);
        play_button=make_transport_button(window,instance,ID_PLAY,L"\x25B6",39);
        make_transport_button(window,instance,ID_STOP,L"\x25A0",68);
        next_button=make_transport_button(window,instance,ID_NEXT,L"\x2502\x25B6",97);
        mute_button=CreateWindowW(L"BUTTON",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,130,98,26,22,window,(HMENU)ID_MUTE,instance,NULL);
        volume_text=CreateWindowA("STATIC","100%",WS_CHILD|WS_VISIBLE|SS_CENTER,157,76,90,16,window,NULL,instance,NULL);
        volume_bar=CreateWindowExA(0,TRACKBAR_CLASSA,"",WS_CHILD|WS_VISIBLE|TBS_NOTICKS,
            156,94,106,28,window,(HMENU)ID_VOLUME,instance,NULL);
        SendMessage(volume_bar,TBM_SETRANGE,TRUE,MAKELONG(0,100));
        SendMessage(volume_bar,TBM_SETPOS,TRUE,player_get_volume());
        status_proc=(WNDPROC)SetWindowLongPtr(status_text,GWLP_WNDPROC,(LONG_PTR)ticker_proc);
        previous_proc=(WNDPROC)SetWindowLongPtr(previous_button,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
        next_proc=(WNDPROC)SetWindowLongPtr(next_button,GWLP_WNDPROC,(LONG_PTR)seek_button_proc);
        SetTimer(window,TIMER_REFRESH,200,NULL);
        update_modes(window);
        update_play_button();update_mute_button();
        return 0;
    }
    case WM_TIMER:
        if(wp==TIMER_REFRESH) { update_progress();update_track_label();update_play_button();update_mute_button();
            {
                const char *name=player_get_track_name();
                SIZE extent;
                RECT rc;
                HDC dc=GetDC(status_text);
                int max_offset=0;
                if(name && dc) {
                    HFONT font=(HFONT)SendMessage(status_text,WM_GETFONT,0,0);
                    if(font)SelectObject(dc,font);
                    GetTextExtentPoint32A(dc,name,(int)strlen(name),&extent);
                    GetClientRect(status_text,&rc);
                    max_offset=extent.cx-(rc.right-rc.left);
                    if(max_offset<0)max_offset=0;
                }
                if(dc)ReleaseDC(status_text,dc);
                if(max_offset>0) {
                    marquee_offset+=marquee_direction*2;
                    if(marquee_offset>=max_offset) {
                        marquee_offset=max_offset;
                        marquee_direction=-1;
                    } else if(marquee_offset<=0) {
                        marquee_offset=0;
                        marquee_direction=1;
                    }
                } else {
                    marquee_offset=0;
                    marquee_direction=1;
                }
                InvalidateRect(status_text,NULL,TRUE);
            }
        }
        else if(wp==TIMER_HOLD&&held_direction) {
            ++hold_ticks;player_seek_relative((double)held_direction*1.5);update_progress();
        }
        return 0;
    case WM_HSCROLL:
        if((HWND)lp==volume_bar) {
            int volume=(int)SendMessage(volume_bar,TBM_GETPOS,0,0);
            player_set_volume(volume);
            { char label[16]; wsprintfA(label,"%d%%",volume); SetWindowTextA(volume_text,label); }
        } else if((HWND)lp==seek_bar) {
            if(LOWORD(wp)==TB_THUMBTRACK)dragging_seek=1;
            else if(LOWORD(wp)==TB_ENDTRACK) {
                double d=player_get_duration();
                int v=(int)SendMessage(seek_bar,TBM_GETPOS,0,0);
                dragging_seek=0;if(d>0.0)player_seek(d*v/1000.0);update_progress();
            }
        }
        return 0;
    case WM_COMMAND:
        switch(LOWORD(wp)) {
        case ID_OPEN: open_file(window);break;
        case ID_FOLDER: open_folder(window);break;
        case ID_SHUFFLE: player_set_shuffle(!player_get_shuffle());update_modes(window);break;
        case ID_REPEAT_OFF: player_set_repeat_mode(PLAYER_REPEAT_OFF);update_modes(window);break;
        case ID_REPEAT_ALL: player_set_repeat_mode(PLAYER_REPEAT_ALL);update_modes(window);break;
        case ID_REPEAT_ONE: player_set_repeat_mode(PLAYER_REPEAT_ONE);update_modes(window);break;
        case ID_ABOUT: show_about(window);break;
        case ID_EXIT: DestroyWindow(window);break;
        case ID_PREVIOUS: if(hold_ticks==0)player_previous();break;
        case ID_NEXT: if(hold_ticks==0)player_next();break;
        case ID_MUTE: player_set_muted(!player_get_muted());update_mute_button();break;
        case ID_PLAY:
            if(player_get_state()==PLAYER_PLAYING)player_pause();else player_play();
            update_play_button();break;
        case ID_STOP: player_stop();update_progress();update_play_button();break;
        }
        return 0;
    case WM_DESTROY:
        KillTimer(window,TIMER_REFRESH);KillTimer(window,TIMER_HOLD);
        player_close();PostQuitMessage(0);return 0;
    }
    return DefWindowProc(window,message,wp,lp);
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command_line,int show)
{
    WNDCLASSA wc;
    HWND window;
    MSG msg;
    INITCOMMONCONTROLSEX controls;
    (void)previous;(void)command_line;
    controls.dwSize=sizeof(controls);controls.dwICC=ICC_BAR_CLASSES;
    InitCommonControlsEx(&controls);
    ZeroMemory(&wc,sizeof(wc));
    wc.lpfnWndProc=window_proc;wc.hInstance=instance;wc.lpszClassName="1oplayerWindow";
    wc.hIcon=LoadIconA(instance,MAKEINTRESOURCEA(1));
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    if(!RegisterClassA(&wc))return 1;
    window=CreateWindowA("1oplayerWindow","1oplayer",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,300,180,NULL,NULL,instance,NULL);
    if(!window)return 1;
    ShowWindow(window,show);
    while(GetMessage(&msg,NULL,0,0)>0) { TranslateMessage(&msg);DispatchMessage(&msg); }
    return (int)msg.wParam;
}
