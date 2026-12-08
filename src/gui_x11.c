#include "player.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

#define WINDOW_WIDTH 300
#define WINDOW_HEIGHT 165
#define BAR_LEFT 12
#define BAR_RIGHT (WINDOW_WIDTH-12)
#define BAR_Y 88
#define NAME_LEFT 12
#define NAME_RIGHT (WINDOW_WIDTH-12)
#define NAME_Y 48
#define BUTTON_Y 130
#define BUTTON_W 26
#define BUTTON_H 22
#define VOLUME_LEFT 164
#define VOLUME_RIGHT 286
#define VOLUME_Y 142

enum { BTN_PREVIOUS, BTN_PLAY, BTN_STOP, BTN_NEXT, BTN_COUNT };
static int button_x[BTN_COUNT]={10,42,74,106};
static const char *button_text[BTN_COUNT]={"◀|","▶","■","|▶"};
static int dragging,drag_x,dragging_volume,running=1,marquee_offset;
static int held_direction,hold_ticks,hold_elapsed;
static int open_menu,prompt_type,about_open;
static char path_input[1024];
static size_t path_length;
static Display *display;
static Window main_window,about_window;
static GC gc;
static Pixmap back_buffer;
static Drawable canvas;
static unsigned long window_background,menu_background,popup_background;
static XFontStruct *font_info;
static XFontSet font_set;
static unsigned long button_background;

static int bar_value_from_x(int x)
{
    if(x<BAR_LEFT)x=BAR_LEFT;
    if(x>BAR_RIGHT)x=BAR_RIGHT;
    return (int)((double)(x-BAR_LEFT)*1000.0/(BAR_RIGHT-BAR_LEFT));
}

static int button_at(int x,int y)
{
    int i;
    if(y<BUTTON_Y||y>BUTTON_Y+BUTTON_H)return -1;
    for(i=0;i<BTN_COUNT;++i)
        if(x>=button_x[i]&&x<=button_x[i]+BUTTON_W)return i;
    return -1;
}

static void launch_url(const char *url)
{
    pid_t pid=fork();
    if(pid==0) { execlp("xdg-open","xdg-open",url,(char *)NULL);_exit(127); }
}

static void show_about(void)
{
    if(about_open) { XMapRaised(display,about_window);return; }
    about_window=XCreateSimpleWindow(display,DefaultRootWindow(display),180,160,320,180,1,
        BlackPixel(display,DefaultScreen(display)),WhitePixel(display,DefaultScreen(display)));
    XStoreName(display,about_window,"About");
    XSelectInput(display,about_window,ExposureMask|ButtonPressMask|StructureNotifyMask);
    XMapWindow(display,about_window);
    about_open=1;
}

static void draw_about_button(int x,int y,int width,const char *label)
{
    XSetForeground(display,gc,button_background);
    XFillRectangle(display,about_window,gc,x,y,(unsigned int)width,24);
    XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
    XDrawRectangle(display,about_window,gc,x,y,(unsigned int)width-1,23);
    XDrawLine(display,about_window,gc,x+1,y+1,x+width-2,y+1);
    XDrawLine(display,about_window,gc,x+1,y+1,x+1,y+22);
    XDrawLine(display,about_window,gc,x+1,y+22,x+width-2,y+22);
    XDrawLine(display,about_window,gc,x+width-2,y+1,x+width-2,y+22);
    XDrawString(display,about_window,gc,x+7,y+16,label,(int)strlen(label));
}

static void draw_about(void)
{
    XDrawString(display,about_window,gc,12,24,"1oplayer",8);
    XDrawString(display,about_window,gc,12,44,"Copyright (C) BenFreedomWalker",31);
    XDrawString(display,about_window,gc,12,64,"GNU General Public License, version 3",38);
    XDrawString(display,about_window,gc,12,91,"GitHub: BenFreedomWalker",24);
    XDrawString(display,about_window,gc,12,111,"Repository: github.com/BenFreedomWalker/1oplayer",49);
    draw_about_button(12,124,142,"View GPL-3.0 license");
    draw_about_button(162,124,124,"Report an issue");
}

static void draw_button(int id)
{
    int x=button_x[id],y=BUTTON_Y;
    XSetForeground(display,gc,button_background);
    XFillRectangle(display,canvas,gc,x,y,BUTTON_W,BUTTON_H);
    XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
    XDrawRectangle(display,canvas,gc,x,y,BUTTON_W-1,BUTTON_H-1);
    XDrawLine(display,canvas,gc,x+1,y+1,x+BUTTON_W-2,y+1);
    XDrawLine(display,canvas,gc,x+1,y+1,x+1,y+BUTTON_H-2);
    XDrawLine(display,canvas,gc,x+1,y+BUTTON_H-2,x+BUTTON_W-2,y+BUTTON_H-2);
    XDrawLine(display,canvas,gc,x+BUTTON_W-2,y+1,x+BUTTON_W-2,y+BUTTON_H-2);
    {
        const char *glyph=button_text[id];
        if(id==BTN_PLAY)glyph=player_get_state()==PLAYER_PLAYING?"⏸":"▶";
        if(font_set)
            Xutf8DrawString(display,canvas,font_set,gc,x+BUTTON_W/2-6,y+16,
                            glyph,(int)strlen(glyph));
        else if(id==BTN_PLAY && player_get_state()==PLAYER_PLAYING)
            XDrawString(display,canvas,gc,x+BUTTON_W/2-3,y+16,"||",2);
        else
            XDrawString(display,canvas,gc,x+BUTTON_W/2-4,y+17,
                        glyph,(int)strlen(glyph));
    }
}

static void draw_menu(void)
{
    int x,width,rows;
    XSetForeground(display,gc,menu_background);
    XFillRectangle(display,canvas,gc,0,0,WINDOW_WIDTH,25);
    XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
    XDrawLine(display,canvas,gc,0,24,WINDOW_WIDTH,24);
    XDrawString(display,canvas,gc,8,16,"File",4);
    XDrawString(display,canvas,gc,48,16,"Options",7);
    XDrawString(display,canvas,gc,112,16,"Help",4);
    if(open_menu) {
        x=open_menu==1?4:open_menu==2?44:108;
        width=open_menu==1?112:open_menu==2?126:96;
        rows=open_menu==1?3:open_menu==2?4:1;
        XSetForeground(display,gc,popup_background);
        XFillRectangle(display,canvas,gc,x,25,(unsigned int)width,(unsigned int)(rows*20+4));
        XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
        XDrawRectangle(display,canvas,gc,x,25,(unsigned int)width,(unsigned int)(rows*20+4));
        if(open_menu==1) {
            XDrawString(display,canvas,gc,x+8,42,"Open file...",12);
            XDrawString(display,canvas,gc,x+8,62,"Open folder...",14);
            XDrawLine(display,canvas,gc,x+1,68,x+width-1,68);
            XDrawString(display,canvas,gc,x+8,82,"Quit",4);
        } else if(open_menu==2) {
            XDrawString(display,canvas,gc,x+8,42,player_get_shuffle()?"[x] Shuffle":"[ ] Shuffle",11);
            XDrawString(display,canvas,gc,x+8,62,"Repeat: Off",11);
            XDrawString(display,canvas,gc,x+8,82,"Repeat: Folder",14);
            XDrawString(display,canvas,gc,x+8,102,"Repeat: One",11);
        } else XDrawString(display,canvas,gc,x+8,44,"About",5);
    }
}
static void draw_interface(void)
{
    char text[128];
    const char *name=player_get_track_name();
    double duration=player_get_duration(),position=player_get_position();
    int progress=0,fill,width,clip_width=NAME_RIGHT-NAME_LEFT,i;
    XRectangle clip;
    XSetForeground(display,gc,window_background);
    XFillRectangle(display,canvas,gc,0,0,WINDOW_WIDTH,WINDOW_HEIGHT);
    draw_menu();
    if(!name)name="No file loaded";
    width=font_info?XTextWidth(font_info,name,(int)strlen(name)):(int)strlen(name)*8;
    clip.x=NAME_LEFT;clip.y=NAME_Y-18;clip.width=(unsigned short)clip_width;clip.height=24;
    XSetClipRectangles(display,gc,0,0,&clip,1,Unsorted);
    if(width>clip_width) {
        XDrawString(display,canvas,gc,NAME_LEFT-marquee_offset,NAME_Y,name,(int)strlen(name));
        XDrawString(display,canvas,gc,NAME_LEFT-marquee_offset+width+48,NAME_Y,name,(int)strlen(name));
        marquee_offset=(marquee_offset+2)%(width+48);
    } else {
        marquee_offset=0;
        XDrawString(display,canvas,gc,NAME_LEFT,NAME_Y,name,(int)strlen(name));
    }
    XSetClipMask(display,gc,None);
    if(dragging&&duration>0.0)progress=bar_value_from_x(drag_x);
    else if(duration>0.0) {
        progress=(int)(position*1000.0/duration);
        if(progress<0)progress=0;
        if(progress>1000)progress=1000;
    }
    fill=BAR_LEFT+(BAR_RIGHT-BAR_LEFT)*progress/1000;
    XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
    XDrawRectangle(display,canvas,gc,BAR_LEFT,BAR_Y-5,BAR_RIGHT-BAR_LEFT,10);
    if(fill>BAR_LEFT) { XSetForeground(display,gc,menu_background); XFillRectangle(display,canvas,gc,BAR_LEFT+1,BAR_Y-4,(unsigned int)(fill-BAR_LEFT),8); }
    snprintf(text,sizeof(text),"%.1f / %.1f sec",dragging?duration*progress/1000.0:position,duration);
    XDrawString(display,canvas,gc,BAR_LEFT,109,text,(int)strlen(text));
    for(i=0;i<BTN_COUNT;++i)draw_button(i);
    {
        char volume_label[16];
        int volume=player_get_volume();
        int fill=VOLUME_LEFT+(VOLUME_RIGHT-VOLUME_LEFT)*volume/100;
        snprintf(volume_label,sizeof(volume_label),"%d%%",volume);
        XDrawString(display,canvas,gc,VOLUME_LEFT+38,125,volume_label,(int)strlen(volume_label));
        if(font_set)Xutf8DrawString(display,canvas,font_set,gc,VOLUME_LEFT-22,VOLUME_Y+5,"◖))",(int)strlen("◖))"));
        XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
        XDrawRectangle(display,canvas,gc,VOLUME_LEFT,VOLUME_Y-4,VOLUME_RIGHT-VOLUME_LEFT,8);
        if(fill>VOLUME_LEFT) { XSetForeground(display,gc,menu_background); XFillRectangle(display,canvas,gc,VOLUME_LEFT+1,VOLUME_Y-3,(unsigned int)(fill-VOLUME_LEFT),6); }
    }
    XCopyArea(display,back_buffer,main_window,gc,0,0,WINDOW_WIDTH,WINDOW_HEIGHT,0,0);
}

static void start_path_prompt(int type)
{
    prompt_type=type;path_length=0;path_input[0]='\0';
}

int main(int argc,char **argv)
{
    XEvent ev;
    const char *path=argc>1?argv[1]:NULL;
    int screen;
    setlocale(LC_CTYPE,"");
    display=XOpenDisplay(NULL);
    if(!display){fprintf(stderr,"1oplayer: cannot open X display\n");return 1;}
    screen=DefaultScreen(display);
    main_window=XCreateSimpleWindow(display,RootWindow(display,screen),100,100,
        WINDOW_WIDTH,WINDOW_HEIGHT,1,BlackPixel(display,screen),WhitePixel(display,screen));
    XStoreName(display,main_window,"1oplayer");
    XSelectInput(display,main_window,ExposureMask|KeyPressMask|ButtonPressMask|
        ButtonReleaseMask|PointerMotionMask|StructureNotifyMask);
    XMapWindow(display,main_window);
    {
        XSizeHints hints;
        hints.flags=PMinSize|PMaxSize;
        hints.min_width=hints.max_width=WINDOW_WIDTH;
        hints.min_height=hints.max_height=WINDOW_HEIGHT;
        XSetWMNormalHints(display,main_window,&hints);
    }
    gc=XCreateGC(display,main_window,0,NULL);
    back_buffer=XCreatePixmap(display,main_window,WINDOW_WIDTH,WINDOW_HEIGHT,
                              (unsigned int)DefaultDepth(display,screen));
    canvas=back_buffer;
    font_info=XQueryFont(display,XGContextFromGC(gc));
    {
        XColor exact,color;
        Colormap cmap=DefaultColormap(display,screen);
        window_background=WhitePixel(display,screen);
        menu_background=WhitePixel(display,screen);
        popup_background=WhitePixel(display,screen);
        button_background=WhitePixel(display,screen);
        if(XAllocNamedColor(display,cmap,"gray90",&color,&exact))window_background=color.pixel;
        if(XAllocNamedColor(display,cmap,"gray80",&color,&exact))menu_background=color.pixel;
        if(XAllocNamedColor(display,cmap,"gray95",&color,&exact))popup_background=color.pixel;
        if(XAllocNamedColor(display,cmap,"gray85",&color,&exact))button_background=color.pixel;
        XSetWindowBackground(display,main_window,window_background);
    }
    {
        char **missing=NULL;int missing_count=0;
        font_set=XCreateFontSet(display,"-*-*-medium-r-normal--16-*-*-*-*-*-*-*",
            &missing,&missing_count,NULL);
        if(missing)XFreeStringList(missing);
    }
    if(path) {
        struct stat st;
        if(stat(path,&st)==0&&S_ISDIR(st.st_mode)) {
            if(player_open_folder(path)==0)player_play();
        } else if(player_open(path)==0)player_play();
    }

    while(running) {
        fd_set fds;struct timeval tv;
        int fd=ConnectionNumber(display),ready;
        FD_ZERO(&fds);FD_SET(fd,&fds);tv.tv_sec=0;tv.tv_usec=100000;
        ready=select(fd+1,&fds,NULL,NULL,&tv);
        if(held_direction) {
            hold_elapsed+=100;
            if(hold_elapsed>=250) {
                hold_elapsed=0;++hold_ticks;
                player_seek_relative((double)held_direction*1.5);
            }
        }
        if(ready>0&&FD_ISSET(fd,&fds))while(XPending(display)) {
            XNextEvent(display,&ev);
            if(ev.type==Expose) {
                if(ev.xexpose.window==about_window)draw_about();
                else draw_interface();
            } else if(ev.type==ButtonPress) {
                if(ev.xbutton.window==about_window) {
                    if(ev.xbutton.y>=124&&ev.xbutton.y<148) {
                        if(ev.xbutton.x>=12&&ev.xbutton.x<154)
                            launch_url("https://github.com/BenFreedomWalker/1oplayer/blob/main/LICENSE");
                        else if(ev.xbutton.x>=162&&ev.xbutton.x<286)
                            launch_url("https://github.com/BenFreedomWalker/1oplayer/issues");
                    } else if(ev.xbutton.y>=88&&ev.xbutton.y<108&&ev.xbutton.x>=12&&ev.xbutton.x<250)
                        launch_url("https://github.com/BenFreedomWalker");
                    else if(ev.xbutton.y>=108&&ev.xbutton.y<124&&ev.xbutton.x>=12&&ev.xbutton.x<310)
                        launch_url("https://github.com/BenFreedomWalker/1oplayer");
                } else if(ev.xbutton.y<24) {
                    if(ev.xbutton.x<40)open_menu=1;
                    else if(ev.xbutton.x<102)open_menu=2;
                    else open_menu=3;
                } else if(open_menu) {
                    int menu_x=open_menu==1?4:open_menu==2?44:108;
                    int menu_width=open_menu==1?112:open_menu==2?126:96;
                    int menu_rows=open_menu==1?3:open_menu==2?4:1;
                    if(ev.xbutton.x>=menu_x&&ev.xbutton.x<menu_x+menu_width&&
                       ev.xbutton.y>=25&&ev.xbutton.y<25+menu_rows*20+4) {
                        int row=(ev.xbutton.y-25)/20;
                        if(open_menu==1) {
                            if(row==0)start_path_prompt(1);
                            else if(row==1)start_path_prompt(2);
                            else if(row==2)running=0;
                        } else if(open_menu==2) {
                            if(row==0)player_set_shuffle(!player_get_shuffle());
                            else if(row==1)player_set_repeat_mode(PLAYER_REPEAT_OFF);
                            else if(row==2)player_set_repeat_mode(PLAYER_REPEAT_ALL);
                            else if(row==3)player_set_repeat_mode(PLAYER_REPEAT_ONE);
                        } else if(row==0)show_about();
                    }
                    open_menu=0;
                } else if(ev.xbutton.y>=BAR_Y-12&&ev.xbutton.y<=BAR_Y+12) {
                    dragging=1;drag_x=ev.xbutton.x;
                } else if(ev.xbutton.y>=BUTTON_Y-3&&ev.xbutton.y<=BUTTON_Y+BUTTON_H+4&&
                          ev.xbutton.x>=VOLUME_LEFT&&ev.xbutton.x<=VOLUME_RIGHT) {
                    dragging_volume=1;
                    { int x=ev.xbutton.x;int v=(x-VOLUME_LEFT)*100/(VOLUME_RIGHT-VOLUME_LEFT);
                      if(v<0)v=0;if(v>100)v=100;player_set_volume(v); }
                } else {
                    int b=button_at(ev.xbutton.x,ev.xbutton.y);
                    if(b==BTN_PREVIOUS||b==BTN_NEXT) {
                        held_direction=b==BTN_NEXT?1:-1;hold_ticks=hold_elapsed=0;
                    } else if(b==BTN_PLAY) {
                        if(player_get_state()==PLAYER_PLAYING)player_pause();else player_play();
                    } else if(b==BTN_STOP)player_stop();
                }
            } else if(ev.type==MotionNotify&&dragging)drag_x=ev.xmotion.x;
            else if(ev.type==MotionNotify&&dragging_volume) {
                int v=(ev.xmotion.x-VOLUME_LEFT)*100/(VOLUME_RIGHT-VOLUME_LEFT);
                if(v<0)v=0;if(v>100)v=100;player_set_volume(v);
            } else if(ev.type==ButtonRelease) {
                if(dragging) {
                    double duration=player_get_duration();int v=bar_value_from_x(ev.xbutton.x);
                    dragging=0;if(duration>0.0)player_seek(duration*v/1000.0);
                } else if(dragging_volume)dragging_volume=0;
                else if(held_direction) {
                    if(hold_ticks==0) {
                        if(held_direction>0)player_next();else player_previous();
                    }
                    held_direction=hold_elapsed=0;
                }
            } else if(ev.type==KeyPress) {
                char bytes[32];KeySym key;int n=XLookupString(&ev.xkey,bytes,sizeof(bytes),&key,NULL);
                if(prompt_type) {
                    if(key==XK_Return) {
                        if(path_length) {
                            if(prompt_type==1)player_open(path_input);
                            else if(player_open_folder(path_input)==0)player_play();
                        }
                        prompt_type=0;
                    } else if(key==XK_Escape)prompt_type=0;
                    else if(key==XK_BackSpace&&path_length)path_input[--path_length]='\0';
                    else if(n>0&&path_length+(size_t)n<sizeof(path_input)-1) {
                        memcpy(path_input+path_length,bytes,(size_t)n);
                        path_length+=(size_t)n;path_input[path_length]='\0';
                    }
                } else if(key==XK_q||key==XK_Escape)running=0;
                else if(key==XK_space) {
                    if(player_get_state()==PLAYER_PLAYING)player_pause();else player_play();
                } else if(key==XK_s)player_stop();
                else if(key==XK_Right)player_seek_relative(5.0);
                else if(key==XK_Left)player_seek_relative(-5.0);
                else if(key==XK_n)player_next();
                else if(key==XK_p)player_previous();
            }
        }
        if(prompt_type) {
            XSetForeground(display,gc,window_background);
            XFillRectangle(display,back_buffer,gc,0,0,WINDOW_WIDTH,WINDOW_HEIGHT);
            draw_menu();
            XSetForeground(display,gc,BlackPixel(display,DefaultScreen(display)));
            XDrawString(display,back_buffer,gc,12,55,
                prompt_type==1?"Enter file path and press Enter:":"Enter folder path and press Enter:",
                prompt_type==1?34:36);
            XDrawRectangle(display,back_buffer,gc,12,68,276,24);
            XDrawString(display,back_buffer,gc,18,85,path_input,(int)path_length);
            XCopyArea(display,back_buffer,main_window,gc,0,0,WINDOW_WIDTH,WINDOW_HEIGHT,0,0);
        } else draw_interface();
    }
    player_close();
    if(about_open)XDestroyWindow(display,about_window);
    if(font_set)XFreeFontSet(display,font_set);
    if(font_info)XFreeFont(display,font_info);
    if(back_buffer)XFreePixmap(display,back_buffer);
    XFreeGC(display,gc);XDestroyWindow(display,main_window);XCloseDisplay(display);
    return 0;
}
