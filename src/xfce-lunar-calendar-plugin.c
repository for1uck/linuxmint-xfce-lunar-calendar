/* xfce-lunar-calendar: Xfce 面板「时钟 + 农历 + 农历月历弹窗」插件
 *
 * 面板部分保持系统原时钟的两行版式：
 *   17:25                     Sans Bold 8
 *   2026-12-18 冬月初十        Sans 8
 * 点击面板项弹出月历：每天下方显示农历日 / 二十四节气 / 节日，
 * 节日红色、节气青色、今天高亮，可翻月、回到今天。
 *
 * 农历算法与数据移植自 https://github.com/xueke114/cinnamon-lunar-calendar
 * （位表压缩算法，1900-2100；数据由 lunar-javascript 6tail, MIT 生成）。
 *
 * 编译：
 *   cc -O2 -fPIC -shared -o liblunarcalendar.so xfce-lunar-calendar-plugin.c \
 *      $(pkg-config --cflags --libs libxfce4panel-2.0 libxfce4ui-2 gtk+-3.0)
 */

#include <gtk/gtk.h>
#include <libxfce4panel/libxfce4panel.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#include "lunar_data.h"

#define TIME_FONT "Sans Bold 8"
#define DATE_FONT "Sans 8"
#define ACCENT_COLOR "#3584e4"
#define MUTED_COLOR "#9aa0a6"
#define FEST_COLOR "#e01b24"
#define TERM_COLOR "#1c9c8a"

static const char *LUNAR_MONTHS[12] = {
    "正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊"
};
static const char *LUNAR_DAYS[30] = {
    "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"
};
static const char *GAN[10] = { "甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸" };
static const char *ZHI[12] = { "子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥" };
static const char *ZODIAC[12] = { "鼠", "牛", "虎", "兔", "龙", "蛇", "马", "羊", "猴", "鸡", "狗", "猪" };
static const char *TERMS[24] = {
    "小寒", "大寒", "立春", "雨水", "惊蛰", "春分", "清明", "谷雨",
    "立夏", "小满", "芒种", "夏至", "小暑", "大暑", "立秋", "处暑",
    "白露", "秋分", "寒露", "霜降", "立冬", "小雪", "大雪", "冬至"
};
static const char *WEEKDAYS[7] = {
    "星期一", "星期二", "星期三", "星期四", "星期五", "星期六", "星期日"
};
static const char *WEEKDAYS_SHORT[7] = { "一", "二", "三", "四", "五", "六", "日" };
static const char *MONTH_NAMES_CN[12] = {
    "一月", "二月", "三月", "四月", "五月", "六月",
    "七月", "八月", "九月", "十月", "十一月", "十二月"
};

static const struct { int month, day; const char *name; } SOLAR_FESTIVALS[] = {
    {1, 1, "元旦"}, {3, 8, "妇女节"}, {3, 12, "植树节"}, {5, 1, "劳动节"},
    {5, 4, "青年节"}, {6, 1, "儿童节"}, {7, 1, "建党节"}, {8, 1, "建军节"},
    {9, 10, "教师节"}, {10, 1, "国庆节"},
};
static const struct { int month, day; const char *name; } LUNAR_FESTIVALS[] = {
    {1, 1, "春节"}, {1, 15, "元宵节"}, {2, 2, "龙抬头"}, {3, 3, "上巳节"},
    {5, 5, "端午节"}, {7, 7, "七夕节"}, {7, 15, "中元节"}, {8, 15, "中秋节"},
    {9, 9, "重阳节"}, {12, 8, "腊八节"},
};

typedef struct {
    int year, month, day, is_leap;
    char year_cn[16];
    const char *zodiac;
    char month_cn[16];
    const char *day_cn;
} lunar_t;

typedef struct {
    XfcePanelPlugin *plugin;
    GtkWidget *ebox, *time_label, *date_label;
    GtkWidget *popup_window, *grid;
    GtkWidget *year_label, *month_label;
    GtkWidget *prev_year_btn, *next_year_btn;
    GtkWidget *prev_month_btn, *next_month_btn, *today_btn;
    int view_year, view_month;
    int sel_year, sel_month, sel_day;
    guint timer;
    char last_minute[8];
} lunar_plugin_t;

/* ---------- 农历核心 ---------- */

static int days_from_civil(int y, unsigned m, unsigned d)
{
    int era;
    unsigned yoe, doy, doe;

    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (unsigned)(y - era * 400);
    doy = (153u * (m + (m > 2 ? -3u : 9u)) + 2u) / 5u + d - 1u;
    doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int)doe - 719468;
}

static void civil_from_days(int z, int *y, int *m, int *d)
{
    int era, yy;
    unsigned doe, yoe, doy, mp, dd, mm;

    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = (unsigned)(z - era * 146097);
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    yy = (int)yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    dd = doy - (153 * mp + 2) / 5 + 1;
    mm = mp + (mp < 10 ? 3 : -9);
    *y = yy + (mm <= 2);
    *m = (int)mm;
    *d = (int)dd;
}

/* 0 = 星期一 */
static int weekday_index(int y, int m, int d)
{
    return ((days_from_civil(y, (unsigned)m, (unsigned)d) % 7) + 7 + 3) % 7;
}

static int leap_month(int year)
{
    if (year < LUNAR_YEAR_MIN || year > LUNAR_YEAR_MAX)
        return 0;
    return LUNAR_INFO[year - LUNAR_YEAR_MIN] & 0xF;
}

static int month_bit(int year, int index)
{
    return (LUNAR_INFO[year - LUNAR_YEAR_MIN] >> (4 + index)) & 0x1;
}

static int lunar_month_index(int year, int month, int is_leap)
{
    int leap = leap_month(year);

    if (is_leap)
        return leap;
    return month - 1 + (leap > 0 && month > leap ? 1 : 0);
}

static int lunar_month_days(int year, int month, int is_leap)
{
    return month_bit(year, lunar_month_index(year, month, is_leap)) ? 30 : 29;
}

static int lunar_year_days(int year)
{
    int total = 0, m;

    for (m = 1; m <= 12; m++)
        total += lunar_month_days(year, m, 0);
    if (leap_month(year))
        total += lunar_month_days(year, leap_month(year), 1);
    return total;
}

static int solar_to_lunar(int y, int m, int d, lunar_t *out)
{
    int offset, year, rest, leap, month, is_leap;

    offset = days_from_civil(y, (unsigned)m, (unsigned)d)
             - days_from_civil(1900, 1, 31);
    if (offset < 0)
        return 0;

    year = LUNAR_YEAR_MIN;
    rest = offset;
    while (year <= LUNAR_YEAR_MAX) {
        int yd = lunar_year_days(year);
        if (rest < yd)
            break;
        rest -= yd;
        year++;
    }
    if (year > LUNAR_YEAR_MAX)
        return 0;

    leap = leap_month(year);
    month = 1;
    is_leap = 0;
    for (;;) {
        int md = lunar_month_days(year, month, is_leap);
        if (rest < md)
            break;
        rest -= md;
        if (!is_leap && month == leap)
            is_leap = 1;
        else {
            month++;
            is_leap = 0;
        }
    }

    out->year = year;
    out->month = month;
    out->day = rest + 1;
    out->is_leap = is_leap;
    snprintf(out->year_cn, sizeof(out->year_cn), "%s%s年",
             GAN[(year - 4) % 10], ZHI[(year - 4) % 12]);
    out->zodiac = ZODIAC[(year - 4) % 12];
    snprintf(out->month_cn, sizeof(out->month_cn), "%s%s月",
             is_leap ? "闰" : "", LUNAR_MONTHS[month - 1]);
    out->day_cn = LUNAR_DAYS[rest];
    return 1;
}

static const char *term_name(int y, int m, int d)
{
    const char *row;
    int n;

    if (y < LUNAR_YEAR_MIN || y > LUNAR_YEAR_MAX)
        return NULL;
    row = TERM_DAYS[y - LUNAR_YEAR_MIN];
    for (n = (m - 1) * 2; n <= (m - 1) * 2 + 1; n++) {
        char hex[3] = { row[n * 2], row[n * 2 + 1], 0 };
        if ((int)strtol(hex, NULL, 16) == d)
            return TERMS[n];
    }
    return NULL;
}


/* 当天节日（公历 + 农历 + 除夕 + 清明），返回个数 */
static int collect_festivals(int y, int m, int d, const lunar_t *lunar,
                             const char **names, int max)
{
    int count = 0;
    size_t i;

    for (i = 0; i < G_N_ELEMENTS(SOLAR_FESTIVALS); i++) {
        if (SOLAR_FESTIVALS[i].month == m && SOLAR_FESTIVALS[i].day == d
                && count < max)
            names[count++] = SOLAR_FESTIVALS[i].name;
    }
    if (lunar && !lunar->is_leap) {
        for (i = 0; i < G_N_ELEMENTS(LUNAR_FESTIVALS); i++) {
            if (LUNAR_FESTIVALS[i].month == lunar->month
                    && LUNAR_FESTIVALS[i].day == lunar->day && count < max)
                names[count++] = LUNAR_FESTIVALS[i].name;
        }
        if (lunar->month == 12 && lunar->day == lunar_month_days(lunar->year, 12, 0)
                && count < max)
            names[count++] = "除夕";
    }
    if (term_name(y, m, d) && strcmp(term_name(y, m, d), "清明") == 0
            && count < max)
        names[count++] = "清明节";
    return count;
}

/* ---------- 文案拼装 ---------- */

/* 面板附加内容：节日 > 节气 > 农历日 */
static void build_panel_text(int y, int m, int d, char *out, size_t size)
{
    lunar_t lunar;
    const char *fests[8];
    int nfests = collect_festivals(y, m, d,
                                   solar_to_lunar(y, m, d, &lunar) ? &lunar : NULL,
                                   fests, 8);
    const char *term = term_name(y, m, d);

    out[0] = '\0';
    if (nfests > 0)
        snprintf(out, size, " %s", fests[0]);
    else if (term)
        snprintf(out, size, " %s", term);
    else if (solar_to_lunar(y, m, d, &lunar))
        snprintf(out, size, " %s%s", lunar.month_cn, lunar.day_cn);
}

/* 悬浮提示：冬月初十 星期五 18 十二月 2026 */
static char *build_tooltip(int y, int m, int d)
{
    lunar_t lunar;

    if (!solar_to_lunar(y, m, d, &lunar))
        return g_strdup_printf("%s %d %s %d",
                               WEEKDAYS[weekday_index(y, m, d)],
                               d, MONTH_NAMES_CN[m - 1], y);
    return g_strdup_printf("%s%s %s %d %s %d",
                           lunar.month_cn, lunar.day_cn,
                           WEEKDAYS[weekday_index(y, m, d)],
                           d, MONTH_NAMES_CN[m - 1], y);
}

/* ---------- 面板 ---------- */

static void update_panel(lunar_plugin_t *p)
{
    time_t now = time(NULL);
    struct tm tm;
    char time_text[16], date_text[32], extra[64], full[128];

    localtime_r(&now, &tm);
    strftime(time_text, sizeof(time_text), "%H:%M", &tm);
    if (strcmp(time_text, p->last_minute) != 0) {
        char *tip;

        g_strlcpy(p->last_minute, time_text, sizeof(p->last_minute));
        strftime(date_text, sizeof(date_text), "%m-%d", &tm);
        build_panel_text(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                         extra, sizeof(extra));
        g_snprintf(full, sizeof(full), "%s%s", date_text, extra);

        gtk_label_set_text(GTK_LABEL(p->time_label), time_text);
        gtk_label_set_text(GTK_LABEL(p->date_label), full);

        tip = build_tooltip(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
        gtk_widget_set_tooltip_markup(p->ebox, tip);
        g_free(tip);
    }
}

static gboolean on_timer(gpointer data)
{
    update_panel((lunar_plugin_t *)data);
    return G_SOURCE_CONTINUE;
}

/* ---------- 月历弹窗 ---------- */

static GtkWidget *make_label(const char *markup, GtkAlign align)
{
    GtkWidget *label = gtk_label_new(NULL);

    gtk_label_set_markup(GTK_LABEL(label), markup);
    gtk_widget_set_halign(label, align);
    return label;
}

static GtkWidget *make_clickable(const char *markup, GCallback cb, gpointer data)
{
    GtkWidget *eb = gtk_event_box_new();
    GtkWidget *label = make_label(markup, GTK_ALIGN_CENTER);

    gtk_widget_set_margin_start(label, 5);
    gtk_widget_set_margin_end(label, 5);
    gtk_widget_set_margin_top(label, 2);
    gtk_widget_set_margin_bottom(label, 2);
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(eb), TRUE);
    gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK);
    gtk_container_add(GTK_CONTAINER(eb), label);
    g_signal_connect(eb, "button-press-event", G_CALLBACK(cb), data);
    return eb;
}

static void update_nav(lunar_plugin_t *p)
{
    gtk_label_set_markup(GTK_LABEL(p->year_label),
                         g_strdup_printf("<span font=\"Sans Bold 10\">%d</span>",
                                         p->view_year));
    gtk_label_set_markup(GTK_LABEL(p->month_label),
                         g_strdup_printf("<span font=\"Sans Bold 10\">%s</span>",
                                         MONTH_NAMES_CN[p->view_month - 1]));
}

static void show_popup_content(lunar_plugin_t *p)
{
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(p->popup_window));

    if (child)
        gtk_widget_show_all(child);
}

static void rebuild_calendar(lunar_plugin_t *p);

static gboolean on_cell_click(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)event;
    p->sel_year = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "lc-y"));
    p->sel_month = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "lc-m"));
    p->sel_day = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "lc-d"));
    rebuild_calendar(p);
    return TRUE;
}

static void rebuild_calendar(lunar_plugin_t *p)
{
    GList *children, *l;
    GtkWidget *cell, *box, *label;
    char sub[64];
    int i, y, m, d, today_y, today_m, today_d;
    time_t now;
    struct tm tm_now;
    int first_wday, offset;

    update_nav(p);

    children = gtk_container_get_children(GTK_CONTAINER(p->grid));
    for (l = children; l != NULL; l = l->next)
        gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(children);

    for (i = 0; i < 7; i++) {
        char wm[64];
        g_snprintf(wm, sizeof(wm), "<span font=\"Sans 9\" foreground=\"%s\">%s</span>",
                   MUTED_COLOR, WEEKDAYS_SHORT[i]);
        gtk_grid_attach(GTK_GRID(p->grid), make_label(wm, GTK_ALIGN_CENTER),
                        i, 0, 1, 1);
    }

    now = time(NULL);
    localtime_r(&now, &tm_now);
    today_y = tm_now.tm_year + 1900;
    today_m = tm_now.tm_mon + 1;
    today_d = tm_now.tm_mday;

    first_wday = weekday_index(p->view_year, p->view_month, 1);
    offset = days_from_civil(p->view_year, (unsigned)p->view_month, 1)
             - first_wday;   /* 网格第一天 */

    for (i = 0; i < 42; i++) {
        lunar_t lunar;
        const char *fests[8];
        int nfests, in_month, is_today;
        const char *term;
        const char *sub_color = NULL;
        int sub_bold = 0;
        char day_markup[128];

        civil_from_days(offset + i, &y, &m, &d);
        in_month = (y == p->view_year && m == p->view_month);
        is_today = (y == today_y && m == today_m && d == today_d);
        term = term_name(y, m, d);
        nfests = collect_festivals(y, m, d,
                                   solar_to_lunar(y, m, d, &lunar) ? &lunar : NULL,
                                   fests, 8);

        /* 格子内文字优先级：节日 > 节气 > 农历日（初一显示月名） */
        sub[0] = '\0';
        if (nfests > 0) {
            g_strlcpy(sub, fests[0], sizeof(sub));
            sub_color = FEST_COLOR;
            sub_bold = 1;
        } else if (term) {
            g_strlcpy(sub, term, sizeof(sub));
            sub_color = TERM_COLOR;
        } else if (solar_to_lunar(y, m, d, &lunar)) {
            if (lunar.day == 1)
                g_strlcpy(sub, lunar.month_cn, sizeof(sub));
            else
                g_strlcpy(sub, lunar.day_cn, sizeof(sub));
        }

        if (!in_month)
            sub_color = "#6b6b6b";

        cell = gtk_event_box_new();
        gtk_event_box_set_visible_window(GTK_EVENT_BOX(cell), TRUE);
        gtk_widget_add_events(cell, GDK_BUTTON_PRESS_MASK);
        gtk_style_context_add_class(gtk_widget_get_style_context(cell), "lc-cell");
        if (is_today)
            gtk_style_context_add_class(gtk_widget_get_style_context(cell), "lc-today");
        else if (y == p->sel_year && m == p->sel_month && d == p->sel_day)
            gtk_style_context_add_class(gtk_widget_get_style_context(cell), "lc-sel");
        g_object_set_data(G_OBJECT(cell), "lc-y", GINT_TO_POINTER(y));
        g_object_set_data(G_OBJECT(cell), "lc-m", GINT_TO_POINTER(m));
        g_object_set_data(G_OBJECT(cell), "lc-d", GINT_TO_POINTER(d));
        g_signal_connect(cell, "button-press-event", G_CALLBACK(on_cell_click), p);
        box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_size_request(box, 34, 36);
        gtk_container_add(GTK_CONTAINER(cell), box);
        gtk_grid_attach(GTK_GRID(p->grid), cell, i % 7, 1 + i / 7, 1, 1);

        if (in_month)
            g_snprintf(day_markup, sizeof(day_markup),
                       "<span font=\"Sans Bold 9\">%d</span>", d);
        else
            g_snprintf(day_markup, sizeof(day_markup),
                       "<span font=\"Sans Bold 9\" foreground=\"%s\">%d</span>",
                       "#6b6b6b", d);
        label = make_label(day_markup, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);

        if (sub[0]) {
            char sub_markup[256];
            const char *color = sub_color ? sub_color : MUTED_COLOR;

            if (sub_bold)
                g_snprintf(sub_markup, sizeof(sub_markup),
                           "<span font=\"Sans Bold 7\" foreground=\"%s\">%s</span>",
                           color, sub);
            else
                g_snprintf(sub_markup, sizeof(sub_markup),
                           "<span font=\"Sans 7\" foreground=\"%s\">%s</span>",
                           color, sub);
            label = make_label(sub_markup, GTK_ALIGN_CENTER);
            gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
        }
    }

    show_popup_content(p);
}

static gboolean on_prev_year(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)w;
    (void)ev;
    if (p->view_year > LUNAR_YEAR_MIN)
        p->view_year--;
    rebuild_calendar(p);
    return TRUE;
}

static gboolean on_next_year(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)w;
    (void)ev;
    if (p->view_year < LUNAR_YEAR_MAX)
        p->view_year++;
    rebuild_calendar(p);
    return TRUE;
}

static gboolean on_prev_month(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)w;
    (void)ev;
    if (--p->view_month < 1) {
        p->view_month = 12;
        if (p->view_year > LUNAR_YEAR_MIN)
            p->view_year--;
    }
    rebuild_calendar(p);
    return TRUE;
}

static gboolean on_next_month(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)w;
    (void)ev;
    if (++p->view_month > 12) {
        p->view_month = 1;
        if (p->view_year < LUNAR_YEAR_MAX)
            p->view_year++;
    }
    rebuild_calendar(p);
    return TRUE;
}

static gboolean on_today(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;
    time_t now = time(NULL);
    struct tm tm;

    (void)w;
    (void)ev;
    localtime_r(&now, &tm);
    p->view_year = p->sel_year = tm.tm_year + 1900;
    p->view_month = p->sel_month = tm.tm_mon + 1;
    p->sel_day = tm.tm_mday;
    rebuild_calendar(p);
    return TRUE;
}

static void hide_popup(lunar_plugin_t *p)
{
    if (!gtk_widget_get_visible(p->popup_window))
        return;
    gtk_widget_hide(p->popup_window);
}

static void place_popup(lunar_plugin_t *p, gboolean use_real)
{
    GdkWindow *win = gtk_widget_get_window(p->ebox);
    GtkAllocation alloc;
    GdkMonitor *mon;
    GdkRectangle geo;
    GtkRequisition req;
    int wx = 0, wy = 0, x, y;

    if (win == NULL)
        return;
    {
        GtkWidget *toplevel = gtk_widget_get_toplevel(p->ebox);
        GdkWindow *top_win = gtk_widget_get_window(toplevel);
        gint tx = 0, ty = 0, rx = 0, ry = 0;

        if (top_win)
            gdk_window_get_origin(top_win, &tx, &ty);
        gtk_widget_translate_coordinates(p->ebox, toplevel, 0, 0, &rx, &ry);
        wx = tx + rx;
        wy = ty + ry;
    }
    gtk_widget_get_allocation(p->ebox, &alloc);
    if (use_real) {
        gtk_window_get_size(GTK_WINDOW(p->popup_window), &req.width, &req.height);
    } else {
        gtk_widget_get_preferred_size(p->popup_window, &req, NULL);
    }

    mon = gdk_display_get_monitor_at_window(gdk_display_get_default(), win);
    gdk_monitor_get_geometry(mon, &geo);

    x = wx + alloc.width / 2 - req.width / 2;
    if (wy + alloc.height / 2 > geo.y + geo.height / 2)
        y = wy - req.height - 6;
    else
        y = wy + alloc.height + 6;

    if (x + req.width > geo.x + geo.width)
        x = geo.x + geo.width - req.width;
    if (x < geo.x)
        x = geo.x;
    if (y < geo.y)
        y = geo.y;

    gtk_window_move(GTK_WINDOW(p->popup_window), x, y);
}

/* 抓取鼠标后，落在弹窗之外的点击会以窗外坐标送到这里 → 收起 */
static gboolean on_popup_button(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    lunar_plugin_t *p = data;
    GtkAllocation alloc;

    (void)w;
    gtk_widget_get_allocation(p->popup_window, &alloc);
    if (ev->x < 0 || ev->y < 0
            || ev->x >= alloc.width || ev->y >= alloc.height) {
        hide_popup(p);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_popup_focus_out(GtkWidget *w, GdkEvent *ev, gpointer data)
{
    (void)w;
    (void)ev;
    hide_popup((lunar_plugin_t *)data);
    return FALSE;
}

static gboolean on_popup_key(GtkWidget *w, GdkEventKey *ev, gpointer data)
{
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) {
        hide_popup((lunar_plugin_t *)data);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_panel_click(GtkWidget *w, GdkEventButton *event, gpointer data)
{
    lunar_plugin_t *p = data;
    time_t now = time(NULL);
    struct tm tm;
    GdkSeat *seat;

    (void)w;
    if (event->button != 1)
        return FALSE;

    if (gtk_widget_get_visible(p->popup_window)) {
        hide_popup(p);
        return TRUE;
    }

    localtime_r(&now, &tm);
    p->view_year = p->sel_year = tm.tm_year + 1900;
    p->view_month = p->sel_month = tm.tm_mon + 1;
    p->sel_day = tm.tm_mday;
    rebuild_calendar(p);

    place_popup(p, FALSE);
    gtk_widget_show_all(p->popup_window);
    place_popup(p, TRUE);   /* 显示后按实际尺寸再校正一次，避免超出屏幕 */
    gtk_window_present_with_time(GTK_WINDOW(p->popup_window), event->time);

    (void)seat;
    return TRUE;
}

/* ---------- 构造 ---------- */

static void lunar_free(XfcePanelPlugin *plugin, gpointer data)
{
    lunar_plugin_t *p = data;

    (void)plugin;
    if (p->timer)
        g_source_remove(p->timer);
    hide_popup(p);
    if (p->popup_window)
        gtk_widget_destroy(p->popup_window);
    g_free(p);
}

static void load_css(void)
{
    static const char *css =
        ".lc-cell { border-radius: 4px; padding: 1px; }"
        ".lc-cell:hover { background-color: alpha(currentColor, 0.08); }"
        ".lc-today { background-color: " ACCENT_COLOR "; }"
        ".lc-sel { background-color: alpha(" ACCENT_COLOR ", 0.35); }"
        ".lc-today label { color: #ffffff; }"
        ".lc-popup { background-color: @theme_bg_color; border-radius: 4px; }";
    GtkCssProvider *provider = gtk_css_provider_new();

    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static gboolean on_size_changed(XfcePanelPlugin *plugin, gint size, gpointer data)
{
    (void)plugin;
    (void)size;
    (void)data;
    return TRUE;
}

static void lunar_construct(XfcePanelPlugin *plugin)
{
    lunar_plugin_t *p = g_new0(lunar_plugin_t, 1);
    GtkWidget *box, *content, *nav, *sep;

    p->plugin = plugin;

    load_css();

    /* 面板两行文字，字体与本机原时钟一致 */
    p->ebox = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(p->ebox), FALSE);
    gtk_widget_add_events(p->ebox, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(p->ebox, "button-press-event", G_CALLBACK(on_panel_click), p);
    xfce_panel_plugin_add_action_widget(plugin, p->ebox);

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(p->ebox), box);

    p->time_label = make_label("", GTK_ALIGN_CENTER);
    p->date_label = make_label("", GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(box), p->time_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), p->date_label, FALSE, FALSE, 0);
    {
        PangoAttrList *attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_font_desc_new(
            pango_font_description_from_string(TIME_FONT)));
        gtk_label_set_attributes(GTK_LABEL(p->time_label), attrs);
        pango_attr_list_unref(attrs);

        attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_font_desc_new(
            pango_font_description_from_string(DATE_FONT)));
        gtk_label_set_attributes(GTK_LABEL(p->date_label), attrs);
        pango_attr_list_unref(attrs);
    }

    /* 弹窗窗口：面板插件里 GtkPopover 不渲染，改用 GTK_WINDOW_POPUP 自绘 */
    p->popup_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(p->popup_window), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(p->popup_window),
                             GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_keep_above(GTK_WINDOW(p->popup_window), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(p->popup_window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(p->popup_window), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(p->popup_window), TRUE);

    content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(content), 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(content), "lc-popup");
    gtk_container_add(GTK_CONTAINER(p->popup_window), content);

    g_signal_connect(p->popup_window, "button-press-event",
                     G_CALLBACK(on_popup_button), p);
    g_signal_connect(p->popup_window, "key-press-event",
                     G_CALLBACK(on_popup_key), p);
    g_signal_connect(p->popup_window, "focus-out-event",
                     G_CALLBACK(on_popup_focus_out), p);

    nav = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    p->prev_year_btn = make_clickable("<span font=\"Sans Bold 12\">‹</span>",
                                      G_CALLBACK(on_prev_year), p);
    gtk_box_pack_start(GTK_BOX(nav), p->prev_year_btn, FALSE, FALSE, 0);

    p->year_label = make_label("", GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(nav), p->year_label, TRUE, TRUE, 0);

    p->next_year_btn = make_clickable("<span font=\"Sans Bold 12\">›</span>",
                                      G_CALLBACK(on_next_year), p);
    gtk_box_pack_start(GTK_BOX(nav), p->next_year_btn, FALSE, FALSE, 0);

    sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_box_pack_start(GTK_BOX(nav), sep, FALSE, FALSE, 6);

    p->prev_month_btn = make_clickable("<span font=\"Sans Bold 12\">‹</span>",
                                       G_CALLBACK(on_prev_month), p);
    gtk_box_pack_start(GTK_BOX(nav), p->prev_month_btn, FALSE, FALSE, 0);

    p->month_label = make_label("", GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(nav), p->month_label, TRUE, TRUE, 0);

    p->next_month_btn = make_clickable("<span font=\"Sans Bold 12\">›</span>",
                                       G_CALLBACK(on_next_month), p);
    gtk_box_pack_start(GTK_BOX(nav), p->next_month_btn, FALSE, FALSE, 0);

    sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_box_pack_start(GTK_BOX(nav), sep, FALSE, FALSE, 6);

    p->today_btn = make_clickable("<span font=\"Sans 9\">今天</span>",
                                  G_CALLBACK(on_today), p);
    gtk_box_pack_start(GTK_BOX(nav), p->today_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), nav, FALSE, FALSE, 0);

    p->grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(p->grid), 1);
    gtk_grid_set_column_spacing(GTK_GRID(p->grid), 1);
    gtk_box_pack_start(GTK_BOX(content), p->grid, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(plugin), p->ebox);

    g_signal_connect(plugin, "free-data", G_CALLBACK(lunar_free), p);
    g_signal_connect(plugin, "size-changed", G_CALLBACK(on_size_changed), p);

    xfce_panel_plugin_set_small(plugin, TRUE);

    update_panel(p);
    gtk_widget_show_all(p->ebox);
    p->timer = g_timeout_add(1000, on_timer, p);
}

XFCE_PANEL_PLUGIN_REGISTER(lunar_construct)
