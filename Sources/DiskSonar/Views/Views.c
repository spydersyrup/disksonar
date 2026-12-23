#define _GNU_SOURCE
#include "Views.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static bool str_contains_ci(const char *haystack, const char *needle) {
    if (!needle || !*needle) return true;
    if (!haystack || !*haystack) return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static DDColor node_color_for_mode(const DDAppState *st, int32_t node_idx, int top_branch_idx, int depth) {
    const DDTheme *th = &st->theme;
    if (!st->tree || node_idx < 0 || node_idx >= st->tree->node_count) return th->categories[CAT_OTHER];
    const DDFileNode *n = &st->tree->nodes[node_idx];

    if (st->color_mode == COLOR_BY_TYPE) {
        DDFileCategory cat = dd_node_dominant_category(st->tree, node_idx);
        DDColor base = th->categories[cat];
        if (cat == CAT_OTHER && n->is_directory) {
            int fam = (top_branch_idx >= 0) ? (top_branch_idx % 8) : (node_idx % 8);
            base = th->folder_families[fam];
        }
        return dd_color_shade(base, (depth > 1) ? -0.09 * (depth - 1) : 0.0);
    } else if (st->color_mode == COLOR_BY_FOLDER) {
        int fam = (top_branch_idx >= 0) ? (top_branch_idx % 8) : (node_idx % 8);
        double shade = (depth > 1) ? -0.09 * (depth - 1) : 0.0;
        return dd_color_shade(th->folder_families[fam], shade);
    } else {
        double now = dd_now_seconds();
        double days = (n->modified_stamp > 0.0 && now > n->modified_stamp) ? ((now - n->modified_stamp) / 86400.0) : 0.0;
        int b = 0;
        if (days <= 7.0) b = 0;
        else if (days <= 30.0) b = 1;
        else if (days <= 90.0) b = 2;
        else if (days <= 365.0) b = 3;
        else if (days <= 730.0) b = 4;
        else b = 5;
        return dd_color_shade(th->age_buckets[b], (depth > 1) ? -0.08 * (depth - 1) : 0.0);
    }
}

static DDIconType category_icon(DDFileCategory cat, bool is_dir) {
    if (is_dir) return ICON_FOLDER;
    return (DDIconType)(ICON_VIDEO + (int)cat);
}

static void draw_ink_button(DDCanvas *cv, const DDTheme *th, DDRect r, const char *label, int action, int p1, int p2, const char *pstr) {
    dd_canvas_round_rect(cv, r, 8.0, th->ink, dd_color_hex(0, 0), 0.0);
    dd_canvas_text_center(cv, r, label, 12.0, true, false, th->on_ink);
    dd_canvas_register_hit(cv, action, p1, p2, pstr, label, r, true);
}

static void draw_outline_button(DDCanvas *cv, const DDTheme *th, DDRect r, const char *label, bool active, int action, int p1, int p2, const char *pstr) {
    DDColor fill = active ? th->ink : th->chip;
    DDColor txt  = active ? th->on_ink : th->text;
    dd_canvas_round_rect(cv, r, 8.0, fill, dd_color_hex(0, 0), 0.0);
    dd_canvas_text_center(cv, r, label, 12.0, active, false, txt);
    dd_canvas_register_hit(cv, action, p1, p2, pstr, label, r, true);
}

static void draw_square_icon_button(DDCanvas *cv, const DDTheme *th, DDRect r, DDIconType icon, bool active, const char *label, int action, int p1) {
    if (active) {
        dd_canvas_round_rect(cv, r, 7.0, th->chip, dd_color_hex(0, 0), 0.0);
    }
    double isz = 14.5;
    dd_canvas_draw_icon(cv, icon, r.x + (r.w - isz) * 0.5, r.y + (r.h - isz) * 0.5, isz, active ? th->text : th->text_tertiary);
    dd_canvas_register_hit(cv, action, p1, 0, NULL, label, r, true);
}

static void draw_square_icon_button2(DDCanvas *cv, const DDTheme *th, DDRect r, DDIconType icon, bool active, const char *label, int action, int p1, int p2) {
    if (active) {
        dd_canvas_round_rect(cv, r, 7.0, th->chip, dd_color_hex(0, 0), 0.0);
    }
    double isz = 14.5;
    dd_canvas_draw_icon(cv, icon, r.x + (r.w - isz) * 0.5, r.y + (r.h - isz) * 0.5, isz, active ? th->text : th->text_tertiary);
    dd_canvas_register_hit(cv, action, p1, p2, NULL, label, r, true);
}

static void draw_section_caption(DDCanvas *cv, const DDTheme *th, double x, double y, const char *title) {
    dd_canvas_text(cv, x, y, title, 10.5, true, false, th->text_tertiary);
}

static double draw_segmented_pills(DDCanvas *cv, const DDTheme *th, double x, double y, double h,
                                   const char * const *labels, const char * const *hit_labels,
                                   int count, int active_idx, int action, double font_sz, double pad_x, bool accent_bar) {
    (void)accent_bar;
    /* Modern macOS/Linear elevated segmented switch */
    double ws[16], total_w = 0.0;
    for (int i = 0; i < count; i++) {
        ws[i] = dd_canvas_measure_text(cv, labels[i], font_sz, true, false) + pad_x;
        total_w += ws[i];
    }
    dd_canvas_round_rect(cv, (DDRect){x, y, total_w, h}, 8.0, th->chip, dd_color_hex(0, 0), 0.0);
    double ix = x;
    for (int i = 0; i < count; i++) {
        bool act = (i == active_idx);
        DDRect ir = {ix, y, ws[i], h};
        if (act) {
            DDRect thumb = {ix + 2.0, y + 2.0, ws[i] - 4.0, h - 4.0};
            if (!th->is_dark) dd_canvas_shadow(cv, thumb, 6.0, 4.0, 1.0, 0.08);
            dd_canvas_round_rect(cv, thumb, 6.0, th->card, th->is_dark ? th->border : dd_color_hex(0, 0), th->is_dark ? 1.0 : 0.0);
        }
        dd_canvas_text_center(cv, ir, labels[i], font_sz, act, false, act ? th->text : th->text_secondary);
        dd_canvas_register_hit(cv, action, i, 0, NULL, hit_labels ? hit_labels[i] : labels[i], ir, true);
        ix += ws[i];
    }
    return total_w;
}

static bool is_folder_expanded(const DDAppState *st, int32_t node_idx) {
    for (int i = 0; i < st->expanded_count; i++) {
        if (st->expanded_folders[i] == node_idx) return true;
    }
    return false;
}

static void toggle_folder_expanded(DDAppState *st, int32_t node_idx) {
    for (int i = 0; i < st->expanded_count; i++) {
        if (st->expanded_folders[i] == node_idx) {
            for (int j = i; j < st->expanded_count - 1; j++) {
                st->expanded_folders[j] = st->expanded_folders[j + 1];
            }
            st->expanded_count--;
            return;
        }
    }
    if (st->expanded_count < 512) {
        st->expanded_folders[st->expanded_count++] = node_idx;
    }
}

static void set_current_folder(DDAppState *st, int32_t folder_idx) {
    if (!st || !st->tree || folder_idx < 0 || folder_idx >= st->tree->node_count) return;
    if (!st->tree->nodes[folder_idx].is_directory) {
        if (st->tree->nodes[folder_idx].parent_idx >= 0) {
            folder_idx = st->tree->nodes[folder_idx].parent_idx;
        } else {
            return;
        }
    }
    st->current_folder = folder_idx;
    st->selected_node = folder_idx;
    st->hovered_node = -1;
    st->scroll_y_main = 0;
    st->top_sizes_cache.valid = false;
    st->age_report.valid = false;
    dd_quick_wins_compute_for(st->tree, folder_idx, &st->quick_wins);
}

static void clamp_scroll(int *val, double content_h, double view_h, int *out_max) {
    int m = (content_h > view_h) ? (int)(content_h - view_h + 24.0) : 0;
    if (m < 0) m = 0;
    if (out_max) *out_max = m;
    if (*val > m) *val = m;
    if (*val < 0) *val = 0;
}

static bool is_node_staged(const DDAppState *st, int32_t node_idx) {
    if (!st || !st->tree || node_idx < 0 || node_idx >= st->tree->node_count) return false;
    if (st->cleanup_queue.count == 0) return false;
    bool has_unindexed = false;
    for (int i = 0; i < st->cleanup_queue.count; i++) {
        int32_t qidx = st->cleanup_queue.items[i].node_idx;
        if (qidx == node_idx) return true;
        if (qidx < 0) has_unindexed = true;
    }
    if (!has_unindexed) return false;
    char p[512];
    dd_node_build_path(st->tree, node_idx, p, sizeof(p));
    return dd_queue_contains_path(&st->cleanup_queue, p);
}

void dd_app_state_init(DDAppState *st) {
    memset(st, 0, sizeof(*st));
    dd_settings_load(&st->settings);
    dd_theme_init(&st->theme, st->settings.is_dark);
    st->scanner = dd_scanner_create();
    st->active_tab = TAB_OVERVIEW;
    st->clean_subtab = CLEAN_FINDINGS;
    st->browse_view = BROWSE_LIST;
    st->browse_use_treemap = false;
    st->filter_category = -1;
    st->viz_mode = VIZ_TREEMAP;
    st->color_mode = COLOR_BY_TYPE;
    st->depth_limit = 3;
    st->abbreviate_labels = false;
    st->show_inspector = false;
    st->show_sidebar_drawer = false;
    st->current_folder = 0;
    st->selected_node = 0;
    st->hovered_node = -1;
    st->focused_hit_idx = -1;
    st->last_win_w = 1680;
    st->last_win_h = 1050;
    dd_queue_init(&st->cleanup_queue);
    dd_get_primary_volume("/", &st->primary_vol);
    dd_monitor_init(&st->monitor);
    dd_snapshots_load_index(&st->snapshots);
}

void dd_app_state_destroy(DDAppState *st) {
    if (!st) return;
    dd_apps_cancel(&st->app_store);
    dd_scanner_destroy(st->scanner);
    dd_duplicates_free(&st->duplicates);
    dd_tree_free(st->tree);
    dd_tree_free_async_wait();
}

void dd_app_start_scan(DDAppState *st, const char *path) {
    if (!st || !path || !*path) return;
    char resolved[4096];
#ifdef _WIN32
    const char *use_path = _fullpath(resolved, path, sizeof(resolved)) ? resolved : path;
#else
    const char *use_path = realpath(path, resolved) ? resolved : path;
#endif
    dd_duplicates_free(&st->duplicates);
    st->denied_banner_dismissed = false;
    st->filter_category = -1;
    st->hovered_node = -1;
    st->scroll_y_main = 0;
    dd_get_primary_volume(use_path, &st->primary_vol);
    dd_settings_add_recent(&st->settings, use_path);
    dd_scanner_start(st->scanner, use_path);
    dd_scanner_get_progress(st->scanner, &st->scan_progress);
}

bool dd_app_tick(DDAppState *st) {
    if (!st) return false;
    bool changed = false;

    bool dup_scanning = (st->duplicates.scanning != 0);
    if (dup_scanning || st->prev_dup_scanning != dup_scanning) {
        st->prev_dup_scanning = dup_scanning;
        changed = true;
    }

    bool apps_loading = (st->app_store.loading != 0);
    if (apps_loading || st->prev_apps_loading != apps_loading) {
        st->prev_apps_loading = apps_loading;
        changed = true;
    }

    if (st->app_store.pending_result) {
        DDAppStore *res = (DDAppStore *)st->app_store.pending_result;
        st->app_store.pending_result = NULL;
        memcpy(st->app_store.apps, res->apps, sizeof(st->app_store.apps));
        st->app_store.count = res->count;
        st->app_store.grand_total = res->grand_total;
        free(res);
        changed = true;
    }

    DDScanProgress prev = st->scan_progress;
    dd_scanner_get_progress(st->scanner, &st->scan_progress);
    if (st->scan_progress.is_running || prev.is_running != st->scan_progress.is_running ||
        prev.files_scanned != st->scan_progress.files_scanned) {
        changed = true;
    }

    if (st->scan_progress.is_finished) {
        DDFileTree *new_tree = dd_scanner_take_result(st->scanner);
        if (new_tree) {
            dd_duplicates_free(&st->duplicates);
            if (st->tree) dd_tree_free_async(st->tree);
            st->tree = new_tree;
            st->current_folder = 0;
            st->selected_node = 0;
            st->hovered_node = -1;
            st->expanded_count = 0;
            st->expanded_folders[st->expanded_count++] = 0;
            st->top_sizes_cache.valid = false;
            st->age_report.valid = false;
            dd_quick_wins_compute_for(st->tree, 0, &st->quick_wins);
            dd_get_primary_volume(st->tree->root_path, &st->primary_vol);
            changed = true;
        }
    }
    if (st->last_freed_count > 0 && dd_now_seconds() >= st->last_freed_until) {
        st->last_freed_count = 0;
        changed = true;
    }

    return changed;
}

static void render_top_bar(DDAppState *st, DDCanvas *cv, int W) {
    const DDTheme *th = &st->theme;
    DDRect bar = {0, 0, (double)W, 54.0};
    dd_canvas_fill_rect(cv, bar, th->panel);
    dd_canvas_fill_rect(cv, (DDRect){0, 53.0, (double)W, 1.0}, th->divider);

    /* Left: Compact Braun icon mark + wordmark */
    double x = 20.0;
    DDRect logo_tile = {x, 13.0, 28.0, 28.0};
    dd_canvas_round_rect(cv, logo_tile, 5.0, dd_color_hex(0x18181B, 1.0), th->border, 1.0);
    dd_canvas_draw_icon(cv, ICON_SONAR, x + 4.0, 17.0, 20.0, dd_color_hex(0xF4F4F5, 1.0));
    dd_canvas_text(cv, x + 36.0, 32.0, "DiskSonar", 14.5, true, false, th->text);

    /* Native flat underline tabs (no capsule pill track) */
    static const char * const main_tabs[3] = {"Overview", "Clean Up", "Browse Files"};
    double tx = x + 136.0;
    for (int i = 0; i < 3; i++) {
        bool act = ((int)st->active_tab == i);
        double tw = dd_canvas_measure_text(cv, main_tabs[i], 13.0, act, false) + 24.0;
        DDRect tr = {tx, 0.0, tw, 53.0};
        dd_canvas_text_center(cv, tr, main_tabs[i], 13.0, act, false, act ? th->text : th->text_secondary);
        if (act) {
            dd_canvas_fill_rect(cv, (DDRect){tx + 10.0, 51.0, tw - 20.0, 2.0}, th->text);
        }
        dd_canvas_register_hit(cv, ACT_SWITCH_TAB, i, 0, NULL, main_tabs[i], tr, true);
        tx += tw + 4.0;
    }

    /* Right: Scan Folder, Trash (plain text count, no floating badge), Theme toggle */
    double rx = (double)W - 20.0;

    DDRect theme_btn = {rx - 32.0, 11.0, 32.0, 32.0};
    draw_square_icon_button(cv, th, theme_btn, th->is_dark ? ICON_SUN : ICON_MOON, false, "Toggle Light/Dark Theme", ACT_TOGGLE_THEME, 0);
    rx -= 40.0;

    char trash_lbl[32];
    if (st->cleanup_queue.count > 0) snprintf(trash_lbl, sizeof(trash_lbl), "Trash (%d)", st->cleanup_queue.count);
    else snprintf(trash_lbl, sizeof(trash_lbl), "Trash");
    double q_w = dd_canvas_measure_text(cv, trash_lbl, 12.0, true, false) + 38.0;
    DDRect q_btn = {rx - q_w, 11.0, q_w, 32.0};
    dd_canvas_round_rect(cv, q_btn, 4.0, st->show_queue_popover ? th->chip : th->card,
                         st->cleanup_queue.count > 0 ? th->used : th->control_border, 1.0);
    dd_canvas_draw_icon(cv, ICON_TRASH, q_btn.x + 10.0, q_btn.y + 8.5, 15.0,
                        st->cleanup_queue.count > 0 ? th->used : th->text_secondary);
    dd_canvas_text(cv, q_btn.x + 29.0, q_btn.y + 20.5, trash_lbl, 12.0, st->cleanup_queue.count > 0, false,
                   st->cleanup_queue.count > 0 ? th->used_text : th->text);
    dd_canvas_register_hit(cv, ACT_TOGGLE_QUEUE_POPOVER, 0, 0, NULL, "Trash Queue", q_btn, true);
    rx -= (q_w + 8.0);

    if (W >= 780) {
        draw_outline_button(cv, th, (DDRect){rx - 122.0, 11.0, 122.0, 32.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);
    }
}

static void render_sidebar(DDAppState *st, DDCanvas *cv, DDRect sb) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, sb);
    dd_canvas_fill_rect(cv, sb, th->panel);
    dd_canvas_fill_rect(cv, (DDRect){sb.x + sb.w - 1.0, sb.y, 1.0, sb.h}, th->divider);

    double x = sb.x + 14.0;
    double w = sb.w - 28.0;
    double y0 = sb.y + 14.0 - st->scroll_y_sidebar;
    double y = y0;

    DDRect disk_card = {x, y, w, 92.0};
    dd_canvas_round_rect_grad(cv, disk_card, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);

    double used_ratio = (st->primary_vol.total_bytes > 0)
        ? ((double)st->primary_vol.used_bytes / (double)st->primary_vol.total_bytes) : 0.0;
    if (used_ratio > 1.0) used_ratio = 1.0;

    dd_canvas_draw_icon(cv, ICON_TRAY, x + 12.0, y + 11.0, 14.0, th->ink);
    dd_canvas_text_clipped(cv, (DDRect){x + 30.0, y + 8.0, w - 96.0, 18.0}, st->primary_vol.name, 12.5, true, false, th->text);
    char pct_str[32];
    snprintf(pct_str, sizeof(pct_str), "%.0f%%", used_ratio * 100.0);
    dd_canvas_text_Right(cv, x + w - 12.0, y + 21.0, pct_str, 11.5, true, false, (used_ratio > 0.9) ? th->used_text : th->ink);

    DDRect pbar_bg = {x + 12.0, y + 33.0, w - 24.0, 7.0};
    dd_canvas_round_rect(cv, pbar_bg, 3.5, th->background, dd_color_hex(0,0), 0.0);
    if (used_ratio > 0.005) {
        DDRect pbar_fg = {x + 12.0, y + 33.0, fmax(7.0, (w - 24.0) * used_ratio), 7.0};
        DDColor bar_c = (used_ratio > 0.9) ? th->used : th->ink;
        dd_canvas_round_rect_grad(cv, pbar_fg, 3.5, dd_color_shade(bar_c, 0.15), bar_c, dd_color_hex(0,0), 0.0);
    }

    char b_tot[32], b_used[32], b_free[32];
    dd_format_bytes(st->primary_vol.total_bytes, b_tot, sizeof(b_tot));
    dd_format_bytes(st->primary_vol.used_bytes, b_used, sizeof(b_used));
    dd_format_bytes(st->primary_vol.free_bytes, b_free, sizeof(b_free));

    char used_line[64], free_line[64], cap_line[64];
    snprintf(used_line, sizeof(used_line), "%s used", b_used);
    snprintf(free_line, sizeof(free_line), "%s free", b_free);
    snprintf(cap_line, sizeof(cap_line), "Capacity %s", b_tot);
    dd_canvas_text(cv, x + 12.0, y + 57.0, used_line, 11.5, true, false, th->text);
    dd_canvas_text_Right(cv, x + w - 12.0, y + 57.0, free_line, 11.5, true, false, th->free_text);
    dd_canvas_text(cv, x + 12.0, y + 75.0, cap_line, 10.5, false, false, th->text_tertiary);
    y += 102.0;

    double hw = (w - 8.0) * 0.5;
    draw_outline_button(cv, th, (DDRect){x, y, hw, 30.0}, "Home Folder", false, ACT_SCAN_HOME, 0, 0, NULL);
    draw_outline_button(cv, th, (DDRect){x + hw + 8.0, y, hw, 30.0}, "Choose...", false, ACT_SCAN_PICK, 0, 0, NULL);
    y += 36.0;
    draw_outline_button(cv, th, (DDRect){x, y, w, 30.0}, "Scan Entire Volume", false, ACT_SCAN_ROOT, 0, 0, NULL);
    y += 46.0;

    if (st->settings.recent_count > 0) {
        draw_section_caption(cv, th, x + 2.0, y + 4.0, "RECENT SCANS");
        y += 14.0;
        double rh = 30.0;
        DDRect rcard = {x, y, w, st->settings.recent_count * rh};
        dd_canvas_round_rect(cv, rcard, 8.0, th->card, th->border, 1.0);
        for (int i = 0; i < st->settings.recent_count; i++) {
            DDRect rr = {x, y, w, rh};
            if (i > 0) {
                dd_canvas_fill_rect(cv, (DDRect){x + 12.0, y, w - 24.0, 1.0}, th->divider);
            }
            char trunc[96];
            dd_truncate_middle(st->settings.recent_paths[i], 32, trunc, sizeof(trunc));
            dd_canvas_draw_icon(cv, ICON_FOLDER, rr.x + 11.0, rr.y + 8.0, 14.0, th->ink);
            dd_canvas_text_clipped(cv, (DDRect){rr.x + 30.0, rr.y, rr.w - 38.0, rr.h}, trunc, 11.5, false, false, th->text);
            dd_canvas_register_hit(cv, ACT_SCAN_RECENT, i, 0, st->settings.recent_paths[i], trunc, rr, true);
            y += rh;
        }
        y += 18.0;
    }

    if (st->tree) {
        char qw_sz[32];
        dd_format_bytes(st->quick_wins.grand_total, qw_sz, sizeof(qw_sz));
        draw_section_caption(cv, th, x + 2.0, y + 8.0, "QUICK CLEANUP");
        if (st->quick_wins.grand_total > 0) {
            dd_canvas_text_Right(cv, x + w - 2.0, y + 8.0, qw_sz, 10.5, true, false, th->free_text);
        }
        y += 16.0;

        if (st->quick_wins.group_count == 0) {
            DDRect empty_qw = {x, y, w, 36.0};
            dd_canvas_round_rect(cv, empty_qw, 8.0, th->card, th->border, 1.0);
            dd_canvas_text_center(cv, empty_qw, "No cache or build folders found", 11.0, false, false, th->text_secondary);
            y += 48.0;
        } else {
            double qrh = 34.0;
            DDRect qcard = {x, y, w, st->quick_wins.group_count * qrh};
            dd_canvas_round_rect(cv, qcard, 8.0, th->card, th->border, 1.0);
            for (int i = 0; i < st->quick_wins.group_count; i++) {
                const DDQuickWinGroup *g = &st->quick_wins.groups[i];
                bool all_staged = (g->item_count > 0);
                for (int k = 0; k < g->item_count && k < 16; k++) {
                    if (!is_node_staged(st, g->items[k])) {
                        all_staged = false;
                        break;
                    }
                }
                if (i > 0) {
                    dd_canvas_fill_rect(cv, (DDRect){x + 12.0, y, w - 24.0, 1.0}, th->divider);
                }
                dd_canvas_draw_icon(cv, ICON_CACHE, x + 10.0, y + 10.0, 14.0, th->categories[CAT_DEVELOPER]);
                char g_title[96], g_sz[32];
                snprintf(g_title, sizeof(g_title), "%s (%d)", g->title, g->item_count);
                dd_format_bytes(g->total_size, g_sz, sizeof(g_sz));
                dd_canvas_text_clipped(cv, (DDRect){x + 28.0, y, w - 114.0, qrh}, g_title, 11.5, false, false, th->text);
                dd_canvas_text_Right(cv, x + w - 34.0, y + 21.0, g_sz, 11.0, true, false, th->text_secondary);

                dd_canvas_register_hit(cv, ACT_QUICK_WIN_CLICK, i, 0, NULL, g->title, (DDRect){x, y, w - 30.0, qrh}, true);

                DDRect stg_btn = {x + w - 28.0, y + 6.0, 22.0, 22.0};
                dd_canvas_round_rect(cv, stg_btn, 6.0, all_staged ? th->ink : th->chip, th->border, 1.0);
                dd_canvas_draw_icon(cv, all_staged ? ICON_CHECK : ICON_PLUS, stg_btn.x + 4.5, stg_btn.y + 4.5, 13.0, all_staged ? th->on_ink : th->text_secondary);
                dd_canvas_register_hit(cv, ACT_QUICK_WIN_STAGE_ALL, i, 0, NULL, "Stage Cache Group", stg_btn, true);
                y += qrh;
            }
            y += 18.0;
        }

        draw_section_caption(cv, th, x + 2.0, y + 8.0, "STORAGE BY CATEGORY");
        y += 16.0;
        int32_t root_fidx = st->tree->nodes[st->current_folder].folder_idx;
        if (root_fidx >= 0) {
            const DDFolderExtra *fe = &st->tree->folders[root_fidx];
            int64_t tot_sz = st->tree->nodes[st->current_folder].size_on_disk;
            DDRect bar_r = {x, y, w, 8.0};
            dd_canvas_round_rect(cv, bar_r, 4.0, th->background, dd_color_hex(0,0), 0.0);
            if (tot_sz > 0) {
                dd_canvas_push_clip(cv, bar_r);
                double bx = x;
                for (int c = 0; c < CAT_COUNT; c++) {
                    double cw = (double)fe->type_sizes[c] / (double)tot_sz * w;
                    if (cw >= 1.0) {
                        dd_canvas_fill_rect(cv, (DDRect){bx, y, cw, 8.0}, th->categories[c]);
                        bx += cw;
                    }
                }
                dd_canvas_pop_clip(cv);
            }
            y += 18.0;
            for (int c = 0; c < CAT_COUNT; c++) {
                if (fe->type_sizes[c] <= 0 && c != CAT_OTHER) continue;
                dd_canvas_circle(cv, x + 6.0, y + 9.0, 4.5, th->categories[c], dd_color_hex(0,0), 0.0);
                dd_canvas_text(cv, x + 18.0, y + 13.0, dd_category_name((DDFileCategory)c), 11.5, false, false, th->text);
                char csz[32];
                dd_format_bytes(fe->type_sizes[c], csz, sizeof(csz));
                dd_canvas_text_Right(cv, x + w, y + 13.0, csz, 11.5, true, false, th->text_secondary);
                y += 22.0;
            }
        }
    }
    clamp_scroll(&st->scroll_y_sidebar, y - y0, sb.h, &st->max_scroll_sidebar);
    dd_canvas_pop_clip(cv);
}

typedef struct {
    int32_t node_idx;
    int64_t size;
    int top_branch;
    char synth_name[64];
    DDColor synth_col;
    bool is_synth;
} VizItem;

static void draw_treemap_cells(DDAppState *st, DDCanvas *cv, DDRect box, int32_t folder_node_idx, int depth, int max_depth, int branch_idx) {
    if (box.w * box.h < 6.0 || box.w < 2.0 || box.h < 2.0 || depth > max_depth) return;
    const DDFileTree *tree = st->tree;
    const DDTheme *th = &st->theme;
    const DDFileNode *fn = &tree->nodes[folder_node_idx];
    if (!fn->is_directory || fn->folder_idx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fn->folder_idx];
    if (fe->child_count == 0) return;

    int count = fe->child_count < 64 ? fe->child_count : 64;
    int64_t sum = 0;
    for (int i = 0; i < count; i++) {
        int32_t cidx = fe->children[i];
        if (!tree->nodes[cidx].is_deleted) sum += tree->nodes[cidx].size_on_disk;
    }
    if (sum <= 0) return;

    DDRect rem = box;
    int64_t rem_bytes = sum;

    int i = 0;
    while (i < count && rem.w >= 2.0 && rem.h >= 2.0 && rem_bytes > 0) {
        bool horiz_split = (rem.w >= rem.h);
        double short_side = horiz_split ? rem.h : rem.w;
        if (short_side < 2.0) break;

        int row_end = i;
        int64_t row_bytes = 0;
        double best_aspect = 1e18;

        for (int j = i; j < count; j++) {
            int32_t cidx = fe->children[j];
            int64_t csz = tree->nodes[cidx].size_on_disk;
            if (csz <= 0 || tree->nodes[cidx].is_deleted) continue;
            int64_t cand_bytes = row_bytes + csz;
            double strip_thick = ((double)cand_bytes / (double)rem_bytes) * (horiz_split ? rem.w : rem.h);
            if (strip_thick < 1.0) strip_thick = 1.0;

            double worst = 0.0;
            for (int k = i; k <= j; k++) {
                int64_t ksz = tree->nodes[fe->children[k]].size_on_disk;
                if (ksz <= 0) continue;
                double klen = ((double)ksz / (double)cand_bytes) * short_side;
                if (klen < 0.5) klen = 0.5;
                double asp = (strip_thick > klen) ? (strip_thick / klen) : (klen / strip_thick);
                if (asp > worst) worst = asp;
            }
            if (worst <= best_aspect || j == i) {
                best_aspect = worst;
                row_bytes = cand_bytes;
                row_end = j;
            } else {
                break;
            }
        }

        if (row_bytes <= 0) break;
        double strip_frac = (double)row_bytes / (double)rem_bytes;
        if (strip_frac > 1.0) strip_frac = 1.0;
        double strip_thick = strip_frac * (horiz_split ? rem.w : rem.h);

        double pos = horiz_split ? rem.y : rem.x;
        for (int k = i; k <= row_end; k++) {
            int32_t cidx = fe->children[k];
            const DDFileNode *cn = &tree->nodes[cidx];
            if (cn->is_deleted || cn->size_on_disk <= 0) continue;
            double clen = ((double)cn->size_on_disk / (double)row_bytes) * short_side;
            DDRect cell = horiz_split
                ? (DDRect){rem.x, pos, strip_thick, clen}
                : (DDRect){pos, rem.y, clen, strip_thick};
            pos += clen;

            if (cell.w * cell.h < 6.0) continue;

            const char *nm = dd_node_name(tree, cidx);
            int top_b = (depth == 1) ? k : branch_idx;
            DDColor col = node_color_for_mode(st, cidx, top_b, depth);

            if (st->search_query[0] && !cn->is_directory && !str_contains_ci(nm, st->search_query)) {
                col.a = 0.25;
            }
            double gap_pad = (depth == 1) ? 2.0 : 1.5;
            DDRect pad = {cell.x + gap_pad, cell.y + gap_pad, cell.w - gap_pad * 2.0, cell.h - gap_pad * 2.0};
            if (pad.w <= 1.0 || pad.h <= 1.0) pad = cell;

            bool is_sel = (st->selected_node == cidx);
            bool is_hov = (st->hovered_node == cidx);
            bool is_match = (st->search_query[0] && str_contains_ci(nm, st->search_query));
            bool is_container = (cn->is_directory && depth < max_depth && pad.w > 44.0 && pad.h > 34.0);

            char ab[16];
            if (st->abbreviate_labels) {
                dd_abbreviate_label(nm, ab, sizeof(ab));
                nm = ab;
            }

            DDColor tile_txt = dd_color_hex(0xFFFFFF, 0.96);
            DDColor tile_sub = dd_color_hex(0xE2E8F0, 0.85);

            if (is_container) {
                DDColor c_bg = th->is_dark ? dd_color_hex(0x211F1C, 0.96) : dd_color_hex(0xEFECE6, 0.96);
                DDColor c_brd = (is_sel || is_hov || is_match)
                    ? th->focus_ring
                    : th->border;
                dd_canvas_round_rect(cv, pad, 6.0, c_bg, c_brd, (is_sel || is_hov || is_match) ? 2.0 : 1.0);
                DDRect hdr_r = {pad.x + 1.0, pad.y + 1.0, pad.w - 2.0, 21.0};
                dd_canvas_round_rect(cv, hdr_r, 5.0, (DDColor){col.r, col.g, col.b, th->is_dark ? 0.18 : 0.10}, dd_color_hex(0,0), 0.0);
                dd_canvas_add_viz_rect(cv, cidx, pad);

                char d_hdr[192], d_sz[32];
                dd_format_bytes(cn->size_on_disk, d_sz, sizeof(d_sz));
                double tx = pad.x + 7.0;
                if (pad.w > 56.0) {
                    dd_canvas_draw_icon(cv, ICON_FOLDER, tx, pad.y + 5.0, 12.0, col);
                    tx += 16.0;
                }
                if (pad.w > 130.0) {
                    dd_canvas_text_clipped(cv, (DDRect){tx, pad.y + 2.0, pad.w - (tx - pad.x) - 56.0, 19.0}, nm, 11.0, true, false, th->text);
                    dd_canvas_text_Right(cv, pad.x + pad.w - 7.0, pad.y + 15.0, d_sz, 10.0, true, false, th->text_secondary);
                } else {
                    snprintf(d_hdr, sizeof(d_hdr), "%s", nm);
                    dd_canvas_text_clipped(cv, (DDRect){tx, pad.y + 2.0, pad.w - (tx - pad.x) - 6.0, 19.0}, d_hdr, 11.0, true, false, th->text);
                }
                DDRect inner = {pad.x + 3.5, pad.y + 22.0, pad.w - 7.0, pad.h - 25.5};
                draw_treemap_cells(st, cv, inner, cidx, depth + 1, max_depth, top_b);
            } else {
                DDColor tile_border = (is_sel || is_hov || is_match)
                    ? dd_color_hex(0xFFFFFF, 0.95)
                    : dd_color_hex(0xFFFFFF, 0.18);
                DDColor fill_c = is_hov ? dd_color_shade(col, 0.10) : col;
                dd_canvas_round_rect(cv, pad, 5.0, fill_c, tile_border, (is_sel || is_hov || is_match) ? 2.0 : 0.8);
                dd_canvas_add_viz_rect(cv, cidx, pad);

                if (pad.w > 26.0 && pad.h > 15.0) {
                    DDFileCategory cat = dd_node_dominant_category(tree, cidx);
                    DDIconType ico = category_icon(cat, cn->is_directory);
                    char sz_s[32];
                    dd_format_bytes(cn->size_on_disk, sz_s, sizeof(sz_s));

                    if (pad.w >= 72.0 && pad.h >= 50.0) {
                        dd_canvas_draw_icon(cv, ico, pad.x + 8.0, pad.y + 8.0, 15.0, tile_sub);
                        dd_canvas_text_clipped(cv, (DDRect){pad.x + 27.0, pad.y + 6.0, pad.w - 33.0, 18.0}, nm, 11.5, true, false, tile_txt);
                        dd_canvas_text_clipped(cv, (DDRect){pad.x + 8.0, pad.y + 26.0, pad.w - 16.0, 16.0}, sz_s, 11.0, true, false, tile_sub);
                        if (pad.h >= 72.0) {
                            char sub_txt[64];
                            if (cn->is_directory && cn->folder_idx >= 0) {
                                snprintf(sub_txt, sizeof(sub_txt), "%d items", (int)tree->folders[cn->folder_idx].child_count);
                            } else {
                                snprintf(sub_txt, sizeof(sub_txt), "%s", (cat == CAT_OTHER) ? "Binary / File" : dd_category_name(cat));
                            }
                            dd_canvas_text_clipped(cv, (DDRect){pad.x + 8.0, pad.y + 44.0, pad.w - 16.0, 14.0}, sub_txt, 10.0, false, false, (DDColor){tile_sub.r, tile_sub.g, tile_sub.b, 0.72});
                        }
                    } else if (pad.w >= 44.0 && pad.h >= 26.0) {
                        dd_canvas_draw_icon(cv, ico, pad.x + 5.5, pad.y + 5.5, 12.5, tile_sub);
                        dd_canvas_text_clipped(cv, (DDRect){pad.x + 21.0, pad.y + 4.0, pad.w - 25.0, 15.0}, nm, 10.5, true, false, tile_txt);
                        if (pad.h >= 34.0) {
                            dd_canvas_text_clipped(cv, (DDRect){pad.x + 5.5, pad.y + 19.0, pad.w - 11.0, 14.0}, sz_s, 10.0, false, false, tile_sub);
                        }
                    } else {
                        dd_canvas_text_clipped(cv, (DDRect){pad.x + 4.0, pad.y + 2.0, pad.w - 8.0, pad.h - 4.0}, nm, 10.0, true, false, tile_txt);
                    }
                }
            }
        }

        if (horiz_split) {
            rem.x += strip_thick;
            rem.w -= strip_thick;
        } else {
            rem.y += strip_thick;
            rem.h -= strip_thick;
        }
        rem_bytes -= row_bytes;
        i = row_end + 1;
    }
}

static void render_viz_treemap(DDAppState *st, DDCanvas *cv, DDRect area) {
    dd_canvas_clear_viz_hits(cv);
    st->max_scroll_main = 0;
    DDRect pad = {area.x + 12.0, area.y + 8.0, area.w - 24.0, area.h - 16.0};
    draw_treemap_cells(st, cv, pad, st->current_folder, 1, st->depth_limit, 0);
}

static void render_viz_folders(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    const DDFileTree *tree = st->tree;
    dd_canvas_clear_viz_hits(cv);
    dd_canvas_push_clip(cv, area);

    int32_t fidx = tree->nodes[st->current_folder].folder_idx;
    if (fidx < 0) {
        dd_canvas_pop_clip(cv);
        return;
    }
    const DDFolderExtra *fe = &tree->folders[fidx];

    double x0 = area.x + 16.0;
    double avail_w = area.w - 32.0;
    int cols = (int)(avail_w / 260.0);
    if (cols < 1) cols = 1;
    if (cols > 4) cols = 4;
    double gap = 12.0;
    double card_w = (avail_w - gap * (cols - 1)) / cols;
    double card_h = 92.0;
    double y0 = area.y + 12.0 - st->scroll_y_main;
    double y = y0;

    draw_section_caption(cv, th, x0, y + 10.0, "FOLDERS  (CLICK TO OPEN)");
    y += 20.0;

    int col = 0;
    int folder_shown = 0;
    for (int32_t i = 0; i < fe->child_count && folder_shown < 400; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (!cn->is_directory || cn->is_deleted) continue;
        const char *nm = dd_node_name(tree, cidx);
        if (!str_contains_ci(nm, st->search_query)) continue;

        double cx = x0 + col * (card_w + gap);
        DDRect cr = {cx, y, card_w, card_h};
        if (cr.y + cr.h >= area.y && cr.y <= area.y + area.h) {
            bool hov = (st->hovered_node == cidx);
            bool sel = (st->selected_node == cidx);
            bool staged = is_node_staged(st, cidx);
            DDColor dom_c = th->categories[dd_node_dominant_category(tree, cidx)];
            dd_canvas_round_rect(cv, cr, 5.0, (sel || hov) ? th->chip : th->card, (sel || hov) ? th->control_border : th->border, (sel || hov) ? 1.5 : 1.0);
            dd_canvas_add_viz_rect(cv, cidx, (DDRect){cr.x, cr.y, cr.w - 34.0, cr.h});

            DDRect ibox = {cr.x + 12.0, cr.y + 12.0, 32.0, 32.0};
            dd_canvas_round_rect(cv, ibox, 4.0, th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, ICON_FOLDER, ibox.x + 8.0, ibox.y + 8.0, 16.0, dom_c);

            DDRect nm_box = {cr.x + 52.0, cr.y + 9.0, cr.w - 86.0, 18.0};
            dd_canvas_text_clipped(cv, nm_box, nm, 13.0, true, false, th->text);

            DDRect sbtn = {cr.x + cr.w - 28.0, cr.y + 10.0, 20.0, 20.0};
            dd_canvas_round_rect(cv, sbtn, 3.0, staged ? th->ink : th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, staged ? ICON_CHECK : ICON_PLUS, sbtn.x + 3.0, sbtn.y + 3.0, 14.0, staged ? th->on_ink : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_STAGE_NODE, cidx, 0, NULL, "Stage Folder", sbtn, true);

            int32_t cfidx = cn->folder_idx;
            int32_t nitems = (cfidx >= 0) ? tree->folders[cfidx].child_count : 0;
            char items_s[48], sz_s[32];
            snprintf(items_s, sizeof(items_s), "%d item%s", (int)nitems, nitems == 1 ? "" : "s");
            dd_format_bytes(cn->size_on_disk, sz_s, sizeof(sz_s));
            dd_canvas_text(cv, cr.x + 52.0, cr.y + 41.0, items_s, 11.0, false, false, th->text_tertiary);

            DDRect bar_r = {cr.x + 12.0, cr.y + 56.0, cr.w - 24.0, 4.0};
            dd_canvas_round_rect(cv, bar_r, 2.0, th->track, dd_color_hex(0,0), 0);
            int64_t parent_sz = tree->nodes[st->current_folder].size_on_disk;
            if (parent_sz > 0 && cn->size_on_disk > 0) {
                double fill_ratio = (double)cn->size_on_disk / (double)parent_sz;
                if (fill_ratio > 1.0) fill_ratio = 1.0;
                if (fill_ratio > 0.005) {
                    dd_canvas_round_rect(cv, (DDRect){bar_r.x, bar_r.y, fmax(4.0, bar_r.w * fill_ratio), bar_r.h}, 2.0, dom_c, dd_color_hex(0,0), 0);
                }
            }

            dd_canvas_text(cv, cr.x + 12.0, cr.y + 78.0, sz_s, 13.0, true, true, th->text);

            DDFileCategory top_cats[3];
            int tc_count = 0;
            dd_node_top_categories(tree, cidx, 3, top_cats, &tc_count);
            for (int d = 0; d < tc_count; d++) {
                dd_canvas_circle(cv, cr.x + cr.w - 14.0 - (tc_count - 1 - d) * 11.0, cr.y + 74.0, 4.0, th->categories[top_cats[d]], th->border, 0.5);
            }
        }
        folder_shown++;
        col++;
        if (col >= cols) {
            col = 0;
            y += card_h + gap;
        }
    }
    if (col > 0) y += card_h + gap;
    if (folder_shown == 0) {
        dd_canvas_text(cv, x0, y + 16.0, "No subfolders match the current filter.", 12.0, false, false, th->text_secondary);
        y += 32.0;
    }

    y += 12.0;
    draw_section_caption(cv, th, x0, y + 10.0, "FILES");
    y += 20.0;

    col = 0;
    int files_shown = 0;
    double tile_h = 64.0;
    for (int32_t i = 0; i < fe->child_count && files_shown < 600; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (cn->is_directory || cn->is_deleted) continue;
        const char *nm = dd_node_name(tree, cidx);
        if (!str_contains_ci(nm, st->search_query)) continue;

        double cx = x0 + col * (card_w + gap);
        DDRect tr = {cx, y, card_w, tile_h};
        if (tr.y + tr.h >= area.y && tr.y <= area.y + area.h) {
            bool sel = (st->selected_node == cidx);
            bool hov = (st->hovered_node == cidx);
            bool staged = is_node_staged(st, cidx);
            dd_canvas_round_rect(cv, tr, 5.0, (sel || hov) ? th->chip : th->card, (sel || hov) ? th->control_border : th->border, (sel || hov) ? 1.5 : 1.0);
            dd_canvas_add_viz_rect(cv, cidx, (DDRect){tr.x, tr.y, tr.w - 34.0, tr.h});

            DDRect ibox = {tr.x + 12.0, tr.y + 12.0, 40.0, 40.0};
            dd_canvas_round_rect(cv, ibox, 4.0, th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, category_icon((DDFileCategory)cn->category, false), ibox.x + 11.0, ibox.y + 11.0, 18.0, th->categories[cn->category]);

            char sz_s[32], age_s[48], meta_s[96];
            dd_format_bytes(cn->size_on_disk, sz_s, sizeof(sz_s));
            dd_format_relative_age(cn->modified_stamp, age_s, sizeof(age_s));
            snprintf(meta_s, sizeof(meta_s), "%s · %s", dd_category_name((DDFileCategory)cn->category), age_s);

            dd_canvas_text_clipped(cv, (DDRect){tr.x + 60.0, tr.y + 11.0, tr.w - 160.0, 20.0}, nm, 12.5, true, false, th->text);
            dd_canvas_text_clipped(cv, (DDRect){tr.x + 60.0, tr.y + 33.0, tr.w - 160.0, 18.0}, meta_s, 11.0, false, false, th->text_secondary);
            dd_canvas_text_Right(cv, tr.x + tr.w - 40.0, tr.y + 37.0, sz_s, 12.0, true, true, th->text);

            DDRect sbtn = {tr.x + tr.w - 28.0, tr.y + 21.0, 22.0, 22.0};
            dd_canvas_round_rect(cv, sbtn, 3.0, staged ? th->ink : th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, staged ? ICON_CHECK : ICON_PLUS, sbtn.x + 4.0, sbtn.y + 4.0, 14.0, staged ? th->on_ink : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_STAGE_NODE, cidx, 0, NULL, "Stage File", sbtn, true);
        }
        files_shown++;
        col++;
        if (col >= cols) {
            col = 0;
            y += tile_h + 10.0;
        }
    }
    if (col > 0) y += tile_h + 10.0;
    if (files_shown == 0) {
        dd_canvas_text(cv, x0, y + 16.0, "No files in this directory match the current view.", 12.0, false, false, th->text_secondary);
        y += 32.0;
    }

    clamp_scroll(&st->scroll_y_main, y - y0, area.h, &st->max_scroll_main);
    dd_canvas_pop_clip(cv);
}

static void draw_sunburst_arcs(DDAppState *st, DDCanvas *cv, double cx, double cy, double r_base, double ring_w,
                               int32_t folder_idx, int depth, int max_depth, double a0, double a1, int branch_idx) {
    if (depth > max_depth || a1 - a0 < 0.008) return;
    const DDFileTree *tree = st->tree;
    const DDTheme *th = &st->theme;
    const DDFileNode *fn = &tree->nodes[folder_idx];
    if (!fn->is_directory || fn->folder_idx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fn->folder_idx];
    int64_t psize = fn->size_on_disk;
    if (psize <= 0) return;

    double r_in = r_base + (depth - 1) * ring_w;
    double r_out = r_in + ring_w - 3.5;
    double cur_a = a0;

    for (int32_t i = 0; i < fe->child_count && i < 64; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (cn->is_deleted || cn->size_on_disk <= 0) continue;
        double span = ((double)cn->size_on_disk / (double)psize) * (a1 - a0);
        if (span < 0.014) break;

        const char *nm = dd_node_name(tree, cidx);
        int top_b = (depth == 1) ? i : branch_idx;
        DDColor col = node_color_for_mode(st, cidx, top_b, depth);
        if (depth == 2) col.a = 0.88;
        else if (depth >= 3) col.a = 0.76;
        if (st->search_query[0] && !cn->is_directory && !str_contains_ci(nm, st->search_query)) {
            col.a = 0.24;
        }
        if (st->filter_category >= 0 && dd_node_dominant_category(tree, cidx) != (DDFileCategory)st->filter_category) {
            col.a = 0.20;
        }
        bool hov = (st->hovered_node == cidx);
        bool sel = (st->selected_node == cidx || hov);
        if (hov) {
            col = dd_color_shade(col, st->settings.is_dark ? 0.16 : -0.08);
            col.a = 1.0;
        }
        dd_canvas_arc_ring(cv, cx, cy, r_in, r_out, cur_a, cur_a + span - 0.006, col,
                           sel ? th->text : th->card);
        dd_canvas_add_viz_arc(cv, cidx, cx, cy, r_in, r_out, cur_a, cur_a + span);

        double mid_a = cur_a + span * 0.5;
        double mid_r = (r_in + r_out) * 0.5;
        /* Only show real readable labels on generous slices — never ugly 2-letter abbreviations */
        if (span * mid_r > 72.0 && ring_w > 26.0 && col.a > 0.5) {
            char lbl[18];
            dd_truncate_middle(nm, 12, lbl, sizeof(lbl));
            double lx = cx + cos(mid_a) * mid_r;
            double ly = cy + sin(mid_a) * mid_r;
            dd_canvas_text_center(cv, (DDRect){lx - 38.0, ly - 9.0, 76.0, 18.0}, lbl, 10.5, true, false, th->pastel_text_primary);
        }

        if (cn->is_directory && depth < max_depth) {
            draw_sunburst_arcs(st, cv, cx, cy, r_base, ring_w, cidx, depth + 1, max_depth, cur_a, cur_a + span, top_b);
        }
        cur_a += span;
    }
}

static void render_viz_sunburst(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_clear_viz_hits(cv);
    double cx = area.x + area.w * 0.5;
    double cy = area.y + area.h * 0.5;
    double max_r = fmin(area.w, area.h) * 0.44;
    if (max_r < 90.0) max_r = 90.0;
    double r_center = max_r * 0.34;
    if (r_center < 58.0) r_center = 58.0;
    if (r_center > 88.0) r_center = 88.0;
    int levels = st->depth_limit < 3 ? st->depth_limit : 3;
    if (levels < 2) levels = 2;
    double ring_w = (max_r - r_center) / (double)levels;

    /* Subtle base ring track */
    dd_canvas_arc_ring(cv, cx, cy, r_center + 5.0, r_center + 5.0 + ring_w - 3.5, 0.0, 2.0 * M_PI, th->track, dd_color_hex(0,0));

    draw_sunburst_arcs(st, cv, cx, cy, r_center + 5.0, ring_w, st->current_folder, 1, levels, -M_PI * 0.5, 1.5 * M_PI, 0);

    if (!th->is_dark) {
        dd_canvas_shadow(cv, (DDRect){cx - r_center, cy - r_center, r_center * 2.0, r_center * 2.0}, r_center, 10.0, 2.0, 0.09);
    }
    dd_canvas_circle(cv, cx, cy, r_center, th->card, th->border, 1.0);
    if (st->current_folder > 0) {
        dd_canvas_register_hit(cv, ACT_NAV_BACK, 0, 0, NULL, "Navigate Up",
                               (DDRect){cx - r_center * 0.78, cy - r_center * 0.78, r_center * 1.56, r_center * 1.56}, true);
    } else {
        dd_canvas_add_viz_circle(cv, st->current_folder, cx, cy, r_center);
    }

    bool show_hov = (st->hovered_node >= 0 && st->hovered_node < st->tree->node_count &&
                     st->hovered_node != st->current_folder && !st->tree->nodes[st->hovered_node].is_deleted);
    int32_t hub_idx = show_hov ? st->hovered_node : st->current_folder;
    const char *rname = dd_node_name(st->tree, hub_idx);
    char rtrunc[24], rsz[32], rsub[32];
    dd_truncate_middle(rname, 15, rtrunc, sizeof(rtrunc));
    dd_format_bytes(st->tree->nodes[hub_idx].size_on_disk, rsz, sizeof(rsz));

    dd_canvas_text_center(cv, (DDRect){cx - r_center + 8.0, cy - 26.0, (r_center - 8.0) * 2.0, 18.0}, rtrunc, 12.0, true, false, th->text);
    dd_canvas_text_center(cv, (DDRect){cx - r_center + 6.0, cy - 6.0, (r_center - 6.0) * 2.0, 20.0}, rsz, 13.5, true, false, show_hov ? th->focus_ring : th->text_secondary);
    if (show_hov) {
        int64_t ptot = st->tree->nodes[st->current_folder].size_on_disk;
        double share = (ptot > 0) ? ((double)st->tree->nodes[hub_idx].size_on_disk / (double)ptot) : 0.0;
        if (share > 1.0) share = 1.0;
        char pct[16];
        dd_format_percent(share, pct, sizeof(pct));
        snprintf(rsub, sizeof(rsub), "%s of folder", pct);
        dd_canvas_text_center(cv, (DDRect){cx - r_center + 6.0, cy + 16.0, (r_center - 6.0) * 2.0, 16.0}, rsub, 10.0, false, false, th->text_tertiary);
    } else if (st->current_folder > 0) {
        dd_canvas_text_center(cv, (DDRect){cx - r_center + 6.0, cy + 16.0, (r_center - 6.0) * 2.0, 16.0}, "\xe2\x86\x91 Back", 10.5, true, false, th->text_tertiary);
    }
}

static void draw_flame_bars(DDAppState *st, DDCanvas *cv, double x0, double w0, double y_top, double row_h,
                            int32_t folder_idx, int depth, int max_depth, int branch_idx) {
    if (depth > max_depth || w0 < 1.0) return;
    const DDFileTree *tree = st->tree;
    const DDTheme *th = &st->theme;
    const DDFileNode *fn = &tree->nodes[folder_idx];
    if (!fn->is_directory || fn->folder_idx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fn->folder_idx];
    int64_t psize = fn->size_on_disk;
    if (psize <= 0) return;

    double cx = x0;
    double ry = y_top + (depth - 1) * (row_h + 3.0);
    for (int32_t i = 0; i < fe->child_count && i < 96; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (cn->is_deleted || cn->size_on_disk <= 0) continue;
        double bw = ((double)cn->size_on_disk / (double)psize) * w0;
        if (bw < 1.0) break;

        const char *nm = dd_node_name(tree, cidx);
        int top_b = (depth == 1) ? i : branch_idx;
        DDColor col = node_color_for_mode(st, cidx, top_b, depth);
        if (st->search_query[0] && !cn->is_directory && !str_contains_ci(nm, st->search_query)) {
            col.a = 0.28;
        }
        DDRect br = {cx, ry, bw > 2.0 ? bw - 1.0 : bw, row_h};
        bool sel = (st->selected_node == cidx || st->hovered_node == cidx);
        dd_canvas_round_rect(cv, br, 4.0, col, sel ? th->pastel_text_primary : dd_color_hex(0x0F172A, 0.2), sel ? 2.0 : 0.8);
        dd_canvas_add_viz_rect(cv, cidx, br);

        if (br.w > 28.0) {
            char ab[16];
            if (st->abbreviate_labels) {
                dd_abbreviate_label(nm, ab, sizeof(ab));
                nm = ab;
            }
            dd_canvas_text_clipped(cv, (DDRect){br.x + 5.0, br.y, br.w - 10.0, br.h}, nm, 11.0, true, false, th->pastel_text_primary);
        }
        if (cn->is_directory && depth < max_depth) {
            draw_flame_bars(st, cv, cx, bw, y_top, row_h, cidx, depth + 1, max_depth, top_b);
        }
        cx += bw;
    }
}

static void render_viz_flame(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_clear_viz_hits(cv);
    st->max_scroll_main = 0;
    double x0 = area.x + 14.0;
    double w0 = area.w - 28.0;
    int levels = st->depth_limit;
    double row_h = (area.h - 56.0) / (double)levels - 3.0;
    if (row_h > 38.0) row_h = 38.0;
    if (row_h < 22.0) row_h = 22.0;

    DDRect root_bar = {x0, area.y + 10.0, w0, 30.0};
    dd_canvas_round_rect(cv, root_bar, 4.0, th->chip, th->control_border, 1.0);
    char rlbl[256];
    if (st->current_folder > 0) {
        snprintf(rlbl, sizeof(rlbl), "↑ %s  (click to navigate up)", dd_node_name(st->tree, st->current_folder));
        dd_canvas_register_hit(cv, ACT_NAV_BACK, 0, 0, NULL, "Navigate Up", root_bar, true);
    } else {
        snprintf(rlbl, sizeof(rlbl), "%s", dd_node_name(st->tree, st->current_folder));
        dd_canvas_add_viz_rect(cv, st->current_folder, root_bar);
    }
    dd_canvas_text_clipped(cv, (DDRect){root_bar.x + 10.0, root_bar.y, root_bar.w - 20.0, root_bar.h},
                           rlbl, 12.5, true, false, th->text);

    draw_flame_bars(st, cv, x0, w0, area.y + 44.0, row_h, st->current_folder, 1, levels, 0);
}

static void draw_packed_bubbles(DDAppState *st, DDCanvas *cv, double cx, double cy, double R, int32_t folder_idx, int depth, int branch_idx) {
    if (R < 5.0 || depth > 3) return;
    const DDFileTree *tree = st->tree;
    const DDTheme *th = &st->theme;
    const DDFileNode *fn = &tree->nodes[folder_idx];
    if (!fn->is_directory || fn->folder_idx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fn->folder_idx];
    int64_t psize = fn->size_on_disk;
    if (psize <= 0 || fe->child_count == 0) return;

    int count = fe->child_count < 9 ? fe->child_count : 9;
    for (int i = 0; i < count; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (cn->is_deleted || cn->size_on_disk <= 0) continue;
        double ratio = (double)cn->size_on_disk / (double)psize;
        double bx = cx, by = cy, cr = R * 0.65;

        if (count == 1) {
            cr = R * 0.72;
        } else if (i == 0) {
            cr = R * (0.24 + 0.10 * sqrt(ratio));
            if (cr > R * 0.34) cr = R * 0.34;
            bx = cx;
            by = cy;
        } else {
            int ring_n = count - 1;
            double ang = -M_PI * 0.5 + (i - 1) * (2.0 * M_PI / (double)ring_n);
            double ring_r = R * 0.64;
            double max_ring_cr = (ring_n > 1) ? fmin(R * 0.21, ring_r * sin(M_PI / (double)ring_n) * 0.88) : (R * 0.24);
            cr = sqrt(ratio) * R * 0.48;
            if (cr < 7.0) cr = 7.0;
            if (cr > max_ring_cr) cr = max_ring_cr;
            bx = cx + cos(ang) * ring_r;
            by = cy + sin(ang) * ring_r;
        }

        const char *nm = dd_node_name(tree, cidx);
        int top_b = (depth == 1) ? i : branch_idx;
        DDColor col = node_color_for_mode(st, cidx, top_b, depth);
        col.a = cn->is_directory ? 0.62 : 0.92;
        if (st->search_query[0] && !cn->is_directory && !str_contains_ci(nm, st->search_query)) {
            col.a = 0.22;
        }
        bool sel = (st->selected_node == cidx || st->hovered_node == cidx);
        dd_canvas_circle(cv, bx, by, cr, col, sel ? th->pastel_text_primary : dd_color_hex(0x0F172A, 0.35), sel ? 2.0 : 1.0);
        dd_canvas_add_viz_circle(cv, cidx, bx, by, cr);

        if (cn->is_directory && depth < 3 && cr > 28.0) {
            draw_packed_bubbles(st, cv, bx, by, cr * 0.86, cidx, depth + 1, top_b);
        }
        if (cr > 18.0 && (!cn->is_directory || depth >= 3 || cr <= 28.0)) {
            char ab[20];
            if (st->abbreviate_labels || cr < 32.0) {
                dd_abbreviate_label(nm, ab, sizeof(ab));
                nm = ab;
            } else {
                dd_truncate_middle(nm, (int)(cr / 3.5), ab, sizeof(ab));
                nm = ab;
            }
            dd_canvas_text_center(cv, (DDRect){bx - cr + 4.0, by - 9.0, (cr - 4.0) * 2.0, 18.0}, nm, 10.5, true, false, th->pastel_text_primary);
        }
    }
}

static void render_viz_bubbles(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_clear_viz_hits(cv);
    st->max_scroll_main = 0;
    double cx = area.x + area.w * 0.5;
    double cy = area.y + area.h * 0.5;
    double R = fmin(area.w, area.h) * 0.45;
    dd_canvas_circle(cv, cx, cy, R, th->chip, th->border, 1.5);
    dd_canvas_add_viz_circle(cv, st->current_folder, cx, cy, R);
    draw_packed_bubbles(st, cv, cx, cy, R * 0.94, st->current_folder, 1, 0);
}

static void render_viz_mindmap(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    const DDFileTree *tree = st->tree;
    dd_canvas_clear_viz_hits(cv);
    st->max_scroll_main = 0;

    double rx = area.x + 90.0;
    double ry = area.y + area.h * 0.5;
    int32_t root_idx = st->current_folder;
    int32_t fidx = tree->nodes[root_idx].folder_idx;
    if (fidx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fidx];
    int64_t rsize = tree->nodes[root_idx].size_on_disk;
    if (rsize <= 0) rsize = 1;

    int l1_count = fe->child_count < 10 ? fe->child_count : 10;
    double col1_x = area.x + area.w * 0.44;
    double col2_x = area.x + area.w * 0.78;
    double l2_step = (l1_count > 1) ? fmin(22.0, ((area.h - 88.0) / (double)(l1_count - 1)) / 3.1) : 22.0;

    for (int i = 0; i < l1_count; i++) {
        int32_t cidx = fe->children[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        if (cn->is_deleted) continue;
        double frac = (l1_count == 1) ? 0.5 : ((double)i / (double)(l1_count - 1));
        double cy = area.y + 44.0 + frac * (area.h - 88.0);
        double share = (double)cn->size_on_disk / (double)rsize;
        double lw = 1.5 + share * 10.0;
        DDColor col = node_color_for_mode(st, cidx, i, 1);

        dd_canvas_bezier(cv, rx, ry, (rx + col1_x) * 0.5, ry, (rx + col1_x) * 0.5, cy, col1_x, cy, col, lw);

        if (cn->is_directory && cn->folder_idx >= 0) {
            const DDFolderExtra *cfe = &tree->folders[cn->folder_idx];
            int l2_n = cfe->child_count < 3 ? cfe->child_count : 3;
            for (int j = 0; j < l2_n; j++) {
                int32_t gcidx = cfe->children[j];
                const DDFileNode *gcn = &tree->nodes[gcidx];
                if (gcn->is_deleted) continue;
                double gcy = cy + (j - (l2_n - 1) * 0.5) * l2_step;
                if (gcy < area.y + 18.0 || gcy > area.y + area.h - 18.0) continue;
                DDColor gcol = node_color_for_mode(st, gcidx, i, 2);
                dd_canvas_bezier(cv, col1_x, cy, (col1_x + col2_x) * 0.5, cy, (col1_x + col2_x) * 0.5, gcy, col2_x, gcy, gcol, 1.6);
                dd_canvas_circle(cv, col2_x, gcy, 6.0, gcol, th->pastel_text_primary, 1.0);
                dd_canvas_add_viz_circle(cv, gcidx, col2_x, gcy, 10.0);

                const char *gnm = dd_node_name(tree, gcidx);
                char gab[16];
                if (st->abbreviate_labels) {
                    dd_abbreviate_label(gnm, gab, sizeof(gab));
                    gnm = gab;
                }
                dd_canvas_text_clipped(cv, (DDRect){col2_x + 12.0, gcy - 9.0, area.x + area.w - col2_x - 20.0, 18.0}, gnm, 11.0, false, false, th->text);
            }
        }

        double rad = 7.0 + sqrt(share) * 14.0;
        dd_canvas_circle(cv, col1_x, cy, rad, col, th->pastel_text_primary, 1.4);
        dd_canvas_add_viz_circle(cv, cidx, col1_x, cy, rad + 4.0);

        const char *nm = dd_node_name(tree, cidx);
        char ab[16], sz_s[32], lbl[160];
        if (st->abbreviate_labels) {
            dd_abbreviate_label(nm, ab, sizeof(ab));
            nm = ab;
        }
        dd_format_bytes(cn->size_on_disk, sz_s, sizeof(sz_s));
        snprintf(lbl, sizeof(lbl), "%s (%s)", nm, sz_s);
        DDRect lbox = {col1_x + rad + 8.0, cy - 11.0, 170.0, 22.0};
        dd_canvas_round_rect(cv, lbox, 4.0, th->card, th->border, 1.0);
        dd_canvas_text_clipped(cv, (DDRect){lbox.x + 6.0, lbox.y, lbox.w - 12.0, lbox.h}, lbl, 11.0, true, false, th->text);
        dd_canvas_add_viz_rect(cv, cidx, lbox);
    }

    dd_canvas_circle(cv, rx, ry, 26.0, th->card, th->control_border, 1.5);
    dd_canvas_draw_icon(cv, ICON_FOLDER, rx - 9.0, ry - 9.0, 18.0, th->text_secondary);
    if (st->current_folder > 0) {
        dd_canvas_register_hit(cv, ACT_NAV_BACK, 0, 0, NULL, "Navigate Up", (DDRect){rx - 26.0, ry - 26.0, 52.0, 52.0}, true);
    } else {
        dd_canvas_add_viz_circle(cv, root_idx, rx, ry, 26.0);
    }
    char rtrunc[24];
    dd_truncate_middle(dd_node_name(tree, root_idx), 16, rtrunc, sizeof(rtrunc));
    dd_canvas_text_center(cv, (DDRect){rx - 54.0, ry + 30.0, 108.0, 20.0}, rtrunc, 12.0, true, false, th->text);
}

static void render_viz_topsizes(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    const DDFileTree *tree = st->tree;
    dd_canvas_clear_viz_hits(cv);
    dd_canvas_push_clip(cv, area);

    dd_top_sizes_compute(tree, st->current_folder, &st->top_sizes_cache);

    double x0 = area.x + 16.0;
    double w0 = area.w - 32.0;
    double y = area.y + 10.0;

    static const char * const scopes[3] = {"In this folder", "Biggest files anywhere", "Biggest folders anywhere"};
    draw_segmented_pills(cv, th, x0, y, 28.0, scopes, NULL, 3, (int)st->top_scope, ACT_TOP_SCOPE, 11.5, 20.0, false);
    y += 36.0;

    draw_section_caption(cv, th, x0 + 18.0, y + 12.0, "#");
    draw_section_caption(cv, th, x0 + 66.0, y + 12.0, "NAME");
    draw_section_caption(cv, th, x0 + w0 - 188.0, y + 12.0, "KIND");
    draw_section_caption(cv, th, x0 + w0 - 128.0, y + 12.0, "SHARE");
    draw_section_caption(cv, th, x0 + w0 - 68.0, y + 12.0, "SIZE");
    y += 18.0;
    dd_canvas_fill_rect(cv, (DDRect){x0, y, w0, 1.0}, th->divider);
    y += 1.0;

    DDRect list_area = {area.x, y, area.w, area.h - (y - area.y)};
    dd_canvas_push_clip(cv, list_area);
    double y0 = y - st->scroll_y_main;
    y = y0;

    int count = 0;
    int32_t folder_fidx = tree->nodes[st->current_folder].folder_idx;
    if (st->top_scope == SCOPE_THIS_FOLDER && folder_fidx >= 0) {
        count = tree->folders[folder_fidx].child_count;
        if (count > 200) count = 200;
    } else if (st->top_scope == SCOPE_FILES_ANYWHERE) {
        count = st->top_sizes_cache.top_files_count;
    } else if (st->top_scope == SCOPE_FOLDERS_ANYWHERE) {
        count = st->top_sizes_cache.top_folders_count;
    }

    int64_t max_sz = 1;
    int64_t folder_total = tree->nodes[st->current_folder].size_on_disk;
    if (folder_total <= 0) folder_total = 1;

    int rank = 1;
    for (int i = 0; i < count; i++) {
        int32_t nidx = -1;
        if (st->top_scope == SCOPE_THIS_FOLDER) nidx = tree->folders[folder_fidx].children[i];
        else if (st->top_scope == SCOPE_FILES_ANYWHERE) nidx = st->top_sizes_cache.top_files[i].node_idx;
        else nidx = st->top_sizes_cache.top_folders[i].node_idx;

        if (nidx < 0 || tree->nodes[nidx].is_deleted) continue;
        const DDFileNode *n = &tree->nodes[nidx];
        const char *nm = dd_node_name(tree, nidx);
        if (!str_contains_ci(nm, st->search_query)) continue;
        if (rank == 1 && n->size_on_disk > 0) max_sz = n->size_on_disk;

        DDRect row = {x0, y, w0, 38.0};
        if (row.y + row.h >= list_area.y && row.y <= list_area.y + list_area.h) {
            bool sel = (st->selected_node == nidx || st->hovered_node == nidx);
            bool staged = is_node_staged(st, nidx);
            if (sel) dd_canvas_round_rect(cv, row, 4.0, th->chip, dd_color_hex(0,0), 0.0);
            dd_canvas_fill_rect(cv, (DDRect){x0, y + 38.0, w0, 1.0}, th->divider);
            dd_canvas_add_viz_rect(cv, nidx, (DDRect){x0, y, w0 - 40.0, 38.0});

            char rstr[16];
            snprintf(rstr, sizeof(rstr), "%d", rank);
            dd_canvas_text_Right(cv, x0 + 28.0, y + 24.0, rstr, 11.0, false, true, th->text_tertiary);

            DDFileCategory cat = dd_node_dominant_category(tree, nidx);
            DDColor cat_c = th->categories[cat];
            dd_canvas_draw_icon(cv, category_icon(cat, n->is_directory), x0 + 42.0, y + 11.0, 16.0, cat_c);

            double name_x = x0 + 66.0;
            double name_w = w0 - 420.0;
            if (name_w < 110.0) name_w = 110.0;

            char label_buf[256];
            if (st->top_scope != SCOPE_THIS_FOLDER && n->parent_idx >= 0) {
                snprintf(label_buf, sizeof(label_buf), "%s  (%s)", nm, dd_node_name(tree, n->parent_idx));
            } else {
                snprintf(label_buf, sizeof(label_buf), "%s", nm);
            }
            dd_canvas_text_clipped(cv, (DDRect){name_x, y, name_w, 38.0}, label_buf, 12.0, n->is_directory, false, th->text);

            double bar_x = name_x + name_w + 10.0;
            double bar_w = w0 - (bar_x - x0) - 240.0;
            if (bar_w >= 48.0) {
                DDRect btrack = {bar_x, y + 15.0, bar_w, 8.0};
                dd_canvas_round_rect(cv, btrack, 2.0, th->track, dd_color_hex(0,0), 0.0);
                double fill_w = ((double)n->size_on_disk / (double)max_sz) * bar_w;
                if (fill_w < 4.0 && n->size_on_disk > 0) fill_w = 4.0;
                if (fill_w > 0.0) {
                    dd_canvas_round_rect(cv, (DDRect){bar_x, y + 15.0, fill_w, 8.0}, 2.0, cat_c, dd_color_hex(0,0), 0.0);
                }
            }

            char kind_s[48], pct_s[24], sz_s[32];
            if (n->is_directory && n->folder_idx >= 0) {
                snprintf(kind_s, sizeof(kind_s), "%d files", (int)tree->folders[n->folder_idx].file_count);
            } else {
                snprintf(kind_s, sizeof(kind_s), "%s", dd_category_name(cat));
            }
            double share = (double)n->size_on_disk / (double)folder_total;
            if (share > 1.0) share = 1.0;
            dd_format_percent(share, pct_s, sizeof(pct_s));
            dd_format_bytes(n->size_on_disk, sz_s, sizeof(sz_s));

            dd_canvas_text_Right(cv, x0 + w0 - 152.0, y + 24.0, kind_s, 11.0, false, false, th->text_secondary);
            dd_canvas_text_Right(cv, x0 + w0 - 102.0, y + 24.0, pct_s, 11.0, false, true, th->text_tertiary);
            dd_canvas_text_Right(cv, x0 + w0 - 42.0, y + 24.0, sz_s, 12.0, true, true, th->text);

            DDRect sbtn = {x0 + w0 - 32.0, y + 7.0, 24.0, 24.0};
            dd_canvas_round_rect(cv, sbtn, 3.0, staged ? th->ink : th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, staged ? ICON_CHECK : ICON_PLUS, sbtn.x + 5.0, sbtn.y + 5.0, 14.0, staged ? th->on_ink : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_STAGE_NODE, nidx, 0, NULL, "Stage Item", sbtn, true);
        }
        rank++;
        y += 39.0;
    }

    clamp_scroll(&st->scroll_y_main, y - y0, list_area.h, &st->max_scroll_main);
    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_viz_agemap(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    const DDFileTree *tree = st->tree;
    dd_canvas_clear_viz_hits(cv);
    dd_canvas_push_clip(cv, area);

    dd_age_report_compute(tree, st->current_folder, &st->age_report);
    const DDAgeReport *rep = &st->age_report;

    double x0 = area.x + 16.0;
    double w0 = area.w - 32.0;
    double y0 = area.y + 12.0 - st->scroll_y_main;
    double y = y0;

    draw_section_caption(cv, th, x0, y + 10.0, "AGE DISTRIBUTION");
    y += 18.0;

    const char *b_names[6] = {"Last 7 days", "8-30 days", "1-3 months", "3-12 months", "1-2 years", "Over 2 years"};
    int64_t max_b = 1;
    for (int b = 0; b < 6; b++) if (rep->bucket_bytes[b] > max_b) max_b = rep->bucket_bytes[b];

    double bw = (w0 - 50.0) / 6.0;
    for (int b = 0; b < 6; b++) {
        DDRect bc = {x0 + b * (bw + 10.0), y, bw, 74.0};
        dd_canvas_round_rect(cv, bc, 4.0, th->card, th->border, 1.0);
        DDRect track_r = {bc.x + 10.0, bc.y + 10.0, bc.w - 20.0, 6.0};
        dd_canvas_round_rect(cv, track_r, 2.0, th->track, dd_color_hex(0,0), 0.0);
        double fill_w = track_r.w * ((double)rep->bucket_bytes[b] / (double)max_b);
        if (fill_w > 0.0) {
            dd_canvas_round_rect(cv, (DDRect){track_r.x, track_r.y, fmax(4.0, fill_w), 6.0}, 2.0, th->age_buckets[b], dd_color_hex(0,0), 0.0);
        }
        dd_canvas_text_clipped(cv, (DDRect){bc.x + 10.0, bc.y + 22.0, bc.w - 20.0, 18.0}, b_names[b], 11.0, false, false, th->text_secondary);
        char bsz[32];
        dd_format_bytes(rep->bucket_bytes[b], bsz, sizeof(bsz));
        dd_canvas_text_clipped(cv, (DDRect){bc.x + 10.0, bc.y + 44.0, bc.w - 20.0, 20.0}, bsz, 13.0, true, true, th->text);
    }
    y += 92.0;

    static const char * const months[12] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    char hm_hdr[128];
    if (rep->busiest_bytes > 0) {
        char bus_sz[32];
        dd_format_bytes(rep->busiest_bytes, bus_sz, sizeof(bus_sz));
        snprintf(hm_hdr, sizeof(hm_hdr), "ACTIVITY BY MONTH  ·  PEAK: %s %d (%s)", months[rep->busiest_month], rep->busiest_year, bus_sz);
    } else {
        snprintf(hm_hdr, sizeof(hm_hdr), "ACTIVITY BY MONTH");
    }
    draw_section_caption(cv, th, x0, y + 10.0, hm_hdr);
    y += 20.0;

    double cell_w = (w0 - 60.0) / 12.0;
    for (int m = 0; m < 12; m++) {
        dd_canvas_text(cv, x0 + 52.0 + m * cell_w, y + 12.0, months[m], 10.5, false, false, th->text_tertiary);
    }
    y += 18.0;

    int64_t hm_max = rep->busiest_bytes > 0 ? rep->busiest_bytes : 1;
    for (int yr = 0; yr < rep->year_count; yr++) {
        char ystr[16];
        snprintf(ystr, sizeof(ystr), "%d", rep->years[yr]);
        dd_canvas_text(cv, x0, y + 16.0, ystr, 11.0, false, true, th->text_secondary);
        for (int m = 0; m < 12; m++) {
            double intensity = (double)rep->heatmap[yr][m] / (double)hm_max;
            DDColor c = th->categories[CAT_VIDEO];
            c.a = 0.25 + 0.75 * sqrt(intensity);
            if (intensity <= 0.0) c = th->track;
            dd_canvas_round_rect(cv, (DDRect){x0 + 50.0 + m * cell_w, y + 2.0, cell_w - 4.0, 18.0}, 2.0, c, th->border, 0.6);
        }
        y += 22.0;
    }
    y += 20.0;

    draw_section_caption(cv, th, x0, y + 14.0, "LARGE UNTOUCHED FILES (>= 40 MB, > 1 YEAR)");
    if (rep->big_untouched_count > 0) {
        char btn_lbl[64];
        snprintf(btn_lbl, sizeof(btn_lbl), "Stage top %d", rep->big_untouched_count);
        draw_outline_button(cv, th, (DDRect){x0 + w0 - 140.0, y, 140.0, 26.0}, btn_lbl, false, ACT_STAGE_TOP_UNTOUCHED, 0, 0, NULL);
    }
    y += 32.0;

    if (rep->big_untouched_count == 0) {
        DDRect emp = {x0, y, w0, 40.0};
        dd_canvas_round_rect(cv, emp, 4.0, th->card, th->border, 1.0);
        dd_canvas_text_center(cv, emp, "No files >= 40 MB older than 1 year in this folder.", 11.5, false, false, th->text_secondary);
        y += 48.0;
    } else {
        dd_canvas_fill_rect(cv, (DDRect){x0, y, w0, 1.0}, th->divider);
        for (int i = 0; i < rep->big_untouched_count; i++) {
            int32_t nidx = rep->big_untouched[i].node_idx;
            if (nidx < 0 || tree->nodes[nidx].is_deleted) continue;
            const char *nm = dd_node_name(tree, nidx);
            if (!str_contains_ci(nm, st->search_query)) continue;
            DDRect r = {x0, y, w0, 36.0};
            if (r.y + r.h >= area.y && r.y <= area.y + area.h) {
                const DDFileNode *n = &tree->nodes[nidx];
                char sz_s[32], age_s[48];
                dd_format_bytes(n->size_on_disk, sz_s, sizeof(sz_s));
                dd_format_relative_age(n->modified_stamp, age_s, sizeof(age_s));
                bool staged = is_node_staged(st, nidx);
                bool sel = (st->selected_node == nidx || st->hovered_node == nidx);

                if (sel) dd_canvas_round_rect(cv, r, 4.0, th->chip, dd_color_hex(0,0), 0.0);
                dd_canvas_fill_rect(cv, (DDRect){x0, y + 36.0, w0, 1.0}, th->divider);
                dd_canvas_add_viz_rect(cv, nidx, (DDRect){x0, y, w0 - 44.0, 36.0});
                dd_canvas_text_clipped(cv, (DDRect){x0 + 10.0, y, w0 - 210.0, 36.0}, nm, 12.0, true, false, th->text);
                dd_canvas_text_Right(cv, x0 + w0 - 118.0, y + 23.0, age_s, 11.0, false, false, th->text_secondary);
                dd_canvas_text_Right(cv, x0 + w0 - 46.0, y + 23.0, sz_s, 12.0, true, true, th->text);

                DDRect sbtn = {x0 + w0 - 34.0, y + 5.0, 26.0, 26.0};
                dd_canvas_round_rect(cv, sbtn, 3.0, staged ? th->ink : th->chip, th->border, 1.0);
                dd_canvas_draw_icon(cv, staged ? ICON_CHECK : ICON_PLUS, sbtn.x + 6.0, sbtn.y + 6.0, 14.0, staged ? th->on_ink : th->text_secondary);
                dd_canvas_register_hit(cv, ACT_STAGE_NODE, nidx, 1, NULL, "Toggle Stage Untouched File", sbtn, true);
            }
            y += 37.0;
        }
    }

    clamp_scroll(&st->scroll_y_main, y - y0, area.h, &st->max_scroll_main);
    dd_canvas_pop_clip(cv);
}

static void draw_list_outline(DDAppState *st, DDCanvas *cv, DDRect area, double x0, double w0, double *io_y, int32_t folder_idx, int depth) {
    const DDFileTree *tree = st->tree;
    const DDTheme *th = &st->theme;
    int32_t fidx = tree->nodes[folder_idx].folder_idx;
    if (fidx < 0) return;
    const DDFolderExtra *fe = &tree->folders[fidx];
    int64_t psize = tree->nodes[folder_idx].size_on_disk;
    if (psize <= 0) psize = 1;

    int limit = fe->child_count < 300 ? fe->child_count : 300;
    int32_t sorted[300];
    int scount = 0;
    for (int i = 0; i < limit; i++) {
        int32_t cidx = fe->children[i];
        if (!tree->nodes[cidx].is_deleted) sorted[scount++] = cidx;
    }

    if (st->list_sort_col != 0 || st->list_sort_asc) {
        for (int i = 0; i < scount - 1; i++) {
            for (int j = i + 1; j < scount; j++) {
                const DDFileNode *na = &tree->nodes[sorted[i]];
                const DDFileNode *nb = &tree->nodes[sorted[j]];
                int cmp = 0;
                if (st->list_sort_col == 1) {
                    cmp = strcasecmp(dd_node_name(tree, sorted[i]), dd_node_name(tree, sorted[j]));
                } else if (st->list_sort_col == 2) {
                    cmp = (nb->modified_stamp > na->modified_stamp) - (nb->modified_stamp < na->modified_stamp);
                } else {
                    cmp = (nb->size_on_disk > na->size_on_disk) - (nb->size_on_disk < na->size_on_disk);
                }
                if (st->list_sort_asc) cmp = -cmp;
                if (cmp > 0) {
                    int32_t t = sorted[i];
                    sorted[i] = sorted[j];
                    sorted[j] = t;
                }
            }
        }
    }

    for (int i = 0; i < scount; i++) {
        int32_t cidx = sorted[i];
        const DDFileNode *cn = &tree->nodes[cidx];
        const char *nm = dd_node_name(tree, cidx);
        if (st->search_query[0] && !cn->is_directory && !str_contains_ci(nm, st->search_query)) continue;

        double y = *io_y;
        DDRect row = {x0, y, w0, 32.0};
        if (row.y + row.h >= area.y && row.y <= area.y + area.h) {
            bool sel = (st->selected_node == cidx || st->hovered_node == cidx);
            bool staged = is_node_staged(st, cidx);
            if (sel) dd_canvas_round_rect(cv, row, 4.0, th->chip, dd_color_hex(0,0), 0.0);
            dd_canvas_fill_rect(cv, (DDRect){x0, y + 32.0, w0, 1.0}, th->divider);
            dd_canvas_add_viz_rect(cv, cidx, (DDRect){x0, y, w0 - 38.0, 32.0});

            double indent = x0 + 6.0 + depth * 20.0;
            bool has_children = (cn->is_directory && cn->folder_idx >= 0 && tree->folders[cn->folder_idx].child_count > 0);
            bool exp = is_folder_expanded(st, cidx);
            if (has_children) {
                DDRect disc = {indent, y + 6.0, 20.0, 20.0};
                dd_canvas_draw_icon(cv, exp ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, disc.x + 3.0, disc.y + 3.0, 14.0, th->text_secondary);
                dd_canvas_register_hit(cv, ACT_TOGGLE_LIST_EXPAND, cidx, 0, NULL, "Expand Folder", disc, true);
            }
            indent += 22.0;

            DDFileCategory cat = dd_node_dominant_category(tree, cidx);
            dd_canvas_draw_icon(cv, category_icon(cat, cn->is_directory), indent, y + 8.0, 15.0, th->categories[cat]);
            dd_canvas_text_clipped(cv, (DDRect){indent + 20.0, y, w0 - (indent - x0) - 310.0, 32.0}, nm, 12.0, cn->is_directory, false, th->text);

            char mod_s[48];
            dd_format_relative_age(cn->modified_stamp, mod_s, sizeof(mod_s));
            dd_canvas_text_Right(cv, x0 + w0 - 216.0, y + 21.0, mod_s, 11.0, false, false, th->text_secondary);

            double share = (double)cn->size_on_disk / (double)psize;
            if (share > 1.0) share = 1.0;
            DDRect mbar = {x0 + w0 - 198.0, y + 12.0, 56.0, 8.0};
            dd_canvas_round_rect(cv, mbar, 2.0, th->track, dd_color_hex(0,0), 0);
            if (share > 0.01) {
                dd_canvas_round_rect(cv, (DDRect){mbar.x, mbar.y, mbar.w * share, mbar.h}, 2.0, th->categories[cat], dd_color_hex(0,0), 0);
            }

            char pct_s[24], sz_s[32];
            dd_format_percent(share, pct_s, sizeof(pct_s));
            dd_format_bytes(cn->size_on_disk, sz_s, sizeof(sz_s));
            dd_canvas_text_Right(cv, x0 + w0 - 104.0, y + 21.0, pct_s, 11.0, false, true, th->text_secondary);
            dd_canvas_text_Right(cv, x0 + w0 - 40.0, y + 21.0, sz_s, 12.0, true, true, th->text);

            DDRect sbtn = {x0 + w0 - 30.0, y + 5.0, 22.0, 22.0};
            dd_canvas_round_rect(cv, sbtn, 3.0, staged ? th->ink : th->chip, th->border, 1.0);
            dd_canvas_draw_icon(cv, staged ? ICON_CHECK : ICON_PLUS, sbtn.x + 4.0, sbtn.y + 4.0, 14.0, staged ? th->on_ink : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_STAGE_NODE, cidx, 0, NULL, "Stage Item", sbtn, true);
        }
        *io_y += 33.0;

        if (cn->is_directory && is_folder_expanded(st, cidx) && depth < 8) {
            draw_list_outline(st, cv, area, x0, w0, io_y, cidx, depth + 1);
        }
    }
}

static void render_viz_list(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_clear_viz_hits(cv);
    dd_canvas_push_clip(cv, area);

    double x0 = area.x + 16.0;
    double w0 = area.w - 32.0;
    double hdr_y = area.y + 6.0;

    const char *n_hdr = st->list_sort_col == 1 ? (st->list_sort_asc ? "NAME ↑" : "NAME ↓") : "NAME";
    const char *m_hdr = st->list_sort_col == 2 ? (st->list_sort_asc ? "MODIFIED ↑" : "MODIFIED ↓") : "MODIFIED";
    const char *s_hdr = st->list_sort_col == 0 ? (st->list_sort_asc ? "SIZE ↑" : "SIZE ↓") : "SIZE";

    dd_canvas_text(cv, x0 + 28.0, hdr_y + 18.0, n_hdr, 10.5, true, false, st->list_sort_col == 1 ? th->text : th->text_tertiary);
    dd_canvas_register_hit(cv, ACT_LIST_SORT, 1, 0, NULL, "Sort by Name", (DDRect){x0, hdr_y, 140.0, 26.0}, true);

    dd_canvas_text_Right(cv, x0 + w0 - 216.0, hdr_y + 18.0, m_hdr, 10.5, true, false, st->list_sort_col == 2 ? th->text : th->text_tertiary);
    dd_canvas_register_hit(cv, ACT_LIST_SORT, 2, 0, NULL, "Sort by Modified", (DDRect){x0 + w0 - 296.0, hdr_y, 88.0, 26.0}, true);

    dd_canvas_text_Right(cv, x0 + w0 - 104.0, hdr_y + 18.0, "SHARE", 10.5, true, false, th->text_tertiary);

    dd_canvas_text_Right(cv, x0 + w0 - 40.0, hdr_y + 18.0, s_hdr, 10.5, true, false, st->list_sort_col == 0 ? th->text : th->text_tertiary);
    dd_canvas_register_hit(cv, ACT_LIST_SORT, 0, 0, NULL, "Sort by Size", (DDRect){x0 + w0 - 96.0, hdr_y, 64.0, 26.0}, true);

    dd_canvas_fill_rect(cv, (DDRect){x0, hdr_y + 26.0, w0, 1.0}, th->divider);

    DDRect list_r = {area.x, hdr_y + 27.0, area.w, area.h - 33.0};
    dd_canvas_push_clip(cv, list_r);
    double y0 = list_r.y - st->scroll_y_main;
    double y = y0;
    draw_list_outline(st, cv, list_r, x0, w0, &y, st->current_folder, 0);
    clamp_scroll(&st->scroll_y_main, y - y0, list_r.h, &st->max_scroll_main);
    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_explore_tab(DDAppState *st, DDCanvas *cv, DDRect main_r) {
    const DDTheme *th = &st->theme;
    dd_canvas_fill_rect(cv, main_r, th->background);

    if (st->scan_progress.is_running) {
        double cx = main_r.x + main_r.w * 0.5;
        double cy = main_r.y + main_r.h * 0.45;
        double ang = fmod(dd_now_seconds() * 4.0, 2.0 * M_PI);
        dd_canvas_arc_ring(cv, cx, cy - 44.0, 20.0, 28.0, ang, ang + 4.2, th->ink, dd_color_hex(0,0));
        dd_canvas_text_center(cv, (DDRect){cx - 160.0, cy - 4.0, 320.0, 28.0}, "Scanning...", 18.0, true, false, th->text);

        char b_sz[32], counter[128], trunc_p[96];
        dd_format_bytes(st->scan_progress.bytes_scanned, b_sz, sizeof(b_sz));
        snprintf(counter, sizeof(counter), "%lld files · %s", (long long)st->scan_progress.files_scanned, b_sz);
        dd_canvas_text_center(cv, (DDRect){cx - 200.0, cy + 28.0, 400.0, 24.0}, counter, 14.0, true, true, th->ink);

        dd_truncate_middle(st->scan_progress.current_path, 60, trunc_p, sizeof(trunc_p));
        dd_canvas_text_center(cv, (DDRect){cx - 260.0, cy + 56.0, 520.0, 20.0}, trunc_p, 11.5, false, true, th->text_secondary);

        draw_outline_button(cv, th, (DDRect){cx - 60.0, cy + 92.0, 120.0, 34.0}, "Cancel Scan", false, ACT_CANCEL_SCAN, 0, 0, NULL);
        return;
    }

    if (!st->tree || st->tree->node_count == 0) {
        double cx = main_r.x + main_r.w * 0.5;
        double cy = main_r.y + 130.0;
        dd_canvas_circle(cv, cx, cy - 64.0, 32.0, th->chip, th->control_border, 1.0);
        dd_canvas_draw_icon(cv, ICON_SONAR, cx - 18.0, cy - 82.0, 36.0, th->ink);
        dd_canvas_text_center(cv, (DDRect){cx - 280.0, cy - 14.0, 560.0, 30.0}, "Map every byte on your system", 22.0, true, false, th->text);
        dd_canvas_text_center(cv, (DDRect){cx - 280.0, cy + 20.0, 560.0, 22.0}, "Select a drive or folder to visualize where your storage is going.", 12.5, false, false, th->text_secondary);
        draw_ink_button(cv, th, (DDRect){cx - 156.0, cy + 58.0, 150.0, 36.0}, "Scan Home", ACT_SCAN_HOME, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){cx + 6.0, cy + 58.0, 150.0, 36.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);

        if (st->monitor.volume_count > 0) {
            double vy = cy + 126.0;
            draw_section_caption(cv, th, cx - 100.0, vy, "DETECTED STORAGE DRIVES");
            vy += 22.0;

            int n_vol = (st->monitor.volume_count < 6) ? st->monitor.volume_count : 6;
            double card_w = 270.0;
            double card_h = 76.0;
            double gap = 14.0;
            int cols = (main_r.w >= 880.0) ? 3 : (main_r.w >= 600.0 ? 2 : 1);
            if (cols > n_vol) cols = n_vol;
            if (cols < 1) cols = 1;

            double total_grid_w = cols * card_w + (cols - 1) * gap;
            double start_x = cx - total_grid_w * 0.5;

            for (int i = 0; i < n_vol; i++) {
                int r = i / cols;
                int c = i % cols;
                DDRect card_r = {start_x + c * (card_w + gap), vy + r * (card_h + gap), card_w, card_h};
                const DDVolumeInfo *v = &st->monitor.volumes[i];

                dd_canvas_round_rect(cv, card_r, 5.0, th->card, th->border, 1.0);
                dd_canvas_draw_icon(cv, ICON_TRAY, card_r.x + 12.0, card_r.y + 12.0, 16.0, th->ink);

                dd_canvas_text_clipped(cv, (DDRect){card_r.x + 36.0, card_r.y + 10.0, card_r.w - 44.0, 18.0}, v->name, 12.5, true, false, th->text);
                dd_canvas_text_clipped(cv, (DDRect){card_r.x + 36.0, card_r.y + 28.0, card_r.w - 44.0, 14.0}, v->mount_path, 10.5, false, true, th->text_secondary);

                double ratio = (v->total_bytes > 0) ? ((double)v->used_bytes / (double)v->total_bytes) : 0.0;
                DDRect bar_track = {card_r.x + 12.0, card_r.y + 48.0, card_r.w - 24.0, 6.0};
                dd_canvas_round_rect(cv, bar_track, 2.0, th->track, (DDColor){0,0,0,0}, 0.0);
                DDRect bar_fill = {card_r.x + 12.0, card_r.y + 48.0, bar_track.w * ratio, 6.0};
                dd_canvas_round_rect(cv, bar_fill, 2.0, (ratio > 0.9) ? th->used : (ratio > 0.8 ? th->ink : th->free_col), (DDColor){0,0,0,0}, 0.0);

                char f_buf[32], t_buf[32], stat_lbl[80];
                dd_format_bytes(v->free_bytes, f_buf, sizeof(f_buf));
                dd_format_bytes(v->total_bytes, t_buf, sizeof(t_buf));
                snprintf(stat_lbl, sizeof(stat_lbl), "%s free of %s", f_buf, t_buf);
                dd_canvas_text_clipped(cv, (DDRect){card_r.x + 12.0, card_r.y + 57.0, card_r.w - 24.0, 14.0}, stat_lbl, 10.0, false, false, th->text_secondary);

                dd_canvas_register_hit(cv, ACT_SCAN_RECENT, i, 0, v->mount_path, v->name, card_r, true);
            }
        }

        if (main_r.h >= 500.0) {
            DDRect feat_bar = {cx - 260.0, main_r.y + main_r.h - 48.0, 520.0, 26.0};
            dd_canvas_round_rect(cv, feat_bar, 4.0, th->chip, th->border, 1.0);
            dd_canvas_text_center(cv, feat_bar, "Parallel Work-Stealing Scan  ·  SHA-256 Deduplication  ·  Safe Trash Queue", 10.5, false, false, th->text_tertiary);
        }
        return;
    }

    double y = main_r.y + 10.0;
    double x = main_r.x + 16.0;
    double w = main_r.w - 32.0;

    if (st->tree->denied_count > 0 && !st->denied_banner_dismissed) {
        DDRect ban = {x, y, w, 36.0};
        dd_canvas_round_rect(cv, ban, 7.0, th->chip, th->control_border, 1.0);
        dd_canvas_draw_icon(cv, ICON_LOCK, x + 10.0, y + 10.0, 16.0, th->used_text);
        char msg[256];
        snprintf(msg, sizeof(msg), "%d folder%s couldn't be read: sizes may be incomplete (e.g. %s)",
                 (int)st->tree->denied_count, st->tree->denied_count == 1 ? "" : "s",
                 st->tree->denied_sample_count > 0 ? st->tree->denied_samples[0] : "restricted directory");
        dd_canvas_text_clipped(cv, (DDRect){x + 32.0, y, w - 280.0, 36.0}, msg, 11.5, false, false, th->text);
        draw_outline_button(cv, th, (DDRect){x + w - 240.0, y + 4.0, 72.0, 28.0}, "Rescan", false, ACT_RESCAN_CURRENT, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){x + w - 164.0, y + 4.0, 126.0, 28.0}, "Permissions Help", false, ACT_OPEN_PERMS_HELP, 0, 0, NULL);
        draw_square_icon_button(cv, th, (DDRect){x + w - 32.0, y + 4.0, 28.0, 28.0}, ICON_CLOSE, false, "Dismiss Notice", ACT_DISMISS_DENIED, 0);
        y += 44.0;
    }

    const DDFileNode *cur_n = &st->tree->nodes[st->current_folder];
    const DDFolderExtra *cur_fe = (cur_n->folder_idx >= 0) ? &st->tree->folders[cur_n->folder_idx] : NULL;
    char sz_str[32], dur_str[32];
    dd_format_bytes(cur_n->size_on_disk, sz_str, sizeof(sz_str));
    dd_format_duration(st->tree->scan_duration, dur_str, sizeof(dur_str));

    int32_t chain[64];
    int clen = 0;
    int32_t cur = st->current_folder;
    while (cur >= 0 && clen < 64) {
        chain[clen++] = cur;
        cur = st->tree->nodes[cur].parent_idx;
    }

    double bar_x = x;
    bool can_back = (st->current_folder > 0);
    DDRect back_r = {bar_x, y + 1.0, 28.0, 28.0};
    dd_canvas_round_rect(cv, back_r, 7.0, can_back ? th->card : th->panel, th->border, 1.0);
    dd_canvas_draw_icon(cv, ICON_CHEVRON_LEFT, back_r.x + 6.5, back_r.y + 6.5, 15.0, can_back ? th->text : th->text_tertiary);
    if (can_back) {
        dd_canvas_register_hit(cv, ACT_NAV_BACK, 0, 0, NULL, "Navigate Up", back_r, true);
    }
    bar_x += 34.0;

    int max_crumbs = (w < 850) ? 3 : (w < 1150 ? 5 : 7);
    int start = clen > max_crumbs ? max_crumbs : clen;
    if (clen > max_crumbs) {
        dd_canvas_text(cv, bar_x, y + 20.0, "\xe2\x80\xa6 /", 12.0, false, false, th->text_tertiary);
        bar_x += 26.0;
    }
    for (int i = start - 1; i >= 0; i--) {
        int32_t nidx = chain[i];
        const char *nm = dd_node_name(st->tree, nidx);
        bool is_cur = (i == 0);
        double nw = dd_canvas_measure_text(cv, nm, 12.5, is_cur, false) + 18.0;
        if (nw > 180.0) nw = 180.0;
        if (bar_x + nw > x + w - 240.0) break;
        DDRect cr = {bar_x, y + 1.0, nw, 28.0};
        if (is_cur) {
            dd_canvas_round_rect(cv, cr, 6.0, th->card, th->control_border, 1.0);
        }
        dd_canvas_text_clipped(cv, (DDRect){cr.x + 9.0, cr.y, cr.w - 18.0, cr.h}, nm, 12.5, is_cur, false, is_cur ? th->text : th->text_secondary);
        dd_canvas_register_hit(cv, ACT_BREADCRUMB, nidx, 0, NULL, nm, cr, true);
        bar_x += nw + 4.0;
        if (i > 0 && bar_x + 12.0 < x + w - 240.0) {
            dd_canvas_draw_icon(cv, ICON_CHEVRON_RIGHT, bar_x - 1.0, y + 9.5, 11.0, th->text_tertiary);
            bar_x += 12.0;
        }
    }

    if (bar_x + 96.0 < x + w - 130.0) {
        char sz_badge[96];
        snprintf(sz_badge, sizeof(sz_badge), "%s  \xc2\xb7  %d items", sz_str, cur_fe ? (int)(cur_fe->file_count + cur_fe->folder_count) : 0);
        double bw = dd_canvas_measure_text(cv, sz_badge, 11.0, true, false) + 18.0;
        DDRect s_pill = {bar_x + 6.0, y + 3.0, bw, 24.0};
        dd_canvas_round_rect(cv, s_pill, 12.0, th->panel, th->border, 1.0);
        dd_canvas_text_center(cv, s_pill, sz_badge, 11.0, true, false, th->text_secondary);
    }

    bool cur_copied = (dd_now_seconds() < st->copy_confirm_until);
    draw_outline_button(cv, th, (DDRect){x + w - 110.0, y + 1.0, 78.0, 28.0}, cur_copied ? "Copied \xe2\x9c\x93" : "Copy Path", cur_copied, ACT_COPY_CURRENT_PATH, 0, 0, NULL);
    draw_square_icon_button(cv, th, (DDRect){x + w - 28.0, y + 1.0, 28.0, 28.0}, ICON_REVEAL, false, "Show in Files", ACT_REVEAL_CURRENT, 0);
    y += 36.0;

    static const char * const mode_names[9] = {
        "Treemap", "Folders", "Sunburst", "Flame", "Bubbles", "Mind Map", "Top Sizes", "Age Map", "List"
    };

    bool has_color_mode = (st->viz_mode == VIZ_TREEMAP || st->viz_mode == VIZ_SUNBURST ||
                           st->viz_mode == VIZ_FLAME || st->viz_mode == VIZ_BUBBLES || st->viz_mode == VIZ_MINDMAP);
    bool has_depth = (st->viz_mode == VIZ_TREEMAP || st->viz_mode == VIZ_SUNBURST || st->viz_mode == VIZ_FLAME);

    double mode_ws[9];
    double total_modes_w = 18.0;
    for (int m = 0; m < 9; m++) {
        mode_ws[m] = dd_canvas_measure_text(cv, mode_names[m], 11.5, true, false) + 14.0;
        total_modes_w += mode_ws[m];
    }

    double right_tools_w = (has_color_mode ? 240.0 : 0.0) + (has_depth ? 120.0 : 0.0);
    bool single_toolbar_row = (total_modes_w + right_tools_w + 16.0 <= w);

    if (total_modes_w <= w) {
        draw_segmented_pills(cv, th, x, y, 30.0, mode_names, NULL, 9, (int)st->viz_mode, ACT_VIZ_MODE, 11.5, 14.0, true);
    } else {
        double mx = x;
        double mode_y = y;
        for (int m = 0; m < 9; m++) {
            bool act = ((int)st->viz_mode == m);
            if (mx > x && mx + mode_ws[m] > x + w) {
                mx = x;
                mode_y += 30.0;
            }
            DDRect mr = {mx, mode_y, mode_ws[m], 26.0};
            dd_canvas_round_rect(cv, mr, 6.0, act ? th->chip : th->panel, act ? th->control_border : th->border, 1.0);
            dd_canvas_text_center(cv, mr, mode_names[m], 11.5, act, false, act ? th->text : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_VIZ_MODE, m, 0, NULL, mode_names[m], mr, true);
            mx += mode_ws[m] + 4.0;
        }
        y = mode_y;
        single_toolbar_row = false;
    }

    double tools_y = single_toolbar_row ? (y + 2.0) : (y + 34.0);
    double ctrl_x = x + w;
    if (has_color_mode) {
        DDRect ab_r = {ctrl_x - 28.0, tools_y, 28.0, 26.0};
        draw_outline_button(cv, th, ab_r, "A", st->abbreviate_labels, ACT_TOGGLE_ABBREV, 0, 0, NULL);
        ctrl_x -= 34.0;
    }
    if (has_depth) {
        char d_lbl[32];
        snprintf(d_lbl, sizeof(d_lbl), "Depth %d", st->depth_limit);
        draw_outline_button(cv, th, (DDRect){ctrl_x - 24.0, tools_y, 24.0, 26.0}, "+", false, ACT_DEPTH_INC, 0, 0, NULL);
        dd_canvas_text_center(cv, (DDRect){ctrl_x - 84.0, tools_y, 58.0, 26.0}, d_lbl, 11.0, true, false, th->text_secondary);
        draw_outline_button(cv, th, (DDRect){ctrl_x - 110.0, tools_y, 24.0, 26.0}, "-", false, ACT_DEPTH_DEC, 0, 0, NULL);
        ctrl_x -= 118.0;
    }
    if (has_color_mode) {
        const char *cm_names[3] = {"By type", "By folder", "By age"};
        double seg_w = 198.0;
        DDRect c_seg = {ctrl_x - seg_w, tools_y, seg_w, 26.0};
        dd_canvas_round_rect(cv, c_seg, 7.0, th->panel, th->border, 1.0);
        double cw = (seg_w - 4.0) / 3.0;
        for (int c = 0; c < 3; c++) {
            bool act = ((int)st->color_mode == c);
            DDRect cr = {c_seg.x + 2.0 + c * cw, tools_y + 2.0, cw, 22.0};
            if (act) {
                DDColor brd = {th->ink.r, th->ink.g, th->ink.b, 0.42};
                dd_canvas_round_rect_grad(cv, cr, 5.5, dd_color_shade(th->chip, 0.10), th->chip, brd, 1.0);
            }
            dd_canvas_text_center(cv, cr, cm_names[c], 11.0, act, false, act ? th->text : th->text_secondary);
            dd_canvas_register_hit(cv, ACT_COLOR_MODE, c, 0, NULL, cm_names[c], cr, true);
        }
    }

    y = (single_toolbar_row || (!has_color_mode && !has_depth)) ? (y + 36.0) : (tools_y + 32.0);

    dd_canvas_fill_rect(cv, (DDRect){main_r.x, y, main_r.w, 1.0}, th->divider);
    y += 1.0;

    DDRect viz_area = {main_r.x, y, main_r.w, main_r.y + main_r.h - y - 32.0};
    bool show_legend = has_color_mode && (st->color_mode == COLOR_BY_TYPE || st->color_mode == COLOR_BY_AGE);

    switch (st->viz_mode) {
        case VIZ_TREEMAP:  render_viz_treemap(st, cv, viz_area); break;
        case VIZ_FOLDERS:  render_viz_folders(st, cv, viz_area); break;
        case VIZ_SUNBURST: render_viz_sunburst(st, cv, viz_area); break;
        case VIZ_FLAME:    render_viz_flame(st, cv, viz_area); break;
        case VIZ_BUBBLES:  render_viz_bubbles(st, cv, viz_area); break;
        case VIZ_MINDMAP:  render_viz_mindmap(st, cv, viz_area); break;
        case VIZ_TOPSIZES: render_viz_topsizes(st, cv, viz_area); break;
        case VIZ_AGEMAP:   render_viz_agemap(st, cv, viz_area); break;
        case VIZ_LIST:     render_viz_list(st, cv, viz_area); break;
        default: break;
    }

    DDRect strip = {viz_area.x, viz_area.y + viz_area.h, viz_area.w, 32.0};
    dd_canvas_fill_rect(cv, strip, th->panel);
    dd_canvas_fill_rect(cv, (DDRect){strip.x, strip.y, strip.w, 1.0}, th->divider);
    dd_canvas_push_clip(cv, strip);

    double lx = strip.x + 16.0;
    if (show_legend) {
        static const char * const age_names[6] = {"<7d", "7-30d", "1-3m", "3-12m", "1-2y", ">2y"};
        int n_leg = (st->color_mode == COLOR_BY_TYPE) ? CAT_COUNT : 6;
        for (int g = 0; g < n_leg; g++) {
            DDColor gc = (st->color_mode == COLOR_BY_TYPE) ? th->categories[g] : th->age_buckets[g];
            const char *gn = (st->color_mode == COLOR_BY_TYPE) ? dd_category_name((DDFileCategory)g) : age_names[g];
            if (lx + 65.0 > strip.x + strip.w - 300.0) break;
            dd_canvas_circle(cv, lx + 4.5, strip.y + 16.0, 4.5, gc, dd_color_hex(0,0), 0.0);
            dd_canvas_text(cv, lx + 13.0, strip.y + 20.0, gn, 10.5, false, false, th->text_secondary);
            lx += dd_canvas_measure_text(cv, gn, 10.5, false, false) + 24.0;
        }
    }

    if (st->hovered_node >= 0 && st->hovered_node < st->tree->node_count) {
        const DDFileNode *hn = &st->tree->nodes[st->hovered_node];
        const char *hname = dd_node_name(st->tree, st->hovered_node);
        char hsz[32], hpct[24], hchip[256];
        dd_format_bytes(hn->size_on_disk, hsz, sizeof(hsz));
        int64_t rtot = st->tree->nodes[0].size_on_disk > 0 ? st->tree->nodes[0].size_on_disk : 1;
        dd_format_percent((double)hn->size_on_disk / (double)rtot, hpct, sizeof(hpct));
        if (hn->is_directory && hn->folder_idx >= 0) {
            snprintf(hchip, sizeof(hchip), "%s  \xc2\xb7  %s (%s)  \xc2\xb7  %d files",
                     hname, hsz, hpct, (int)st->tree->folders[hn->folder_idx].file_count);
        } else {
            snprintf(hchip, sizeof(hchip), "%s  \xc2\xb7  %s (%s)", hname, hsz, hpct);
        }
        dd_canvas_text_Right(cv, strip.x + strip.w - 16.0, strip.y + 20.0, hchip, 11.0, true, false, th->text);
    } else if (strip.x + strip.w - lx > 240.0) {
        dd_canvas_text_Right(cv, strip.x + strip.w - 16.0, strip.y + 20.0,
                             "Click to inspect  \xc2\xb7  Double-click to open  \xc2\xb7  Right-click for actions",
                             10.5, false, false, th->text_tertiary);
    }
    dd_canvas_pop_clip(cv);
}

static void render_inspector(DDAppState *st, DDCanvas *cv, DDRect ins) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, ins);
    dd_canvas_fill_rect(cv, ins, th->panel);
    dd_canvas_fill_rect(cv, (DDRect){ins.x, ins.y, 1.0, ins.h}, th->divider);

    if (!st->tree || st->tree->node_count == 0) {
        dd_canvas_text_center(cv, ins, "Run a scan to inspect files and folders.", 12.5, false, false, th->text_secondary);
        dd_canvas_pop_clip(cv);
        return;
    }

    int32_t target = (st->selected_node >= 0 && st->selected_node < st->tree->node_count) ? st->selected_node : st->current_folder;
    const DDFileNode *n = &st->tree->nodes[target];
    const char *name = dd_node_name(st->tree, target);
    DDFileCategory cat = dd_node_dominant_category(st->tree, target);

    int child_rows = 0;
    if (n->is_directory && n->folder_idx >= 0) {
        const DDFolderExtra *fe = &st->tree->folders[n->folder_idx];
        child_rows = fe->child_count < 8 ? fe->child_count : 8;
    }
    double content_h = 440.0 + (child_rows > 0 ? (24.0 + child_rows * 32.0) : 0.0);
    clamp_scroll(&st->scroll_y_inspector, content_h, ins.h - 24.0, &st->max_scroll_inspector);

    double x = ins.x + 16.0;
    double w = ins.w - 32.0;
    double y = ins.y + 16.0 - st->scroll_y_inspector;

    char full_p[512], trunc_p[96];
    dd_node_build_path(st->tree, target, full_p, sizeof(full_p));
    dd_truncate_middle(full_p, 42, trunc_p, sizeof(trunc_p));

    DDRect ibox = {x, y, 40.0, 40.0};
    DDColor cat_col = th->categories[cat];
    if (!n->is_directory && cat == CAT_IMAGE) {
        dd_canvas_round_rect(cv, ibox, 8.0, th->card, th->border, 1.0);
        if (!dd_canvas_draw_image_file(cv, full_p, ibox.x + 4.0, ibox.y + 4.0, 32.0, 32.0)) {
            dd_canvas_round_rect_grad(cv, ibox, 8.0, dd_color_shade(cat_col, 0.12), cat_col, th->border, 1.0);
            dd_canvas_draw_icon(cv, category_icon(cat, n->is_directory), ibox.x + 11.0, ibox.y + 11.0, 18.0, dd_color_hex(0xFFFFFF, 1.0));
        }
    } else {
        dd_canvas_round_rect_grad(cv, ibox, 8.0, dd_color_shade(cat_col, 0.12), cat_col, th->border, 1.0);
        dd_canvas_draw_icon(cv, category_icon(cat, n->is_directory), ibox.x + 11.0, ibox.y + 11.0, 18.0, dd_color_hex(0xFFFFFF, 1.0));
    }

    dd_canvas_text_clipped(cv, (DDRect){x + 50.0, y + 2.0, w - 50.0, 20.0}, name, 13.5, true, false, th->text);
    dd_canvas_text(cv, x + 50.0, y + 34.0, n->is_directory ? "Directory" : dd_category_name(cat), 11.5, false, false, th->text_secondary);
    y += 50.0;

    DDRect pbox = {x, y, w, 28.0};
    dd_canvas_round_rect(cv, pbox, 6.0, th->background, th->border, 1.0);
    dd_canvas_text_clipped(cv, (DDRect){x + 10.0, y, w - 20.0, 28.0}, trunc_p, 10.5, false, false, th->text_secondary);
    y += 36.0;

    char sz_s[32], pct_s[32], scan_sub[64];
    dd_format_bytes(n->size_on_disk, sz_s, sizeof(sz_s));
    int64_t rtot = st->tree->nodes[0].size_on_disk > 0 ? st->tree->nodes[0].size_on_disk : 1;
    dd_format_percent((double)n->size_on_disk / (double)rtot, pct_s, sizeof(pct_s));
    snprintf(scan_sub, sizeof(scan_sub), "%s of scan", pct_s);

    dd_canvas_text(cv, x, y + 20.0, sz_s, 20.0, true, false, th->text);
    dd_canvas_text_Right(cv, x + w, y + 18.0, scan_sub, 12.0, true, false, th->ink);
    y += 32.0;

    const char *prot_reason = NULL;
    bool is_protected = dd_is_protected_path(full_p, name, &prot_reason);
    bool staged = !is_protected && dd_queue_contains_path(&st->cleanup_queue, full_p);
    const char *stg_lbl = is_protected ? "Protected" : (staged ? "\xe2\x9c\x93 Staged for Trash" : "Stage for Trash");
    double ib = 32.0, igap = 6.0;
    double stage_w = w - 4.0 * (ib + igap);
    if (is_protected) {
        DDRect pr = {x, y, stage_w, 32.0};
        dd_canvas_round_rect(cv, pr, 7.0, dd_color_hex(0x10B981, 0.14), dd_color_hex(0x10B981, 0.35), 1.0);
        dd_canvas_text_center(cv, pr, stg_lbl, 11.5, true, false, th->free_text);
    } else {
        draw_outline_button(cv, th, (DDRect){x, y, stage_w, 32.0}, stg_lbl, staged, ACT_INSPECTOR_STAGE, target, 0, NULL);
    }
    bool copied = dd_now_seconds() < st->inspector_copy_until;
    bool to_parent = (target == st->current_folder && n->parent_idx >= 0);
    const char *foc_lbl = to_parent ? "Parent Folder" : (n->is_directory ? "Open Folder" : "Focus Parent");
    double ix = x + stage_w + igap;
    draw_square_icon_button(cv, th, (DDRect){ix, y, ib, 32.0}, to_parent ? ICON_CHEVRON_LEFT : ICON_FOLDER, false, foc_lbl, ACT_INSPECTOR_FOCUS, target);
    ix += ib + igap;
    draw_square_icon_button(cv, th, (DDRect){ix, y, ib, 32.0}, ICON_EYE, false, "Preview File", ACT_INSPECTOR_QUICKLOOK, target);
    ix += ib + igap;
    draw_square_icon_button(cv, th, (DDRect){ix, y, ib, 32.0}, ICON_REVEAL, false, "Show in Files", ACT_INSPECTOR_REVEAL, target);
    ix += ib + igap;
    draw_square_icon_button(cv, th, (DDRect){ix, y, ib, 32.0}, copied ? ICON_CHECK : ICON_COPY, copied, copied ? "Copied" : "Copy Path", ACT_INSPECTOR_COPY, target);
    y += 44.0;

    draw_section_caption(cv, th, x + 2.0, y + 8.0, "DETAILS");
    y += 16.0;
    DDRect dcard = {x, y, w, 156.0};
    dd_canvas_round_rect(cv, dcard, 8.0, th->card, th->border, 1.0);

    char log_s[32], sav_s[32], par_s[24], mod_s[48], crt_s[48], cnt_s[64];
    dd_format_bytes(n->logical_size, log_s, sizeof(log_s));
    dd_format_bytes(dd_node_compression_savings(st->tree, target), sav_s, sizeof(sav_s));
    dd_format_percent(dd_node_share_of_parent(st->tree, target), par_s, sizeof(par_s));
    dd_format_relative_age(n->modified_stamp, mod_s, sizeof(mod_s));
    dd_format_date(n->created_stamp, crt_s, sizeof(crt_s));
    if (n->is_directory && n->folder_idx >= 0) {
        snprintf(cnt_s, sizeof(cnt_s), "%d files / %d folders",
                 (int)st->tree->folders[n->folder_idx].file_count, (int)st->tree->folders[n->folder_idx].folder_count);
    } else {
        snprintf(cnt_s, sizeof(cnt_s), "%s file", dd_category_name(cat));
    }

    struct { const char *k; const char *v; bool green; bool mono; } rows[7] = {
        {"Size on disk", sz_s, false, false},
        {"Logical size", log_s, false, false},
        {"Compressed by", sav_s, true, false},
        {n->is_directory ? "Files / Folders" : "Kind", cnt_s, false, false},
        {"Of parent", par_s, false, false},
        {"Modified", mod_s, false, false},
        {"Created", crt_s, false, false}
    };
    for (int r = 0; r < 7; r++) {
        double ry = y + 18.0 + r * 20.0;
        dd_canvas_text(cv, x + 12.0, ry, rows[r].k, 11.0, false, false, th->text_secondary);
        dd_canvas_text_Right(cv, x + w - 12.0, ry, rows[r].v, 11.5, rows[r].green, rows[r].mono, rows[r].green ? th->free_text : th->text);
    }
    y += 168.0;

    if (n->is_directory && n->folder_idx >= 0 && st->tree->folders[n->folder_idx].child_count > 0) {
        const DDFolderExtra *fe = &st->tree->folders[n->folder_idx];
        int lim = fe->child_count < 8 ? fe->child_count : 8;
        int vis_cnt = 0;
        for (int i = 0; i < lim; i++) {
            if (!st->tree->nodes[fe->children[i]].is_deleted) vis_cnt++;
        }
        if (vis_cnt > 0) {
            draw_section_caption(cv, th, x + 2.0, y + 8.0, "LARGEST ITEMS");
            y += 16.0;
            DDRect lcard = {x, y, w, vis_cnt * 32.0};
            dd_canvas_round_rect(cv, lcard, 8.0, th->card, th->border, 1.0);
            int row_idx = 0;
            for (int i = 0; i < lim; i++) {
                int32_t cidx = fe->children[i];
                const DDFileNode *cn = &st->tree->nodes[cidx];
                if (cn->is_deleted) continue;
                DDRect cr = {x, y, w, 32.0};
                if (st->selected_node == cidx) {
                    dd_canvas_round_rect(cv, (DDRect){x + 2.0, y + 2.0, w - 4.0, 28.0}, 6.0, th->chip, dd_color_hex(0,0), 0.0);
                }
                if (row_idx > 0) {
                    dd_canvas_line(cv, x + 12.0, y, x + w - 12.0, y, th->divider, 1.0);
                }
                char csz[32];
                dd_format_bytes(cn->size_on_disk, csz, sizeof(csz));
                DDFileCategory ccat = dd_node_dominant_category(st->tree, cidx);
                dd_canvas_draw_icon(cv, category_icon(ccat, cn->is_directory),
                                    x + 12.0, y + 9.0, 14.0, th->categories[ccat]);
                dd_canvas_text_clipped(cv, (DDRect){x + 32.0, y, w - 108.0, 32.0}, dd_node_name(st->tree, cidx), 11.5, false, false, th->text);
                dd_canvas_text_Right(cv, x + w - 12.0, y + 20.5, csz, 11.0, true, false, th->text_secondary);
                dd_canvas_register_hit(cv, ACT_SELECT_NODE, cidx, 1, NULL, dd_node_name(st->tree, cidx), cr, true);
                y += 32.0;
                row_idx++;
            }
        }
    }

    dd_canvas_pop_clip(cv);
}

static void render_findings_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    double x = area.x + 20.0;
    double w = area.w - 40.0;
    double y = area.y + 18.0;

    dd_canvas_text(cv, x, y + 20.0, "Safe to Clean", 20.0, true, false, th->text);

    if (!st->tree || st->tree->node_count == 0) {
        y += 56.0;
        double cw = fmin(560.0, w);
        DDRect card = {x + (w - cw) * 0.5, y + 20.0, cw, 196.0};
        dd_canvas_round_rect_grad(cv, card, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_CACHE, card.x + 24.0, card.y + 24.0, 24.0, th->ink);
        dd_canvas_text(cv, card.x + 56.0, card.y + 42.0, "Scan to Discover Safe Space Savings", 16.0, true, false, th->text);
        dd_canvas_text(cv, card.x + 24.0, card.y + 74.0,
                       "DiskSonar identifies build outputs, package caches, Docker layers, AI models,", 12.0, false, false, th->text_secondary);
        dd_canvas_text(cv, card.x + 24.0, card.y + 94.0,
                       "and IDE caches, explaining why each is safe while protecting keys, .env, and .git.", 12.0, false, false, th->text_secondary);
        draw_ink_button(cv, th, (DDRect){card.x + 24.0, card.y + 132.0, 150.0, 34.0}, "Scan Home Folder", ACT_SCAN_HOME, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){card.x + 184.0, card.y + 132.0, 146.0, 34.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);
        dd_canvas_pop_clip(cv);
        return;
    }

    if (st->quick_wins.safe_total > 0) {
        char safe_sz[32], btn_lbl[64];
        dd_format_bytes(st->quick_wins.safe_total, safe_sz, sizeof(safe_sz));
        snprintf(btn_lbl, sizeof(btn_lbl), "Select All Safe (%s)", safe_sz);
        double bw = dd_canvas_measure_text(cv, btn_lbl, 12.0, true, false) + 28.0;
        draw_ink_button(cv, th, (DDRect){x + w - bw, y, bw, 34.0}, btn_lbl, ACT_FINDINGS_STAGE_SAFE, 0, 0, NULL);
    }
    y += 44.0;

    /* Plain summary header matching the Select All Safe count clearly */
    DDRect sum = {x, y, w, 64.0};
    if (!th->is_dark) dd_canvas_shadow(cv, sum, 12.0, 10.0, 2.0, 0.05);
    dd_canvas_round_rect(cv, sum, 12.0, th->card, th->border, 1.0);
    char tot_sz[32], safe_sz_s[32], headline[128], sub[192];
    dd_format_bytes(st->quick_wins.grand_total, tot_sz, sizeof(tot_sz));
    dd_format_bytes(st->quick_wins.safe_total, safe_sz_s, sizeof(safe_sz_s));
    int total_items = 0;
    for (int g = 0; g < st->quick_wins.group_count; g++) total_items += st->quick_wins.groups[g].item_count;
    if (st->quick_wins.safe_total > 0 && st->quick_wins.safe_total < st->quick_wins.grand_total) {
        snprintf(headline, sizeof(headline), "%s safe to clean automatically  (%s total found)", safe_sz_s, tot_sz);
    } else {
        snprintf(headline, sizeof(headline), "%s ready to free up", tot_sz);
    }
    snprintf(sub, sizeof(sub), "%d items across %d categories  \xc2\xb7  Personal files, keys, and system folders are protected automatically",
             total_items, st->quick_wins.group_count);
    dd_canvas_text(cv, x + 18.0, y + 26.0, headline, 14.0, true, false, th->text);
    dd_canvas_text(cv, x + 18.0, y + 46.0, sub, 11.5, false, false, th->text_secondary);
    y += 74.0;

    if (st->quick_wins.group_count == 0) {
        DDRect clean = {x, y, w, 96.0};
        dd_canvas_round_rect(cv, clean, 10.0, th->card, th->border, 1.0);
        dd_canvas_text(cv, x + 20.0, y + 38.0, "Looking Clean!", 15.0, true, false, th->free_text);
        dd_canvas_text(cv, x + 20.0, y + 62.0, "No build artifacts, package caches, Docker leftovers, or large clutter were detected in this folder.", 12.0, false, false, th->text_secondary);
        dd_canvas_pop_clip(cv);
        return;
    }

    DDRect list_r = {area.x, y, area.w, area.y + area.h - y};
    double total_h = 20.0;
    for (int g = 0; g < st->quick_wins.group_count; g++) {
        int show_n = st->quick_wins.groups[g].item_count < 6 ? st->quick_wins.groups[g].item_count : 6;
        total_h += 74.0 + show_n * 36.0 + 14.0;
    }
    clamp_scroll(&st->scroll_y_main, total_h, list_r.h, &st->max_scroll_main);

    dd_canvas_push_clip(cv, list_r);
    double cy = list_r.y - st->scroll_y_main;

    for (int g = 0; g < st->quick_wins.group_count; g++) {
        const DDQuickWinGroup *grp = &st->quick_wins.groups[g];
        int show_n = grp->item_count < 6 ? grp->item_count : 6;
        double card_h = 74.0 + show_n * 36.0;
        DDRect card = {x, cy, w, card_h};

        if (card.y + card.h >= list_r.y && card.y <= list_r.y + list_r.h) {
            if (!th->is_dark) dd_canvas_shadow(cv, card, 12.0, 10.0, 2.0, 0.05);
            dd_canvas_round_rect(cv, card, 12.0, th->card, th->border, 1.0);

            char gsz[32], gtitle[128];
            dd_format_bytes(grp->total_size, gsz, sizeof(gsz));
            snprintf(gtitle, sizeof(gtitle), "%s (%d)  \xc2\xb7  %s", grp->title, grp->item_count, grp->safety_label);
            dd_canvas_draw_icon(cv, ICON_FOLDER, x + 16.0, cy + 16.0, 15.0, th->text_secondary);
            dd_canvas_text(cv, x + 38.0, cy + 28.0, gtitle, 13.5, true, false, th->text);

            dd_canvas_text_clipped(cv, (DDRect){x + 38.0, cy + 38.0, w - 260.0, 22.0}, grp->explanation, 11.5, false, false, th->text_secondary);

            dd_canvas_text_Right(cv, x + w - 134.0, cy + 30.0, gsz, 14.0, true, false, th->text);
            draw_outline_button(cv, th, (DDRect){x + w - 120.0, cy + 14.0, 104.0, 28.0}, "Select All", false, ACT_QUICK_WIN_STAGE_ALL, g, 0, NULL);

            dd_canvas_line(cv, x + 14.0, cy + 66.0, x + w - 14.0, cy + 66.0, th->divider, 1.0);

            for (int k = 0; k < show_n; k++) {
                int32_t nidx = grp->items[k];
                if (nidx < 0 || nidx >= st->tree->node_count) continue;
                const DDFileNode *n = &st->tree->nodes[nidx];
                double ry = cy + 70.0 + k * 36.0;
                char full_p[512], trunc_p[140], isz[32], age[48];
                dd_node_build_path(st->tree, nidx, full_p, sizeof(full_p));
                dd_truncate_middle(full_p, 72, trunc_p, sizeof(trunc_p));
                dd_format_bytes(n->size_on_disk, isz, sizeof(isz));
                dd_format_relative_age(n->modified_stamp, age, sizeof(age));
                bool staged = dd_queue_contains_path(&st->cleanup_queue, full_p);

                if (k > 0) dd_canvas_line(cv, x + 16.0, ry, x + w - 16.0, ry, th->border, 1.0);
                const char *item_nm = dd_node_name(st->tree, nidx);
                char home_p[512], disp_p[512];
                dd_get_home_dir(home_p, sizeof(home_p));
                size_t hlen = strlen(home_p);
                if (hlen > 1 && strncmp(full_p, home_p, hlen) == 0 && (full_p[hlen] == '/' || full_p[hlen] == '\\')) {
                    snprintf(disp_p, sizeof(disp_p), "~%s", full_p + hlen);
                } else {
                    snprintf(disp_p, sizeof(disp_p), "%s", full_p);
                }
                dd_truncate_middle(disp_p, 58, trunc_p, sizeof(trunc_p));
                dd_canvas_draw_icon(cv, n->is_directory ? ICON_FOLDER : ICON_OTHER, x + 18.0, ry + 10.0, 15.0, th->text_secondary);
                double nm_w = fmin(220.0, dd_canvas_measure_text(cv, item_nm, 12.0, true, false) + 12.0);
                dd_canvas_text_clipped(cv, (DDRect){x + 40.0, ry, nm_w, 36.0}, item_nm, 12.0, true, false, th->text);
                double path_w = w - 360.0 - nm_w - 8.0;
                if (path_w > 60.0) {
                    dd_canvas_text_clipped(cv, (DDRect){x + 40.0 + nm_w + 6.0, ry, path_w, 36.0}, trunc_p, 11.0, false, false, th->text_tertiary);
                }
                dd_canvas_text_Right(cv, x + w - 234.0, ry + 22.0, age, 10.5, false, false, th->text_tertiary);
                dd_canvas_text_Right(cv, x + w - 156.0, ry + 22.0, isz, 11.5, true, false, th->text);

                draw_square_icon_button(cv, th, (DDRect){x + w - 144.0, ry + 5.0, 26.0, 26.0}, ICON_REVEAL, false, "Show in Files", ACT_FINDINGS_REVEAL, nidx);
                draw_outline_button(cv, th, (DDRect){x + w - 112.0, ry + 5.0, 96.0, 26.0},
                                    staged ? "\xe2\x9c\x93 Selected" : "Select", staged, ACT_STAGE_NODE, nidx, 0, NULL);
            }
        }
        cy += card_h + 14.0;
    }

    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_duplicates_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    double x = area.x + 20.0;
    double w = area.w - 40.0;
    double y = area.y + 18.0;

    dd_canvas_text(cv, x, y + 20.0, "Duplicate Finder", 20.0, true, false, th->text);
    if (st->tree) {
        if (st->duplicates.scanning) {
            draw_outline_button(cv, th, (DDRect){x + w - 120.0, y, 120.0, 34.0}, "Cancel", false, ACT_DUP_CANCEL, 0, 0, NULL);
        } else {
            if (st->duplicates.has_run && st->duplicates.group_count > 0) {
                draw_outline_button(cv, th, (DDRect){x + w - 378.0, y, 198.0, 34.0},
                                    "Keep Newest in All Groups", false, ACT_DUP_KEEP_ALL_NEWEST, 0, 0, NULL);
            }
            draw_ink_button(cv, th, (DDRect){x + w - 170.0, y, 170.0, 34.0}, "Scan for Duplicates", ACT_DUP_SCAN, 0, 0, NULL);
        }
    }
    y += 44.0;

    if (!st->tree) {
        double hc_w = fmin(540.0, w - 40.0);
        double hc_h = 160.0;
        DDRect hc = {x + (w - hc_w) * 0.5, area.y + (area.h - hc_h) * 0.4, hc_w, hc_h};
        dd_canvas_round_rect_grad(cv, hc, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_FOLDER, hc.x + 24.0, hc.y + 24.0, 24.0, th->ink);
        dd_canvas_text(cv, hc.x + 58.0, hc.y + 42.0, "No Directory Scanned", 16.0, true, false, th->text);
        dd_canvas_text(cv, hc.x + 24.0, hc.y + 72.0, "Scan a directory on the Disk Map tab first to detect duplicate files.", 12.0, false, false, th->text_secondary);
        draw_outline_button(cv, th, (DDRect){hc.x + 24.0, hc.y + 102.0, 160.0, 34.0}, "Scan Home Folder", false, ACT_SCAN_HOME, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){hc.x + 196.0, hc.y + 102.0, 150.0, 34.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);
        dd_canvas_pop_clip(cv);
        return;
    }
    if (st->duplicates.scanning) {
        int pass = st->duplicates.pass_num;
        int done = st->duplicates.progress_done;
        int tot  = st->duplicates.progress_total;
        char status_s[160];
        if (pass <= 1) {
            snprintf(status_s, sizeof(status_s), "Pass 1 of 3: Grouping candidate files by exact byte size...");
        } else if (pass == 2) {
            snprintf(status_s, sizeof(status_s), "Pass 2 of 3: Hashing 64 KB samples (%d / %d candidates)...", done, tot);
        } else {
            snprintf(status_s, sizeof(status_s), "Pass 3 of 3: Verifying SHA-256 content (%d / %d candidates)...", done, tot);
        }
        double cw = fmin(500.0, w - 40.0);
        DDRect card = {x + (w - cw) * 0.5, area.y + (area.h - 110.0) * 0.45, cw, 100.0};
        dd_canvas_round_rect_grad(cv, card, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_text_center(cv, (DDRect){card.x + 16.0, card.y + 18.0, card.w - 32.0, 24.0}, status_s, 12.5, true, false, th->text);
        DDRect pbar = {card.x + 24.0, card.y + 56.0, card.w - 48.0, 8.0};
        dd_canvas_round_rect(cv, pbar, 4.0, th->track, dd_color_hex(0,0), 0);
        double ratio = (tot > 0) ? ((double)done / (double)tot) : 0.25;
        if (ratio < 0.05) ratio = 0.05;
        if (ratio > 1.0) ratio = 1.0;
        dd_canvas_round_rect(cv, (DDRect){pbar.x, pbar.y, pbar.w * ratio, pbar.h}, 4.0, th->ink, dd_color_hex(0,0), 0);
        dd_canvas_pop_clip(cv);
        return;
    }
    if (!st->duplicates.has_run) {
        double hc_w = fmin(580.0, w - 40.0);
        double hc_h = 246.0;
        DDRect hc = {x + (w - hc_w) * 0.5, area.y + (area.h - hc_h) * 0.38, hc_w, hc_h};
        dd_canvas_round_rect_grad(cv, hc, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);

        dd_canvas_draw_icon(cv, ICON_COPY, hc.x + 24.0, hc.y + 24.0, 24.0, th->ink);
        dd_canvas_text(cv, hc.x + 58.0, hc.y + 42.0, "Find Duplicate Files", 16.5, true, false, th->text);
        dd_canvas_text(cv, hc.x + 24.0, hc.y + 70.0,
                       "Reclaim wasted storage using DiskSonar's 3-pass verification pipeline:", 12.0, false, false, th->text_secondary);

        dd_canvas_text(cv, hc.x + 32.0, hc.y + 98.0, "1. Exact byte-size clustering across scanned hierarchy", 11.5, false, false, th->text);
        dd_canvas_text(cv, hc.x + 32.0, hc.y + 120.0, "2. Fast 64 KB sparse sample hash for instant non-match rejection", 11.5, false, false, th->text);
        dd_canvas_text(cv, hc.x + 32.0, hc.y + 142.0, "3. Cryptographic SHA-256 verification (zero false positives)", 11.5, false, false, th->text);

        draw_ink_button(cv, th, (DDRect){hc.x + 24.0, hc.y + 180.0, hc.w - 48.0, 36.0},
                        "Scan Current Folder for Duplicates", ACT_DUP_SCAN, 0, 0, NULL);

        dd_canvas_pop_clip(cv);
        return;
    }

    if (st->duplicates.group_count > 0) {
        DDRect sum_c = {x, y, w, 58.0};
        dd_canvas_round_rect_grad(cv, sum_c, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_COPY, sum_c.x + 18.0, sum_c.y + 17.0, 24.0, th->free_text);
        char rec_s[32], title_s[96], sub_s[128];
        dd_format_bytes(st->duplicates.total_reclaimable, rec_s, sizeof(rec_s));
        snprintf(title_s, sizeof(title_s), "%s Potential Savings Identified", rec_s);
        snprintf(sub_s, sizeof(sub_s), "Found %d duplicate group%s via SHA-256 cryptographic verification",
                 st->duplicates.group_count, st->duplicates.group_count == 1 ? "" : "s");
        dd_canvas_text(cv, sum_c.x + 54.0, sum_c.y + 24.0, title_s, 14.0, true, false, th->text);
        dd_canvas_text(cv, sum_c.x + 54.0, sum_c.y + 44.0, sub_s, 11.5, false, false, th->text_secondary);
        y += 70.0;
    } else {
        DDRect sum_c = {x, y, w, 48.0};
        dd_canvas_round_rect_grad(cv, sum_c, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_CHECK, sum_c.x + 18.0, sum_c.y + 14.0, 20.0, th->free_text);
        dd_canvas_text(cv, sum_c.x + 48.0, sum_c.y + 29.0, "Zero Duplicate Files Found \xe2\x80\x94 No redundant files detected in the scanned hierarchy.", 12.5, true, false, th->text);
        y += 60.0;
    }

    DDRect list_r = {area.x, y, area.w, area.h - (y - area.y)};
    double total_h = 20.0;
    for (int g = 0; g < st->duplicates.group_count; g++) {
        const DDDuplicateGroup *grp = &st->duplicates.groups[g];
        bool match = !st->search_query[0];
        for (int j = 0; j < grp->count && !match; j++) {
            if (str_contains_ci(grp->paths[j], st->search_query)) match = true;
        }
        if (match) total_h += 38.0 + grp->count * 35.0 + 16.0;
    }
    clamp_scroll(&st->scroll_y_main, total_h, list_r.h, &st->max_scroll_main);

    dd_canvas_push_clip(cv, list_r);
    y -= st->scroll_y_main;

    for (int g = 0; g < st->duplicates.group_count; g++) {
        const DDDuplicateGroup *grp = &st->duplicates.groups[g];
        bool match = !st->search_query[0];
        for (int j = 0; j < grp->count && !match; j++) {
            if (str_contains_ci(grp->paths[j], st->search_query)) match = true;
        }
        if (!match) continue;

        double gh = 38.0 + grp->count * 35.0 + 8.0;
        DDRect gc = {x, y, w, gh};
        if (gc.y + gc.h >= list_r.y && gc.y <= list_r.y + list_r.h) {
            dd_canvas_round_rect(cv, gc, 8.0, th->card, th->border, 1.0);
            DDRect ghdr_r = {gc.x + 1.0, gc.y + 1.0, gc.w - 2.0, 34.0};
            dd_canvas_round_rect(cv, ghdr_r, 7.0, th->panel, dd_color_hex(0,0), 0.0);

            char fsz[32], wsz[32], ghdr[128];
            dd_format_bytes(grp->file_size, fsz, sizeof(fsz));
            dd_format_bytes(grp->wasted_bytes, wsz, sizeof(wsz));
            snprintf(ghdr, sizeof(ghdr), "Group #%d  \xc2\xb7  %d identical copies  \xc2\xb7  %s each", g + 1, grp->total_count, fsz);
            dd_canvas_text(cv, gc.x + 16.0, gc.y + 22.0, ghdr, 12.0, true, false, th->text);

            char r_badge[48];
            snprintf(r_badge, sizeof(r_badge), "+%s reclaimable", wsz);
            dd_canvas_text_Right(cv, gc.x + gc.w - 200.0, gc.y + 22.0, r_badge, 11.5, true, false, th->free_text);

            char h_pill[48];
            snprintf(h_pill, sizeof(h_pill), "SHA-256: %.12s\xe2\x80\xa6", grp->hash_hex);
            dd_canvas_text_Right(cv, gc.x + gc.w - 16.0, gc.y + 22.0, h_pill, 10.5, false, true, th->text_tertiary);

            int staged_in_grp = 0;
            for (int j = 0; j < grp->count; j++) {
                if (dd_queue_contains_path(&st->cleanup_queue, grp->paths[j])) staged_in_grp++;
            }

            for (int j = 0; j < grp->count; j++) {
                double ry = gc.y + 38.0 + j * 35.0;
                bool is_stg = dd_queue_contains_path(&st->cleanup_queue, grp->paths[j]);
                bool is_kept = (!is_stg && staged_in_grp == grp->count - 1);

                DDRect row_r = {gc.x + 8.0, ry + 1.0, gc.w - 16.0, 32.0};
                if (is_kept) {
                    DDColor bg = {th->free_text.r, th->free_text.g, th->free_text.b, 0.10};
                    DDColor brd = {th->free_text.r, th->free_text.g, th->free_text.b, 0.45};
                    dd_canvas_round_rect(cv, row_r, 6.0, bg, brd, 1.0);
                } else if (is_stg) {
                    DDColor bg = {th->used_text.r, th->used_text.g, th->used_text.b, 0.10};
                    DDColor brd = {th->used_text.r, th->used_text.g, th->used_text.b, 0.45};
                    dd_canvas_round_rect(cv, row_r, 6.0, bg, brd, 1.0);
                }

                dd_canvas_draw_icon(cv, is_kept ? ICON_CHECK : (is_stg ? ICON_TRASH : ICON_DOCUMENT),
                                    row_r.x + 8.0, row_r.y + 8.0, 16.0,
                                    is_kept ? th->free_text : (is_stg ? th->used_text : th->text_secondary));

                char trunc[200];
                dd_truncate_middle(grp->paths[j], 90, trunc, sizeof(trunc));

                double btn_w = 148.0;
                double r_ctrls_w = btn_w + 30.0 + 30.0 + 12.0;
                dd_canvas_text_clipped(cv, (DDRect){row_r.x + 30.0, row_r.y + 2.0, row_r.w - r_ctrls_w - 36.0, 28.0}, trunc, 11.5,
                                       is_kept, false, is_stg ? th->used_text : (is_kept ? th->free_text : th->text));

                double cur_bx = row_r.x + row_r.w - r_ctrls_w;
                draw_square_icon_button2(cv, th, (DDRect){cur_bx, row_r.y + 3.0, 26.0, 26.0},
                                         ICON_EYE, false, "Preview File", ACT_DUP_QUICKLOOK, g, j);
                cur_bx += 30.0;
                draw_square_icon_button2(cv, th, (DDRect){cur_bx, row_r.y + 3.0, 26.0, 26.0},
                                         ICON_REVEAL, false, "Show in Files", ACT_DUP_REVEAL, g, j);
                cur_bx += 30.0;
                const char *blbl = is_kept ? "\xe2\x9c\x93 Keep this copy" : (is_stg ? "\xe2\x9c\x93 In Trash Queue" : "Keep this copy");
                draw_outline_button(cv, th, (DDRect){cur_bx, row_r.y + 3.0, btn_w, 26.0},
                                    blbl, is_kept, ACT_DUP_KEEP_ONE, g, j, NULL);
            }
        }
        y += gh + 12.0;
    }

    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_applications_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    if (!st->app_store.loaded && !st->app_store.loading) {
        dd_apps_start_load(&st->app_store);
    }

    double x = area.x + 20.0;
    double w = area.w - 40.0;
    double y = area.y + 18.0;

    char tot_s[32], hdr_s[128], sub_s[128];
    dd_format_bytes(st->app_store.grand_total, tot_s, sizeof(tot_s));
    if (st->app_store.loading && !st->app_store.loaded) {
        snprintf(hdr_s, sizeof(hdr_s), "Application Storage");
        snprintf(sub_s, sizeof(sub_s), "Scanning installed applications and leftover caches...");
    } else {
        snprintf(hdr_s, sizeof(hdr_s), "Application Storage");
        snprintf(sub_s, sizeof(sub_s), "%d installed applications  \xc2\xb7  %s total disk footprint", st->app_store.count, tot_s);
    }
    dd_canvas_text(cv, x, y + 16.0, hdr_s, 20.0, true, false, th->text);
    dd_canvas_text(cv, x, y + 36.0, sub_s, 11.5, false, false, th->text_secondary);
    draw_outline_button(cv, th, (DDRect){x + w - 110.0, y + 6.0, 110.0, 32.0},
                        st->app_store.loading ? "Scanning..." : "Refresh",
                        st->app_store.loading != 0, ACT_APPS_REFRESH, 0, 0, NULL);
    y += 50.0;

    if (st->app_store.loading && !st->app_store.loaded) {
        double cw = fmin(500.0, w - 40.0);
        DDRect card = {x + (w - cw) * 0.5, area.y + (area.h - 110.0) * 0.45, cw, 100.0};
        dd_canvas_round_rect_grad(cv, card, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_APPS, card.x + 24.0, card.y + 24.0, 24.0, th->ink);
        dd_canvas_text(cv, card.x + 58.0, card.y + 40.0, "Cataloging Application Storage...", 14.0, true, false, th->text);
        dd_canvas_text(cv, card.x + 58.0, card.y + 64.0, "Searching /Applications and user library for caches & leftovers.", 11.5, false, false, th->text_secondary);
        dd_canvas_pop_clip(cv);
        return;
    }

    DDRect list_r = {area.x, y, area.w, area.h - (y - area.y)};
    double total_h = 20.0;
    for (int i = 0; i < st->app_store.count; i++) {
        const DDInstalledApp *app = &st->app_store.apps[i];
        if (!str_contains_ci(app->name, st->search_query)) continue;
        total_h += (app->expanded ? (56.0 + (1 + app->leftover_count) * 30.0 + 12.0) : 56.0) + 8.0;
    }
    clamp_scroll(&st->scroll_y_main, total_h, list_r.h, &st->max_scroll_main);

    dd_canvas_push_clip(cv, list_r);
    y -= st->scroll_y_main;

    for (int i = 0; i < st->app_store.count; i++) {
        const DDInstalledApp *app = &st->app_store.apps[i];
        if (!str_contains_ci(app->name, st->search_query)) continue;
        double rh = app->expanded ? (56.0 + (1 + app->leftover_count) * 30.0 + 12.0) : 56.0;
        DDRect ar = {x, y, w, rh};
        if (ar.y + ar.h >= list_r.y && ar.y <= list_r.y + list_r.h) {
            dd_canvas_round_rect_grad(cv, ar, 8.0, dd_color_shade(th->card, 0.03), th->card, th->border, 1.0);
            dd_canvas_draw_icon(cv, app->expanded ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, x + 12.0, y + 20.0, 16.0, th->text_secondary);
            if (!dd_canvas_draw_image_file(cv, app->icon_path, x + 34.0, y + 15.0, 26.0, 26.0)) {
                dd_canvas_draw_icon(cv, ICON_APPS, x + 36.0, y + 17.0, 22.0, th->ink);
            }

            char meta[256], used_s[48], tot_b[32], left_b[48];
            dd_format_relative_age(app->last_used_stamp, used_s, sizeof(used_s));
            snprintf(meta, sizeof(meta), "%s  \xc2\xb7  v%s  \xc2\xb7  Last used: %s", app->bundle_id, app->version, used_s);
            dd_format_bytes(app->total_size, tot_b, sizeof(tot_b));

            dd_canvas_text_clipped(cv, (DDRect){x + 68.0, y + 8.0, w - 346.0, 22.0}, app->name, 13.5, true, false, th->text);
            dd_canvas_text_clipped(cv, (DDRect){x + 68.0, y + 28.0, w - 346.0, 18.0}, meta, 11.0, false, false, th->text_secondary);

            if (app->leftovers_size > 0) {
                char lsz[32];
                dd_format_bytes(app->leftovers_size, lsz, sizeof(lsz));
                snprintf(left_b, sizeof(left_b), "+%s leftovers", lsz);
                dd_canvas_text_Right(cv, x + w - 210.0, y + 33.0, left_b, 11.0, true, false, th->categories[CAT_ARCHIVE]);
            }
            dd_canvas_text_Right(cv, x + w - 120.0, y + 33.0, tot_b, 13.5, true, false, th->text);

            dd_canvas_register_hit(cv, ACT_APP_TOGGLE_EXPAND, i, 0, NULL, app->name, (DDRect){x, y, w - 110.0, 56.0}, true);
            bool app_staged = dd_queue_contains_path(&st->cleanup_queue, app->bundle_path);
            draw_outline_button(cv, th, (DDRect){x + w - 104.0, y + 14.0, 92.0, 28.0},
                                app_staged ? "\xe2\x9c\x93 Staged" : "Uninstall...", app_staged, ACT_APP_ASK_UNINSTALL, i, 0, NULL);

            if (app->expanded) {
                double ly = y + 56.0;
                char bsz[32];
                dd_format_bytes(app->bundle_size, bsz, sizeof(bsz));
                dd_canvas_text(cv, x + 68.0, ly + 18.0, "App bundle", 11.5, true, false, th->text);
                dd_canvas_text_clipped(cv, (DDRect){x + 190.0, ly + 2.0, w - 380.0, 24.0}, app->bundle_path, 11.0, false, false, th->text_secondary);
                draw_square_icon_button(cv, th, (DDRect){x + w - 172.0, ly + 3.0, 24.0, 24.0}, ICON_REVEAL, false, "Show in Files", ACT_APP_REVEAL_BUNDLE, i);
                dd_canvas_text_Right(cv, x + w - 116.0, ly + 18.0, bsz, 11.5, true, false, th->text);
                ly += 30.0;

                for (int l = 0; l < app->leftover_count; l++) {
                    char lsz[32];
                    dd_format_bytes(app->leftovers[l].size, lsz, sizeof(lsz));
                    bool l_staged = dd_queue_contains_path(&st->cleanup_queue, app->leftovers[l].path);
                    dd_canvas_text(cv, x + 68.0, ly + 18.0, app->leftovers[l].category, 11.5, false, false, th->ink);
                    dd_canvas_text_clipped(cv, (DDRect){x + 190.0, ly + 2.0, w - 380.0, 24.0}, app->leftovers[l].path, 11.0, false, false, th->text_secondary);
                    draw_square_icon_button2(cv, th, (DDRect){x + w - 172.0, ly + 3.0, 24.0, 24.0}, ICON_REVEAL, false, "Show in Files", ACT_APP_REVEAL_LEFTOVER, i, l);
                    dd_canvas_text_Right(cv, x + w - 116.0, ly + 18.0, lsz, 11.5, true, false, th->text);
                    draw_outline_button(cv, th, (DDRect){x + w - 104.0, ly + 3.0, 92.0, 24.0},
                                        l_staged ? "\xe2\x9c\x93 Staged" : "Stage", l_staged, ACT_APP_STAGE_LEFTOVER, i, l, NULL);
                    ly += 30.0;
                }
            }
        }
        y += rh + 8.0;
    }

    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void draw_sparkline(DDCanvas *cv, DDRect box, const double *vals, int count, double max_val, DDColor col) {
    if (count < 3 || box.w < 10.0 || box.h < 8.0) return;
    if (max_val <= 0.0) {
        for (int i = 0; i < count; i++) if (vals[i] > max_val) max_val = vals[i];
        if (max_val <= 0.0) max_val = 100.0;
    }
    dd_canvas_round_rect(cv, box, 6.0, dd_color_hex(0x000000, 0.18), dd_color_hex(0xFFFFFF, 0.04), 1.0);
    double denom = (count > 1) ? (double)(count - 1) : 1.0;
    double px = box.x + 2.0;
    double py = box.y + box.h - 2.0 - (vals[0] / max_val) * (box.h - 4.0);
    if (py < box.y + 2.0) py = box.y + 2.0;
    if (py > box.y + box.h - 2.0) py = box.y + box.h - 2.0;
    for (int i = 1; i < count; i++) {
        double nx = box.x + 2.0 + ((double)i / denom) * (box.w - 4.0);
        double v = vals[i] / max_val;
        if (v < 0.0) v = 0.0;
        if (v > 1.0) v = 1.0;
        double ny = box.y + box.h - 2.0 - v * (box.h - 4.0);
        dd_canvas_line(cv, px, py, nx, ny, col, 2.0);
        px = nx; py = ny;
    }
}

static void render_monitor_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    const DDSystemMonitor *mon = &st->monitor;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    double x = area.x + 20.0;
    double w = area.w - 40.0;
    double hdr_y = area.y + 18.0;

    dd_canvas_text(cv, x, hdr_y + 22.0, "Resource Monitor", 20.0, true, false, th->text);
    DDRect list_r = {area.x, hdr_y + 36.0, area.w, area.h - 54.0};

    bool single_col = (w < 680.0);
    double cw = single_col ? w : (w - 16.0) * 0.5;
    double ch = 158.0;
    const DDProcessInfo *plist = st->mon_sort_by_mem ? mon->procs_by_mem : mon->procs_by_cpu;
    int pcount = st->mon_sort_by_mem ? mon->procs_mem_count : mon->procs_cpu_count;
    int pmax = st->mon_show_all_procs ? pcount : (pcount < 15 ? pcount : 15);
    int vis_procs = 0;
    for (int i = 0; i < pmax; i++) {
        if (str_contains_ci(plist[i].name, st->search_query)) vis_procs++;
    }
    double cards_h = single_col ? (ch * 4.0 + 42.0) : (ch * 2.0 + 16.0);
    double total_h = cards_h + 90.0 + vis_procs * 32.0 + 44.0;
    clamp_scroll(&st->scroll_y_main, total_h, list_r.h, &st->max_scroll_main);

    dd_canvas_push_clip(cv, list_r);
    double y = list_r.y + 4.0 - st->scroll_y_main;

    DDRect c_cpu = {x, y, cw, ch};
    DDRect c_mem = single_col ? (DDRect){x, y + ch + 16.0, cw, ch} : (DDRect){x + cw + 16.0, y, cw, ch};
    double y_row2 = single_col ? (y + (ch + 16.0) * 2.0) : (y + ch + 16.0);
    DDRect c_net = {x, y_row2, cw, ch};
    DDRect c_sto = single_col ? (DDRect){x, y_row2 + ch + 16.0, cw, ch} : (DDRect){x + cw + 16.0, y_row2, cw, ch};

    dd_canvas_round_rect_grad(cv, c_cpu, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
    draw_section_caption(cv, th, c_cpu.x + 16.0, c_cpu.y + 20.0, "CPU UTILIZATION");
    char cpu_big[32], cpu_sub[128];
    snprintf(cpu_big, sizeof(cpu_big), "%.1f%%", mon->cpu_total_pct);
    snprintf(cpu_sub, sizeof(cpu_sub), "User %.1f%%   \xc2\xb7   System %.1f%%   \xc2\xb7   Load %.2f",
             mon->cpu_user_pct, mon->cpu_sys_pct, mon->load_avg[0]);
    dd_canvas_text(cv, c_cpu.x + 16.0, c_cpu.y + 50.0, cpu_big, 24.0, true, false, th->text);
    draw_sparkline(cv, (DDRect){c_cpu.x + 16.0, c_cpu.y + 62.0, c_cpu.w - 32.0, 56.0}, mon->cpu_history, mon->history_count, 100.0, th->ink);
    dd_canvas_text(cv, c_cpu.x + 16.0, c_cpu.y + 142.0, cpu_sub, 11.0, false, false, th->text_secondary);

    dd_canvas_round_rect_grad(cv, c_mem, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
    draw_section_caption(cv, th, c_mem.x + 16.0, c_mem.y + 20.0, "MEMORY PRESSURE");
    char m_used[32], m_wire[32], m_comp[32], m_tot[32], m_sub[160];
    dd_format_bytes(mon->mem_used, m_used, sizeof(m_used));
    dd_format_bytes(mon->mem_wired, m_wire, sizeof(m_wire));
    dd_format_bytes(mon->mem_compressed, m_comp, sizeof(m_comp));
    dd_format_bytes(mon->mem_total, m_tot, sizeof(m_tot));
    dd_canvas_text(cv, c_mem.x + 16.0, c_mem.y + 50.0, m_used, 24.0, true, false, th->text);

    DDRect mbar = {c_mem.x + 16.0, c_mem.y + 62.0, c_mem.w - 32.0, 10.0};
    dd_canvas_round_rect(cv, mbar, 5.0, th->background, dd_color_hex(0,0), 0.0);
    if (mon->mem_total > 0) {
        dd_canvas_push_clip(cv, mbar);
        double w_w = ((double)mon->mem_wired / (double)mon->mem_total) * mbar.w;
        double w_c = ((double)mon->mem_compressed / (double)mon->mem_total) * mbar.w;
        double w_o = ((double)mon->mem_other_used / (double)mon->mem_total) * mbar.w;
        dd_canvas_fill_rect(cv, (DDRect){mbar.x, mbar.y, w_w, mbar.h}, th->used);
        dd_canvas_fill_rect(cv, (DDRect){mbar.x + w_w, mbar.y, w_c, mbar.h}, th->categories[CAT_DOCUMENT]);
        dd_canvas_fill_rect(cv, (DDRect){mbar.x + w_w + w_c, mbar.y, w_o, mbar.h}, th->ink);
        dd_canvas_pop_clip(cv);
    }
    draw_sparkline(cv, (DDRect){c_mem.x + 16.0, c_mem.y + 80.0, c_mem.w - 32.0, 40.0}, mon->mem_history, mon->history_count, 100.0, th->categories[CAT_AUDIO]);
    snprintf(m_sub, sizeof(m_sub), "Wired %s   \xc2\xb7   Cached %s   \xc2\xb7   Total %s", m_wire, m_comp, m_tot);
    dd_canvas_text(cv, c_mem.x + 16.0, c_mem.y + 142.0, m_sub, 11.0, false, false, th->text_secondary);

    dd_canvas_round_rect_grad(cv, c_net, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
    draw_section_caption(cv, th, c_net.x + 16.0, c_net.y + 20.0, "NETWORK THROUGHPUT");
    char ndown[32], nup[32], nsin[32], nbig[48], nsub[160];
    dd_format_bytes(mon->net_down_per_sec, ndown, sizeof(ndown));
    dd_format_bytes(mon->net_up_per_sec, nup, sizeof(nup));
    dd_format_bytes(mon->net_session_in, nsin, sizeof(nsin));
    snprintf(nbig, sizeof(nbig), "%s/s down", ndown);
    snprintf(nsub, sizeof(nsub), "Down %s/s   \xc2\xb7   Up %s/s   \xc2\xb7   Session In %s", ndown, nup, nsin);
    dd_canvas_text(cv, c_net.x + 16.0, c_net.y + 54.0, nbig, 24.0, true, false, th->text);
    draw_sparkline(cv, (DDRect){c_net.x + 16.0, c_net.y + 66.0, c_net.w - 32.0, 52.0}, mon->free_history, mon->history_count, 100.0, th->free_col);
    dd_canvas_text(cv, c_net.x + 16.0, c_net.y + 142.0, nsub, 11.0, false, false, th->text_secondary);

    dd_canvas_round_rect_grad(cv, c_sto, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
    draw_section_caption(cv, th, c_sto.x + 16.0, c_sto.y + 20.0, "MOUNTED VOLUMES");
    int vshow = (st->mon_show_all_vols || mon->volume_count <= 3) ? mon->volume_count : 3;
    double vy = c_sto.y + 34.0;
    for (int v = 0; v < vshow && v < 4; v++) {
        const DDVolumeInfo *vi = &mon->volumes[v];
        char vsz[64], vu[32], vt[32];
        dd_format_bytes(vi->used_bytes, vu, sizeof(vu));
        dd_format_bytes(vi->total_bytes, vt, sizeof(vt));
        double vr = vi->total_bytes > 0 ? ((double)vi->used_bytes / (double)vi->total_bytes) : 0.0;
        snprintf(vsz, sizeof(vsz), "%s / %s (%.0f%%)", vu, vt, vr * 100.0);
        dd_canvas_draw_icon(cv, ICON_TRAY, c_sto.x + 16.0, vy + 1.0, 14.0, th->ink);
        dd_canvas_text_clipped(cv, (DDRect){c_sto.x + 36.0, vy, c_sto.w * 0.45, 16.0}, vi->name, 11.5, true, false, th->text);
        dd_canvas_text_Right(cv, c_sto.x + c_sto.w - 16.0, vy + 12.0, vsz, 10.5, true, false, th->text_secondary);
        DDRect vbar = {c_sto.x + 16.0, vy + 17.0, c_sto.w - 32.0, 6.0};
        dd_canvas_round_rect(cv, vbar, 3.0, th->background, dd_color_hex(0,0), 0);
        DDColor bar_col = (vr >= 0.90) ? th->used : ((vr >= 0.75) ? th->categories[CAT_DOCUMENT] : th->ink);
        dd_canvas_round_rect(cv, (DDRect){vbar.x, vbar.y, fmax(10.0, vbar.w * vr), vbar.h}, 3.0, bar_col, dd_color_hex(0,0), 0);
        vy += 32.0;
    }
    if (mon->volume_count > 3) {
        char more_v[48];
        snprintf(more_v, sizeof(more_v), st->mon_show_all_vols ? "Show fewer volumes" : "Show %d more volumes", mon->volume_count - 3);
        draw_outline_button(cv, th, (DDRect){c_sto.x + 16.0, c_sto.y + 122.0, 150.0, 24.0}, more_v, false, ACT_MON_TOGGLE_VOLUMES, 0, 0, NULL);
    }

    y = (single_col ? (c_sto.y + ch) : (y_row2 + ch)) + 24.0;

    dd_canvas_text(cv, x, y + 20.0, "Top Processes", 16.0, true, false, th->text);
    DDRect p_seg = {x + w - 196.0, y - 2.0, 196.0, 28.0};
    dd_canvas_round_rect(cv, p_seg, 8.0, th->panel, th->border, 1.0);
    for (int s = 0; s < 2; s++) {
        bool act = (s == 1) == st->mon_sort_by_mem;
        DDRect sb = {p_seg.x + 2.0 + s * 96.0, p_seg.y + 2.0, 94.0, 24.0};
        const char *lbl = (s == 0) ? "By CPU" : "By Memory";
        if (act) {
            DDColor brd = {th->ink.r, th->ink.g, th->ink.b, 0.42};
            dd_canvas_round_rect_grad(cv, sb, 6.0, dd_color_shade(th->chip, 0.10), th->chip, brd, 1.0);
        }
        dd_canvas_text_center(cv, sb, lbl, 11.5, act, false, act ? th->text : th->text_secondary);
        dd_canvas_register_hit(cv, ACT_MON_SORT_TOGGLE, s, 0, NULL, lbl, sb, true);
    }
    y += 36.0;

    DDRect phdr_r = {x, y, w, 28.0};
    dd_canvas_round_rect(cv, phdr_r, 6.0, th->panel, th->border, 1.0);
    draw_section_caption(cv, th, x + 36.0, y + 18.0, "PROCESS NAME");
    draw_section_caption(cv, th, x + w - 250.0, y + 18.0, "PID");
    draw_section_caption(cv, th, x + w - 160.0, y + 18.0, "CPU %");
    dd_canvas_text_Right(cv, x + w - 14.0, y + 18.0, "MEMORY (RSS)", 10.0, true, false, th->text_tertiary);
    y += 32.0;

    static struct { char name[64]; char icon[512]; bool tried; } proc_icons[128];
    static int proc_icon_cnt = 0;

    for (int i = 0; i < pmax; i++) {
        if (!str_contains_ci(plist[i].name, st->search_query)) continue;
        const char *picon = NULL;
        for (int k = 0; k < proc_icon_cnt; k++) {
            if (strcmp(proc_icons[k].name, plist[i].name) == 0) {
                picon = proc_icons[k].icon;
                break;
            }
        }
        if (!picon) {
            int slot = proc_icon_cnt < 128 ? proc_icon_cnt++ : (int)((unsigned)plist[i].name[0] % 128);
            snprintf(proc_icons[slot].name, sizeof(proc_icons[slot].name), "%s", plist[i].name);
            proc_icons[slot].icon[0] = '\0';
            proc_icons[slot].tried = true;
            for (int a = 0; a < st->app_store.count; a++) {
                if (str_contains_ci(st->app_store.apps[a].name, plist[i].name) ||
                    str_contains_ci(st->app_store.apps[a].bundle_id, plist[i].name)) {
                    snprintf(proc_icons[slot].icon, sizeof(proc_icons[slot].icon), "%s", st->app_store.apps[a].icon_path);
                    break;
                }
            }
            if (!proc_icons[slot].icon[0]) {
                dd_resolve_app_icon(plist[i].name, plist[i].name, NULL, proc_icons[slot].icon, sizeof(proc_icons[slot].icon));
            }
            picon = proc_icons[slot].icon;
        }
        if (!picon || !*picon || !dd_canvas_draw_image_file(cv, picon, x + 10.0, y + 7.0, 18.0, 18.0)) {
            dd_canvas_draw_icon(cv, ICON_SYSTEM, x + 11.0, y + 8.0, 16.0, th->text_secondary);
        }
        char pid_s[24], cpu_s[24], mem_s[32];
        snprintf(pid_s, sizeof(pid_s), "%d", plist[i].pid);
        snprintf(cpu_s, sizeof(cpu_s), "%.1f%%", plist[i].cpu_percent);
        dd_format_bytes(plist[i].rss_bytes, mem_s, sizeof(mem_s));
        dd_canvas_text_clipped(cv, (DDRect){x + 36.0, y, w - 300.0, 31.0}, plist[i].name, 12.0, false, false, th->text);
        dd_canvas_text(cv, x + w - 250.0, y + 20.0, pid_s, 11.5, false, false, th->text_secondary);
        dd_canvas_text(cv, x + w - 160.0, y + 20.0, cpu_s, 11.5, true, false, th->text);
        dd_canvas_text_Right(cv, x + w - 14.0, y + 20.0, mem_s, 11.5, true, false, th->text);
        dd_canvas_line(cv, x, y + 31.0, x + w, y + 31.0, th->divider, 1.0);
        y += 32.0;
    }

    if (pcount > 15) {
        char exp_lbl[64];
        snprintf(exp_lbl, sizeof(exp_lbl), st->mon_show_all_procs ? "Show top 15" : "Show all %d", pcount);
        draw_outline_button(cv, th, (DDRect){x, y + 4.0, 140.0, 30.0}, exp_lbl, false, ACT_MON_TOGGLE_PROCS, 0, 0, NULL);
    }

    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_snapshots_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    double x = area.x + 20.0;
    double w = area.w - 40.0;
    double hdr_y = area.y + 18.0;

    dd_canvas_text(cv, x, hdr_y + 22.0, "Snapshots", 20.0, true, false, th->text);
    bool can_snap = (st->tree != NULL && !st->scan_progress.is_running && !st->snapshots.saving);
    if (can_snap) {
        draw_ink_button(cv, th, (DDRect){x + w - 170.0, hdr_y, 170.0, 34.0}, "Take Snapshot Now", ACT_SNAP_TAKE, 0, 0, NULL);
    } else {
        dd_canvas_round_rect(cv, (DDRect){x + w - 170.0, hdr_y, 170.0, 34.0}, 7.0, th->chip, th->border, 1.0);
        dd_canvas_text_center(cv, (DDRect){x + w - 170.0, hdr_y, 170.0, 34.0}, "Take Snapshot Now", 12.5, true, false, th->text_tertiary);
    }

    DDRect list_r = {area.x, hdr_y + 44.0, area.w, area.h - 62.0};
    if (st->snapshots.count == 0) {
        double ec_w = fmin(540.0, w - 40.0);
        double ec_h = 190.0;
        DDRect ec = {x + (w - ec_w) * 0.5, list_r.y + 40.0, ec_w, ec_h};
        dd_canvas_round_rect_grad(cv, ec, 10.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_SONAR, ec.x + 24.0, ec.y + 24.0, 26.0, th->ink);
        dd_canvas_text(cv, ec.x + 60.0, ec.y + 42.0, "No Storage Snapshots Recorded", 16.0, true, false, th->text);
        dd_canvas_text(cv, ec.x + 24.0, ec.y + 74.0,
                       "DiskSonar snapshots allow you to track disk space growth over time by capturing", 12.0, false, false, th->text_secondary);
        dd_canvas_text(cv, ec.x + 24.0, ec.y + 94.0,
                       "directory sizes >= 1 MB and highlighting net differences between points in time.", 12.0, false, false, th->text_secondary);
        if (can_snap) {
            draw_ink_button(cv, th, (DDRect){ec.x + 24.0, ec.y + 128.0, 180.0, 34.0}, "Take Snapshot Now", ACT_SNAP_TAKE, 0, 0, NULL);
        } else {
            dd_canvas_text(cv, ec.x + 24.0, ec.y + 134.0, "Scan a folder on the Disk Map tab first to capture your first snapshot.", 12.0, true, false, th->ink);
        }
        dd_canvas_pop_clip(cv);
        return;
    }

    if (st->snapshots.before_idx >= 0 && st->snapshots.after_idx >= 0 && !st->snapshots.diff_valid) {
        dd_snapshots_compute_diff(&st->snapshots);
    }

    bool split_layout = (w >= 840.0);
    double left_w = split_layout ? 490.0 : w;
    double right_x = split_layout ? (x + left_w + 24.0) : x;
    double right_w = split_layout ? (w - left_w - 24.0) : w;

    double left_h = st->snapshots.count * 62.0 + 20.0;
    double right_h = 110.0 + st->snapshots.diff_count * 35.0 + 30.0;
    double total_h = split_layout ? fmax(left_h, right_h) : (left_h + right_h);
    clamp_scroll(&st->scroll_y_main, total_h, list_r.h, &st->max_scroll_main);

    dd_canvas_push_clip(cv, list_r);
    double y = list_r.y + 4.0 - st->scroll_y_main;

    for (int i = 0; i < st->snapshots.count; i++) {
        const DDSnapshotSummary *s = &st->snapshots.summaries[i];
        DDRect sr = {x, y, left_w, 54.0};
        dd_canvas_round_rect_grad(cv, sr, 8.0, dd_color_shade(th->card, 0.03), th->card, th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_SONAR, x + 14.0, y + 18.0, 18.0, th->ink);

        char sz_s[32], dt_s[48], meta[128], root_disp[512];
        dd_format_bytes(s->total_bytes, sz_s, sizeof(sz_s));
        dd_format_date(s->timestamp, dt_s, sizeof(dt_s));
        snprintf(meta, sizeof(meta), "%s  \xc2\xb7  %s  \xc2\xb7  %d folders", sz_s, dt_s, (int)s->folder_count);

        if (strcmp(s->root_path, ".") == 0) {
            if (st->tree && st->tree->root_path[0] && strcmp(st->tree->root_path, ".") != 0) {
                snprintf(root_disp, sizeof(root_disp), "%s", st->tree->root_path);
            } else {
                snprintf(root_disp, sizeof(root_disp), "Scanned Project Root");
            }
        } else {
            snprintf(root_disp, sizeof(root_disp), "%s", s->root_path);
        }

        dd_canvas_text_clipped(cv, (DDRect){x + 38.0, y + 8.0, left_w - 224.0, 20.0}, root_disp, 12.5, true, false, th->text);
        dd_canvas_text_clipped(cv, (DDRect){x + 38.0, y + 28.0, left_w - 224.0, 18.0}, meta, 11.0, false, false, th->text_secondary);

        double bx = x + left_w - 180.0;
        draw_outline_button(cv, th, (DDRect){bx, y + 13.0, 56.0, 28.0}, "Before", st->snapshots.before_idx == i, ACT_SNAP_SET_BEFORE, i, 0, NULL);
        bx += 60.0;
        draw_outline_button(cv, th, (DDRect){bx, y + 13.0, 52.0, 28.0}, "After", st->snapshots.after_idx == i, ACT_SNAP_SET_AFTER, i, 0, NULL);
        bx += 56.0;
        draw_outline_button(cv, th, (DDRect){bx, y + 13.0, 52.0, 28.0}, "Delete", false, ACT_SNAP_DELETE, i, 0, NULL);
        y += 62.0;
    }

    double dy = split_layout ? (list_r.y + 4.0 - st->scroll_y_main) : y + 14.0;
    dd_canvas_text(cv, right_x, dy + 18.0, "Diff Inspector", 16.0, true, false, th->text);
    dy += 28.0;

    if (st->snapshots.before_idx >= 0 && st->snapshots.after_idx >= 0) {
        const DDSnapshotSummary *sb = &st->snapshots.summaries[st->snapshots.before_idx];
        const DDSnapshotSummary *sa = &st->snapshots.summaries[st->snapshots.after_idx];
        int64_t net = sa->total_bytes - sb->total_bytes;
        int64_t abs_net = net >= 0 ? net : -net;
        char net_s[32], net_hdr[64], d_sub[160];
        dd_format_bytes(abs_net, net_s, sizeof(net_s));
        snprintf(net_hdr, sizeof(net_hdr), "%s%s Net Change", net >= 0 ? "+" : "-", net_s);

        char dt_b[48], dt_a[48];
        dd_format_date(sb->timestamp, dt_b, sizeof(dt_b));
        dd_format_date(sa->timestamp, dt_a, sizeof(dt_a));
        snprintf(d_sub, sizeof(d_sub), "From %s to %s  \xc2\xb7  %d changed folder%s >= 1 MB",
                 dt_b, dt_a, st->snapshots.diff_count, st->snapshots.diff_count == 1 ? "" : "s");

        DDRect stat_c = {right_x, dy, right_w, 72.0};
        dd_canvas_round_rect_grad(cv, stat_c, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_text(cv, right_x + 16.0, dy + 28.0, net_hdr, 17.0, true, false, net >= 0 ? th->used_text : th->free_text);
        dd_canvas_text(cv, right_x + 16.0, dy + 50.0, d_sub, 11.0, false, false, th->text_secondary);
        dy += 82.0;

        if (st->snapshots.roots_differ) {
            dd_canvas_text(cv, right_x, dy + 14.0, "Note: Selected snapshots have different root paths.", 11.5, true, false, th->ink);
            dy += 22.0;
        }

        if (st->snapshots.diff_count == 0) {
            dd_canvas_text(cv, right_x, dy + 20.0, "No folder size changes >= 1 MB detected between these snapshots.", 12.0, false, false, th->text_secondary);
        } else {
            for (int d = 0; d < st->snapshots.diff_count; d++) {
                const DDSnapshotDiffRow *dr = &st->snapshots.diff_rows[d];
                DDRect rr = {right_x, dy, right_w, 32.0};
                dd_canvas_round_rect(cv, rr, 6.0, th->card, th->border, 1.0);
                dd_canvas_text_clipped(cv, (DDRect){right_x + 12.0, dy, right_w - 140.0, 32.0}, dr->path, 11.5, false, false, th->text);
                char dsz[32], dlbl[48];
                dd_format_bytes(dr->delta >= 0 ? dr->delta : -dr->delta, dsz, sizeof(dsz));
                snprintf(dlbl, sizeof(dlbl), "%s%s", dr->delta >= 0 ? "+" : "-", dsz);
                dd_canvas_text_Right(cv, right_x + right_w - 12.0, dy + 21.0, dlbl, 12.0, true, false, dr->delta >= 0 ? th->used_text : th->free_text);
                dy += 36.0;
            }
        }
    } else {
        DDRect empty_card = {right_x, dy, right_w, 82.0};
        dd_canvas_round_rect_grad(cv, empty_card, 8.0, dd_color_shade(th->card, 0.04), th->card, th->border, 1.0);
        dd_canvas_text(cv, right_x + 16.0, dy + 32.0, "Select Before & After Snapshots", 13.5, true, false, th->text);
        dd_canvas_text(cv, right_x + 16.0, dy + 54.0, "Pick any two snapshots on the left to see folder size deltas over time.", 11.5, false, false, th->text_secondary);
    }

    dd_canvas_pop_clip(cv);
    dd_canvas_pop_clip(cv);
}

static void render_queue_popover(DDAppState *st, DDCanvas *cv, int W) {
    const DDTheme *th = &st->theme;
    double pw = 460.0, ph = 520.0;
    if (pw > W - 24.0) pw = W - 24.0;
    DDRect pop = {(double)W - pw - 16.0, 62.0, pw, ph};

    dd_canvas_shadow(cv, pop, 10.0, 14.0, 6.0, 0.42);
    dd_canvas_round_rect(cv, pop, 10.0, th->panel, th->control_border, 1.5);
    dd_canvas_push_clip(cv, pop);
    dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Trash Queue Popover", pop, false);

    double x = pop.x + 16.0, w = pop.w - 32.0, y = pop.y + 14.0;
    char tot_s[32], sub_s[64];
    dd_format_bytes(st->cleanup_queue.total_size, tot_s, sizeof(tot_s));
    snprintf(sub_s, sizeof(sub_s), "%s staged (%d items)", tot_s, st->cleanup_queue.count);

    dd_canvas_text(cv, x, y + 18.0, "Trash Queue", 15.0, true, false, th->text);
    dd_canvas_text(cv, x, y + 36.0, sub_s, 11.5, false, false, th->text_secondary);

    if (st->cleanup_queue.count > 0) {
        draw_outline_button(cv, th, (DDRect){x + w - 196.0, y + 6.0, 62.0, 30.0}, "Clear", false, ACT_QUEUE_CLEAR, 0, 0, NULL);
        DDRect tr_btn = {x + w - 128.0, y + 6.0, 128.0, 30.0};
        dd_canvas_round_rect_grad(cv, tr_btn, 7.0, dd_color_shade(th->used, 0.10), th->used, th->control_border, 1.0);
        dd_canvas_text_center(cv, tr_btn, "Move to Trash...", 12.0, true, false, dd_color_hex(0xFFFFFF, 1.0));
        dd_canvas_register_hit(cv, ACT_QUEUE_ASK_TRASH, 0, 0, NULL, "Move to Trash", tr_btn, true);
    } else {
        dd_canvas_round_rect(cv, (DDRect){x + w - 196.0, y + 6.0, 62.0, 30.0}, 7.0, th->chip, th->border, 1.0);
        dd_canvas_text_center(cv, (DDRect){x + w - 196.0, y + 6.0, 62.0, 30.0}, "Clear", 12.0, false, false, th->text_tertiary);
        dd_canvas_round_rect(cv, (DDRect){x + w - 128.0, y + 6.0, 128.0, 30.0}, 7.0, th->chip, th->border, 1.0);
        dd_canvas_text_center(cv, (DDRect){x + w - 128.0, y + 6.0, 128.0, 30.0}, "Move to Trash...", 12.0, false, false, th->text_tertiary);
    }
    y += 48.0;
    dd_canvas_fill_rect(cv, (DDRect){pop.x, y, pop.w, 1.0}, th->divider);
    y += 8.0;

    if (st->cleanup_queue.count == 0) {
        st->max_scroll_popover = 0;
        st->scroll_y_popover = 0;
        double cy = pop.y + pop.h * 0.52;
        dd_canvas_draw_icon(cv, ICON_TRASH, pop.x + pop.w * 0.5 - 16.0, cy - 36.0, 32.0, th->text_tertiary);
        dd_canvas_text_center(cv, (DDRect){x, cy + 4.0, w, 24.0}, "Trash queue is empty", 14.0, true, false, th->text);
        dd_canvas_text_center(cv, (DDRect){x, cy + 28.0, w, 20.0}, "Stage items from Clean Up or Browse Files before moving to Trash.", 11.5, false, false, th->text_secondary);
    } else {
        DDRect list_r = {pop.x, y, pop.w, pop.y + pop.h - y - 6.0};
        double total_h = st->cleanup_queue.count * 44.0 + 8.0;
        clamp_scroll(&st->scroll_y_popover, total_h, list_r.h, &st->max_scroll_popover);
        dd_canvas_push_clip(cv, list_r);
        y -= st->scroll_y_popover;
        for (int i = 0; i < st->cleanup_queue.count; i++) {
            const DDCleanupItem *it = &st->cleanup_queue.items[i];
            DDRect ir = {x, y, w, 40.0};
            if (ir.y + ir.h >= list_r.y && ir.y <= list_r.y + list_r.h) {
                dd_canvas_round_rect(cv, ir, 7.0, th->card, th->border, 1.0);
                dd_canvas_text_clipped(cv, (DDRect){x + 12.0, y + 3.0, w - 110.0, 20.0}, it->name, 12.5, true, false, th->text);
                dd_canvas_text_clipped(cv, (DDRect){x + 12.0, y + 20.0, w - 110.0, 18.0}, it->reason, 11.0, false, false, th->text_secondary);
                char isz[32];
                dd_format_bytes(it->size, isz, sizeof(isz));
                dd_canvas_text_Right(cv, x + w - 34.0, y + 25.0, isz, 12.0, true, false, th->text);

                DDRect rm = {x + w - 28.0, y + 8.0, 22.0, 24.0};
                dd_canvas_draw_icon(cv, ICON_CLOSE, rm.x + 4.0, rm.y + 5.0, 14.0, th->text_secondary);
                dd_canvas_register_hit(cv, ACT_QUEUE_REMOVE_ITEM, i, 0, NULL, "Remove from Trash Queue", rm, true);
            }
            y += 44.0;
        }
        dd_canvas_pop_clip(cv);
    }

    dd_canvas_pop_clip(cv);
}

static void render_modals(DDAppState *st, DDCanvas *cv, int W, int H) {
    const DDTheme *th = &st->theme;

    bool any_modal = st->show_ctx_menu || st->show_trash_confirm || st->show_uninstall_modal ||
                     st->show_quicklook || st->show_trash_error || st->show_shortcuts_help;
    if (any_modal) {
        dd_canvas_clear_hits(cv);
        dd_canvas_clear_viz_hits(cv);
        dd_canvas_register_hit(cv, ACT_CLOSE_MODAL, 0, 0, NULL, "Close Modal", (DDRect){0, 0, (double)W, (double)H}, false);
    }

    if (st->show_ctx_menu) {
        DDRect cm = {st->ctx_x, st->ctx_y, 220.0, 168.0};
        if (cm.x + cm.w > W - 10.0) cm.x = W - cm.w - 10.0;
        if (cm.y + cm.h > H - 10.0) cm.y = H - cm.h - 10.0;
        dd_canvas_shadow(cv, cm, 8.0, 10.0, 4.0, 0.38);
        dd_canvas_round_rect(cv, cm, 8.0, th->panel, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Context Menu", cm, false);
        double y = cm.y + 8.0;
        bool is_staged = is_node_staged(st, st->ctx_node_idx);
        struct { const char *lbl; int act; } items[5] = {
            {"Open", ACT_CTX_OPEN},
            {"Preview File", ACT_CTX_QUICKLOOK},
            {"Show in Files", ACT_CTX_REVEAL},
            {"Copy Path", ACT_CTX_COPY},
            {is_staged ? "Remove from Trash Queue" : "Stage for Trash", ACT_CTX_STAGE}
        };
        for (int i = 0; i < 5; i++) {
            DDRect ir = {cm.x + 6.0, y, cm.w - 12.0, 28.0};
            dd_canvas_round_rect(cv, ir, 6.0, th->card, dd_color_hex(0,0), 0);
            dd_canvas_text(cv, ir.x + 10.0, ir.y + 19.0, items[i].lbl, 12.0, false, false, th->text);
            dd_canvas_register_hit(cv, items[i].act, st->ctx_node_idx, st->ctx_qw_group, NULL, items[i].lbl, ir, true);
            y += 30.0;
        }
    }

    if (st->show_trash_confirm) {
        dd_canvas_fill_rect(cv, (DDRect){0, 0, (double)W, (double)H}, dd_color_hex(0x000000, 0.55));
        DDRect md = {(W - 420.0) * 0.5, (H - 190.0) * 0.5, 420.0, 190.0};
        dd_canvas_shadow(cv, md, 10.0, 14.0, 6.0, 0.45);
        dd_canvas_round_rect(cv, md, 10.0, th->card, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Trash Confirm Dialog", md, false);
        char title[96], body[160], sz_s[32];
        dd_format_bytes(st->cleanup_queue.total_size, sz_s, sizeof(sz_s));
        snprintf(title, sizeof(title), "Move %d item%s to Trash?", st->cleanup_queue.count, st->cleanup_queue.count == 1 ? "" : "s");
        snprintf(body, sizeof(body), "This frees %s. Items go to the system Trash and are never permanently deleted.", sz_s);
        dd_canvas_text(cv, md.x + 20.0, md.y + 38.0, title, 16.0, true, false, th->text);
        dd_canvas_text_clipped(cv, (DDRect){md.x + 20.0, md.y + 56.0, md.w - 40.0, 48.0}, body, 12.5, false, false, th->text_secondary);

        draw_outline_button(cv, th, (DDRect){md.x + md.w - 230.0, md.y + 136.0, 96.0, 34.0}, "Cancel", false, ACT_CONFIRM_TRASH_CANCEL, 0, 0, NULL);
        DDRect yes_r = {md.x + md.w - 124.0, md.y + 136.0, 104.0, 34.0};
        dd_canvas_round_rect_grad(cv, yes_r, 7.0, dd_color_shade(th->used, 0.10), th->used, th->control_border, 1.0);
        dd_canvas_text_center(cv, yes_r, "Move to Trash", 12.5, true, false, dd_color_hex(0xFFFFFF, 1.0));
        dd_canvas_register_hit(cv, ACT_CONFIRM_TRASH_YES, 0, 0, NULL, "Confirm Move to Trash", yes_r, true);
    }

    if (st->show_uninstall_modal && st->uninstall_app_idx >= 0 && st->uninstall_app_idx < st->app_store.count) {
        const DDInstalledApp *app = &st->app_store.apps[st->uninstall_app_idx];
        dd_canvas_fill_rect(cv, (DDRect){0, 0, (double)W, (double)H}, dd_color_hex(0x000000, 0.55));
        DDRect md = {(W - 460.0) * 0.5, (H - 210.0) * 0.5, 460.0, 210.0};
        dd_canvas_shadow(cv, md, 10.0, 14.0, 6.0, 0.45);
        dd_canvas_round_rect(cv, md, 10.0, th->card, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Uninstall Dialog", md, false);
        char title[160], body[200], tsz[32];
        dd_format_bytes(app->total_size, tsz, sizeof(tsz));
        snprintf(title, sizeof(title), "Uninstall %s?", app->name);
        snprintf(body, sizeof(body), "Bundle + %d leftover group(s) total %s. Choose whether to move to Trash now or stage in Trash Queue.",
                 app->leftover_count, tsz);
        dd_canvas_text(cv, md.x + 20.0, md.y + 38.0, title, 16.0, true, false, th->text);
        dd_canvas_text_clipped(cv, (DDRect){md.x + 20.0, md.y + 58.0, md.w - 40.0, 50.0}, body, 12.0, false, false, th->text_secondary);

        draw_outline_button(cv, th, (DDRect){md.x + 20.0, md.y + 152.0, 90.0, 34.0}, "Cancel", false, ACT_CLOSE_MODAL, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){md.x + 120.0, md.y + 152.0, 172.0, 34.0}, "Stage for Trash", false, ACT_APP_UNINSTALL_QUEUE, st->uninstall_app_idx, 0, NULL);
        DDRect tr_r = {md.x + 302.0, md.y + 152.0, 138.0, 34.0};
        dd_canvas_round_rect_grad(cv, tr_r, 7.0, dd_color_shade(th->used, 0.10), th->used, th->control_border, 1.0);
        dd_canvas_text_center(cv, tr_r, "Move to Trash", 12.5, true, false, dd_color_hex(0xFFFFFF, 1.0));
        dd_canvas_register_hit(cv, ACT_APP_UNINSTALL_TRASH, st->uninstall_app_idx, 0, NULL, "Move App to Trash", tr_r, true);
    }

    if (st->show_quicklook && st->tree && st->quicklook_node >= 0 && st->quicklook_node < st->tree->node_count) {
        const DDFileNode *qn = &st->tree->nodes[st->quicklook_node];
        dd_canvas_fill_rect(cv, (DDRect){0, 0, (double)W, (double)H}, dd_color_hex(0x000000, 0.55));
        DDRect md = {(W - 500.0) * 0.5, (H - 250.0) * 0.5, 500.0, 250.0};
        dd_canvas_shadow(cv, md, 10.0, 14.0, 6.0, 0.45);
        dd_canvas_round_rect(cv, md, 10.0, th->card, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Quick Look Dialog", md, false);
        char qpath[512], qsz[32], qmod[64];
        dd_node_build_path(st->tree, st->quicklook_node, qpath, sizeof(qpath));
        dd_format_bytes(qn->size_on_disk, qsz, sizeof(qsz));
        dd_format_date(qn->modified_stamp, qmod, sizeof(qmod));

        dd_canvas_text(cv, md.x + 20.0, md.y + 36.0, "File Preview", 15.0, true, false, th->text);
        dd_canvas_text_clipped(cv, (DDRect){md.x + 20.0, md.y + 58.0, md.w - 40.0, 24.0}, dd_node_name(st->tree, st->quicklook_node), 14.0, true, false, th->ink);
        dd_canvas_text_clipped(cv, (DDRect){md.x + 20.0, md.y + 88.0, md.w - 40.0, 22.0}, qpath, 11.5, false, false, th->text_secondary);
        dd_canvas_text(cv, md.x + 20.0, md.y + 132.0, "Size on disk:", 12.0, false, false, th->text_secondary);
        dd_canvas_text(cv, md.x + 130.0, md.y + 132.0, qsz, 12.0, true, false, th->text);

        if (qn->is_directory && qn->folder_idx >= 0) {
            const DDFolderExtra *fe = &st->tree->folders[qn->folder_idx];
            char qcont[64];
            snprintf(qcont, sizeof(qcont), "(%d files, %d folders)", fe->file_count, fe->folder_count);
            dd_canvas_text(cv, md.x + 220.0, md.y + 132.0, qcont, 11.5, false, false, th->text_tertiary);
        }

        dd_canvas_text(cv, md.x + 20.0, md.y + 156.0, "Last modified:", 12.0, false, false, th->text_secondary);
        dd_canvas_text(cv, md.x + 130.0, md.y + 156.0, qmod, 12.0, false, false, th->text);

        bool staged = is_node_staged(st, st->quicklook_node);
        draw_outline_button(cv, th, (DDRect){md.x + 20.0, md.y + 196.0, 110.0, 34.0}, "Show in Files", false, ACT_INSPECTOR_REVEAL, st->quicklook_node, 0, NULL);
        draw_outline_button(cv, th, (DDRect){md.x + 138.0, md.y + 196.0, 90.0, 34.0}, "Copy Path", false, ACT_INSPECTOR_COPY, st->quicklook_node, 0, NULL);
        draw_outline_button(cv, th, (DDRect){md.x + 236.0, md.y + 196.0, staged ? 116.0 : 138.0, 34.0}, staged ? "Staged \xe2\x9c\x93" : "Stage for Trash", staged, ACT_INSPECTOR_STAGE, st->quicklook_node, 0, NULL);
        draw_outline_button(cv, th, (DDRect){md.x + md.w - 96.0, md.y + 196.0, 76.0, 34.0}, "Close (Esc)", false, ACT_CLOSE_MODAL, 0, 0, NULL);
    }

    if (st->show_shortcuts_help) {
        dd_canvas_fill_rect(cv, (DDRect){0, 0, (double)W, (double)H}, dd_color_hex(0x000000, 0.55));
        DDRect md = {(W - 540.0) * 0.5, (H - 430.0) * 0.5, 540.0, 430.0};
        dd_canvas_shadow(cv, md, 10.0, 14.0, 6.0, 0.45);
        dd_canvas_round_rect(cv, md, 10.0, th->card, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Shortcuts Help", md, false);

        dd_canvas_text(cv, md.x + 24.0, md.y + 34.0, "Keyboard Shortcuts", 16.0, true, false, th->text);
        dd_canvas_text(cv, md.x + 24.0, md.y + 56.0, "Fast navigation and inspection controls", 12.0, false, false, th->text_secondary);

        double sy = md.y + 86.0;
        static const struct { const char *key; const char *desc; } scs[] = {
            {"Arrow Keys", "Navigate files and folders in Overview"},
            {"Enter / Right", "Drill down into selected folder"},
            {"Backspace / Left", "Navigate up to parent directory"},
            {"Space", "Toggle Quick Look file preview"},
            {"Ctrl+F / Ctrl+K", "Focus filter search box"},
            {"Ctrl+1 .. Ctrl+6", "Switch tabs (Map, Findings, Dups, Apps, Monitor, Snaps)"},
            {"1 .. 9", "Switch visualization mode (Treemap, Folders, Sunburst, etc.)"},
            {"+ / -", "Increase or decrease visualization depth limit"},
            {"A", "Toggle compact label abbreviation on / off"},
            {"Ctrl+R", "Rescan current folder"},
            {"Ctrl+O", "Choose new folder to scan"},
            {"Ctrl+D", "Toggle Dark and Light theme"},
            {"Ctrl+I", "Toggle Inspector panel sidebar"},
            {"Escape", "Close popovers and clear search filter"}
        };
        int num_scs = (int)(sizeof(scs) / sizeof(scs[0]));
        for (int i = 0; i < num_scs; i++) {
            double row_y = sy + i * 21.0;
            dd_canvas_text(cv, md.x + 24.0, row_y, scs[i].key, 11.5, true, false, th->ink);
            dd_canvas_text(cv, md.x + 160.0, row_y, scs[i].desc, 11.5, false, false, th->text);
        }

        draw_outline_button(cv, th, (DDRect){md.x + md.w - 110.0, md.y + md.h - 44.0, 86.0, 32.0}, "Close (Esc)", false, ACT_CLOSE_MODAL, 0, 0, NULL);
    }

    if (st->show_trash_error) {
        dd_canvas_fill_rect(cv, (DDRect){0, 0, (double)W, (double)H}, dd_color_hex(0x000000, 0.55));
        DDRect md = {(W - 440.0) * 0.5, (H - 180.0) * 0.5, 440.0, 180.0};
        dd_canvas_shadow(cv, md, 10.0, 14.0, 6.0, 0.45);
        dd_canvas_round_rect(cv, md, 10.0, th->card, th->control_border, 1.5);
        dd_canvas_register_hit(cv, ACT_NONE, 0, 0, NULL, "Error Dialog", md, false);
        dd_canvas_text(cv, md.x + 20.0, md.y + 38.0, st->trash_error_msg, 14.0, true, false, th->used_text);
        dd_canvas_text(cv, md.x + 20.0, md.y + 68.0, "Check filesystem permissions for the restricted items.", 12.0, false, false, th->text_secondary);
        draw_outline_button(cv, th, (DDRect){md.x + md.w - 110.0, md.y + 128.0, 90.0, 34.0}, "Dismiss", false, ACT_CLOSE_MODAL, 0, 0, NULL);
    }
}

static void render_left_rail(DDAppState *st, DDCanvas *cv, DDRect rail) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, rail);
    dd_canvas_fill_rect(cv, rail, th->background);
    dd_canvas_fill_rect(cv, (DDRect){rail.x + rail.w - 1.0, rail.y, 1.0, rail.h}, th->divider);

    double x = rail.x + 14.0;
    double w = rail.w - 28.0;
    double y = rail.y + 18.0;

    /* Brand mark */
    DDRect logo_tile = {x, y, 28.0, 28.0};
    dd_canvas_round_rect(cv, logo_tile, 8.0, dd_color_hex(0x111827, 1.0), th->is_dark ? th->border : dd_color_hex(0, 0), th->is_dark ? 1.0 : 0.0);
    dd_canvas_draw_icon(cv, ICON_SONAR, x + 4.0, y + 4.0, 20.0, dd_color_hex(0xFFFFFF, 1.0));
    dd_canvas_text(cv, x + 36.0, y + 19.5, "DiskSonar", 15.0, true, false, th->text);
    y += 48.0;

    /* 5 flat navigation items (floating modern selection, zero legacy side stripe) */
    static const struct { const char *label; DDIconType icon; DDTab tab; } nav[5] = {
        {"Overview",     ICON_SONAR,  TAB_OVERVIEW},
        {"Safe Cleanup", ICON_TRASH,  TAB_CLEANUP},
        {"Browse Files", ICON_FOLDER, TAB_BROWSE},
        {"Duplicates",   ICON_COPY,   TAB_DUPLICATES},
        {"Apps",         ICON_APPS,   TAB_APPS}
    };
    for (int i = 0; i < 5; i++) {
        bool act = (st->active_tab == nav[i].tab);
        DDRect r = {x - 4.0, y, w + 8.0, 36.0};
        if (act) {
            if (!th->is_dark) {
                dd_canvas_shadow(cv, r, 8.0, 6.0, 1.5, 0.06);
                dd_canvas_round_rect(cv, r, 8.0, th->card, th->border, 1.0);
            } else {
                dd_canvas_round_rect(cv, r, 8.0, th->chip, dd_color_hex(0, 0), 0.0);
            }
        }
        dd_canvas_draw_icon(cv, nav[i].icon, x + 8.0, y + 10.5, 15.0, act ? th->focus_ring : th->text_secondary);
        dd_canvas_text(cv, x + 30.0, y + 22.5, nav[i].label, 12.5, act, false, act ? th->text : th->text_secondary);
        if (nav[i].tab == TAB_CLEANUP && st->tree && st->quick_wins.safe_total > 0) {
            char ssz[24];
            dd_format_bytes(st->quick_wins.safe_total, ssz, sizeof(ssz));
            dd_canvas_text_Right(cv, x + w - 4.0, y + 22.0, ssz, 11.0, true, false, th->free_text);
        }
        dd_canvas_register_hit(cv, ACT_SWITCH_TAB, (int)nav[i].tab, 0, NULL, nav[i].label, r, true);
        y += 40.0;
    }

    y += 14.0;
    dd_canvas_fill_rect(cv, (DDRect){x, y, w, 1.0}, th->divider);
    y += 18.0;

    /* Quick Locations always 1 click away */
    dd_canvas_text(cv, x + 4.0, y + 8.0, "LOCATIONS", 10.0, true, false, th->text_tertiary);
    y += 18.0;

    char home_dir[512], dl_dir[560];
    dd_get_home_dir(home_dir, sizeof(home_dir));
#ifdef _WIN32
    snprintf(dl_dir, sizeof(dl_dir), "%s\\Downloads", home_dir);
#else
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", home_dir);
#endif

    DDRect hrow = {x - 4.0, y, w + 8.0, 30.0};
    dd_canvas_draw_icon(cv, ICON_FOLDER, x + 6.0, y + 8.0, 14.0, th->text_secondary);
    dd_canvas_text(cv, x + 26.0, y + 19.5, "Home Folder", 12.0, false, false, th->text);
    dd_canvas_register_hit(cv, ACT_SCAN_HOME, 0, 0, NULL, "Home Folder", hrow, true);
    y += 32.0;

    DDRect drow = {x - 4.0, y, w + 8.0, 30.0};
    dd_canvas_draw_icon(cv, ICON_DOWNLOADS, x + 6.0, y + 8.0, 14.0, th->text_secondary);
    dd_canvas_text(cv, x + 26.0, y + 19.5, "Downloads", 12.0, false, false, th->text);
    dd_canvas_register_hit(cv, ACT_SCAN_RECENT, 99, 0, dl_dir, "Downloads", drow, true);
    y += 32.0;

    int n_vol = st->monitor.volume_count < 3 ? st->monitor.volume_count : 3;
    for (int i = 0; i < n_vol; i++) {
        const DDVolumeInfo *v = &st->monitor.volumes[i];
        DDRect vrow = {x - 4.0, y, w + 8.0, 30.0};
        dd_canvas_draw_icon(cv, ICON_TRAY, x + 6.0, y + 8.0, 14.0, th->text_secondary);
        dd_canvas_text_clipped(cv, (DDRect){x + 26.0, y, w - 30.0, 30.0}, v->name, 12.0, false, false, th->text);
        dd_canvas_register_hit(cv, ACT_SCAN_RECENT, i, 0, v->mount_path, v->name, vrow, true);
        y += 32.0;
    }

    /* Pinned Bottom Footer: Drive space + Choose Folder + Trash + Theme */
    double fy = rail.y + rail.h - 150.0;
    if (fy > y + 12.0) {
        dd_canvas_fill_rect(cv, (DDRect){x, fy, w, 1.0}, th->divider);
        fy += 14.0;

        double vr = st->primary_vol.total_bytes > 0 ? ((double)st->primary_vol.used_bytes / (double)st->primary_vol.total_bytes) : 0.0;
        if (vr > 1.0) vr = 1.0;
        char fsz[32], tsz[32], vline[80];
        dd_format_bytes(st->primary_vol.free_bytes, fsz, sizeof(fsz));
        dd_format_bytes(st->primary_vol.total_bytes, tsz, sizeof(tsz));
        snprintf(vline, sizeof(vline), "%s free of %s", fsz, tsz);
        dd_canvas_text(cv, x + 2.0, fy + 10.0, st->primary_vol.name[0] ? st->primary_vol.name : "System Volume", 11.5, true, false, th->text);
        DDRect bar = {x + 2.0, fy + 18.0, w - 4.0, 6.0};
        dd_canvas_round_rect(cv, bar, 3.0, th->track, dd_color_hex(0,0), 0.0);
        if (vr > 0.005) {
            dd_canvas_round_rect(cv, (DDRect){bar.x, bar.y, fmax(6.0, bar.w * vr), bar.h}, 3.0, vr > 0.88 ? th->used : th->focus_ring, dd_color_hex(0,0), 0.0);
        }
        dd_canvas_text(cv, x + 2.0, fy + 38.0, vline, 11.0, false, false, th->text_secondary);
        fy += 52.0;

        draw_outline_button(cv, th, (DDRect){x, fy, w, 34.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);
        fy += 42.0;

        char trash_lbl[32];
        if (st->cleanup_queue.count > 0) snprintf(trash_lbl, sizeof(trash_lbl), "Trash (%d)", st->cleanup_queue.count);
        else snprintf(trash_lbl, sizeof(trash_lbl), "Trash");
        double tw = w - 40.0;
        DDRect q_btn = {x, fy, tw, 34.0};
        DDColor q_fill = st->cleanup_queue.count > 0
            ? (DDColor){th->used.r, th->used.g, th->used.b, th->is_dark ? 0.18 : 0.10}
            : th->chip;
        dd_canvas_round_rect(cv, q_btn, 8.0, q_fill, dd_color_hex(0, 0), 0.0);
        dd_canvas_draw_icon(cv, ICON_TRASH, q_btn.x + 11.0, q_btn.y + 9.5, 15.0,
                            st->cleanup_queue.count > 0 ? th->used_text : th->text_secondary);
        dd_canvas_text(cv, q_btn.x + 31.0, q_btn.y + 21.5, trash_lbl, 12.0, st->cleanup_queue.count > 0, false,
                       st->cleanup_queue.count > 0 ? th->used_text : th->text);
        dd_canvas_register_hit(cv, ACT_TOGGLE_QUEUE_POPOVER, 0, 0, NULL, "Trash Queue", q_btn, true);

        DDRect th_btn = {x + w - 34.0, fy, 34.0, 34.0};
        dd_canvas_round_rect(cv, th_btn, 8.0, th->chip, dd_color_hex(0, 0), 0.0);
        dd_canvas_draw_icon(cv, th->is_dark ? ICON_SUN : ICON_MOON, th_btn.x + 9.5, th_btn.y + 9.5, 15.0, th->text_secondary);
        dd_canvas_register_hit(cv, ACT_TOGGLE_THEME, 0, 0, NULL, "Toggle Light/Dark Theme", th_btn, true);
    }

    dd_canvas_pop_clip(cv);
}

static void render_overview_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    if (st->scan_progress.is_running) {
        double cw = fmin(480.0, area.w - 48.0);
        DDRect card = {area.x + (area.w - cw) * 0.5, area.y + (area.h - 220.0) * 0.42, cw, 220.0};
        dd_canvas_round_rect(cv, card, 6.0, th->card, th->border, 1.0);
        double cx = card.x + card.w * 0.5;
        double ang = fmod(dd_now_seconds() * 4.0, 2.0 * M_PI);
        dd_canvas_arc_ring(cv, cx, card.y + 56.0, 18.0, 24.0, 0.0, 2.0 * M_PI, th->track, dd_color_hex(0,0));
        dd_canvas_arc_ring(cv, cx, card.y + 56.0, 18.0, 24.0, ang, ang + 2.4, th->text, dd_color_hex(0,0));
        dd_canvas_text_center(cv, (DDRect){card.x + 20.0, card.y + 92.0, card.w - 40.0, 24.0}, "Scanning files...", 16.0, true, false, th->text);
        char b_sz[32], counter[128], trunc_p[96];
        dd_format_bytes(st->scan_progress.bytes_scanned, b_sz, sizeof(b_sz));
        snprintf(counter, sizeof(counter), "%lld items  \xc2\xb7  %s", (long long)st->scan_progress.files_scanned, b_sz);
        dd_canvas_text_center(cv, (DDRect){card.x + 20.0, card.y + 120.0, card.w - 40.0, 20.0}, counter, 13.0, true, false, th->text_secondary);
        dd_truncate_middle(st->scan_progress.current_path, 52, trunc_p, sizeof(trunc_p));
        dd_canvas_text_center(cv, (DDRect){card.x + 20.0, card.y + 144.0, card.w - 40.0, 18.0}, trunc_p, 11.0, false, false, th->text_tertiary);
        draw_outline_button(cv, th, (DDRect){cx - 52.0, card.y + 174.0, 104.0, 32.0}, "Cancel", false, ACT_CANCEL_SCAN, 0, 0, NULL);
        dd_canvas_pop_clip(cv);
        return;
    }

    if (!st->tree || st->tree->node_count == 0) {
        double cx = area.x + area.w * 0.5;
        double y = area.y + (area.h - 240.0) * 0.42;
        if (y < area.y + 40.0) y = area.y + 40.0;
        DDRect logo_box = {cx - 28.0, y, 56.0, 56.0};
        dd_canvas_round_rect(cv, logo_box, 12.0, dd_color_hex(0x18181B, 1.0), th->border, 1.0);
        dd_canvas_draw_icon(cv, ICON_SONAR, cx - 19.0, y + 9.0, 38.0, dd_color_hex(0xF4F4F5, 1.0));
        y += 74.0;
        dd_canvas_text_center(cv, (DDRect){area.x + 24.0, y, area.w - 48.0, 32.0}, "See what is taking up space", 24.0, true, false, th->text);
        y += 36.0;
        dd_canvas_text_center(cv, (DDRect){area.x + 24.0, y, area.w - 48.0, 22.0}, "Scan your Home folder or pick any location from the sidebar.", 13.0, false, false, th->text_secondary);
        y += 38.0;
        draw_ink_button(cv, th, (DDRect){cx - 166.0, y, 160.0, 38.0}, "Scan Home Folder", ACT_SCAN_HOME, 0, 0, NULL);
        draw_outline_button(cv, th, (DDRect){cx + 6.0, y, 160.0, 38.0}, "Choose Folder...", false, ACT_SCAN_PICK, 0, 0, NULL);
        dd_canvas_pop_clip(cv);
        return;
    }

    /* Modern Floating Elevated Storage Hero Card */
    double pad = 20.0;
    double gap = 16.0;
    double hdr_h = 162.0;
    DDRect hdr = {area.x + pad, area.y + pad, area.w - pad * 2.0, hdr_h};
    if (!th->is_dark) dd_canvas_shadow(cv, hdr, 12.0, 10.0, 2.0, 0.05);
    dd_canvas_round_rect(cv, hdr, 12.0, th->card, th->border, 1.0);

    double px = hdr.x + 24.0;
    double pw = hdr.w - 48.0;
    double vol_ratio = st->primary_vol.total_bytes > 0 ? ((double)st->primary_vol.used_bytes / (double)st->primary_vol.total_bytes) : 0.0;
    if (vol_ratio > 1.0) vol_ratio = 1.0;

    /* Clean modern storage ring */
    double rcx = px + 34.0;
    double rcy = hdr.y + 48.0;
    dd_canvas_arc_ring(cv, rcx, rcy, 23.0, 31.0, 0.0, 2.0 * M_PI, th->track, dd_color_hex(0,0));
    if (vol_ratio > 0.005) {
        dd_canvas_arc_ring(cv, rcx, rcy, 23.0, 31.0, -M_PI * 0.5, -M_PI * 0.5 + vol_ratio * 2.0 * M_PI,
                           vol_ratio > 0.88 ? th->used : th->focus_ring, dd_color_hex(0,0));
    }
    char rpct[16];
    snprintf(rpct, sizeof(rpct), "%.0f%%", vol_ratio * 100.0);
    dd_canvas_text_center(cv, (DDRect){rcx - 22.0, rcy - 10.0, 44.0, 20.0}, rpct, 12.5, true, false, th->text);

    char f_sz[32], t_sz[32], scan_sz[32], headline[128], sub[192];
    dd_format_bytes(st->primary_vol.free_bytes, f_sz, sizeof(f_sz));
    dd_format_bytes(st->primary_vol.total_bytes, t_sz, sizeof(t_sz));
    dd_format_bytes(st->tree->nodes[0].size_on_disk, scan_sz, sizeof(scan_sz));
    snprintf(headline, sizeof(headline), "%s free", f_sz);
    snprintf(sub, sizeof(sub), "of %s on %s  \xc2\xb7  Showing %s (%s across %d items)",
             t_sz, st->primary_vol.name[0] ? st->primary_vol.name : "System Volume",
             dd_node_name(st->tree, 0), scan_sz, (int)st->tree->node_count);

    dd_canvas_text(cv, px + 82.0, hdr.y + 42.0, headline, 28.0, true, false, th->text);
    dd_canvas_text_clipped(cv, (DDRect){px + 82.0, hdr.y + 52.0, pw - 290.0, 20.0}, sub, 12.0, false, false, th->text_secondary);

    draw_outline_button(cv, th, (DDRect){hdr.x + hdr.w - 196.0, hdr.y + 24.0, 82.0, 32.0}, "Rescan", false, ACT_RESCAN_CURRENT, 0, 0, NULL);
    draw_outline_button(cv, th, (DDRect){hdr.x + hdr.w - 106.0, hdr.y + 24.0, 82.0, 32.0}, "Home", false, ACT_SCAN_HOME, 0, 0, NULL);

    DDRect sbar = {px, hdr.y + 98.0, pw, 12.0};
    dd_canvas_round_rect(cv, sbar, 6.0, th->track, dd_color_hex(0,0), 0.0);
    const DDFolderExtra *rfe = &st->tree->folders[st->tree->nodes[0].folder_idx];
    int64_t rtot = st->tree->nodes[0].size_on_disk > 0 ? st->tree->nodes[0].size_on_disk : 1;
    dd_canvas_push_clip(cv, sbar);
    double bx = sbar.x;
    for (int c = 0; c < CAT_COUNT; c++) {
        if (rfe->type_sizes[c] <= 0) continue;
        double seg_w = ((double)rfe->type_sizes[c] / (double)rtot) * sbar.w;
        if (seg_w < 3.0) seg_w = 3.0;
        dd_canvas_fill_rect(cv, (DDRect){bx, sbar.y, seg_w, sbar.h}, th->categories[c]);
        bx += seg_w + 2.0;
    }
    dd_canvas_pop_clip(cv);

    int cat_order[CAT_COUNT];
    for (int i = 0; i < CAT_COUNT; i++) cat_order[i] = i;
    for (int i = 0; i < CAT_COUNT - 1; i++) {
        for (int j = i + 1; j < CAT_COUNT; j++) {
            if (rfe->type_sizes[cat_order[j]] > rfe->type_sizes[cat_order[i]]) {
                int tmp = cat_order[i]; cat_order[i] = cat_order[j]; cat_order[j] = tmp;
            }
        }
    }
    double lx = px;
    double ly = hdr.y + 134.0;
    for (int i = 0; i < CAT_COUNT; i++) {
        int c = cat_order[i];
        if (rfe->type_sizes[c] <= 0) break;
        char csz[32], clbl[64];
        dd_format_bytes(rfe->type_sizes[c], csz, sizeof(csz));
        snprintf(clbl, sizeof(clbl), "%s  %s", dd_category_name((DDFileCategory)c), csz);
        double iw = dd_canvas_measure_text(cv, clbl, 11.5, false, false) + 28.0;
        if (lx + iw > px + pw) break;
        DDRect cat_r = {lx - 6.0, ly - 15.0, iw - 4.0, 24.0};
        bool cat_hov = (st->mouse_x >= cat_r.x && st->mouse_x <= cat_r.x + cat_r.w &&
                        st->mouse_y >= cat_r.y && st->mouse_y <= cat_r.y + cat_r.h);
        if (cat_hov) {
            dd_canvas_round_rect(cv, cat_r, 6.0, th->chip, dd_color_hex(0,0), 0.0);
        }
        dd_canvas_circle(cv, lx + 4.5, ly - 3.5, 4.0, th->categories[c], dd_color_hex(0,0), 0.0);
        dd_canvas_text(cv, lx + 13.0, ly, clbl, 11.5, cat_hov, false, cat_hov ? th->text : th->text_secondary);
        dd_canvas_register_hit(cv, ACT_FILTER_CATEGORY, c, 0, NULL, clbl, cat_r, true);
        lx += iw;
    }

    /* Full-Height Two-Card Split Below Header */
    DDRect split = {area.x + pad, hdr.y + hdr.h + gap, area.w - pad * 2.0, area.h - (pad * 2.0 + hdr_h + gap)};
    double left_w = (split.w >= 760.0) ? floor((split.w - gap) * 0.42) : split.w;
    DDRect p_clean = {split.x, split.y, left_w, split.h};
    DDRect p_files = {split.x + left_w + gap, split.y, split.w - left_w - gap, split.h};

    /* Left Card: Safe to Clean */
    if (!th->is_dark) dd_canvas_shadow(cv, p_clean, 12.0, 10.0, 2.0, 0.05);
    dd_canvas_round_rect(cv, p_clean, 12.0, th->card, th->border, 1.0);
    dd_canvas_push_clip(cv, p_clean);
    double cx0 = p_clean.x + 22.0;
    double cw0 = p_clean.w - 44.0;
    double cy = p_clean.y + 22.0;

    dd_canvas_text(cv, cx0, cy + 14.0, "Ready to Clean", 15.5, true, false, th->text);
    if (st->quick_wins.safe_total > 0) {
        char ssz[32], blbl[48];
        dd_format_bytes(st->quick_wins.safe_total, ssz, sizeof(ssz));
        snprintf(blbl, sizeof(blbl), "Select Safe (%s)", ssz);
        double bw = dd_canvas_measure_text(cv, blbl, 11.5, true, false) + 24.0;
        draw_ink_button(cv, th, (DDRect){cx0 + cw0 - bw, cy - 3.0, bw, 30.0}, blbl, ACT_FINDINGS_STAGE_SAFE, 0, 0, NULL);
    } else {
        draw_outline_button(cv, th, (DDRect){cx0 + cw0 - 92.0, cy - 3.0, 92.0, 30.0}, "View All", false, ACT_SWITCH_TAB, TAB_CLEANUP, 0, NULL);
    }
    cy += 34.0;
    dd_canvas_text_clipped(cv, (DDRect){cx0, cy, cw0, 18.0}, "Safe temporary files & caches. Personal files stay protected.", 11.5, false, false, th->text_tertiary);
    cy += 24.0;
    dd_canvas_fill_rect(cv, (DDRect){cx0, cy, cw0, 1.0}, th->divider);
    cy += 8.0;

    if (st->quick_wins.group_count == 0) {
        dd_canvas_text(cv, cx0, cy + 28.0, "Nothing to clean in this folder.", 13.0, true, false, th->text);
        dd_canvas_text(cv, cx0, cy + 50.0, "Check Duplicates or Apps in the left menu.", 12.0, false, false, th->text_secondary);
    } else {
        for (int g = 0; g < st->quick_wins.group_count && cy + 44.0 < p_clean.y + p_clean.h; g++) {
            const DDQuickWinGroup *grp = &st->quick_wins.groups[g];
            char gsz[32], gmeta[96];
            dd_format_bytes(grp->total_size, gsz, sizeof(gsz));
            snprintf(gmeta, sizeof(gmeta), "%s  \xc2\xb7  %d item%s", grp->safety_label, grp->item_count, grp->item_count == 1 ? "" : "s");

            dd_canvas_text(cv, cx0, cy + 18.0, grp->title, 13.0, true, false, th->text);
            dd_canvas_text(cv, cx0, cy + 34.0, gmeta, 11.0, false, false, th->text_tertiary);
            dd_canvas_text_Right(cv, cx0 + cw0 - 80.0, cy + 22.0, gsz, 12.5, true, false, th->text);
            draw_outline_button(cv, th, (DDRect){cx0 + cw0 - 68.0, cy + 7.0, 68.0, 26.0}, "Select", false, ACT_QUICK_WIN_STAGE_ALL, g, 0, NULL);
            cy += 44.0;

            /* Show up to 3 top items directly under each group */
            int lim = grp->item_count < 3 ? grp->item_count : 3;
            for (int k = 0; k < lim && cy + 32.0 < p_clean.y + p_clean.h; k++) {
                int32_t nidx = grp->items[k];
                const DDFileNode *cn = &st->tree->nodes[nidx];
                char isz[32], full_p[512];
                dd_format_bytes(cn->size_on_disk, isz, sizeof(isz));
                dd_node_build_path(st->tree, nidx, full_p, sizeof(full_p));
                bool stg = dd_queue_contains_path(&st->cleanup_queue, full_p);
                dd_canvas_draw_icon(cv, cn->is_directory ? ICON_FOLDER : ICON_OTHER, cx0 + 10.0, cy + 8.0, 13.5, th->text_tertiary);
                dd_canvas_text_clipped(cv, (DDRect){cx0 + 30.0, cy + 2.0, cw0 - 176.0, 26.0}, dd_node_name(st->tree, nidx), 11.5, false, false, th->text_secondary);
                dd_canvas_text_Right(cv, cx0 + cw0 - 80.0, cy + 19.0, isz, 11.0, false, false, th->text_secondary);
                draw_outline_button(cv, th, (DDRect){cx0 + cw0 - 68.0, cy + 3.0, 68.0, 24.0},
                                    stg ? "\xe2\x9c\x93" : "Add", stg, ACT_STAGE_NODE, nidx, 0, NULL);
                cy += 32.0;
            }
            cy += 8.0;
            dd_canvas_fill_rect(cv, (DDRect){cx0, cy, cw0, 1.0}, th->divider);
            cy += 8.0;
        }
    }
    dd_canvas_pop_clip(cv);

    /* Right Card: Biggest Folders & Files */
    if (split.w >= 760.0) {
        if (!th->is_dark) dd_canvas_shadow(cv, p_files, 12.0, 10.0, 2.0, 0.05);
        dd_canvas_round_rect(cv, p_files, 12.0, th->card, th->border, 1.0);
        dd_canvas_push_clip(cv, p_files);
        double fx0 = p_files.x + 22.0;
        double fw0 = p_files.w - 44.0;
        double fy = p_files.y + 22.0;

        dd_canvas_text(cv, fx0, fy + 14.0, "Biggest Folders & Files", 15.5, true, false, th->text);
        draw_outline_button(cv, th, (DDRect){fx0 + fw0 - 96.0, fy - 3.0, 96.0, 30.0}, "Browse All", false, ACT_SWITCH_TAB, TAB_BROWSE, 0, NULL);
        fy += 34.0;
        dd_canvas_text(cv, fx0, fy + 12.0, "Click any folder to open it in Browse Files", 11.5, false, false, th->text_tertiary);
        fy += 24.0;
        dd_canvas_fill_rect(cv, (DDRect){fx0, fy, fw0, 1.0}, th->divider);
        fy += 6.0;

        int max_rows = (int)((p_files.y + p_files.h - fy - 12.0) / 44.0);
        if (max_rows < 5) max_rows = 5;
        int show_c = rfe->child_count < max_rows ? rfe->child_count : max_rows;
        int64_t top_sz = (show_c > 0 && st->tree->nodes[rfe->children[0]].size_on_disk > 0) ? st->tree->nodes[rfe->children[0]].size_on_disk : 1;

        for (int i = 0; i < show_c; i++) {
            int32_t cidx = rfe->children[i];
            const DDFileNode *cn = &st->tree->nodes[cidx];
            if (cn->is_deleted) continue;
            DDRect row = {fx0 - 6.0, fy, fw0 + 12.0, 42.0};
            bool rhov = (st->mouse_x >= row.x && st->mouse_x <= row.x + row.w &&
                         st->mouse_y >= row.y && st->mouse_y <= row.y + row.h);
            if (rhov) {
                dd_canvas_round_rect(cv, row, 8.0, th->background, dd_color_hex(0,0), 0.0);
            } else if (i > 0) {
                dd_canvas_line(cv, fx0, fy, fx0 + fw0, fy, th->divider, 1.0);
            }
            DDFileCategory cat = dd_node_dominant_category(st->tree, cidx);
            DDColor cc = th->categories[cat];
            DDColor badge_bg = {cc.r, cc.g, cc.b, th->is_dark ? 0.16 : 0.11};
            dd_canvas_round_rect(cv, (DDRect){fx0, fy + 7.0, 28.0, 28.0}, 7.0, badge_bg, dd_color_hex(0,0), 0.0);
            dd_canvas_draw_icon(cv, category_icon(cat, cn->is_directory), fx0 + 6.5, fy + 13.5, 15.0, cc);
            dd_canvas_text_clipped(cv, (DDRect){fx0 + 38.0, fy + 11.0, fw0 * 0.40, 20.0}, dd_node_name(st->tree, cidx), 12.5, true, false, th->text);

            double bar_w = fw0 * 0.24;
            double bar_x = fx0 + fw0 - bar_w - 94.0;
            if (bar_w >= 48.0) {
                double r = (double)cn->size_on_disk / (double)top_sz;
                dd_canvas_round_rect(cv, (DDRect){bar_x, fy + 18.0, bar_w, 6.0}, 3.0, th->track, dd_color_hex(0,0), 0.0);
                dd_canvas_round_rect(cv, (DDRect){bar_x, fy + 18.0, fmax(6.0, bar_w * r), 6.0}, 3.0, cc, dd_color_hex(0,0), 0.0);
            }
            char csz[32];
            dd_format_bytes(cn->size_on_disk, csz, sizeof(csz));
            dd_canvas_text_Right(cv, fx0 + fw0 - (cn->is_directory ? 20.0 : 4.0), fy + 25.0, csz, 12.0, true, false, th->text);
            if (cn->is_directory) {
                dd_canvas_draw_icon(cv, ICON_CHEVRON_RIGHT, fx0 + fw0 - 14.0, fy + 15.0, 12.0, th->text_tertiary);
            }
            dd_canvas_register_hit(cv, ACT_OPEN_NODE, cidx, 0, NULL, dd_node_name(st->tree, cidx), row, true);
            fy += 44.0;
        }
        dd_canvas_pop_clip(cv);
    }

    dd_canvas_pop_clip(cv);
}

static void render_cleanup_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    render_findings_tab(st, cv, area);
}

static void render_browse_tab(DDAppState *st, DDCanvas *cv, DDRect area) {
    const DDTheme *th = &st->theme;
    dd_canvas_push_clip(cv, area);
    dd_canvas_fill_rect(cv, area, th->background);

    if (!st->tree || st->tree->node_count == 0) {
        render_overview_tab(st, cv, area);
        dd_canvas_pop_clip(cv);
        return;
    }

    double pad = 18.0;
    double x = area.x + pad;
    double w = area.w - pad * 2.0;
    double y = area.y + 16.0;

    bool split_view = (area.w >= 960.0);

    bool can_back = (st->current_folder > 0);
    DDRect back_r = {x, y, 70.0, 34.0};
    dd_canvas_round_rect(cv, back_r, 8.0, can_back ? th->card : th->chip, can_back ? th->border : dd_color_hex(0,0), can_back ? 1.0 : 0.0);
    dd_canvas_draw_icon(cv, ICON_CHEVRON_LEFT, back_r.x + 9.0, back_r.y + 10.5, 13.0, can_back ? th->text : th->text_tertiary);
    dd_canvas_text(cv, back_r.x + 26.0, back_r.y + 21.5, "Back", 12.0, can_back, false, can_back ? th->text : th->text_tertiary);
    if (can_back) dd_canvas_register_hit(cv, ACT_NAV_BACK, 0, 0, NULL, "Back", back_r, true);

    double bx = x + 80.0;
    int32_t chain[64];
    int clen = 0;
    int32_t cur = st->current_folder;
    while (cur >= 0 && clen < 64) { chain[clen++] = cur; cur = st->tree->nodes[cur].parent_idx; }
    int start = clen > 4 ? 4 : clen;
    for (int i = start - 1; i >= 0; i--) {
        int32_t nidx = chain[i];
        const char *nm = dd_node_name(st->tree, nidx);
        bool is_cur = (i == 0);
        double nw = fmin(168.0, dd_canvas_measure_text(cv, nm, 13.0, is_cur, false) + 20.0);
        if (bx + nw > x + w - 340.0) break;
        DDRect cr = {bx, y, nw, 34.0};
        if (is_cur) dd_canvas_round_rect(cv, cr, 8.0, th->card, th->border, 1.0);
        dd_canvas_text_clipped(cv, (DDRect){cr.x + 10.0, cr.y, cr.w - 20.0, cr.h}, nm, 13.0, is_cur, false, is_cur ? th->text : th->text_secondary);
        dd_canvas_register_hit(cv, ACT_BREADCRUMB, nidx, 0, NULL, nm, cr, true);
        bx += nw + 4.0;
        if (i > 0) {
            dd_canvas_draw_icon(cv, ICON_CHEVRON_RIGHT, bx, y + 11.5, 11.0, th->text_tertiary);
            bx += 14.0;
        }
    }

    char cur_sz[32];
    dd_format_bytes(st->tree->nodes[st->current_folder].size_on_disk, cur_sz, sizeof(cur_sz));
    if (bx + 80.0 < x + w - 260.0) {
        dd_canvas_text(cv, bx + 10.0, y + 21.5, cur_sz, 12.5, true, false, th->text_secondary);
    }

    double rx = x + w;
    if (!split_view) {
        static const char * const vmodes[2] = {"List", "Visual Map"};
        double toggle_w = dd_canvas_measure_text(cv, "List", 12.0, true, false) +
                          dd_canvas_measure_text(cv, "Visual Map", 12.0, true, false) + 40.0;
        draw_segmented_pills(cv, th, rx - toggle_w, y, 34.0, vmodes, vmodes, 2, (int)st->browse_view, ACT_SWITCH_BROWSE_VIEW, 12.0, 18.0, false);
        rx -= (toggle_w + 10.0);
    }

    double sw = fmin(240.0, fmax(130.0, w - 420.0));
    if (w >= 540.0) {
        DDRect s_box = {rx - sw, y, sw, 34.0};
        dd_canvas_round_rect(cv, s_box, 8.0, th->card, st->search_focused ? th->focus_ring : th->border, st->search_focused ? 1.5 : 1.0);
        dd_canvas_draw_icon(cv, ICON_SEARCH, s_box.x + 11.0, s_box.y + 9.5, 14.0, th->text_tertiary);
        if (st->search_query[0]) {
            dd_canvas_text_clipped(cv, (DDRect){s_box.x + 30.0, s_box.y, s_box.w - 52.0, s_box.h}, st->search_query, 12.0, false, false, th->text);
            DDRect clr = {s_box.x + s_box.w - 26.0, s_box.y + 7.0, 20.0, 20.0};
            dd_canvas_draw_icon(cv, ICON_CLOSE, clr.x + 3.0, clr.y + 3.0, 14.0, th->text_secondary);
            dd_canvas_register_hit(cv, ACT_CLEAR_SEARCH, 0, 0, NULL, "Clear Filter", clr, true);
        } else {
            dd_canvas_text_clipped(cv, (DDRect){s_box.x + 30.0, s_box.y, s_box.w - 38.0, s_box.h}, "Filter files...", 12.0, false, false, th->text_tertiary);
        }
        dd_canvas_register_hit(cv, ACT_FOCUS_SEARCH, 0, 0, NULL, "Filter files", (DDRect){s_box.x, s_box.y, s_box.w - 24.0, s_box.h}, true);
    }

    y += 48.0;

    double gap = 14.0;
    DDRect content = {x, y, w, area.y + area.h - y - pad};
    bool show_list = split_view || (st->browse_view == BROWSE_LIST);
    bool show_map  = split_view || (st->browse_view == BROWSE_MAP);
    double list_w  = split_view ? floor((content.w - gap) * 0.55) : content.w;

    if (show_list) {
        DDRect list_card = {content.x, content.y, list_w, content.h};
        if (!th->is_dark) dd_canvas_shadow(cv, list_card, 12.0, 10.0, 2.0, 0.05);
        dd_canvas_round_rect(cv, list_card, 12.0, th->card, th->border, 1.0);
        dd_canvas_push_clip(cv, list_card);

        double list_top = list_card.y;

        if (st->filter_category >= 0 && st->filter_category < CAT_COUNT) {
            DDRect fbar = {list_card.x, list_top, list_card.w, 38.0};
            dd_canvas_fill_rect(cv, fbar, th->panel);
            dd_canvas_fill_rect(cv, (DDRect){fbar.x, fbar.y + fbar.h - 1.0, fbar.w, 1.0}, th->divider);
            dd_canvas_circle(cv, fbar.x + 18.0, fbar.y + 19.0, 4.5, th->categories[st->filter_category], dd_color_hex(0,0), 0.0);
            char flbl[96];
            snprintf(flbl, sizeof(flbl), "Showing: %s", dd_category_name((DDFileCategory)st->filter_category));
            dd_canvas_text(cv, fbar.x + 30.0, fbar.y + 23.0, flbl, 12.0, true, false, th->text);
            draw_outline_button(cv, th, (DDRect){fbar.x + fbar.w - 76.0, fbar.y + 7.0, 62.0, 24.0},
                                "Clear", false, ACT_CLEAR_CATEGORY, 0, 0, NULL);
            list_top += 38.0;
        }

        dd_canvas_fill_rect(cv, (DDRect){list_card.x, list_top + 34.0, list_card.w, 1.0}, th->divider);
        dd_canvas_text(cv, list_card.x + 54.0, list_top + 22.0, "Name", 11.0, true, false, th->text_tertiary);
        dd_canvas_text_Right(cv, list_card.x + list_card.w - 154.0, list_top + 22.0, "Size", 11.0, true, false, th->text_tertiary);
        dd_canvas_text_Right(cv, list_card.x + list_card.w - 22.0, list_top + 22.0, "Action", 11.0, true, false, th->text_tertiary);

        DDRect rows_clip = {list_card.x, list_top + 35.0, list_card.w, list_card.y + list_card.h - (list_top + 35.0)};
        const DDFileNode *cur_n = &st->tree->nodes[st->current_folder];
        const DDFolderExtra *fe = (cur_n->folder_idx >= 0) ? &st->tree->folders[cur_n->folder_idx] : NULL;
        int child_cnt = fe ? fe->child_count : 0;

        int vis_count = 0;
        int64_t max_sz = 1;
        for (int i = 0; i < child_cnt; i++) {
            int32_t cidx = fe->children[i];
            if (st->tree->nodes[cidx].is_deleted) continue;
            if (st->search_query[0] && !str_contains_ci(dd_node_name(st->tree, cidx), st->search_query)) continue;
            if (st->filter_category >= 0 && dd_node_dominant_category(st->tree, cidx) != (DDFileCategory)st->filter_category) continue;
            if (vis_count == 0 && st->tree->nodes[cidx].size_on_disk > 0) max_sz = st->tree->nodes[cidx].size_on_disk;
            vis_count++;
        }

        clamp_scroll(&st->scroll_y_main, vis_count * 50.0 + 16.0, rows_clip.h, &st->max_scroll_main);
        dd_canvas_push_clip(cv, rows_clip);

        double ry = rows_clip.y + 4.0 - st->scroll_y_main;
        int drawn = 0;
        for (int i = 0; i < child_cnt; i++) {
            int32_t cidx = fe->children[i];
            const DDFileNode *cn = &st->tree->nodes[cidx];
            if (cn->is_deleted) continue;
            const char *nm = dd_node_name(st->tree, cidx);
            if (st->search_query[0] && !str_contains_ci(nm, st->search_query)) continue;
            DDFileCategory cat = dd_node_dominant_category(st->tree, cidx);
            if (st->filter_category >= 0 && cat != (DDFileCategory)st->filter_category) continue;

            if (ry + 50.0 >= rows_clip.y && ry <= rows_clip.y + rows_clip.h) {
                bool row_hov = (st->hovered_node == cidx) ||
                               (st->mouse_x >= list_card.x && st->mouse_x <= list_card.x + list_card.w - 2.0 &&
                                st->mouse_y >= ry && st->mouse_y < ry + 50.0);
                DDColor cc = th->categories[cat];
                if (row_hov) {
                    dd_canvas_round_rect(cv, (DDRect){list_card.x + 8.0, ry + 2.0, list_card.w - 16.0, 46.0}, 8.0, th->background, dd_color_hex(0,0), 0.0);
                } else if (drawn > 0) {
                    dd_canvas_line(cv, list_card.x + 18.0, ry, list_card.x + list_card.w - 18.0, ry, th->divider, 1.0);
                }

                DDColor badge_bg = {cc.r, cc.g, cc.b, th->is_dark ? 0.16 : 0.11};
                dd_canvas_round_rect(cv, (DDRect){list_card.x + 16.0, ry + 11.0, 28.0, 28.0}, 7.0, badge_bg, dd_color_hex(0,0), 0.0);
                dd_canvas_draw_icon(cv, category_icon(cat, cn->is_directory), list_card.x + 22.5, ry + 17.5, 15.0, cc);

                double nm_w = list_card.w - (list_card.w >= 620.0 ? 348.0 : 238.0);
                if (nm_w < 100.0) nm_w = 100.0;
                dd_canvas_text_clipped(cv, (DDRect){list_card.x + 54.0, ry + 8.0, nm_w, 20.0}, nm, 12.5, true, false, th->text);
                char meta[64], age[48], sz[32];
                dd_format_relative_age(cn->modified_stamp, age, sizeof(age));
                dd_format_bytes(cn->size_on_disk, sz, sizeof(sz));
                if (cn->is_directory && cn->folder_idx >= 0) {
                    snprintf(meta, sizeof(meta), "%d items  \xc2\xb7  %s",
                             (int)(st->tree->folders[cn->folder_idx].file_count + st->tree->folders[cn->folder_idx].folder_count), age);
                } else {
                    snprintf(meta, sizeof(meta), "%s  \xc2\xb7  %s", dd_category_name(cat), age);
                }
                dd_canvas_text_clipped(cv, (DDRect){list_card.x + 54.0, ry + 27.0, nm_w, 16.0}, meta, 11.0, false, false, th->text_tertiary);

                DDRect open_r = {list_card.x + 8.0, ry + 2.0, list_card.w - 150.0, 46.0};
                dd_canvas_register_hit(cv, cn->is_directory ? ACT_OPEN_NODE : ACT_INSPECTOR_QUICKLOOK, cidx, 0, NULL, nm, open_r, true);

                if (list_card.w >= 620.0) {
                    double bar_w = 92.0;
                    double bx_bar = list_card.x + list_card.w - 238.0 - bar_w;
                    double ratio = (double)cn->size_on_disk / (double)max_sz;
                    dd_canvas_round_rect(cv, (DDRect){bx_bar, ry + 22.0, bar_w, 6.0}, 3.0, th->track, dd_color_hex(0,0), 0.0);
                    dd_canvas_round_rect(cv, (DDRect){bx_bar, ry + 22.0, fmax(6.0, bar_w * ratio), 6.0}, 3.0, cc, dd_color_hex(0,0), 0.0);
                }

                dd_canvas_text_Right(cv, list_card.x + list_card.w - 154.0, ry + 29.0, sz, 12.0, true, false, th->text);
                if (cn->is_directory) {
                    dd_canvas_draw_icon(cv, ICON_CHEVRON_RIGHT, list_card.x + list_card.w - 144.0, ry + 19.0, 12.0, th->text_tertiary);
                }

                draw_square_icon_button(cv, th, (DDRect){list_card.x + list_card.w - 126.0, ry + 11.0, 28.0, 28.0},
                                        ICON_REVEAL, false, "Show in Files", ACT_FINDINGS_REVEAL, cidx);

                char full_p[512];
                dd_node_build_path(st->tree, cidx, full_p, sizeof(full_p));
                bool prot = dd_is_protected_path(full_p, nm, NULL);
                if (prot) {
                    dd_canvas_draw_icon(cv, ICON_LOCK, list_card.x + list_card.w - 90.0, ry + 18.0, 13.0, th->text_tertiary);
                    dd_canvas_text(cv, list_card.x + list_card.w - 73.0, ry + 29.0, "Protected", 11.0, false, false, th->text_tertiary);
                } else {
                    bool staged = dd_queue_contains_path(&st->cleanup_queue, full_p);
                    draw_outline_button(cv, th, (DDRect){list_card.x + list_card.w - 94.0, ry + 11.0, 78.0, 28.0},
                                        staged ? "\xe2\x9c\x93 Added" : "Remove", staged, ACT_STAGE_NODE, cidx, 0, NULL);
                }
            }
            ry += 50.0;
            drawn++;
        }

        if (vis_count == 0) {
            const char *empty_msg = (st->filter_category >= 0 || st->search_query[0])
                ? "No files match your filter."
                : "This folder is empty.";
            dd_canvas_text_center(cv, rows_clip, empty_msg, 13.0, false, false, th->text_secondary);
        }
        dd_canvas_pop_clip(cv);
        dd_canvas_pop_clip(cv);
    }

    if (show_map) {
        DDRect map_pane = split_view
            ? (DDRect){content.x + list_w + gap, content.y, content.w - list_w - gap, content.h}
            : content;
        if (!th->is_dark) dd_canvas_shadow(cv, map_pane, 12.0, 10.0, 2.0, 0.05);
        dd_canvas_round_rect(cv, map_pane, 12.0, th->card, th->border, 1.0);
        DDRect map_area = {map_pane.x + 14.0, map_pane.y + 14.0, map_pane.w - 28.0, map_pane.h - 56.0};
        if (st->browse_use_treemap) {
            render_viz_treemap(st, cv, map_area);
        } else {
            render_viz_sunburst(st, cv, map_area);
        }

        DDRect strip = {map_pane.x + 18.0, map_area.y + map_area.h + 8.0, map_pane.w - 36.0, 30.0};
        static const char * const rmodes[2] = {"Ring", "Map"};
        double rtoggle_w = dd_canvas_measure_text(cv, "Ring", 11.5, true, false) +
                           dd_canvas_measure_text(cv, "Map", 11.5, true, false) + 34.0;
        draw_segmented_pills(cv, th, strip.x + strip.w - rtoggle_w, strip.y, 28.0,
                             rmodes, rmodes, 2, st->browse_use_treemap ? 1 : 0, ACT_TOGGLE_RIGHT_VIZ, 11.5, 17.0, false);

        double hint_w = strip.w - rtoggle_w - 12.0;
        if (hint_w > 60.0) {
            if (st->hovered_node >= 0 && st->hovered_node < st->tree->node_count) {
                char hsz[32], hbuf[192];
                dd_format_bytes(st->tree->nodes[st->hovered_node].size_on_disk, hsz, sizeof(hsz));
                snprintf(hbuf, sizeof(hbuf), "%s  \xc2\xb7  %s", dd_node_name(st->tree, st->hovered_node), hsz);
                dd_canvas_text_clipped(cv, (DDRect){strip.x, strip.y + 4.0, hint_w, 20.0}, hbuf, 11.5, true, false, th->text);
            } else {
                const char *hint = st->browse_use_treemap
                    ? "Click to inspect  \xc2\xb7  Double-click folder to open"
                    : "Hover any slice or row  \xc2\xb7  Click folder to open";
                dd_canvas_text_clipped(cv, (DDRect){strip.x, strip.y + 4.0, hint_w, 20.0}, hint, 11.0, false, false, th->text_tertiary);
            }
        }
    }

    dd_canvas_pop_clip(cv);
}

void dd_views_render(DDAppState *st, DDCanvas *cv) {
    if (!st || !cv) return;
    int W = dd_canvas_width(cv);
    int H = dd_canvas_height(cv);
    st->last_win_w = W;
    st->last_win_h = H;
    const DDTheme *th = &st->theme;

    dd_canvas_begin_frame(cv, th->background);

    double bottom_h = (st->cleanup_queue.count > 0) ? 56.0 : 0.0;
    bool use_rail = (W >= 820);
    DDRect body;

    if (use_rail) {
        double rail_w = 224.0;
        render_left_rail(st, cv, (DDRect){0, 0, rail_w, (double)H - bottom_h});
        body = (DDRect){rail_w, 0, (double)W - rail_w, (double)H - bottom_h};
    } else {
        render_top_bar(st, cv, W);
        body = (DDRect){0, 54.0, (double)W, (double)H - 54.0 - bottom_h};
    }

    if (st->last_freed_count > 0 && dd_now_seconds() < st->last_freed_until) {
        DDRect banner = {body.x, body.y, body.w, 40.0};
        dd_canvas_fill_rect(cv, banner, th->panel);
        dd_canvas_fill_rect(cv, (DDRect){banner.x, banner.y, 3.0, banner.h}, th->free_text);
        dd_canvas_fill_rect(cv, (DDRect){banner.x, banner.y + banner.h - 1.0, banner.w, 1.0}, th->divider);
        dd_canvas_draw_icon(cv, ICON_CHECK, banner.x + 18.0, banner.y + 13.0, 14.0, th->free_text);
        char fsz[32], fmsg[160];
        dd_format_bytes(st->last_freed_bytes, fsz, sizeof(fsz));
        snprintf(fmsg, sizeof(fmsg), "Freed %s  \xc2\xb7  %d item%s moved safely to your system Trash",
                 fsz, st->last_freed_count, st->last_freed_count == 1 ? "" : "s");
        dd_canvas_text_clipped(cv, (DDRect){banner.x + 40.0, banner.y + 10.0, banner.w - 130.0, 20.0},
                               fmsg, 12.0, true, false, th->text);
        draw_outline_button(cv, th, (DDRect){banner.x + banner.w - 86.0, banner.y + 8.0, 68.0, 24.0},
                            "Dismiss", false, ACT_DISMISS_FREED_BANNER, 0, 0, NULL);
        body.y += 40.0;
        body.h -= 40.0;
    }

    switch (st->active_tab) {
        case TAB_OVERVIEW:   render_overview_tab(st, cv, body); break;
        case TAB_CLEANUP:    render_cleanup_tab(st, cv, body); break;
        case TAB_BROWSE:     render_browse_tab(st, cv, body); break;
        case TAB_DUPLICATES: render_duplicates_tab(st, cv, body); break;
        case TAB_APPS:
            if (!st->app_store.loaded && !st->app_store.loading) {
                dd_apps_start_load(&st->app_store);
            }
            render_applications_tab(st, cv, body);
            break;
    }

    if (st->cleanup_queue.count > 0) {
        DDRect bar = {0, (double)H - bottom_h, (double)W, bottom_h};
        dd_canvas_fill_rect(cv, bar, th->panel);
        dd_canvas_fill_rect(cv, (DDRect){0, bar.y, (double)W, 1.0}, th->divider);
        char q_sz[32], q_msg[128];
        dd_format_bytes(st->cleanup_queue.total_size, q_sz, sizeof(q_sz));
        snprintf(q_msg, sizeof(q_msg), "%d item%s selected (%s)",
                 st->cleanup_queue.count, st->cleanup_queue.count == 1 ? "" : "s", q_sz);
        dd_canvas_text(cv, 24.0, bar.y + 23.0, q_msg, 13.0, true, false, th->text);
        dd_canvas_text(cv, 24.0, bar.y + 41.0, "Nothing is deleted until you confirm. Items move safely to your system Trash.", 11.0, false, false, th->text_secondary);

        draw_outline_button(cv, th, (DDRect){(double)W - 242.0, bar.y + 11.0, 84.0, 32.0}, "Clear", false, ACT_QUEUE_CLEAR, 0, 0, NULL);
        DDRect tr_btn = {(double)W - 148.0, bar.y + 11.0, 126.0, 34.0};
        dd_canvas_round_rect(cv, tr_btn, 8.0, th->used, dd_color_hex(0, 0), 0.0);
        dd_canvas_text_center(cv, tr_btn, "Move to Trash", 12.0, true, false, dd_color_hex(0xFFFFFF, 1.0));
        dd_canvas_register_hit(cv, ACT_QUEUE_ASK_TRASH, 0, 0, NULL, "Move Selected Items to Trash", tr_btn, true);
    }

    if (st->show_queue_popover) {
        render_queue_popover(st, cv, W);
    }

    render_modals(st, cv, W, H);

    if (st->focused_hit_idx >= 0 && st->focused_hit_idx < dd_canvas_hit_count(cv)) {
        const DDHitRegion *fh = dd_canvas_get_hit(cv, st->focused_hit_idx);
        if (fh && fh->focusable) {
            DDRect fr = {fh->rect.x - 2.0, fh->rect.y - 2.0, fh->rect.w + 4.0, fh->rect.h + 4.0};
            dd_canvas_round_rect(cv, fr, 5.0, dd_color_hex(0,0), th->focus_ring, 2.0);
        }
    }

    dd_canvas_end_frame(cv);
    (void)render_sidebar;
    (void)render_explore_tab;
    (void)render_inspector;
    (void)render_monitor_tab;
    (void)render_snapshots_tab;
}

static void stage_node_by_idx(DDAppState *st, int32_t node_idx, const char *reason, bool toggle) {
    if (!st->tree || node_idx < 0 || node_idx >= st->tree->node_count) return;
    char path[512];
    dd_node_build_path(st->tree, node_idx, path, sizeof(path));
    if (toggle && dd_queue_contains_path(&st->cleanup_queue, path)) {
        dd_queue_unstage_path(&st->cleanup_queue, path);
    } else {
        dd_queue_stage(&st->cleanup_queue, path, dd_node_name(st->tree, node_idx),
                       st->tree->nodes[node_idx].size_on_disk, reason, node_idx);
    }
}

static bool path_is_within(const char *path, const char *parent) {
    size_t len = strlen(parent);
    size_t path_len = strlen(path);
    if (path_len < len) return false;
    if (strncmp(path, parent, len) != 0) return false;
    if (len > 0 && (parent[len - 1] == '/' || parent[len - 1] == '\\')) return true;
    return path[len] == '\0' || path[len] == '/' || path[len] == '\\';
}

static void execute_commit_queue_to_trash(DDAppState *st) {
    if (st->cleanup_queue.count <= 0) return;
    int count = st->cleanup_queue.count;
    char (*paths)[512] = (char (*)[512])calloc((size_t)count, 512);
    if (!paths) return;
    for (int i = 0; i < count; i++) {
        snprintf(paths[i], 512, "%s", st->cleanup_queue.items[i].path);
    }
    DDTrashResult res;
    dd_trash_move_paths(paths, count, &res);

    if (st->tree && res.trashed_path_count > 0) {
        dd_tree_prune_paths(st->tree, paths, res.trashed_path_count, &st->current_folder, &st->selected_node);
        dd_quick_wins_compute_for(st->tree, st->current_folder, &st->quick_wins);
        st->top_sizes_cache.valid = false;
        st->age_report.valid = false;
    }
    dd_duplicates_prune(&st->duplicates, paths, res.trashed_path_count);
    dd_apps_prune(&st->app_store, paths, res.trashed_path_count);
    for (int i = st->cleanup_queue.count - 1; i >= 0; i--) {
        bool removed = false;
        for (int p = 0; p < res.trashed_path_count; p++) {
            if (path_is_within(st->cleanup_queue.items[i].path, paths[p])) {
                removed = true;
                break;
            }
        }
        if (removed) dd_queue_remove_at(&st->cleanup_queue, i);
    }

    st->show_trash_confirm = false;
    if (res.trashed_count > 0) {
        st->last_freed_bytes = res.freed_bytes;
        st->last_freed_count = res.trashed_count;
        st->last_freed_until = dd_now_seconds() + 8.0;
    }
    if (res.failed_count > 0) {
        snprintf(st->trash_error_msg, sizeof(st->trash_error_msg), "Couldn't trash %d item(s)", res.failed_count);
        st->show_trash_error = true;
    } else {
        st->show_queue_popover = false;
    }
    free(paths);
}

bool dd_views_handle_action(DDAppState *st, const DDHitRegion *hit) {
    if (!st || !hit) return false;
    if (hit->action == ACT_NONE) return true;
    st->show_ctx_menu = false;

    switch ((DDActionCode)hit->action) {
        case ACT_SWITCH_TAB:
            st->active_tab = (DDTab)hit->param_int;
            st->scroll_y_main = 0;
            return true;
        case ACT_SWITCH_CLEAN_SUBTAB:
            st->clean_subtab = (DDCleanSubTab)hit->param_int;
            st->scroll_y_main = 0;
            return true;
        case ACT_SWITCH_BROWSE_VIEW:
            st->browse_view = (DDBrowseView)hit->param_int;
            st->scroll_y_main = 0;
            return true;
        case ACT_FILTER_CATEGORY:
            st->filter_category = hit->param_int;
            st->active_tab = TAB_BROWSE;
            st->scroll_y_main = 0;
            return true;
        case ACT_CLEAR_CATEGORY:
            st->filter_category = -1;
            st->scroll_y_main = 0;
            return true;
        case ACT_DISMISS_FREED_BANNER:
            st->last_freed_count = 0;
            return true;
        case ACT_TOGGLE_RIGHT_VIZ:
            st->browse_use_treemap = (hit->param_int != 0);
            return true;
        case ACT_TOGGLE_SIDEBAR_DRAWER:
            st->show_sidebar_drawer = !st->show_sidebar_drawer;
            return true;
        case ACT_SCAN_ROOT: {
            char root[512];
            dd_get_root_dir(root, sizeof(root));
            dd_app_start_scan(st, root);
            st->show_sidebar_drawer = false;
            return true;
        }
        case ACT_SCAN_HOME: {
            char home[512];
            dd_get_home_dir(home, sizeof(home));
            dd_app_start_scan(st, home);
            st->show_sidebar_drawer = false;
            return true;
        }
        case ACT_SCAN_PICK: {
            char picked[512];
            if (dd_pick_folder_dialog(picked, sizeof(picked))) {
                dd_app_start_scan(st, picked);
            }
            st->show_sidebar_drawer = false;
            return true;
        }
        case ACT_SCAN_RECENT:
            if (hit->param_str[0]) dd_app_start_scan(st, hit->param_str);
            st->show_sidebar_drawer = false;
            return true;
        case ACT_RESCAN_CURRENT:
            if (st->tree) {
                char root[512];
                snprintf(root, sizeof(root), "%s", st->tree->root_path);
                dd_app_start_scan(st, root);
            }
            return true;
        case ACT_CANCEL_SCAN:
            dd_scanner_cancel(st->scanner);
            dd_scanner_get_progress(st->scanner, &st->scan_progress);
            return true;
        case ACT_BREADCRUMB:
            set_current_folder(st, hit->param_int);
            return true;
        case ACT_NAV_BACK:
            if (st->tree && st->current_folder > 0) {
                int32_t p = st->tree->nodes[st->current_folder].parent_idx;
                if (p >= 0) set_current_folder(st, p);
            }
            return true;
        case ACT_FOCUS_SEARCH:
            st->search_focused = true;
            return true;
        case ACT_CLEAR_SEARCH:
            st->search_query[0] = '\0';
            st->scroll_y_main = 0;
            return true;
        case ACT_TOGGLE_QUEUE_POPOVER:
            st->show_queue_popover = !st->show_queue_popover;
            return true;
        case ACT_TOGGLE_THEME:
            st->settings.is_dark = !st->settings.is_dark;
            st->settings.has_theme_pref = true;
            dd_theme_init(&st->theme, st->settings.is_dark);
            dd_settings_save(&st->settings);
            return true;
        case ACT_TOGGLE_INSPECTOR:
            st->show_inspector = !st->show_inspector;
            return true;
        case ACT_REVEAL_CURRENT:
            if (st->tree) {
                char p[512];
                dd_node_build_path(st->tree, st->current_folder, p, sizeof(p));
                dd_reveal_in_file_manager(p);
            }
            return true;
        case ACT_COPY_CURRENT_PATH:
            if (st->tree) {
                char p[512];
                dd_node_build_path(st->tree, st->current_folder, p, sizeof(p));
                dd_copy_to_clipboard(p);
                st->copy_confirm_until = dd_now_seconds() + 1.0;
            }
            return true;
        case ACT_FINDINGS_STAGE_SAFE:
            if (st->tree) {
                for (int g = 0; g < st->quick_wins.group_count; g++) {
                    if (!st->quick_wins.groups[g].is_safe_auto) continue;
                    const DDQuickWinGroup *grp = &st->quick_wins.groups[g];
                    for (int k = 0; k < grp->item_count; k++) {
                        stage_node_by_idx(st, grp->items[k], grp->title, false);
                    }
                }
            }
            return true;
        case ACT_FINDINGS_REVEAL:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->tree->node_count) {
                char p[512];
                dd_node_build_path(st->tree, hit->param_int, p, sizeof(p));
                dd_reveal_in_file_manager(p);
            }
            return true;
        case ACT_QUICK_WIN_CLICK:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->quick_wins.group_count) {
                int32_t bidx = st->quick_wins.groups[hit->param_int].biggest_node_idx;
                if (bidx >= 0) {
                    st->active_tab = TAB_BROWSE;
                    if (st->tree->nodes[bidx].is_directory) {
                        set_current_folder(st, bidx);
                    } else if (st->tree->nodes[bidx].parent_idx >= 0) {
                        set_current_folder(st, st->tree->nodes[bidx].parent_idx);
                    }
                    st->selected_node = bidx;
                }
            }
            return true;
        case ACT_QUICK_WIN_STAGE_ALL:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->quick_wins.group_count) {
                const DDQuickWinGroup *g = &st->quick_wins.groups[hit->param_int];
                bool all_staged = (g->item_count > 0);
                for (int i = 0; i < g->item_count; i++) {
                    if (!is_node_staged(st, g->items[i])) {
                        all_staged = false;
                        break;
                    }
                }
                char reason[96];
                snprintf(reason, sizeof(reason), "Quick Win: %s", g->title);
                for (int i = 0; i < g->item_count; i++) {
                    if (all_staged) {
                        char path[512];
                        dd_node_build_path(st->tree, g->items[i], path, sizeof(path));
                        dd_queue_unstage_path(&st->cleanup_queue, path);
                    } else {
                        stage_node_by_idx(st, g->items[i], reason, false);
                    }
                }
            }
            return true;
        case ACT_VIZ_MODE:
            st->viz_mode = (DDVizMode)hit->param_int;
            st->scroll_y_main = 0;
            return true;
        case ACT_COLOR_MODE:
            st->color_mode = (DDColorMode)hit->param_int;
            return true;
        case ACT_DEPTH_DEC:
            if (st->depth_limit > 2) st->depth_limit--;
            return true;
        case ACT_DEPTH_INC:
            if (st->depth_limit < 10) st->depth_limit++;
            return true;
        case ACT_TOGGLE_ABBREV:
            st->abbreviate_labels = !st->abbreviate_labels;
            return true;
        case ACT_DISMISS_DENIED:
            st->denied_banner_dismissed = true;
            return true;
        case ACT_OPEN_PERMS_HELP:
            dd_open_permissions_help();
            return true;
        case ACT_TOP_SCOPE:
            st->top_scope = (DDTopScope)hit->param_int;
            st->scroll_y_main = 0;
            return true;
        case ACT_STAGE_NODE:
            stage_node_by_idx(st, hit->param_int, hit->param_int2 == 1 ? "Big & Untouched" : "Staged from Explore", true);
            return true;
        case ACT_STAGE_TOP_UNTOUCHED:
            for (int i = 0; i < st->age_report.big_untouched_count; i++) {
                stage_node_by_idx(st, st->age_report.big_untouched[i].node_idx, "Big & Untouched", false);
            }
            return true;
        case ACT_TOGGLE_LIST_EXPAND:
            toggle_folder_expanded(st, hit->param_int);
            return true;
        case ACT_LIST_SORT:
            if (st->list_sort_col == hit->param_int) {
                st->list_sort_asc = !st->list_sort_asc;
            } else {
                st->list_sort_col = hit->param_int;
                st->list_sort_asc = (hit->param_int == 1);
            }
            return true;
        case ACT_OPEN_NODE:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->tree->node_count) {
                st->active_tab = TAB_BROWSE;
                if (st->tree->nodes[hit->param_int].is_directory) {
                    set_current_folder(st, hit->param_int);
                } else {
                    st->selected_node = hit->param_int;
                    st->quicklook_node = hit->param_int;
                    st->show_quicklook = true;
                }
            }
            return true;
        case ACT_SELECT_NODE:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->tree->node_count) {
                if (hit->param_int2 == 1 && st->selected_node == hit->param_int && st->tree->nodes[hit->param_int].is_directory) {
                    set_current_folder(st, hit->param_int);
                } else {
                    st->selected_node = hit->param_int;
                    st->show_inspector = true;
                }
            }
            return true;
        case ACT_INSPECTOR_REVEAL:
            if (st->tree) {
                char p[512];
                dd_node_build_path(st->tree, hit->param_int, p, sizeof(p));
                dd_reveal_in_file_manager(p);
            }
            return true;
        case ACT_INSPECTOR_QUICKLOOK:
            st->quicklook_node = hit->param_int;
            st->show_quicklook = true;
            return true;
        case ACT_INSPECTOR_FOCUS:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->tree->node_count) {
                if (hit->param_int == st->current_folder && st->tree->nodes[hit->param_int].parent_idx >= 0) {
                    set_current_folder(st, st->tree->nodes[hit->param_int].parent_idx);
                } else if (st->tree->nodes[hit->param_int].is_directory) {
                    set_current_folder(st, hit->param_int);
                } else if (st->tree->nodes[hit->param_int].parent_idx >= 0) {
                    set_current_folder(st, st->tree->nodes[hit->param_int].parent_idx);
                    st->selected_node = hit->param_int;
                }
            }
            return true;
        case ACT_INSPECTOR_COPY:
            if (st->tree) {
                char p[512];
                dd_node_build_path(st->tree, hit->param_int, p, sizeof(p));
                dd_copy_to_clipboard(p);
                st->inspector_copy_until = dd_now_seconds() + 1.0;
            }
            return true;
        case ACT_INSPECTOR_STAGE:
            stage_node_by_idx(st, hit->param_int, "Staged from Inspector", true);
            return true;
        case ACT_QUEUE_CLEAR:
            dd_queue_clear(&st->cleanup_queue);
            return true;
        case ACT_QUEUE_REMOVE_ITEM:
            dd_queue_remove_at(&st->cleanup_queue, hit->param_int);
            return true;
        case ACT_QUEUE_ASK_TRASH:
            if (st->cleanup_queue.count > 0) st->show_trash_confirm = true;
            return true;
        case ACT_CONFIRM_TRASH_CANCEL:
            st->show_trash_confirm = false;
            return true;
        case ACT_CONFIRM_TRASH_YES:
            execute_commit_queue_to_trash(st);
            return true;
        case ACT_CLOSE_MODAL:
            st->show_quicklook = false;
            st->show_uninstall_modal = false;
            st->show_trash_error = false;
            st->show_trash_confirm = false;
            st->show_shortcuts_help = false;
            return true;
        case ACT_TOGGLE_SHORTCUTS_HELP:
            st->show_shortcuts_help = !st->show_shortcuts_help;
            return true;
        case ACT_DUP_SCAN:
            if (st->tree) dd_duplicates_start(st->tree, st->current_folder, &st->duplicates);
            return true;
        case ACT_DUP_CANCEL:
            dd_duplicates_cancel(&st->duplicates);
            return true;
        case ACT_DUP_KEEP_ONE:
            if (hit->param_int >= 0 && hit->param_int < st->duplicates.group_count) {
                const DDDuplicateGroup *g = &st->duplicates.groups[hit->param_int];
                if (hit->param_int2 >= 0 && hit->param_int2 < g->count) {
                    dd_queue_unstage_path(&st->cleanup_queue, g->paths[hit->param_int2]);
                }
                for (int j = 0; j < g->count; j++) {
                    if (j != hit->param_int2) {
                        dd_queue_stage(&st->cleanup_queue, g->paths[j], NULL, g->file_size, "Duplicate", g->node_indices[j]);
                    }
                }
            }
            return true;
        case ACT_DUP_KEEP_ALL_NEWEST:
            for (int gi = 0; gi < st->duplicates.group_count; gi++) {
                const DDDuplicateGroup *g = &st->duplicates.groups[gi];
                int newest_j = 0;
                double newest_ts = -1.0;
                for (int j = 0; j < g->count; j++) {
                    int32_t nidx = g->node_indices[j];
                    double ts = (st->tree && nidx >= 0 && nidx < st->tree->node_count)
                                ? st->tree->nodes[nidx].modified_stamp : 0.0;
                    if (ts > newest_ts) {
                        newest_ts = ts;
                        newest_j = j;
                    }
                }
                dd_queue_unstage_path(&st->cleanup_queue, g->paths[newest_j]);
                for (int j = 0; j < g->count; j++) {
                    if (j != newest_j) {
                        dd_queue_stage(&st->cleanup_queue, g->paths[j], NULL, g->file_size, "Duplicate", g->node_indices[j]);
                    }
                }
            }
            return true;
        case ACT_APPS_REFRESH:
            dd_apps_start_load(&st->app_store);
            return true;
        case ACT_APP_TOGGLE_EXPAND:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                st->app_store.apps[hit->param_int].expanded = !st->app_store.apps[hit->param_int].expanded;
            }
            return true;
        case ACT_APP_STAGE_LEFTOVER:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                const DDInstalledApp *app = &st->app_store.apps[hit->param_int];
                int l = hit->param_int2;
                if (l >= 0 && l < app->leftover_count) {
                    if (dd_queue_contains_path(&st->cleanup_queue, app->leftovers[l].path)) {
                        dd_queue_unstage_path(&st->cleanup_queue, app->leftovers[l].path);
                    } else {
                        char rl[160];
                        snprintf(rl, sizeof(rl), "%s: %s", app->name, app->leftovers[l].category);
                        dd_queue_stage(&st->cleanup_queue, app->leftovers[l].path, NULL, app->leftovers[l].size, rl, -1);
                    }
                }
            }
            return true;
        case ACT_APP_REVEAL_BUNDLE:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                dd_reveal_in_file_manager(st->app_store.apps[hit->param_int].bundle_path);
            }
            return true;
        case ACT_APP_REVEAL_LEFTOVER:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                const DDInstalledApp *app = &st->app_store.apps[hit->param_int];
                int l = hit->param_int2;
                if (l >= 0 && l < app->leftover_count) {
                    dd_reveal_in_file_manager(app->leftovers[l].path);
                }
            }
            return true;
        case ACT_DUP_REVEAL:
            if (hit->param_int >= 0 && hit->param_int < st->duplicates.group_count) {
                const DDDuplicateGroup *g = &st->duplicates.groups[hit->param_int];
                if (hit->param_int2 >= 0 && hit->param_int2 < g->count) {
                    dd_reveal_in_file_manager(g->paths[hit->param_int2]);
                }
            }
            return true;
        case ACT_DUP_QUICKLOOK:
            if (hit->param_int >= 0 && hit->param_int < st->duplicates.group_count) {
                const DDDuplicateGroup *g = &st->duplicates.groups[hit->param_int];
                if (hit->param_int2 >= 0 && hit->param_int2 < g->count) {
                    int32_t nidx = g->node_indices[hit->param_int2];
                    if (st->tree && nidx >= 0 && nidx < st->tree->node_count) {
                        st->quicklook_node = nidx;
                        st->show_quicklook = true;
                    } else {
                        dd_reveal_in_file_manager(g->paths[hit->param_int2]);
                    }
                }
            }
            return true;
        case ACT_APP_ASK_UNINSTALL:
            st->uninstall_app_idx = hit->param_int;
            st->show_uninstall_modal = true;
            return true;
        case ACT_APP_UNINSTALL_QUEUE:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                const DDInstalledApp *app = &st->app_store.apps[hit->param_int];
                char r1[160];
                snprintf(r1, sizeof(r1), "App bundle: %s", app->name);
                dd_queue_stage(&st->cleanup_queue, app->bundle_path, app->name, app->bundle_size, r1, -1);
                for (int l = 0; l < app->leftover_count; l++) {
                    char rl[160];
                    snprintf(rl, sizeof(rl), "%s: %s", app->name, app->leftovers[l].category);
                    dd_queue_stage(&st->cleanup_queue, app->leftovers[l].path, NULL, app->leftovers[l].size, rl, -1);
                }
                st->show_uninstall_modal = false;
            }
            return true;
        case ACT_APP_UNINSTALL_TRASH:
            if (hit->param_int >= 0 && hit->param_int < st->app_store.count) {
                const DDInstalledApp *app = &st->app_store.apps[hit->param_int];
                char r1[160];
                snprintf(r1, sizeof(r1), "App bundle: %s", app->name);
                dd_queue_stage(&st->cleanup_queue, app->bundle_path, app->name, app->bundle_size, r1, -1);
                for (int l = 0; l < app->leftover_count; l++) {
                    char rl[160];
                    snprintf(rl, sizeof(rl), "%s: %s", app->name, app->leftovers[l].category);
                    dd_queue_stage(&st->cleanup_queue, app->leftovers[l].path, NULL, app->leftovers[l].size, rl, -1);
                }
                st->show_uninstall_modal = false;
                st->show_trash_confirm = true;
            }
            return true;
        case ACT_MON_SORT_TOGGLE:
            st->mon_sort_by_mem = (hit->param_int != 0);
            return true;
        case ACT_MON_TOGGLE_VOLUMES:
            st->mon_show_all_vols = !st->mon_show_all_vols;
            return true;
        case ACT_MON_TOGGLE_PROCS:
            st->mon_show_all_procs = !st->mon_show_all_procs;
            return true;
        case ACT_SNAP_TAKE:
            if (st->tree) dd_snapshots_take(&st->snapshots, st->tree);
            return true;
        case ACT_SNAP_SET_BEFORE:
            st->snapshots.before_idx = (st->snapshots.before_idx == hit->param_int) ? -1 : hit->param_int;
            st->snapshots.diff_valid = false;
            return true;
        case ACT_SNAP_SET_AFTER:
            st->snapshots.after_idx = (st->snapshots.after_idx == hit->param_int) ? -1 : hit->param_int;
            st->snapshots.diff_valid = false;
            return true;
        case ACT_SNAP_DELETE:
            dd_snapshots_delete(&st->snapshots, hit->param_int);
            return true;
        case ACT_CTX_OPEN:
            if (st->tree && hit->param_int >= 0 && hit->param_int < st->tree->node_count) {
                if (st->tree->nodes[hit->param_int].is_directory) {
                    set_current_folder(st, hit->param_int);
                } else {
                    st->quicklook_node = hit->param_int;
                    st->show_quicklook = true;
                }
            }
            return true;
        case ACT_CTX_QUICKLOOK:
            st->quicklook_node = hit->param_int;
            st->show_quicklook = true;
            return true;
        case ACT_CTX_REVEAL:
            if (st->tree && hit->param_int >= 0) {
                char p[512];
                dd_node_build_path(st->tree, hit->param_int, p, sizeof(p));
                dd_reveal_in_file_manager(p);
            }
            return true;
        case ACT_CTX_COPY:
            if (st->tree && hit->param_int >= 0) {
                char p[512];
                dd_node_build_path(st->tree, hit->param_int, p, sizeof(p));
                dd_copy_to_clipboard(p);
            }
            return true;
        case ACT_CTX_STAGE:
            stage_node_by_idx(st, hit->param_int, "Staged from Context Menu", true);
            return true;
        default:
            return false;
    }
}

bool dd_views_handle_click(DDAppState *st, DDCanvas *cv, double mx, double my, int button, bool is_double) {
    if (!st || !cv) return false;
    st->search_focused = false;

    int hit_idx = dd_canvas_hit_test(cv, mx, my);
    if (button == 1 && hit_idx >= 0) {
        const DDHitRegion *h = dd_canvas_get_hit(cv, hit_idx);
        st->focused_hit_idx = -1; /* Focus ring is for keyboard Tab navigation only */
        return dd_views_handle_action(st, h);
    }

    st->show_ctx_menu = false;

    if (st->show_queue_popover) {
        int W = dd_canvas_width(cv);
        if (mx < W - 476.0 || my > 582.0 || my < 62.0) {
            st->show_queue_popover = false;
            return true;
        }
        return false;
    }

    if (st->active_tab == TAB_BROWSE && st->tree) {
        int vhit = dd_canvas_viz_hit_test(cv, mx, my);
        if (vhit >= 0) {
            const DDVizHitItem *vi = dd_canvas_get_viz_hit(cv, vhit);
            int32_t nidx = vi->cell_node_idx;
            if (nidx < 0 || nidx >= st->tree->node_count) return false;
            if (button == 3) {
                st->selected_node = nidx;
                st->ctx_node_idx = nidx;
                st->ctx_x = mx;
                st->ctx_y = my;
                st->show_ctx_menu = true;
                return true;
            }
            bool was_selected = (st->selected_node == nidx);
            st->selected_node = nidx;
            bool single_click_drills = (!st->browse_use_treemap || st->viz_mode == VIZ_FOLDERS || st->viz_mode == VIZ_SUNBURST || st->viz_mode == VIZ_FLAME);
            if (is_double || (single_click_drills && st->tree->nodes[nidx].is_directory) ||
                (was_selected && st->tree->nodes[nidx].is_directory && nidx != st->current_folder)) {
                if (st->tree->nodes[nidx].is_directory) {
                    set_current_folder(st, nidx);
                } else {
                    st->quicklook_node = nidx;
                    st->show_quicklook = true;
                }
            }
            return true;
        }
    }

    return false;
}

bool dd_views_handle_motion(DDAppState *st, DDCanvas *cv, double mx, double my) {
    if (!st || !cv) return false;
    st->mouse_x = mx;
    st->mouse_y = my;
    int32_t prev_hov = st->hovered_node;
    st->hovered_node = -1;
    if (st->active_tab == TAB_OVERVIEW && !st->show_queue_popover) {
        int hidx = dd_canvas_hit_test(cv, mx, my);
        if (hidx >= 0) {
            const DDHitRegion *hr = dd_canvas_get_hit(cv, hidx);
            if (hr && (hr->action == ACT_SCAN_HOME || hr->action == ACT_SCAN_RECENT)) {
                st->hovered_node = 100000 + hidx;
            }
        }
    } else if (st->active_tab == TAB_BROWSE && st->tree && !st->show_queue_popover) {
        int vhit = dd_canvas_viz_hit_test(cv, mx, my);
        if (vhit >= 0) {
            st->hovered_node = dd_canvas_get_viz_hit(cv, vhit)->cell_node_idx;
        } else {
            int hidx = dd_canvas_hit_test(cv, mx, my);
            if (hidx >= 0) {
                const DDHitRegion *hr = dd_canvas_get_hit(cv, hidx);
                if (hr && (hr->action == ACT_OPEN_NODE || hr->action == ACT_INSPECTOR_QUICKLOOK)) {
                    st->hovered_node = hr->param_int;
                }
            }
        }
    }
    return prev_hov != st->hovered_node;
}

bool dd_views_handle_scroll(DDAppState *st, double mx, double my, int delta_y) {
    if (!st) return false;
    int W = st->last_win_w > 0 ? st->last_win_w : 1280;

    if (st->show_queue_popover && mx >= W - 476.0 && my >= 62.0 && my <= 582.0) {
        st->scroll_y_popover += delta_y * 28.0;
        if (st->scroll_y_popover < 0) st->scroll_y_popover = 0;
        if (st->scroll_y_popover > st->max_scroll_popover) st->scroll_y_popover = st->max_scroll_popover;
        return true;
    }

    st->scroll_y_main += delta_y * 36.0;
    if (st->scroll_y_main < 0) st->scroll_y_main = 0;
    if (st->scroll_y_main > st->max_scroll_main) st->scroll_y_main = st->max_scroll_main;
    return true;
}

bool dd_views_handle_key(DDAppState *st, DDCanvas *cv, int key_code, uint32_t ch, bool ctrl) {
    if (!st || !cv) return false;

    if (ctrl && (ch == 'k' || ch == 'K' || ch == 'f' || ch == 'F' || key_code == 11)) {
        st->search_focused = true;
        return true;
    }

    if (key_code == 27) {
        if (st->show_ctx_menu || st->show_quicklook || st->show_uninstall_modal ||
            st->show_trash_confirm || st->show_trash_error || st->show_queue_popover ||
            st->show_sidebar_drawer || st->show_shortcuts_help) {
            st->show_ctx_menu = false;
            st->show_quicklook = false;
            st->show_uninstall_modal = false;
            st->show_trash_confirm = false;
            st->show_trash_error = false;
            st->show_queue_popover = false;
            st->show_sidebar_drawer = false;
            st->show_shortcuts_help = false;
            return true;
        }
        if (st->search_focused || st->search_query[0]) {
            st->search_query[0] = '\0';
            st->search_focused = false;
            st->scroll_y_main = 0;
            return true;
        }
        return false;
    }

    if (st->search_focused) {
        if (key_code == 8) {
            size_t l = strlen(st->search_query);
            if (l > 0) {
                st->search_query[l - 1] = '\0';
                st->scroll_y_main = 0;
            }
            return true;
        }
        if (ch >= 32 && ch < 127) {
            size_t l = strlen(st->search_query);
            if (l + 1 < sizeof(st->search_query)) {
                st->search_query[l] = (char)ch;
                st->search_query[l + 1] = '\0';
                st->scroll_y_main = 0;
            }
            return true;
        }
    }

    if (ctrl) {
        if (ch >= '1' && ch <= '5') {
            st->active_tab = (DDTab)(ch - '1');
            st->scroll_y_main = 0;
            return true;
        }
        if (ch == 'r' || ch == 'R') {
            if (st->tree) {
                char root[512];
                snprintf(root, sizeof(root), "%s", st->tree->root_path);
                dd_app_start_scan(st, root);
                return true;
            }
        }
        if (ch == 'o' || ch == 'O') {
            char picked[512];
            if (dd_pick_folder_dialog(picked, sizeof(picked))) {
                dd_app_start_scan(st, picked);
                return true;
            }
        }
        if (ch == 'd' || ch == 'D') {
            st->settings.is_dark = !st->settings.is_dark;
            st->settings.has_theme_pref = true;
            dd_theme_init(&st->theme, st->settings.is_dark);
            dd_settings_save(&st->settings);
            return true;
        }
        if (ch == 'i' || ch == 'I') {
            st->show_inspector = !st->show_inspector;
            return true;
        }
    }

    if (ch == '?') {
        st->show_shortcuts_help = !st->show_shortcuts_help;
        return true;
    }

    bool navigation_blocked = st->show_trash_confirm || st->show_shortcuts_help ||
                              st->show_uninstall_modal || st->show_trash_error ||
                              st->show_quicklook;

    if (!navigation_blocked && (key_code == 8 || key_code == 37)) {
        if (st->tree && st->current_folder > 0) {
            int32_t p = st->tree->nodes[st->current_folder].parent_idx;
            if (p >= 0) {
                set_current_folder(st, p);
                return true;
            }
        }
    }

    if (!navigation_blocked && key_code == 39) {
        if (st->tree && st->selected_node >= 0 && st->selected_node < st->tree->node_count) {
            if (st->tree->nodes[st->selected_node].is_directory) {
                set_current_folder(st, st->selected_node);
                return true;
            }
        }
    }

    if (!navigation_blocked && st->tree && st->active_tab == TAB_BROWSE &&
        (key_code == 38 || key_code == 40)) {
        int32_t fidx = st->tree->nodes[st->current_folder].folder_idx;
        if (fidx >= 0) {
            const DDFolderExtra *fe = &st->tree->folders[fidx];
            if (fe->child_count > 0) {
                int cur_k = -1;
                for (int32_t i = 0; i < fe->child_count; i++) {
                    if (fe->children[i] == st->selected_node) {
                        cur_k = (int)i;
                        break;
                    }
                }
                if (key_code == 40) {
                    int next_k = (cur_k + 1 < fe->child_count) ? cur_k + 1 : 0;
                    st->selected_node = fe->children[next_k];
                } else {
                    int prev_k = (cur_k > 0) ? cur_k - 1 : fe->child_count - 1;
                    st->selected_node = fe->children[prev_k];
                }
                return true;
            }
        }
    }

    if (st->active_tab == TAB_BROWSE) {
        if (ch >= '1' && ch <= '9') {
            st->viz_mode = (DDVizMode)(ch - '1');
            st->scroll_y_main = 0;
            return true;
        }
        if (ch == '+' || ch == '=') {
            if (st->depth_limit < 10) {
                st->depth_limit++;
                return true;
            }
        }
        if (ch == '-' || ch == '_') {
            if (st->depth_limit > 2) {
                st->depth_limit--;
                return true;
            }
        }
        if (ch == 'a' || ch == 'A') {
            st->abbreviate_labels = !st->abbreviate_labels;
            return true;
        }
    }

    if (ch == ' ') {
        if (st->focused_hit_idx >= 0 && st->focused_hit_idx < dd_canvas_hit_count(cv)) {
            const DDHitRegion *h = dd_canvas_get_hit(cv, st->focused_hit_idx);
            return dd_views_handle_action(st, h);
        }
        if (st->tree && st->selected_node >= 0 && st->selected_node < st->tree->node_count) {
            st->quicklook_node = st->selected_node;
            st->show_quicklook = !st->show_quicklook;
            return true;
        }
    }

    if (key_code == 9) {
        int n = dd_canvas_hit_count(cv);
        if (n > 0) {
            st->focused_hit_idx = (st->focused_hit_idx + 1) % n;
            return true;
        }
    }
    if (key_code == -9) {
        int n = dd_canvas_hit_count(cv);
        if (n > 0) {
            if (st->focused_hit_idx <= 0) st->focused_hit_idx = n - 1;
            else st->focused_hit_idx = (st->focused_hit_idx - 1) % n;
            return true;
        }
    }

    if (key_code == 13) {
        if (st->focused_hit_idx >= 0 && st->focused_hit_idx < dd_canvas_hit_count(cv)) {
            const DDHitRegion *h = dd_canvas_get_hit(cv, st->focused_hit_idx);
            return dd_views_handle_action(st, h);
        }
        if (st->tree && st->selected_node >= 0 && st->selected_node < st->tree->node_count) {
            if (st->tree->nodes[st->selected_node].is_directory) {
                set_current_folder(st, st->selected_node);
                return true;
            }
        }
    }
    return false;
}

