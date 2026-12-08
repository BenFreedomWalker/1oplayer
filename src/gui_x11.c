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
#define WINDOW_HEIGHT 220
#define BAR_LEFT 18
#define BAR_RIGHT (WINDOW_WIDTH-18)
#define BAR_Y 112
#define NAME_LEFT 18
#define NAME_RIGHT (WINDOW_WIDTH-18)
#define NAME_Y 48
#define BUTTON_Y 158
#define BUTTON_W 48
#define BUTTON_H 42

enum { BTN_PREVIOUS, BTN_PLAY, BTN_PAUSE, BTN_STOP, BTN_NEXT, BTN_COUNT };
static int button_x[BTN_COUNT]={120,176,232,288,344};
static int dragging, drag_x, running=1, marquee_offset;
static int held_direction, hold_ticks;
static XFontStruct *font_info;

static int bar_value_from_x(int x)
{
    if(x<BAR_LEFT)x=BAR_LEFT;
    if(x>BAR_RIGHT)x=BAR_RIGHT;
    return (int)((double)(x-BAR_LEFT)*1000.0/(BAR_RIGHT-BAR_LEFT));
}

static int button_at(int x,int y)
{
    int i;
    if(y<BUTTON_Y || y>BUTTON_Y+BUTTON_H)return -1;
    for(i=0;i<BTN_COUNT;++i)
        if(x>=button_x[i] && x<=button_x[i]+BUTTON_W)return i;
    return -1;
}

static void draw_triangle(Display *d,Window w,GC gc,int cx,int cy,int dir)
{
    XPoint p[4];
    p[0].x=(short)(cx+(dir>0?-7:7)); p[0].y=(short)(cy-12);
    p[1].x=(short)(cx+(dir>0?7:-7)); p[1].y=(short)cy;
    p[2].x=(short)(cx+(dir>0?-7:7)); p[2].y=(short)(cy+12);
    p[3]=p[0];
    XFillPolygon(d,w,gc,p,3,Convex,CoordModeOrigin);
}

static void draw_button(Display *d,Window w,GC gc,int id)
{
    int x=button_x[id], cx=x+BUTTON_W/2, cy=BUTTON_Y+BUTTON_H/2;
    XDrawRectangle(d,w,gc,x,BUTTON_Y,BUTTON_W,BUTTON_H);
    if(id==BTN_PLAY) draw_triangle(d,w,gc,cx,cy,1);
    else if(id==BTN_PREVIOUS || id==BTN_NEXT) {
        draw_triangle(d,w,gc,cx+(id==BTN_NEXT?-4:4),cy,id==BTN_NEXT?1:-1);
        XDrawLine(d,w,gc,cx+(id==BTN_NEXT?9:-9),cy-12,
                  cx+(id==BTN_NEXT?9:-9),cy+12);
    } else if(id==BTN_PAUSE) {
        XFillRectangle(d,w,gc,cx-9,cy-11,6,22);
        XFillRectangle(d,w,gc,cx+3,cy-11,6,22);
    } else {
        XFillRectangle(d,w,gc,cx-10,cy-10,20,20);
    }
}

static void draw_interface(Display *d,Window w,GC gc)
{
    char text[128];
    const char *name=player_get_track_name();
    double duration=player_get_duration(),position=player_get_position();
    int progress=0,fill,width,clip_width=NAME_RIGHT-NAME_LEFT;
    XRectangle clip;
    int i;
    if(!name)name="No file loaded";
    XClearWindow(d,w);

    width=font_info?XTextWidth(font_info,name,(int)strlen(name)):(int)strlen(name)*8;
    clip.x=NAME_LEFT; clip.y=NAME_Y-18;
    clip.width=(unsigned short)clip_width; clip.height=24;
    XSetClipRectangles(d,gc,0,0,&clip,1,Unsorted);
    if(width>clip_width) {
        XDrawString(d,w,gc,NAME_LEFT-marquee_offset,NAME_Y,name,(int)strlen(name));
        XDrawString(d,w,gc,NAME_LEFT-marquee_offset+width+48,NAME_Y,name,(int)strlen(name));
        marquee_offset=(marquee_offset+2)%(width+48);
    } else {
        marquee_offset=0;
        XDrawString(d,w,gc,NAME_LEFT,NAME_Y,name,(int)strlen(name));
    }
    XSetClipMask(d,gc,None);

    snprintf(text,sizeof(text),"Shuffle %s    Repeat %s    (H / R)",
        player_get_shuffle()?"On":"Off",
        player_get_repeat_mode()==PLAYER_REPEAT_ALL?"Folder":
        player_get_repeat_mode()==PLAYER_REPEAT_ONE?"Song":"Off");
    XDrawString(d,w,gc,NAME_LEFT,78,text,(int)strlen(text));

    if(dragging && duration>0.0)progress=bar_value_from_x(drag_x);
    else if(duration>0.0) {
        progress=(int)(position*1000.0/duration);
        if(progress<0)progress=0;
        if(progress>1000)progress=1000;
    }
    fill=BAR_LEFT+(BAR_RIGHT-BAR_LEFT)*progress/1000;
    XDrawRectangle(d,w,gc,BAR_LEFT,BAR_Y-5,BAR_RIGHT-BAR_LEFT,10);
    if(fill>BAR_LEFT)XFillRectangle(d,w,gc,BAR_LEFT+1,BAR_Y-4,(unsigned int)(fill-BAR_LEFT),8);
    snprintf(text,sizeof(text),"%.1f / %.1f sec",
        dragging?duration*progress/1000.0:position,duration);
    XDrawString(d,w,gc,BAR_LEFT,139,text,(int)strlen(text));
    for(i=0;i<BTN_COUNT;++i)draw_button(d,w,gc,i);
}

int main(int argc,char **argv)
{
    Display *d;
    Window w;
    GC gc;
    XEvent ev;
    const char *path=argc>1?argv[1]:NULL;
    int screen,hold_elapsed=0;
    d=XOpenDisplay(NULL);
    if(!d){fprintf(stderr,"1oplayer: cannot open X display\n");return 1;}
    screen=DefaultScreen(d);
    w=XCreateSimpleWindow(d,RootWindow(d,screen),100,100,WINDOW_WIDTH,WINDOW_HEIGHT,1,
                          BlackPixel(d,screen),WhitePixel(d,screen));
    XStoreName(d,w,"1oplayer");
    XSelectInput(d,w,ExposureMask|KeyPressMask|ButtonPressMask|ButtonReleaseMask|
                 PointerMotionMask|StructureNotifyMask);
    XMapWindow(d,w);
    gc=XCreateGC(d,w,0,NULL);
    font_info=XQueryFont(d,XGContextFromGC(gc));
    if(path) {
        struct stat st;
        if(stat(path,&st)==0 && S_ISDIR(st.st_mode)) {
            if(player_open_folder(path)==0)player_play();
        } else if(player_open(path)==0)player_play();
    }

    while(running) {
        fd_set fds;
        struct timeval tv;
        int fd=ConnectionNumber(d),ready;
        FD_ZERO(&fds);FD_SET(fd,&fds);
        tv.tv_sec=0;tv.tv_usec=100000;
        ready=select(fd+1,&fds,NULL,NULL,&tv);
        if(held_direction) {
            hold_elapsed+=100;
            if(hold_elapsed>=250) {
                hold_elapsed=0;++hold_ticks;
                player_seek_relative((double)held_direction*3.0);
            }
        }
        if(ready>0 && FD_ISSET(fd,&fds))while(XPending(d)) {
            XNextEvent(d,&ev);
            if(ev.type==Expose)draw_interface(d,w,gc);
            else if(ev.type==ButtonPress) {
                if(ev.xbutton.y>=BAR_Y-12 && ev.xbutton.y<=BAR_Y+12) {
                    dragging=1;drag_x=ev.xbutton.x;
                } else {
                    int b=button_at(ev.xbutton.x,ev.xbutton.y);
                    if(b==BTN_PREVIOUS || b==BTN_NEXT) {
                        held_direction=b==BTN_NEXT?1:-1;
                        hold_ticks=0;hold_elapsed=0;
                    }
                }
            } else if(ev.type==MotionNotify && dragging)drag_x=ev.xmotion.x;
            else if(ev.type==ButtonRelease) {
                if(dragging) {
                    double duration=player_get_duration();
                    int v=bar_value_from_x(ev.xbutton.x);
                    dragging=0;
                    if(duration>0.0)player_seek(duration*v/1000.0);
                } else if(held_direction) {
                    if(hold_ticks==0) {
                        if(held_direction>0)player_next();
                        else player_previous();
                    }
                    held_direction=0;hold_elapsed=0;
                } else {
                    int b=button_at(ev.xbutton.x,ev.xbutton.y);
                    if(b==BTN_PLAY)player_play();
                    else if(b==BTN_PAUSE)player_pause();
                    else if(b==BTN_STOP)player_stop();
                }
            } else if(ev.type==KeyPress) {
                KeySym key=XLookupKeysym(&ev.xkey,0);
                if(key==XK_q||key==XK_Escape)running=0;
                else if(key==XK_space) {
                    if(player_get_state()==PLAYER_PLAYING)player_pause();
                    else player_play();
                } else if(key==XK_s)player_stop();
                else if(key==XK_h)player_set_shuffle(!player_get_shuffle());
                else if(key==XK_r)player_set_repeat_mode((player_repeat_mode)((player_get_repeat_mode()+1)%3));
                else if(key==XK_Right)player_seek_relative(5.0);
                else if(key==XK_Left)player_seek_relative(-5.0);
                else if(key==XK_n)player_next();
                else if(key==XK_p)player_previous();
            }
        }
        draw_interface(d,w,gc);
    }
    player_close();
    if(font_info)XFreeFont(d,font_info);
    XFreeGC(d,gc);XDestroyWindow(d,w);XCloseDisplay(d);
    return 0;
}
