#include "gui.h"

#include "daemon.h"
#include "log.h"
#include "wl/wayclick_wl.h"

#include <gtk/gtk.h>

typedef struct {
    WcConfig cfg;
    GtkWidget *win;
    GtkWidget *lbl_header_status;
    GtkWidget *spin_h, *spin_m, *spin_s, *spin_ms;
    GtkWidget *combo_btn, *combo_type;
    GtkWidget *sw_repeat, *spin_repeat;
    GtkWidget *sw_custom, *spin_x, *spin_y;
    GtkWidget *sw_random, *spin_random;
    GtkWidget *sw_hold, *spin_hold;
    GtkWidget *btn_pick;
    GtkWidget *btn_start, *btn_stop;
    wayclick_pick *pick;
    guint pick_timer;
    guint state_timer;
    guint watch_timer;
    int state_tries;
    bool stopping;
    bool daemon_running;
} AppWidgets;

static const char *app_css =
    ".compact-spin { min-width: 48px; }"
    ".option-switch { margin: 0; }"
    ".settings-row { padding: 6px 10px; }";

static void apply_css(GtkWidget *widget) {
    GdkDisplay *display = gtk_widget_get_display(widget);
    if (!display)
        return;
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, app_css);
    gtk_style_context_add_provider_for_display(
        display,
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static GtkWidget *compact_spin(int min, int max, int step) {
    GtkWidget *spin = gtk_spin_button_new_with_range(min, max, step);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(spin), TRUE);
    gtk_widget_add_css_class(spin, "compact-spin");
    return spin;
}

static GtkWidget *option_switch(void) {
    GtkWidget *sw = gtk_switch_new();
    gtk_widget_add_css_class(sw, "option-switch");
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(sw, FALSE);
    return sw;
}

static GtkWidget *settings_row(const char *label, GtkWidget *control) {
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(box, "settings-row");

    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_hexpand(lbl, TRUE);
    gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), lbl);
    gtk_box_append(GTK_BOX(box), control);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    return row;
}

static GtkWidget *new_settings_list(void) {
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    return list;
}

static void read_widgets(AppWidgets *app) {
    WcConfig *c = &app->cfg;
    c->hours = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_h));
    c->minutes = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_m));
    c->seconds = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_s));
    c->milliseconds = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_ms));

    switch (gtk_drop_down_get_selected(GTK_DROP_DOWN(app->combo_btn))) {
    case 1: c->button = WC_BTN_RIGHT; break;
    case 2: c->button = WC_BTN_MIDDLE; break;
    default: c->button = WC_BTN_LEFT; break;
    }
    c->click_type = gtk_drop_down_get_selected(GTK_DROP_DOWN(app->combo_type)) == 1
        ? WC_CLICK_DOUBLE : WC_CLICK_SINGLE;

    c->repeat_count = gtk_switch_get_active(GTK_SWITCH(app->sw_repeat))
        ? gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_repeat)) : 0;

    c->custom_location = gtk_switch_get_active(GTK_SWITCH(app->sw_custom));
    c->x = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_x));
    c->y = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_y));

    c->random_interval = gtk_switch_get_active(GTK_SWITCH(app->sw_random));
    c->random_ms = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_random));

    c->hold = gtk_switch_get_active(GTK_SWITCH(app->sw_hold));
    c->hold_ms = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->spin_hold));
}

static void write_widgets(AppWidgets *app) {
    const WcConfig *c = &app->cfg;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_h), c->hours);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_m), c->minutes);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_s), c->seconds);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_ms), c->milliseconds);

    gtk_drop_down_set_selected(GTK_DROP_DOWN(app->combo_btn), (guint)c->button);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(app->combo_type),
        c->click_type == WC_CLICK_DOUBLE ? 1u : 0u);

    bool rep = c->repeat_count > 0;
    gtk_switch_set_active(GTK_SWITCH(app->sw_repeat), rep);
    gtk_widget_set_sensitive(app->spin_repeat, rep);
    if (rep)
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_repeat), c->repeat_count);

    gtk_switch_set_active(GTK_SWITCH(app->sw_custom), c->custom_location);
    gtk_widget_set_sensitive(app->spin_x, c->custom_location);
    gtk_widget_set_sensitive(app->spin_y, c->custom_location);
    gtk_widget_set_sensitive(app->btn_pick, c->custom_location);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_x), c->x);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_y), c->y);

    gtk_switch_set_active(GTK_SWITCH(app->sw_random), c->random_interval);
    gtk_widget_set_sensitive(app->spin_random, c->random_interval);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_random), c->random_ms);

    gtk_switch_set_active(GTK_SWITCH(app->sw_hold), c->hold);
    gtk_widget_set_sensitive(app->spin_hold, c->hold);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_hold), c->hold_ms);
}

static void state_timer_stop(AppWidgets *app) {
    if (app->state_timer) {
        g_source_remove(app->state_timer);
        app->state_timer = 0;
    }
    app->state_tries = 0;
    app->stopping = false;
}

static void set_status_label(AppWidgets *app, const char *text, const char *css_class) {
    gtk_label_set_text(GTK_LABEL(app->lbl_header_status), text);
    gtk_widget_remove_css_class(app->lbl_header_status, "success");
    gtk_widget_remove_css_class(app->lbl_header_status, "warning");
    if (css_class && css_class[0])
        gtk_widget_add_css_class(app->lbl_header_status, css_class);
}

static void refresh_status(AppWidgets *app) {
    app->daemon_running = wc_daemon_is_running();
    if (app->daemon_running) {
        pid_t pid = wc_daemon_pid();
        g_autofree char *text = g_strdup_printf("Running · pid %d", (int)pid);
        set_status_label(app, text, "success");
        gtk_widget_set_sensitive(app->btn_start, FALSE);
        gtk_widget_set_sensitive(app->btn_stop, TRUE);
    } else {
        set_status_label(app, "Idle", "");
        gtk_widget_set_sensitive(app->btn_start, TRUE);
        gtk_widget_set_sensitive(app->btn_stop, FALSE);
        state_timer_stop(app);
    }
}

static gboolean poll_daemon_state(gpointer data) {
    AppWidgets *app = data;

    if (app->stopping) {
        if (!wc_daemon_is_running()) {
            wc_log("stopped");
            refresh_status(app);
            return G_SOURCE_REMOVE;
        }
        if (++app->state_tries > 80) {
            pid_t pid = wc_daemon_pid();
            if (pid > 0)
                kill(pid, SIGKILL);
            wc_log("force-stopped");
            refresh_status(app);
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }

    if (wc_daemon_is_running()) {
        refresh_status(app);
        return G_SOURCE_REMOVE;
    }
    if (++app->state_tries > 50) {
        wc_log("failed to start daemon");
        refresh_status(app);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void state_timer_start(AppWidgets *app, bool stopping) {
    state_timer_stop(app);
    app->stopping = stopping;
    app->state_timer = g_timeout_add(50, poll_daemon_state, app);
}

static gboolean watch_daemon_state(gpointer data) {
    AppWidgets *app = data;
    if (app->state_timer)
        return G_SOURCE_CONTINUE;

    bool running = wc_daemon_is_running();
    if (running != app->daemon_running)
        refresh_status(app);
    return G_SOURCE_CONTINUE;
}

static void watch_timer_start(AppWidgets *app) {
    if (!app->watch_timer)
        app->watch_timer = g_timeout_add(500, watch_daemon_state, app);
}

static void watch_timer_stop(AppWidgets *app) {
    if (app->watch_timer) {
        g_source_remove(app->watch_timer);
        app->watch_timer = 0;
    }
}

static void on_switch_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    gtk_widget_set_sensitive(GTK_WIDGET(data), gtk_switch_get_active(GTK_SWITCH(obj)));
}

static void on_custom_switch(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    AppWidgets *app = data;
    gboolean on = gtk_switch_get_active(GTK_SWITCH(obj));
    gtk_widget_set_sensitive(app->spin_x, on);
    gtk_widget_set_sensitive(app->spin_y, on);
    gtk_widget_set_sensitive(app->btn_pick, on);
}

static void pick_finish(AppWidgets *app, int rc) {
    if (app->pick_timer) {
        g_source_remove(app->pick_timer);
        app->pick_timer = 0;
    }

    gtk_widget_remove_css_class(app->btn_pick, "suggested-action");
    gtk_widget_set_sensitive(app->btn_pick, gtk_switch_get_active(GTK_SWITCH(app->sw_custom)));

    if (rc == 1) {
        int32_t x = 0, y = 0;
        wayclick_wl_pick_get_result(app->pick, &x, &y);
        wc_log("picked position %d, %d", x, y);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_x), x);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_y), y);
        gtk_switch_set_active(GTK_SWITCH(app->sw_custom), TRUE);
    } else if (rc == -2) {
        wc_log("pick cancelled");
    } else {
        wc_log("could not pick position (needs layer-shell)");
    }

    wayclick_wl_pick_end(app->pick);
    app->pick = NULL;
}

static gboolean pick_tick(gpointer data) {
    AppWidgets *app = data;
    if (!app->pick)
        return G_SOURCE_REMOVE;

    int rc = wayclick_wl_pick_step(app->pick);
    if (rc == 0)
        return G_SOURCE_CONTINUE;

    pick_finish(app, rc);
    return G_SOURCE_REMOVE;
}

static void on_pick(GtkButton *btn, gpointer data) {
    (void)btn;
    AppWidgets *app = data;
    if (app->pick)
        return;

    app->pick = wayclick_wl_pick_begin(120000);
    if (!app->pick) {
        wc_log("could not start position picker");
        return;
    }

    gtk_widget_add_css_class(app->btn_pick, "suggested-action");
    gtk_widget_set_sensitive(app->btn_pick, FALSE);
    wc_log("click on screen to pick position (Esc to cancel)");
    app->pick_timer = g_timeout_add(16, pick_tick, app);
}

static void on_start(GtkButton *btn, gpointer data) {
    (void)btn;
    AppWidgets *app = data;
    read_widgets(app);
    wc_log("starting");
    set_status_label(app, "Starting…", "warning");
    gtk_widget_set_sensitive(app->btn_start, FALSE);
    gtk_widget_set_sensitive(app->btn_stop, FALSE);
    if (wc_daemon_start_async(&app->cfg) != 0)
        wc_log("could not fork daemon");
    state_timer_start(app, false);
}

static void on_stop(GtkButton *btn, gpointer data) {
    (void)btn;
    AppWidgets *app = data;
    if (!wc_daemon_is_running()) {
        refresh_status(app);
        return;
    }
    wc_log("stopping");
    set_status_label(app, "Stopping…", "warning");
    gtk_widget_set_sensitive(app->btn_start, FALSE);
    gtk_widget_set_sensitive(app->btn_stop, FALSE);
    wc_daemon_request_stop();
    state_timer_start(app, true);
}

static void on_settings(GSimpleAction *action, GVariant *param, gpointer data) {
    (void)action;
    (void)param;
    (void)data;
    g_autofree char *path = wc_config_path();
    g_autoptr(GError) err = NULL;
    g_app_info_launch_default_for_uri(g_filename_to_uri(path, NULL, NULL), NULL, &err);
    if (err)
        g_warning("%s", err->message);
}

static GtkWidget *section_label(const char *text) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_add_css_class(lbl, "heading");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_margin_top(lbl, 4);
    gtk_widget_set_margin_bottom(lbl, 2);
    return lbl;
}

static GtkWidget *build_main_form(AppWidgets *app) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

    gtk_box_append(GTK_BOX(box), section_label("Timing"));
    app->spin_h = compact_spin(0, 99, 1);
    app->spin_m = compact_spin(0, 59, 1);
    app->spin_s = compact_spin(0, 59, 1);
    app->spin_ms = compact_spin(0, 9999, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->spin_ms), 100);
    GtkWidget *interval = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(interval, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(interval), app->spin_h);
    gtk_box_append(GTK_BOX(interval), gtk_label_new("h"));
    gtk_box_append(GTK_BOX(interval), app->spin_m);
    gtk_box_append(GTK_BOX(interval), gtk_label_new("m"));
    gtk_box_append(GTK_BOX(interval), app->spin_s);
    gtk_box_append(GTK_BOX(interval), gtk_label_new("s"));
    gtk_box_append(GTK_BOX(interval), app->spin_ms);
    gtk_box_append(GTK_BOX(interval), gtk_label_new("ms"));
    gtk_box_append(GTK_BOX(box), interval);

    gtk_box_append(GTK_BOX(box), section_label("Click"));
    GtkWidget *click_list = new_settings_list();
    const char *buttons[] = {"Left", "Right", "Middle", NULL};
    app->combo_btn = gtk_drop_down_new_from_strings(buttons);
    gtk_widget_set_size_request(app->combo_btn, 120, -1);
    const char *types[] = {"Single", "Double", NULL};
    app->combo_type = gtk_drop_down_new_from_strings(types);
    gtk_widget_set_size_request(app->combo_type, 120, -1);
    gtk_list_box_append(GTK_LIST_BOX(click_list), settings_row("Button", app->combo_btn));
    gtk_list_box_append(GTK_LIST_BOX(click_list), settings_row("Type", app->combo_type));

    app->sw_repeat = option_switch();
    app->spin_repeat = compact_spin(1, 999999, 1);
    gtk_widget_set_sensitive(app->spin_repeat, FALSE);
    g_signal_connect(app->sw_repeat, "notify::active", G_CALLBACK(on_switch_active), app->spin_repeat);
    GtkWidget *repeat = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(repeat), app->sw_repeat);
    gtk_box_append(GTK_BOX(repeat), app->spin_repeat);
    gtk_box_append(GTK_BOX(repeat), gtk_label_new("clicks"));
    gtk_list_box_append(GTK_LIST_BOX(click_list), settings_row("Repeat", repeat));
    gtk_box_append(GTK_BOX(box), click_list);

    gtk_box_append(GTK_BOX(box), section_label("Options"));
    GtkWidget *opt_list = new_settings_list();

    app->sw_custom = option_switch();
    g_signal_connect(app->sw_custom, "notify::active", G_CALLBACK(on_custom_switch), app);
    app->spin_x = compact_spin(0, 99999, 1);
    app->spin_y = compact_spin(0, 99999, 1);
    gtk_widget_set_sensitive(app->spin_x, FALSE);
    gtk_widget_set_sensitive(app->spin_y, FALSE);
    app->btn_pick = gtk_button_new_from_icon_name("find-location-symbolic");
    gtk_widget_set_tooltip_text(app->btn_pick, "Pick position on screen");
    gtk_widget_set_sensitive(app->btn_pick, FALSE);
    g_signal_connect(app->btn_pick, "clicked", G_CALLBACK(on_pick), app);
    GtkWidget *pos = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(pos), app->sw_custom);
    gtk_box_append(GTK_BOX(pos), app->spin_x);
    gtk_box_append(GTK_BOX(pos), gtk_label_new(","));
    gtk_box_append(GTK_BOX(pos), app->spin_y);
    gtk_box_append(GTK_BOX(pos), app->btn_pick);
    gtk_list_box_append(GTK_LIST_BOX(opt_list), settings_row("Fixed position", pos));

    app->sw_random = option_switch();
    app->spin_random = compact_spin(0, 9999, 1);
    gtk_widget_set_sensitive(app->spin_random, FALSE);
    g_signal_connect(app->sw_random, "notify::active", G_CALLBACK(on_switch_active), app->spin_random);
    GtkWidget *rand_ctrl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(rand_ctrl), app->sw_random);
    gtk_box_append(GTK_BOX(rand_ctrl), app->spin_random);
    gtk_box_append(GTK_BOX(rand_ctrl), gtk_label_new("ms"));
    gtk_list_box_append(GTK_LIST_BOX(opt_list), settings_row("Random jitter", rand_ctrl));

    app->sw_hold = option_switch();
    app->spin_hold = compact_spin(0, 9999, 1);
    gtk_widget_set_sensitive(app->spin_hold, FALSE);
    g_signal_connect(app->sw_hold, "notify::active", G_CALLBACK(on_switch_active), app->spin_hold);
    GtkWidget *hold_ctrl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(hold_ctrl), app->sw_hold);
    gtk_box_append(GTK_BOX(hold_ctrl), app->spin_hold);
    gtk_box_append(GTK_BOX(hold_ctrl), gtk_label_new("ms"));
    gtk_list_box_append(GTK_LIST_BOX(opt_list), settings_row("Hold", hold_ctrl));

    gtk_box_append(GTK_BOX(box), opt_list);
    return box;
}

static GtkWidget *build_header(AppWidgets *app, GtkApplication *gapp) {
    GtkWidget *header = gtk_header_bar_new();

    GtkWidget *title = gtk_label_new("wayclick");
    gtk_widget_add_css_class(title, "title");
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), title);

    app->lbl_header_status = gtk_label_new("Idle");
    gtk_widget_add_css_class(app->lbl_header_status, "dim-label");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), app->lbl_header_status);

    app->btn_stop = gtk_button_new_with_mnemonic("_Stop");
    gtk_widget_add_css_class(app->btn_stop, "destructive-action");
    g_signal_connect(app->btn_stop, "clicked", G_CALLBACK(on_stop), app);

    app->btn_start = gtk_button_new_with_mnemonic("_Start");
    gtk_widget_add_css_class(app->btn_start, "suggested-action");
    g_signal_connect(app->btn_start, "clicked", G_CALLBACK(on_start), app);

    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app->btn_stop);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app->btn_start);

    GMenu *menu = g_menu_new();
    g_menu_append(menu, "Open config file", "app.open-config");

    GtkWidget *menu_btn = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_btn), "open-menu-symbolic");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(menu_btn), G_MENU_MODEL(menu));
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), menu_btn);

    GSimpleAction *open_cfg = g_simple_action_new("open-config", NULL);
    g_signal_connect(open_cfg, "activate", G_CALLBACK(on_settings), app);
    g_action_map_add_action(G_ACTION_MAP(gapp), G_ACTION(open_cfg));

    return header;
}

static void on_activate(GtkApplication *gapp, gpointer user_data) {
    (void)user_data;
    AppWidgets *app = g_object_get_data(G_OBJECT(gapp), "app");
    wc_config_load(&app->cfg);

    app->win = gtk_application_window_new(gapp);
    gtk_window_set_title(GTK_WINDOW(app->win), "wayclick");
    gtk_window_set_default_size(GTK_WINDOW(app->win), 380, 380);
    gtk_window_set_resizable(GTK_WINDOW(app->win), FALSE);

    apply_css(app->win);

    GtkWidget *header = build_header(app, gapp);
    gtk_window_set_titlebar(GTK_WINDOW(app->win), header);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(root, 14);
    gtk_widget_set_margin_end(root, 14);
    gtk_widget_set_margin_top(root, 14);
    gtk_widget_set_margin_bottom(root, 14);

    gtk_box_append(GTK_BOX(root), build_main_form(app));

    gtk_window_set_child(GTK_WINDOW(app->win), root);

    write_widgets(app);
    refresh_status(app);
    watch_timer_start(app);
    gtk_window_present(GTK_WINDOW(app->win));
}

int wc_gui_run(int argc, char **argv) {
    setvbuf(stderr, NULL, _IOLBF, 0);

    AppWidgets *app = g_new0(AppWidgets, 1);
    wc_config_defaults(&app->cfg);

    GtkApplication *gapp = gtk_application_new("io.github.lysec.wayclick", G_APPLICATION_DEFAULT_FLAGS);
    g_object_set_data(G_OBJECT(gapp), "app", app);
    g_signal_connect(gapp, "activate", G_CALLBACK(on_activate), NULL);
    int status = g_application_run(G_APPLICATION(gapp), argc, argv);

    if (app->pick) {
        wayclick_wl_pick_end(app->pick);
        app->pick = NULL;
    }
    wayclick_wl_pick_position_cancel();
    state_timer_stop(app);
    watch_timer_stop(app);
    g_object_unref(gapp);
    g_free(app);
    return status;
}
