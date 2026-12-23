#define _GNU_SOURCE
#include "TuiView.h"
#include "../Models/Models.h"
#include "../Scanning/DiskScanner.h"
#include "../Utils/Utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <signal.h>
#endif

// ANSI 24-bit Obsidian & Sapphire palette
#define C_RESET   "\x1b[0m"
#define C_BOLD    "\x1b[1m"
#define C_DIM     "\x1b[2m"
#define C_SAPPH   "\x1b[38;2;59;130;246m"
#define C_SKY     "\x1b[38;2;96;165;250m"
#define C_GREEN   "\x1b[38;2;16;185;129m"
#define C_AMBER   "\x1b[38;2;245;158;11m"
#define C_ROSE    "\x1b[38;2;244;63;94m"
#define C_MUTED   "\x1b[38;2;148;163;184m"
#define C_WHITE   "\x1b[38;2;241;245;249m"
#define C_BG_SEL  "\x1b[48;2;30;41;59m"
#define C_BG_TAB  "\x1b[48;2;37;99;235m"

typedef enum {
    TUI_OVERVIEW = 0,
    TUI_FINDINGS = 1,
    TUI_BROWSE   = 2,
    TUI_TRASH    = 3
} TuiTab;

typedef struct {
    int group_idx;
    int32_t node_idx;
} FindingRow;

typedef struct {
    DDFileTree *tree;
    DDQuickWins qw;
    DDCleanupQueue queue;
    DDVolumeInfo vol;
    char root_dir[1024];
    const char *cli_exclude;

    TuiTab tab;
    int32_t browse_folder;
    int sel_finding;
    int sel_browse;
    int sel_trash;

    FindingRow findings[512];
    int finding_count;

    bool show_help;
    bool confirm_delete;
    char status_msg[192];
} TuiState;

#ifndef _WIN32
static struct termios g_orig_termios;
static bool g_raw_active = false;

static void tui_disable_raw(void) {
    if (g_raw_active) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_orig_termios);
        g_raw_active = false;
    }
    printf("\x1b[?25h\x1b[?1049l" C_RESET);
    fflush(stdout);
}

static void tui_sig_handler(int sig) {
    (void)sig;
    tui_disable_raw();
    _exit(0);
}

static bool tui_enable_raw(void) {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return false;
    if (tcgetattr(STDIN_FILENO, &g_orig_termios) != 0) return false;
    struct termios raw = g_orig_termios;
    raw.c_lflag &= (tcflag_t)~(ECHO | ICANON | IEXTEN);
    raw.c_iflag &= (tcflag_t)~(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) return false;
    g_raw_active = true;
    signal(SIGINT, tui_sig_handler);
    signal(SIGTERM, tui_sig_handler);
    printf("\x1b[?1049h\x1b[?25l");
    fflush(stdout);
    return true;
}

static void tui_get_size(int *rows, int *cols) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        *rows = ws.ws_row;
        *cols = ws.ws_col;
    } else {
        *rows = 28;
        *cols = 100;
    }
}

static int tui_read_key(void) {
    unsigned char c = 0;
    if (read(STDIN_FILENO, &c, 1) != 1) return -1;
    if (c == 0x1b) {
        unsigned char seq[2] = {0, 0};
        struct timeval tv = {0, 20000};
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        if (select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv) <= 0) return 27;
        if (read(STDIN_FILENO, &seq[0], 1) != 1) return 27;
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return 27;
        if (seq[0] == '[') {
            if (seq[1] == 'A') return 1000; // Up
            if (seq[1] == 'B') return 1001; // Down
            if (seq[1] == 'C') return 1002; // Right
            if (seq[1] == 'D') return 1003; // Left
        }
        return 27;
    }
    return (int)c;
}
#else
static bool tui_enable_raw(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) {
        SetConsoleMode(hOut, mode | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */);
    }
    printf("\x1b[?1049h\x1b[?25l");
    fflush(stdout);
    return true;
}

static void tui_disable_raw(void) {
    printf("\x1b[?25h\x1b[?1049l" C_RESET);
    fflush(stdout);
}

static void tui_get_size(int *rows, int *cols) {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
        *cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        *rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    } else {
        *rows = 28;
        *cols = 100;
    }
}

static int tui_read_key(void) {
    int c = _getch();
    if (c == 0 || c == 224) {
        int c2 = _getch();
        if (c2 == 72) return 1000;
        if (c2 == 80) return 1001;
        if (c2 == 77) return 1002;
        if (c2 == 75) return 1003;
    }
    return c;
}
#endif

static void rebuild_findings_list(TuiState *ts) {
    ts->finding_count = 0;
    if (!ts->tree) return;
    dd_quick_wins_compute_for(ts->tree, 0, &ts->qw);
    for (int g = 0; g < ts->qw.group_count; g++) {
        const DDQuickWinGroup *grp = &ts->qw.groups[g];
        int lim = grp->item_count < 64 ? grp->item_count : 64;
        for (int k = 0; k < lim && ts->finding_count < 512; k++) {
            ts->findings[ts->finding_count].group_idx = g;
            ts->findings[ts->finding_count].node_idx = grp->items[k];
            ts->finding_count++;
        }
    }
    if (ts->sel_finding >= ts->finding_count) ts->sel_finding = ts->finding_count > 0 ? ts->finding_count - 1 : 0;
}

static bool tui_scan(TuiState *ts) {
    DDDiskScanner *sc = dd_scanner_create();
    if (!sc) return false;
    if (ts->cli_exclude && *ts->cli_exclude) {
        dd_scanner_add_exclude(sc, ts->cli_exclude);
    }
    const char *env_exclude = getenv("DISKDIVE_EXCLUDE");
    if (env_exclude && *env_exclude) {
        dd_scanner_add_exclude(sc, env_exclude);
    }
    dd_scanner_start(sc, ts->root_dir);
    DDScanProgress pr;
    do {
        dd_scanner_get_progress(sc, &pr);
#ifdef _WIN32
        Sleep(15);
#else
        usleep(15000);
#endif
    } while (pr.is_running);

    DDFileTree *new_tree = dd_scanner_take_result(sc);
    dd_scanner_destroy(sc);
    if (!new_tree) return false;

    if (ts->tree) dd_tree_free(ts->tree);
    ts->tree = new_tree;
    ts->browse_folder = 0;
    ts->sel_browse = 0;
    dd_get_primary_volume(ts->tree->root_path, &ts->vol);
    rebuild_findings_list(ts);
    snprintf(ts->status_msg, sizeof(ts->status_msg), "Scanned %d items in %.2fs", (int)ts->tree->node_count, ts->tree->scan_duration);
    return true;
}

static void draw_bar(double ratio, int width, const char *col) {
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;
    int filled = (int)(ratio * width + 0.5);
    printf("%s", col);
    for (int i = 0; i < filled; i++) printf("\xe2\x96\x88");
    printf(C_DIM C_MUTED);
    for (int i = filled; i < width; i++) printf("\xe2\x96\x91");
    printf(C_RESET);
}

static void toggle_stage_node(TuiState *ts, int32_t nidx, const char *reason) {
    if (!ts->tree || nidx <= 0 || nidx >= ts->tree->node_count) return;
    char full_p[512];
    dd_node_build_path(ts->tree, nidx, full_p, sizeof(full_p));
    const char *nm = dd_node_name(ts->tree, nidx);
    const char *prot = NULL;
    if (dd_is_protected_path(full_p, nm, &prot)) {
        snprintf(ts->status_msg, sizeof(ts->status_msg), "Blocked by Safety Guard: %s (%s)", nm, prot ? prot : "protected");
        return;
    }
    if (dd_queue_contains_path(&ts->queue, full_p)) {
        dd_queue_unstage_path(&ts->queue, full_p);
        snprintf(ts->status_msg, sizeof(ts->status_msg), "Unstaged %s", nm);
    } else {
        dd_queue_stage(&ts->queue, full_p, nm, ts->tree->nodes[nidx].size_on_disk, reason, nidx);
        snprintf(ts->status_msg, sizeof(ts->status_msg), "Staged %s for Trash", nm);
    }
}

static void tui_render(TuiState *ts) {
    int rows = 28, cols = 100;
    tui_get_size(&rows, &cols);
    if (cols < 60) cols = 60;
    if (rows < 16) rows = 16;

    printf("\x1b[H\x1b[2J");

    // Header
    char v_used[32], v_tot[32], q_sz[32];
    dd_format_bytes(ts->vol.used_bytes, v_used, sizeof(v_used));
    dd_format_bytes(ts->vol.total_bytes, v_tot, sizeof(v_tot));
    dd_format_bytes(ts->queue.total_size, q_sz, sizeof(q_sz));
    double vratio = ts->vol.total_bytes > 0 ? ((double)ts->vol.used_bytes / (double)ts->vol.total_bytes) : 0.0;

    printf(C_BOLD C_SAPPH " DiskDive TUI" C_RESET C_MUTED "  |  " C_WHITE "%s " C_RESET, ts->vol.name[0] ? ts->vol.name : "Volume");
    draw_bar(vratio, 16, vratio > 0.88 ? C_ROSE : C_SAPPH);
    printf(C_MUTED " %s / %s (%.0f%%)  |  Trash: " C_RESET, v_used, v_tot, vratio * 100.0);
    if (ts->queue.count > 0) {
        printf(C_BOLD C_ROSE "%d items (%s)" C_RESET "\n", ts->queue.count, q_sz);
    } else {
        printf(C_MUTED "0 items" C_RESET "\n");
    }

    // Tabs bar
    static const char * const tab_names[4] = {"1 Overview", "2 Findings", "3 Browse", "4 Trash"};
    printf(" ");
    for (int t = 0; t < 4; t++) {
        if ((int)ts->tab == t) {
            printf(C_BG_TAB C_BOLD C_WHITE " %s " C_RESET " ", tab_names[t]);
        } else {
            printf(C_MUTED " %s " C_RESET " ", tab_names[t]);
        }
    }
    printf(C_GREEN "  [Safety Guard: .env, SSH, .git, DBs protected]" C_RESET "\n");
    for (int i = 0; i < cols; i++) printf(C_DIM C_MUTED "\xe2\x94\x80");
    printf(C_RESET "\n");

    int body_rows = rows - 6;
    if (body_rows < 6) body_rows = 6;

    if (ts->show_help) {
        printf("\n  " C_BOLD C_WHITE "Keyboard Shortcuts" C_RESET "\n\n");
        printf("    " C_SKY "1 - 4" C_RESET "          Switch tabs (Overview, Findings, Browse, Trash)\n");
        printf("    " C_SKY "j / k / Arrows" C_RESET " Move selection up / down\n");
        printf("    " C_SKY "Enter / Bksp" C_RESET "   Open folder / navigate to parent folder\n");
        printf("    " C_SKY "Space" C_RESET "          Stage or unstage selected item for Trash\n");
        printf("    " C_SKY "s" C_RESET "              Stage all safe findings (Build, Caches, Toolchains)\n");
        printf("    " C_SKY "d" C_RESET "              Move staged Trash items to OS Trash (asks confirmation)\n");
        printf("    " C_SKY "c" C_RESET "              Clear Trash queue\n");
        printf("    " C_SKY "r" C_RESET "              Rescan current root path\n");
        printf("    " C_SKY "? / q" C_RESET "          Toggle help / Quit\n");
    } else if (ts->tab == TUI_OVERVIEW && ts->tree) {
        char root_sz[32], qw_sz[32], safe_sz[32];
        dd_format_bytes(ts->tree->nodes[0].size_on_disk, root_sz, sizeof(root_sz));
        dd_format_bytes(ts->qw.grand_total, qw_sz, sizeof(qw_sz));
        dd_format_bytes(ts->qw.safe_total, safe_sz, sizeof(safe_sz));

        printf("\n  " C_BOLD C_WHITE "Scanned Root:" C_RESET " %s\n", ts->tree->root_path);
        printf("  " C_BOLD C_SKY "%s" C_RESET C_MUTED " across %d files and %d folders (%.2fs)\n",
               root_sz, (int)(ts->tree->node_count - ts->tree->folder_count), (int)ts->tree->folder_count, ts->tree->scan_duration);
        printf("  " C_BOLD C_GREEN "Reclaimable Clutter:" C_RESET " %s total (%s safe to auto-stage) across %d categories\n\n",
               qw_sz, safe_sz, ts->qw.group_count);

        printf("  " C_BOLD C_WHITE "Storage by Category" C_RESET "\n");
        const DDFolderExtra *fe = &ts->tree->folders[ts->tree->nodes[0].folder_idx];
        int64_t total = ts->tree->nodes[0].size_on_disk > 0 ? ts->tree->nodes[0].size_on_disk : 1;
        for (int c = 0; c < CAT_COUNT; c++) {
            if (fe->type_sizes[c] <= 0) continue;
            char csz[32];
            dd_format_bytes(fe->type_sizes[c], csz, sizeof(csz));
            double r = (double)fe->type_sizes[c] / (double)total;
            printf("    %-12s ", dd_category_name((DDFileCategory)c));
            draw_bar(r, 26, C_SAPPH);
            printf("  %9s  " C_MUTED "(%4.1f%%)" C_RESET "\n", csz, r * 100.0);
        }

        if (ts->qw.group_count > 0) {
            printf("\n  " C_BOLD C_WHITE "Top Cleanup Opportunities" C_RESET C_MUTED " (press 2 for Findings, s to stage all safe)" C_RESET "\n");
            int show = ts->qw.group_count < 6 ? ts->qw.group_count : 6;
            for (int g = 0; g < show; g++) {
                const DDQuickWinGroup *grp = &ts->qw.groups[g];
                char gsz[32];
                dd_format_bytes(grp->total_size, gsz, sizeof(gsz));
                printf("    %s%-16s" C_RESET " %-22s %10s  " C_MUTED "(%d items)" C_RESET "\n",
                       grp->is_safe_auto ? C_GREEN : C_AMBER, grp->safety_label, grp->title, gsz, grp->item_count);
            }
        }
    } else if (ts->tab == TUI_FINDINGS && ts->tree) {
        if (ts->finding_count == 0) {
            printf("\n  " C_GREEN C_BOLD "No clutter findings detected!" C_RESET "\n");
        } else {
            int list_rows = body_rows - 4;
            if (list_rows < 4) list_rows = 4;
            int start = 0;
            if (ts->sel_finding >= list_rows) start = ts->sel_finding - list_rows + 1;

            for (int i = start; i < ts->finding_count && i < start + list_rows; i++) {
                const DDQuickWinGroup *grp = &ts->qw.groups[ts->findings[i].group_idx];
                int32_t nidx = ts->findings[i].node_idx;
                const DDFileNode *n = &ts->tree->nodes[nidx];
                char full_p[512], trunc_p[120], sz[32], age[32];
                dd_node_build_path(ts->tree, nidx, full_p, sizeof(full_p));
                dd_truncate_middle(full_p, (size_t)(cols > 62 ? cols - 58 : 24), trunc_p, sizeof(trunc_p));
                dd_format_bytes(n->size_on_disk, sz, sizeof(sz));
                dd_format_relative_age(n->modified_stamp, age, sizeof(age));
                bool staged = dd_queue_contains_path(&ts->queue, full_p);
                bool sel = (i == ts->sel_finding);

                printf("%s %s %s%-8s" C_RESET "%s %-18s %9s  %-10s  %s" C_RESET "\n",
                       sel ? C_BG_SEL C_WHITE : "",
                       staged ? C_ROSE "[x]" C_RESET : C_MUTED "[ ]" C_RESET,
                       grp->is_safe_auto ? C_GREEN : C_AMBER,
                       grp->is_safe_auto ? "SAFE" : "REVIEW",
                       sel ? C_BG_SEL C_WHITE : C_MUTED,
                       grp->title,
                       sz, age, trunc_p);
            }

            // Plain-English Explanation Panel
            const FindingRow *fr = &ts->findings[ts->sel_finding];
            const DDQuickWinGroup *sgrp = &ts->qw.groups[fr->group_idx];
            char sel_path[512];
            dd_node_build_path(ts->tree, fr->node_idx, sel_path, sizeof(sel_path));
            printf("\n");
            for (int i = 0; i < cols; i++) printf(C_DIM C_MUTED "\xe2\x94\x80");
            printf(C_RESET "\n  " C_BOLD C_SKY "%s" C_RESET C_MUTED " (%s): " C_WHITE "%s" C_RESET "\n",
                   sgrp->title, sgrp->safety_label, sgrp->explanation);
            printf("  " C_MUTED "Path: %s" C_RESET "\n", sel_path);
        }
    } else if (ts->tab == TUI_BROWSE && ts->tree) {
        const DDFileNode *cur = &ts->tree->nodes[ts->browse_folder];
        char cur_path[512], cur_sz[32];
        dd_node_build_path(ts->tree, ts->browse_folder, cur_path, sizeof(cur_path));
        dd_format_bytes(cur->size_on_disk, cur_sz, sizeof(cur_sz));
        printf("  " C_BOLD C_SKY "%s" C_RESET C_MUTED "  (%s)\n", cur_path, cur_sz);

        const DDFolderExtra *fe = (cur->folder_idx >= 0) ? &ts->tree->folders[cur->folder_idx] : NULL;
        int child_count = fe ? fe->child_count : 0;
        if (ts->sel_browse >= child_count) ts->sel_browse = child_count > 0 ? child_count - 1 : 0;

        int list_rows = body_rows - 2;
        if (list_rows < 4) list_rows = 4;
        int start = 0;
        if (ts->sel_browse >= list_rows) start = ts->sel_browse - list_rows + 1;

        int64_t psize = cur->size_on_disk > 0 ? cur->size_on_disk : 1;
        for (int i = start; i < child_count && i < start + list_rows; i++) {
            int32_t cidx = fe->children[i];
            const DDFileNode *cn = &ts->tree->nodes[cidx];
            if (cn->is_deleted) continue;
            const char *nm = dd_node_name(ts->tree, cidx);
            char full_p[512], sz[32];
            dd_node_build_path(ts->tree, cidx, full_p, sizeof(full_p));
            dd_format_bytes(cn->size_on_disk, sz, sizeof(sz));
            bool prot = dd_is_protected_path(full_p, nm, NULL);
            bool staged = !prot && dd_queue_contains_path(&ts->queue, full_p);
            bool sel = (i == ts->sel_browse);
            double ratio = (double)cn->size_on_disk / (double)psize;

            printf("%s %s ", sel ? C_BG_SEL C_WHITE : "",
                   prot ? C_GREEN "[P]" C_RESET : (staged ? C_ROSE "[x]" C_RESET : C_MUTED "[ ]" C_RESET));
            printf("%s%9s ", sel ? C_BG_SEL C_BOLD C_WHITE : C_WHITE, sz);
            draw_bar(ratio, 12, cn->is_directory ? C_SAPPH : C_SKY);
            printf("%s %s%s%s" C_RESET "\n",
                   sel ? C_BG_SEL C_WHITE : C_WHITE,
                   cn->is_directory ? "\xf0\x9f\x93\x81 " : "   ",
                   nm,
                   prot ? "  [PROTECTED]" : "");
        }
    } else if (ts->tab == TUI_TRASH) {
        if (ts->queue.count == 0) {
            printf("\n  " C_MUTED "Trash queue is empty. Press 2 (Findings) or 3 (Browse) and hit Space to stage items." C_RESET "\n");
        } else {
            printf("  " C_BOLD C_WHITE "Staged for OS Trash (%d items, %s)" C_RESET C_MUTED " - press 'd' to commit, 'c' to clear\n\n",
                   ts->queue.count, q_sz);
            int list_rows = body_rows - 3;
            int start = 0;
            if (ts->sel_trash >= ts->queue.count) ts->sel_trash = ts->queue.count - 1;
            if (ts->sel_trash >= list_rows) start = ts->sel_trash - list_rows + 1;
            for (int i = start; i < ts->queue.count && i < start + list_rows; i++) {
                const DDCleanupItem *it = &ts->queue.items[i];
                char sz[32], tp[120];
                dd_format_bytes(it->size, sz, sizeof(sz));
                dd_truncate_middle(it->path, (size_t)(cols > 44 ? cols - 40 : 24), tp, sizeof(tp));
                bool sel = (i == ts->sel_trash);
                printf("%s  %9s  %-18s  %s" C_RESET "\n", sel ? C_BG_SEL C_WHITE : C_WHITE, sz, it->reason, tp);
            }
        }
    }

    // Footer
    printf("\x1b[%d;1H", rows - 1);
    for (int i = 0; i < cols; i++) printf(C_DIM C_MUTED "\xe2\x94\x80");
    printf(C_RESET "\n");
    if (ts->confirm_delete) {
        printf(C_BOLD C_ROSE " Confirm moving %d staged item(s) (%s) to OS Trash? [y/N]: " C_RESET, ts->queue.count, q_sz);
    } else {
        printf(C_MUTED " [1-4] Tabs  [j/k] Move  [Enter/Bksp] Open/Up  [Space] Stage  [s] Stage Safe  [d] Trash  [?] Help  [q] Quit" C_RESET);
        if (ts->status_msg[0]) {
            printf("  " C_SKY "| %s" C_RESET, ts->status_msg);
        }
    }
    fflush(stdout);
}

int dd_run_tui(const char *target_dir, const char *cli_exclude) {
    TuiState ts;
    memset(&ts, 0, sizeof(ts));
    dd_queue_init(&ts.queue);
    ts.cli_exclude = cli_exclude;
    if (target_dir && *target_dir) {
        snprintf(ts.root_dir, sizeof(ts.root_dir), "%s", target_dir);
    } else {
        dd_get_home_dir(ts.root_dir, sizeof(ts.root_dir));
    }

    if (!tui_enable_raw()) {
        fprintf(stderr, "DiskDive TUI requires an interactive terminal (TTY).\n");
        return 1;
    }

    printf("\x1b[H\x1b[2J\n  " C_BOLD C_SAPPH "DiskDive TUI" C_RESET "  Scanning %s ...\n", ts.root_dir);
    fflush(stdout);

    if (!tui_scan(&ts)) {
        tui_disable_raw();
        fprintf(stderr, "Failed to scan %s\n", ts.root_dir);
        return 1;
    }

    bool running = true;
    while (running) {
        tui_render(&ts);
        int key = tui_read_key();
        if (key < 0) break;

        if (ts.confirm_delete) {
            if (key == 'y' || key == 'Y') {
                int cnt = ts.queue.count;
                char (*paths)[512] = (char (*)[512])calloc((size_t)cnt, 512);
                if (paths) {
                    for (int i = 0; i < cnt; i++) snprintf(paths[i], 512, "%s", ts.queue.items[i].path);
                    DDTrashResult res;
                    dd_trash_move_paths(paths, cnt, &res);
                    if (ts.tree && res.trashed_path_count > 0) {
                        int32_t dummy_sel = 0;
                        dd_tree_prune_paths(ts.tree, paths, res.trashed_path_count, &ts.browse_folder, &dummy_sel);
                        rebuild_findings_list(&ts);
                    }
                    for (int i = 0; i < res.trashed_path_count; i++) {
                        dd_queue_unstage_path(&ts.queue, paths[i]);
                    }
                    char fsz[32];
                    dd_format_bytes(res.freed_bytes, fsz, sizeof(fsz));
                    if (res.failed_count > 0) {
                        snprintf(ts.status_msg, sizeof(ts.status_msg), "Moved %d item(s) (%s); %d failed and kept in queue", res.trashed_count, fsz, res.failed_count);
                    } else {
                        snprintf(ts.status_msg, sizeof(ts.status_msg), "Moved %d item(s) (%s) to OS Trash", res.trashed_count, fsz);
                    }
                    free(paths);
                }
            } else {
                snprintf(ts.status_msg, sizeof(ts.status_msg), "Trash canceled");
            }
            ts.confirm_delete = false;
            continue;
        }

        if (key == 'q' || key == 'Q') {
            running = false;
        } else if (key == '?') {
            ts.show_help = !ts.show_help;
        } else if (key == 27) {
            ts.show_help = false;
        } else if (key == '1') {
            ts.tab = TUI_OVERVIEW; ts.show_help = false;
        } else if (key == '2') {
            ts.tab = TUI_FINDINGS; ts.show_help = false;
        } else if (key == '3') {
            ts.tab = TUI_BROWSE; ts.show_help = false;
        } else if (key == '4') {
            ts.tab = TUI_TRASH; ts.show_help = false;
        } else if (key == 'r' || key == 'R') {
            tui_scan(&ts);
        } else if (key == 's' || key == 'S') {
            int added = 0;
            for (int g = 0; g < ts.qw.group_count; g++) {
                if (!ts.qw.groups[g].is_safe_auto) continue;
                for (int k = 0; k < ts.qw.groups[g].item_count; k++) {
                    int32_t nidx = ts.qw.groups[g].items[k];
                    char p[512];
                    dd_node_build_path(ts.tree, nidx, p, sizeof(p));
                    if (!dd_queue_contains_path(&ts.queue, p)) {
                        dd_queue_stage(&ts.queue, p, dd_node_name(ts.tree, nidx),
                                       ts.tree->nodes[nidx].size_on_disk, ts.qw.groups[g].title, nidx);
                        added++;
                    }
                }
            }
            snprintf(ts.status_msg, sizeof(ts.status_msg), "Staged %d safe item(s) for Trash", added);
        } else if (key == 'c' || key == 'C') {
            dd_queue_clear(&ts.queue);
            snprintf(ts.status_msg, sizeof(ts.status_msg), "Cleared Trash queue");
        } else if (key == 'd' || key == 'D') {
            if (ts.queue.count > 0) ts.confirm_delete = true;
            else snprintf(ts.status_msg, sizeof(ts.status_msg), "No items staged in Trash queue");
        } else if (key == 'j' || key == 1001) {
            if (ts.tab == TUI_FINDINGS && ts.sel_finding + 1 < ts.finding_count) ts.sel_finding++;
            else if (ts.tab == TUI_BROWSE && ts.tree) {
                const DDFolderExtra *fe = &ts.tree->folders[ts.tree->nodes[ts.browse_folder].folder_idx];
                if (ts.sel_browse + 1 < fe->child_count) ts.sel_browse++;
            } else if (ts.tab == TUI_TRASH && ts.sel_trash + 1 < ts.queue.count) ts.sel_trash++;
        } else if (key == 'k' || key == 1000) {
            if (ts.tab == TUI_FINDINGS && ts.sel_finding > 0) ts.sel_finding--;
            else if (ts.tab == TUI_BROWSE && ts.sel_browse > 0) ts.sel_browse--;
            else if (ts.tab == TUI_TRASH && ts.sel_trash > 0) ts.sel_trash--;
        } else if (key == ' ') {
            if (ts.tab == TUI_FINDINGS && ts.finding_count > 0) {
                const FindingRow *fr = &ts.findings[ts.sel_finding];
                toggle_stage_node(&ts, fr->node_idx, ts.qw.groups[fr->group_idx].title);
            } else if (ts.tab == TUI_BROWSE && ts.tree) {
                const DDFolderExtra *fe = &ts.tree->folders[ts.tree->nodes[ts.browse_folder].folder_idx];
                if (ts.sel_browse >= 0 && ts.sel_browse < fe->child_count) {
                    toggle_stage_node(&ts, fe->children[ts.sel_browse], "Selected in TUI");
                }
            } else if (ts.tab == TUI_TRASH && ts.sel_trash >= 0 && ts.sel_trash < ts.queue.count) {
                dd_queue_remove_at(&ts.queue, ts.sel_trash);
                snprintf(ts.status_msg, sizeof(ts.status_msg), "Removed item from Trash queue");
            }
        } else if (key == '\r' || key == '\n' || key == 1002) {
            if (ts.tab == TUI_BROWSE && ts.tree) {
                const DDFolderExtra *fe = &ts.tree->folders[ts.tree->nodes[ts.browse_folder].folder_idx];
                if (ts.sel_browse >= 0 && ts.sel_browse < fe->child_count) {
                    int32_t cidx = fe->children[ts.sel_browse];
                    if (ts.tree->nodes[cidx].is_directory && ts.tree->nodes[cidx].folder_idx >= 0) {
                        ts.browse_folder = cidx;
                        ts.sel_browse = 0;
                    }
                }
            } else if (ts.tab == TUI_FINDINGS && ts.finding_count > 0) {
                int32_t nidx = ts.findings[ts.sel_finding].node_idx;
                if (ts.tree->nodes[nidx].is_directory) ts.browse_folder = nidx;
                else if (ts.tree->nodes[nidx].parent_idx >= 0) ts.browse_folder = ts.tree->nodes[nidx].parent_idx;
                ts.sel_browse = 0;
                ts.tab = TUI_BROWSE;
            }
        } else if (key == 127 || key == 8 || key == 1003) {
            if (ts.tab == TUI_BROWSE && ts.tree && ts.browse_folder > 0) {
                int32_t p = ts.tree->nodes[ts.browse_folder].parent_idx;
                if (p >= 0) {
                    ts.browse_folder = p;
                    ts.sel_browse = 0;
                }
            }
        }
    }

    tui_disable_raw();
    if (ts.tree) dd_tree_free(ts.tree);
    return 0;
}
