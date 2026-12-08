#include "player.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

Fl_Window *main_window;
Fl_Menu_Bar *menu_bar;
Fl_Box *track_label;
Fl_Box *time_label;
Fl_Slider *seek_slider;
Fl_Slider *volume_slider;
Fl_Button *play_button;
Fl_Button *mute_button;
Fl_Window *about_window;
int updating_controls;

void open_url(const char *url)
{
    pid_t child = fork();
    if (child == 0) {
        execlp("xdg-open", "xdg-open", url, static_cast<char *>(0));
        _exit(127);
    }
}

void update_play_button()
{
    if (play_button)
        play_button->label(player_get_state() == PLAYER_PLAYING ? "Pause" : "Play");
}

void update_mute_button()
{
    if (mute_button)
        mute_button->label(player_get_muted() ? "Unmute" : "Mute");
}

void update_interface(void *)
{
    const char *name = player_get_track_name();
    const double duration = player_get_duration();
    const double position = player_get_position();

    if (track_label)
        track_label->label(name ? name : "No file loaded");

    if (time_label) {
        char text[64];
        std::snprintf(text, sizeof(text), "%.1f / %.1f sec", position, duration);
        time_label->label(text);
    }

    if (seek_slider && !updating_controls) {
        updating_controls = 1;
        seek_slider->value(duration > 0.0 ? position * 1000.0 / duration : 0.0);
        updating_controls = 0;
    }

    update_play_button();
    update_mute_button();
    Fl::repeat_timeout(0.1, update_interface);
}

void open_file_cb(Fl_Widget *, void *)
{
    Fl_File_Chooser chooser(".", "*.opus", Fl_File_Chooser::SINGLE,
                            "Open Opus file");
    chooser.show();
    while (chooser.shown())
        Fl::wait();

    if (chooser.value() && player_open(chooser.value()) == 0)
        player_play();
}

void open_folder_cb(Fl_Widget *, void *)
{
    Fl_File_Chooser chooser(".", 0, Fl_File_Chooser::DIRECTORY,
                            "Open folder");
    chooser.show();
    while (chooser.shown())
        Fl::wait();

    if (chooser.value() && player_open_folder(chooser.value()) == 0)
        player_play();
}

void quit_cb(Fl_Widget *, void *)
{
    if (main_window)
        main_window->hide();
}

void shuffle_cb(Fl_Widget *, void *)
{
    player_set_shuffle(!player_get_shuffle());
}

void repeat_off_cb(Fl_Widget *, void *)
{
    player_set_repeat_mode(PLAYER_REPEAT_OFF);
}

void repeat_all_cb(Fl_Widget *, void *)
{
    player_set_repeat_mode(PLAYER_REPEAT_ALL);
}

void repeat_one_cb(Fl_Widget *, void *)
{
    player_set_repeat_mode(PLAYER_REPEAT_ONE);
}

void show_about_cb(Fl_Widget *, void *)
{
    if (about_window) {
        about_window->show();
        return;
    }

    about_window = new Fl_Window(340, 190, "About 1oplayer");
    Fl_Box *heading = new Fl_Box(12, 12, 316, 26, "1oplayer");
    heading->labelfont(FL_BOLD);
    heading->labelsize(18);
    new Fl_Box(12, 43, 316, 20, "Copyright (C) BenFreedomWalker");
    new Fl_Box(12, 65, 316, 20, "GNU General Public License, version 3");

    Fl_Button *license = new Fl_Button(12, 105, 150, 30, "View GPL-3.0 license");
    license->callback([](Fl_Widget *, void *) {
        open_url("https://github.com/BenFreedomWalker/1oplayer/blob/main/LICENSE");
    });
    Fl_Button *issues = new Fl_Button(174, 105, 154, 30, "Report an issue");
    issues->callback([](Fl_Widget *, void *) {
        open_url("https://github.com/BenFreedomWalker/1oplayer/issues");
    });
    Fl_Button *repository = new Fl_Button(12, 148, 316, 28, "Project repository");
    repository->callback([](Fl_Widget *, void *) {
        open_url("https://github.com/BenFreedomWalker/1oplayer");
    });
    about_window->end();
    about_window->set_non_modal();
    about_window->show();
}

void play_cb(Fl_Widget *, void *)
{
    if (player_get_state() == PLAYER_PLAYING)
        player_pause();
    else
        player_play();
    update_play_button();
}

void stop_cb(Fl_Widget *, void *)
{
    player_stop();
    update_play_button();
}

void previous_cb(Fl_Widget *, void *)
{
    player_previous();
}

void next_cb(Fl_Widget *, void *)
{
    player_next();
}

void mute_cb(Fl_Widget *, void *)
{
    player_set_muted(!player_get_muted());
    update_mute_button();
}

void seek_cb(Fl_Widget *, void *)
{
    if (updating_controls)
        return;
    const double duration = player_get_duration();
    if (duration > 0.0)
        player_seek(duration * seek_slider->value() / 1000.0);
}

void volume_cb(Fl_Widget *, void *)
{
    player_set_volume(static_cast<int>(volume_slider->value() + 0.5));
}

void build_interface()
{
    main_window = new Fl_Window(360, 190, "1oplayer");
    menu_bar = new Fl_Menu_Bar(0, 0, 360, 25);
    menu_bar->add("&File/&Open file...", 0, open_file_cb);
    menu_bar->add("&File/Open &folder...", 0, open_folder_cb);
    menu_bar->add("&File/&Quit", FL_CTRL | 'q', quit_cb);
    menu_bar->add("&Options/&Shuffle", 0, shuffle_cb, 0, FL_MENU_TOGGLE);
    menu_bar->add("&Options/&Repeat/Off", 0, repeat_off_cb);
    menu_bar->add("&Options/Repeat/All", 0, repeat_all_cb);
    menu_bar->add("&Options/Repeat/One", 0, repeat_one_cb);
    menu_bar->add("&Help/&About", 0, show_about_cb);

    track_label = new Fl_Box(12, 32, 336, 22, "No file loaded");
    track_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    track_label->labelfont(FL_HELVETICA);
    track_label->labelsize(13);

    seek_slider = new Fl_Slider(12, 59, 336, 18);
    seek_slider->type(FL_HOR_NICE_SLIDER);
    seek_slider->bounds(0.0, 1000.0);
    seek_slider->value(0.0);
    seek_slider->when(FL_WHEN_RELEASE);
    seek_slider->callback(seek_cb);

    time_label = new Fl_Box(12, 79, 150, 20, "0.0 / 0.0 sec");
    time_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    Fl_Button *previous = new Fl_Button(12, 108, 58, 28, "Previous");
    previous->callback(previous_cb);
    play_button = new Fl_Button(76, 108, 58, 28, "Play");
    play_button->callback(play_cb);
    Fl_Button *stop = new Fl_Button(140, 108, 48, 28, "Stop");
    stop->callback(stop_cb);
    Fl_Button *next = new Fl_Button(194, 108, 48, 28, "Next");
    next->callback(next_cb);

    mute_button = new Fl_Button(12, 151, 58, 26, "Mute");
    mute_button->callback(mute_cb);
    volume_slider = new Fl_Slider(82, 154, 266, 20);
    volume_slider->type(FL_HOR_NICE_SLIDER);
    volume_slider->bounds(0.0, 100.0);
    volume_slider->value(player_get_volume());
    volume_slider->callback(volume_cb);

    main_window->end();
    main_window->size_range(360, 190, 360, 190);
}

} // namespace

int main(int argc, char **argv)
{
    build_interface();

    if (argc > 1) {
        if (player_open(argv[1]) == 0)
            player_play();
    }

    main_window->show(argc, argv);
    Fl::add_timeout(0.1, update_interface);
    const int result = Fl::run();

    Fl::remove_timeout(update_interface);
    player_close();
    delete about_window;
    delete main_window;
    return result;
}
