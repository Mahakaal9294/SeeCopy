#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xcb/xcb.h>
#include <xcb/xfixes.h>

#define POPUP_MS     700
#define LABEL        "Copied"
#define LABEL_LEN    (sizeof(LABEL) - 1)
#define FONT_PREF    "7x14bold"
#define FONT_FALLBK  "fixed"
#define PAD_L        9
#define PAD_R        12
#define PAD_Y        7
#define ICON_SZ      16
#define ICON_GAP     7
#define PTR_OFFSET_X 16
#define PTR_OFFSET_Y 18

/* Outer rounded-corner horizontal insets for top/bottom rows (r ~ 6 px). */
static const uint8_t g_inset[] = { 4, 2, 1, 1 };
#define INSET_LEN ((int32_t)(sizeof(g_inset)))

static volatile sig_atomic_t g_stop;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int64_t now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return -1;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Fill an inset rounded rectangle using horizontal strips (1 px inside border). */
static int fill_rounded_rects(xcb_rectangle_t *rects, int32_t w, int32_t h,
                              int32_t margin) {
    int n = 0;
    for (int32_t i = 0; i < INSET_LEN; i++) {
        int32_t in = (int32_t)g_inset[i] + margin;
        int32_t rw = w - 2 * in;
        if (rw <= 0)
            continue;
        rects[n++] = (xcb_rectangle_t){
            (int16_t)in, (int16_t)(margin + i), (uint16_t)rw, 1
        };
        int32_t by = h - 1 - margin - i;
        if (by > margin + i) {
            rects[n++] = (xcb_rectangle_t){
                (int16_t)in, (int16_t)by, (uint16_t)rw, 1
            };
        }
    }
    int32_t mid_y = margin + INSET_LEN;
    int32_t mid_h = h - 2 * mid_y;
    int32_t mid_w = w - 2 * margin;
    if (mid_h > 0 && mid_w > 0) {
        rects[n++] = (xcb_rectangle_t){
            (int16_t)margin, (int16_t)mid_y, (uint16_t)mid_w, (uint16_t)mid_h
        };
    }
    return n;
}

static void draw_popup(xcb_connection_t *conn, xcb_window_t win,
                       xcb_gcontext_t gc, uint32_t bg_pixel,
                       uint32_t fg_pixel, uint32_t badge_pixel,
                       uint32_t check_pixel, int32_t win_w, int32_t win_h,
                       int16_t text_x, int16_t baseline_y) {
    xcb_rectangle_t rects[2 * INSET_LEN + 1];
    int n = fill_rounded_rects(rects, win_w, win_h, 1);

    /* Window background holds border_pixel; fill interior 1 px smaller. */
    xcb_change_gc(conn, gc, XCB_GC_FOREGROUND, &bg_pixel);
    xcb_poly_fill_rectangle(conn, win, gc, (uint32_t)n, rects);

    /* Small rounded emerald badge behind checkmark. */
    int16_t ix = PAD_L;
    int16_t iy = (int16_t)((win_h - ICON_SZ) / 2);
    xcb_rectangle_t badge[3] = {
        { (int16_t)(ix + 2), iy,               ICON_SZ - 4, ICON_SZ },
        { (int16_t)(ix + 1), (int16_t)(iy + 1), ICON_SZ - 2, ICON_SZ - 2 },
        { ix,                (int16_t)(iy + 2), ICON_SZ,     ICON_SZ - 4 }
    };
    xcb_change_gc(conn, gc, XCB_GC_FOREGROUND, &badge_pixel);
    xcb_poly_fill_rectangle(conn, win, gc, 3, badge);

    /* Crisp rounded checkmark stroke. */
    xcb_point_t chk[3] = {
        { (int16_t)(ix + 4),  (int16_t)(iy + 8) },
        { (int16_t)(ix + 7),  (int16_t)(iy + 11) },
        { (int16_t)(ix + 12), (int16_t)(iy + 5) }
    };
    xcb_change_gc(conn, gc, XCB_GC_FOREGROUND, &check_pixel);
    xcb_poly_line(conn, XCB_COORD_MODE_ORIGIN, win, gc, 3, chk);

    /* Label text. */
    xcb_change_gc(conn, gc, XCB_GC_FOREGROUND, &fg_pixel);
    xcb_image_text_8(conn, (uint8_t)LABEL_LEN, win, gc,
                     text_x, baseline_y, LABEL);
}

static void position_popup(xcb_connection_t *conn, const xcb_screen_t *screen,
                           xcb_window_t win, int32_t win_w, int32_t win_h) {
    xcb_query_pointer_reply_t *ptr =
        xcb_query_pointer_reply(conn, xcb_query_pointer(conn, screen->root), NULL);
    if (!ptr)
        return;

    int32_t sw = screen->width_in_pixels;
    int32_t sh = screen->height_in_pixels;
    int32_t x = (int32_t)ptr->root_x + PTR_OFFSET_X;
    int32_t y = (int32_t)ptr->root_y + PTR_OFFSET_Y;

    if (x + win_w > sw)
        x = (int32_t)ptr->root_x - win_w - 8;
    if (x < 0)
        x = 0;
    if (x + win_w > sw && sw > win_w)
        x = sw - win_w;

    if (y + win_h > sh)
        y = (int32_t)ptr->root_y - win_h - 8;
    if (y < 0)
        y = 0;
    if (y + win_h > sh && sh > win_h)
        y = sh - win_h;

    free(ptr);

    uint32_t values[3] = {
        (uint32_t)x,
        (uint32_t)y,
        XCB_STACK_MODE_ABOVE
    };
    xcb_configure_window(conn, win,
                         XCB_CONFIG_WINDOW_X |
                         XCB_CONFIG_WINDOW_Y |
                         XCB_CONFIG_WINDOW_STACK_MODE,
                         values);
}

int main(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int screen_num = 0;
    xcb_connection_t *conn = xcb_connect(NULL, &screen_num);
    if (!conn || xcb_connection_has_error(conn)) {
        if (conn)
            xcb_disconnect(conn);
        return 1;
    }

    const xcb_setup_t *setup = xcb_get_setup(conn);
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(setup);
    for (int i = 0; i < screen_num && it.rem > 0; i++)
        xcb_screen_next(&it);
    if (it.rem <= 0) {
        xcb_disconnect(conn);
        return 1;
    }
    const xcb_screen_t *screen = it.data;

    const xcb_query_extension_reply_t *ext =
        xcb_get_extension_data(conn, &xcb_xfixes_id);
    if (!ext || !ext->present) {
        xcb_disconnect(conn);
        return 1;
    }
    const uint8_t selection_notify_type =
        (uint8_t)(ext->first_event + XCB_XFIXES_SELECTION_NOTIFY);

    xcb_xfixes_query_version_cookie_t ver_ck =
        xcb_xfixes_query_version(conn, 2, 0);
    xcb_intern_atom_cookie_t atom_ck =
        xcb_intern_atom(conn, 0, 9, "CLIPBOARD");

    xcb_xfixes_query_version_reply_t *ver =
        xcb_xfixes_query_version_reply(conn, ver_ck, NULL);
    int has_xfixes2 = 0;
    if (!ver || ver->major_version < 1) {
        free(ver);
        free(xcb_intern_atom_reply(conn, atom_ck, NULL));
        xcb_disconnect(conn);
        return 1;
    }
    has_xfixes2 = (ver->major_version >= 2);
    free(ver);

    xcb_intern_atom_reply_t *atom_rep =
        xcb_intern_atom_reply(conn, atom_ck, NULL);
    if (!atom_rep || atom_rep->atom == XCB_ATOM_NONE) {
        free(atom_rep);
        xcb_disconnect(conn);
        return 1;
    }
    const xcb_atom_t clipboard_atom = atom_rep->atom;
    free(atom_rep);

    xcb_font_t font = xcb_generate_id(conn);
    xcb_generic_error_t *ferr = xcb_request_check(
        conn, xcb_open_font_checked(conn, font,
                                    (uint16_t)(sizeof(FONT_PREF) - 1),
                                    FONT_PREF));
    if (ferr) {
        free(ferr);
        xcb_open_font(conn, font,
                      (uint16_t)(sizeof(FONT_FALLBK) - 1), FONT_FALLBK);
    }

    xcb_char2b_t label2b[LABEL_LEN];
    for (size_t i = 0; i < LABEL_LEN; i++) {
        label2b[i].byte1 = 0;
        label2b[i].byte2 = (uint8_t)LABEL[i];
    }

    int32_t text_w = 42;
    int16_t ascent = 11;
    int16_t descent = 3;
    xcb_query_text_extents_reply_t *te = xcb_query_text_extents_reply(
        conn, xcb_query_text_extents(conn, font, (uint32_t)LABEL_LEN, label2b),
        NULL);
    if (te) {
        if (te->overall_width > 0)
            text_w = te->overall_width;
        if (te->font_ascent > 0 || te->font_descent > 0) {
            ascent = te->font_ascent;
            descent = te->font_descent;
        }
        free(te);
    }

    const int16_t text_x = PAD_L + ICON_SZ + ICON_GAP;
    const int32_t win_w = text_x + text_w + PAD_R;
    const int32_t win_h = ((ascent + descent > ICON_SZ)
                           ? (ascent + descent) : ICON_SZ) + 2 * PAD_Y;
    const int16_t baseline_y =
        (int16_t)((win_h - (ascent + descent)) / 2 + ascent);

    uint32_t bg_pixel = screen->black_pixel;
    uint32_t fg_pixel = screen->white_pixel;
    uint32_t border_pixel = screen->white_pixel;
    uint32_t badge_pixel = screen->white_pixel;
    uint32_t check_pixel = screen->black_pixel;
    if (screen->root_depth == 24 || screen->root_depth == 32) {
        bg_pixel = 0x18181b;     /* deep zinc-900 surface */
        fg_pixel = 0xf4f4f5;     /* zinc-100 label */
        border_pixel = 0x3f3f46; /* zinc-700 1 px border */
        badge_pixel = 0x143326;  /* muted emerald tint */
        check_pixel = 0x4ade80;  /* emerald-400 check */
    }

    xcb_window_t popup = xcb_generate_id(conn);
    uint32_t win_vals[4] = {
        border_pixel, /* outer 1 px ring shows around inner rounded fill */
        1,            /* override_redirect: never managed or focused */
        1,            /* save_under */
        XCB_EVENT_MASK_EXPOSURE
    };
    xcb_create_window(conn,
                      XCB_COPY_FROM_PARENT,
                      popup,
                      screen->root,
                      0, 0,
                      (uint16_t)win_w, (uint16_t)win_h,
                      0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      screen->root_visual,
                      XCB_CW_BACK_PIXEL |
                      XCB_CW_OVERRIDE_REDIRECT |
                      XCB_CW_SAVE_UNDER |
                      XCB_CW_EVENT_MASK,
                      win_vals);

    if (has_xfixes2) {
        xcb_rectangle_t shape_rects[2 * INSET_LEN + 1];
        int n = fill_rounded_rects(shape_rects, win_w, win_h, 0);
        xcb_xfixes_region_t reg = xcb_generate_id(conn);

        xcb_xfixes_create_region(conn, reg, (uint32_t)n, shape_rects);
        xcb_xfixes_set_window_shape_region(conn, popup,
                                           XCB_SHAPE_SK_BOUNDING, 0, 0, reg);
        xcb_xfixes_destroy_region(conn, reg);

        /* Empty input region makes the popup click-through. */
        xcb_xfixes_create_region(conn, reg, 0, NULL);
        xcb_xfixes_set_window_shape_region(conn, popup,
                                           XCB_SHAPE_SK_INPUT, 0, 0, reg);
        xcb_xfixes_destroy_region(conn, reg);
    }

    xcb_gcontext_t gc = xcb_generate_id(conn);
    uint32_t gc_vals[6] = {
        fg_pixel,
        bg_pixel,
        2,                    /* line_width for crisp checkmark */
        XCB_CAP_STYLE_ROUND,
        XCB_JOIN_STYLE_ROUND,
        font
    };
    xcb_create_gc(conn, gc, popup,
                  XCB_GC_FOREGROUND | XCB_GC_BACKGROUND |
                  XCB_GC_LINE_WIDTH | XCB_GC_CAP_STYLE |
                  XCB_GC_JOIN_STYLE | XCB_GC_FONT,
                  gc_vals);
    xcb_close_font(conn, font);

    xcb_xfixes_select_selection_input(
        conn, popup, clipboard_atom,
        XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER);

    if (xcb_flush(conn) <= 0 || xcb_connection_has_error(conn)) {
        xcb_disconnect(conn);
        return 1;
    }

    struct pollfd pfd;
    pfd.fd = xcb_get_file_descriptor(conn);
    pfd.events = POLLIN;

    int visible = 0;
    int64_t deadline = 0;

    while (!g_stop) {
        int show = 0;
        int expose = 0;
        xcb_generic_event_t *ev;

        while ((ev = xcb_poll_for_event(conn)) != NULL) {
            uint8_t type = (uint8_t)(ev->response_type & 0x7f);
            if (type == selection_notify_type) {
                const xcb_xfixes_selection_notify_event_t *sev =
                    (const xcb_xfixes_selection_notify_event_t *)ev;
                if (sev->subtype ==
                        XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER &&
                    sev->selection == clipboard_atom &&
                    sev->owner != XCB_WINDOW_NONE) {
                    show = 1;
                }
            } else if (type == XCB_EXPOSE) {
                const xcb_expose_event_t *eev =
                    (const xcb_expose_event_t *)ev;
                if (eev->count == 0)
                    expose = 1;
            }
            free(ev);
        }

        if (xcb_connection_has_error(conn))
            break;

        if (show) {
            int64_t now = now_ms();
            if (now >= 0) {
                position_popup(conn, screen, popup, win_w, win_h);
                if (!visible) {
                    xcb_map_window(conn, popup);
                    visible = 1;
                } else {
                    draw_popup(conn, popup, gc, bg_pixel, fg_pixel,
                               badge_pixel, check_pixel, win_w, win_h,
                               text_x, baseline_y);
                    expose = 0;
                }
                deadline = now + POPUP_MS;
            }
        }

        if (expose && visible) {
            draw_popup(conn, popup, gc, bg_pixel, fg_pixel,
                       badge_pixel, check_pixel, win_w, win_h,
                       text_x, baseline_y);
        }

        int timeout = -1;
        if (visible) {
            int64_t rem = deadline - now_ms();
            if (rem <= 0) {
                xcb_unmap_window(conn, popup);
                visible = 0;
            } else {
                timeout = (rem > INT_MAX) ? INT_MAX : (int)rem;
            }
        }

        if (xcb_flush(conn) <= 0 || xcb_connection_has_error(conn))
            break;

        pfd.revents = 0;
        int rc = poll(&pfd, 1, timeout);
        if (rc < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
    }

    xcb_disconnect(conn);
    return 0;
}
