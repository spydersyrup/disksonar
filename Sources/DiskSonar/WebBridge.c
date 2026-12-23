#define _GNU_SOURCE
#include "WebBridge.h"
#include "Views/Views.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#ifndef _WIN32
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#else
#include <windows.h>
#endif

struct DDWebBridge {
    DDAppState st;
#ifndef _WIN32
    pthread_mutex_t mu;
#else
    CRITICAL_SECTION mu;
#endif
};

#ifndef _WIN32
static void *g_gtk_win = NULL;
static void (*g_f_iconify)(void *) = NULL;
static void (*g_f_maximize)(void *) = NULL;
static void (*g_f_unmaximize)(void *) = NULL;
static int (*g_f_is_maximized)(void *) = NULL;
static void (*g_f_close)(void *) = NULL;
static unsigned int (*g_f_idle_add)(int (*)(void *), void *) = NULL;

static int idle_win_min(void *d) { (void)d; if (g_gtk_win && g_f_iconify) g_f_iconify(g_gtk_win); return 0; }
static int idle_win_max(void *d) {
    (void)d;
    if (g_gtk_win && g_f_is_maximized && g_f_maximize && g_f_unmaximize) {
        if (g_f_is_maximized(g_gtk_win)) g_f_unmaximize(g_gtk_win);
        else g_f_maximize(g_gtk_win);
    }
    return 0;
}
static int idle_win_close(void *d) { (void)d; if (g_gtk_win && g_f_close) g_f_close(g_gtk_win); return 0; }
#endif

static void bridge_lock(DDWebBridge *b) {
#ifndef _WIN32
    pthread_mutex_lock(&b->mu);
#else
    EnterCriticalSection(&b->mu);
#endif
}

static void bridge_unlock(DDWebBridge *b) {
#ifndef _WIN32
    pthread_mutex_unlock(&b->mu);
#else
    LeaveCriticalSection(&b->mu);
#endif
}

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} JsonBuf;

static void jb_init(JsonBuf *jb) {
    jb->cap = 16384;
    jb->len = 0;
    jb->buf = (char *)malloc(jb->cap);
    if (jb->buf) jb->buf[0] = '\0';
}

static void jb_reserve(JsonBuf *jb, size_t extra) {
    if (!jb->buf) return;
    if (jb->len + extra + 1 <= jb->cap) return;
    size_t ncap = jb->cap * 2;
    while (ncap < jb->len + extra + 1) ncap *= 2;
    char *nb = (char *)realloc(jb->buf, ncap);
    if (!nb) { free(jb->buf); jb->buf = NULL; return; }
    jb->buf = nb;
    jb->cap = ncap;
}

static void jb_puts(JsonBuf *jb, const char *s) {
    if (!jb->buf || !s) return;
    size_t n = strlen(s);
    jb_reserve(jb, n);
    if (!jb->buf) return;
    memcpy(jb->buf + jb->len, s, n);
    jb->len += n;
    jb->buf[jb->len] = '\0';
}

static void jb_printf(JsonBuf *jb, const char *fmt, ...) {
    if (!jb->buf) return;
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n < sizeof(tmp)) {
        jb_reserve(jb, (size_t)n);
        if (!jb->buf) return;
        memcpy(jb->buf + jb->len, tmp, (size_t)n);
        jb->len += (size_t)n;
        jb->buf[jb->len] = '\0';
    }
}

static void jb_str(JsonBuf *jb, const char *s) {
    jb_puts(jb, "\"");
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if (c == '\"') jb_puts(jb, "\\\"");
            else if (c == '\\') jb_puts(jb, "\\\\");
            else if (c == '\n') jb_puts(jb, "\\n");
            else if (c == '\r') jb_puts(jb, "\\r");
            else if (c == '\t') jb_puts(jb, "\\t");
            else if (c < 0x20) jb_printf(jb, "\\u%04x", c);
            else {
                jb_reserve(jb, 1);
                if (jb->buf) { jb->buf[jb->len++] = (char)c; jb->buf[jb->len] = '\0'; }
            }
        }
    }
    jb_puts(jb, "\"");
}

static void jb_sunburst_node(JsonBuf *jb, const DDFileTree *tree, int32_t idx, int depth, int max_depth) {
    const DDFileNode *n = &tree->nodes[idx];
    const char *nm = dd_node_name(tree, idx);
    DDFileCategory cat = dd_node_dominant_category(tree, idx);
    jb_puts(jb, "{\"id\":");
    jb_printf(jb, "%d", (int)idx);
    jb_puts(jb, ",\"name\":");
    jb_str(jb, nm);
    jb_puts(jb, ",\"size\":");
    jb_printf(jb, "%lld", (long long)n->size_on_disk);
    jb_puts(jb, ",\"is_dir\":");
    jb_puts(jb, n->is_directory ? "true" : "false");
    jb_puts(jb, ",\"cat\":");
    jb_printf(jb, "%d", (int)cat);
    jb_puts(jb, ",\"cat_name\":");
    jb_str(jb, dd_category_name(cat));

    if (n->is_directory && n->folder_idx >= 0) {
        const DDFolderExtra *fe = &tree->folders[n->folder_idx];
        jb_puts(jb, ",\"file_count\":");
        jb_printf(jb, "%d", (int)(fe->file_count + fe->folder_count));
        if (depth < max_depth && fe->child_count > 0) {
            jb_puts(jb, ",\"children\":[");
            int64_t psize = n->size_on_disk > 0 ? n->size_on_disk : 1;
            int emitted = 0;
            int lim = fe->child_count < 36 ? fe->child_count : 36;
            for (int i = 0; i < lim; i++) {
                int32_t cidx = fe->children[i];
                const DDFileNode *cn = &tree->nodes[cidx];
                if (cn->is_deleted || cn->size_on_disk <= 0) continue;
                if (emitted >= 12 && ((double)cn->size_on_disk / (double)psize) < 0.0035) break;
                if (emitted > 0) jb_puts(jb, ",");
                jb_sunburst_node(jb, tree, cidx, depth + 1, max_depth);
                emitted++;
            }
            jb_puts(jb, "]");
        }
    }
    jb_puts(jb, "}");
}

static bool wb_path_within(const char *path, const char *parent) {
    size_t len = strlen(parent);
    size_t plen = strlen(path);
    if (plen < len) return false;
    if (strncmp(path, parent, len) != 0) return false;
    if (len > 0 && (parent[len - 1] == '/' || parent[len - 1] == '\\')) return true;
    return path[len] == '\0' || path[len] == '/' || path[len] == '\\';
}

static void wb_set_folder(DDAppState *st, int32_t fidx) {
    if (!st->tree || fidx < 0 || fidx >= st->tree->node_count) return;
    if (!st->tree->nodes[fidx].is_directory) {
        fidx = st->tree->nodes[fidx].parent_idx;
        if (fidx < 0) return;
    }
    st->current_folder = fidx;
    st->selected_node = fidx;
    dd_quick_wins_compute_for(st->tree, fidx, &st->quick_wins);
}

DDWebBridge *dd_web_bridge_create(void) {
    DDWebBridge *b = (DDWebBridge *)calloc(1, sizeof(DDWebBridge));
    if (!b) return NULL;
#ifndef _WIN32
    pthread_mutex_init(&b->mu, NULL);
#else
    InitializeCriticalSection(&b->mu);
#endif
    dd_app_state_init(&b->st);
    dd_apps_start_load(&b->st.app_store); // Preload apps in background.
    return b;
}

void dd_web_bridge_destroy(DDWebBridge *b) {
    if (!b) return;
    bridge_lock(b);
    dd_app_state_destroy(&b->st);
    bridge_unlock(b);
#ifndef _WIN32
    pthread_mutex_destroy(&b->mu);
#else
    DeleteCriticalSection(&b->mu);
#endif
    free(b);
}

void dd_web_bridge_start_scan(DDWebBridge *b, const char *path) {
    if (!b || !path || !*path) return;
    bridge_lock(b);
    dd_app_start_scan(&b->st, path);
    bridge_unlock(b);
}

char *dd_web_bridge_get_state_json(DDWebBridge *b) {
    if (!b) return NULL;
    bridge_lock(b);
    DDAppState *st = &b->st;
    dd_app_tick(st);

    JsonBuf jb;
    jb_init(&jb);

    jb_puts(&jb, "{");

    jb_puts(&jb, "\"scanning\":");
    jb_puts(&jb, st->scan_progress.is_running ? "true" : "false");
    jb_puts(&jb, ",\"scan_files\":");
    jb_printf(&jb, "%lld", (long long)st->scan_progress.files_scanned);
    jb_puts(&jb, ",\"scan_bytes\":");
    jb_printf(&jb, "%lld", (long long)st->scan_progress.bytes_scanned);
    jb_puts(&jb, ",\"scan_path\":");
    jb_str(&jb, st->scan_progress.current_path);

    jb_puts(&jb, ",\"volume\":{\"name\":");
    jb_str(&jb, st->primary_vol.name[0] ? st->primary_vol.name : "System Volume");
    jb_puts(&jb, ",\"mount\":");
    jb_str(&jb, st->primary_vol.mount_path);
    jb_puts(&jb, ",\"total\":");
    jb_printf(&jb, "%lld", (long long)st->primary_vol.total_bytes);
    jb_puts(&jb, ",\"used\":");
    jb_printf(&jb, "%lld", (long long)st->primary_vol.used_bytes);
    jb_puts(&jb, ",\"free\":");
    jb_printf(&jb, "%lld", (long long)st->primary_vol.free_bytes);
    jb_puts(&jb, "}");

    char home_dir[512], dl_dir[560];
    dd_get_home_dir(home_dir, sizeof(home_dir));
#ifdef _WIN32
    snprintf(dl_dir, sizeof(dl_dir), "%s\\Downloads", home_dir);
#else
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", home_dir);
#endif
    jb_puts(&jb, ",\"locations\":[");
    jb_puts(&jb, "{\"name\":\"Home\",\"kind\":\"home\",\"path\":");
    jb_str(&jb, home_dir);
    jb_puts(&jb, "},{\"name\":\"Downloads\",\"kind\":\"downloads\",\"path\":");
    jb_str(&jb, dl_dir);
    jb_puts(&jb, "}");
    int n_vol = st->monitor.volume_count < 4 ? st->monitor.volume_count : 4;
    for (int i = 0; i < n_vol; i++) {
        const DDVolumeInfo *v = &st->monitor.volumes[i];
        jb_puts(&jb, ",{\"name\":");
        jb_str(&jb, v->name);
        jb_puts(&jb, ",\"kind\":\"volume\",\"path\":");
        jb_str(&jb, v->mount_path);
        jb_puts(&jb, ",\"free\":");
        jb_printf(&jb, "%lld", (long long)v->free_bytes);
        jb_puts(&jb, ",\"total\":");
        jb_printf(&jb, "%lld", (long long)v->total_bytes);
        jb_puts(&jb, "}");
    }
    jb_puts(&jb, "]");

    jb_puts(&jb, ",\"has_tree\":");
    jb_puts(&jb, (st->tree && st->tree->node_count > 0) ? "true" : "false");

    if (st->tree && st->tree->node_count > 0) {
        const DDFileTree *tree = st->tree;
        const DDFileNode *root_n = &tree->nodes[0];
        const DDFolderExtra *rfe = (root_n->folder_idx >= 0) ? &tree->folders[root_n->folder_idx] : NULL;

        jb_puts(&jb, ",\"root\":{\"name\":");
        jb_str(&jb, dd_node_name(tree, 0));
        jb_puts(&jb, ",\"path\":");
        jb_str(&jb, tree->root_path);
        jb_puts(&jb, ",\"size\":");
        jb_printf(&jb, "%lld", (long long)root_n->size_on_disk);
        jb_puts(&jb, ",\"node_count\":");
        jb_printf(&jb, "%d", (int)tree->node_count);
        jb_puts(&jb, "}");

        jb_puts(&jb, ",\"categories\":[");
        if (rfe) {
            int emitted = 0;
            for (int c = 0; c < CAT_COUNT; c++) {
                if (rfe->type_sizes[c] <= 0) continue;
                if (emitted > 0) jb_puts(&jb, ",");
                jb_puts(&jb, "{\"id\":");
                jb_printf(&jb, "%d", c);
                jb_puts(&jb, ",\"name\":");
                jb_str(&jb, dd_category_name((DDFileCategory)c));
                jb_puts(&jb, ",\"size\":");
                jb_printf(&jb, "%lld", (long long)rfe->type_sizes[c]);
                jb_puts(&jb, "}");
                emitted++;
            }
        }
        jb_puts(&jb, "]");

        jb_puts(&jb, ",\"quick_wins\":{\"safe_total\":");
        jb_printf(&jb, "%lld", (long long)st->quick_wins.safe_total);
        jb_puts(&jb, ",\"grand_total\":");
        jb_printf(&jb, "%lld", (long long)st->quick_wins.grand_total);
        jb_puts(&jb, ",\"groups\":[");
        for (int g = 0; g < st->quick_wins.group_count; g++) {
            const DDQuickWinGroup *grp = &st->quick_wins.groups[g];
            if (g > 0) jb_puts(&jb, ",");
            jb_puts(&jb, "{\"index\":");
            jb_printf(&jb, "%d", g);
            jb_puts(&jb, ",\"title\":");
            jb_str(&jb, grp->title);
            jb_puts(&jb, ",\"safety_label\":");
            jb_str(&jb, grp->safety_label);
            jb_puts(&jb, ",\"explanation\":");
            jb_str(&jb, grp->explanation);
            jb_puts(&jb, ",\"is_safe_auto\":");
            jb_puts(&jb, grp->is_safe_auto ? "true" : "false");
            jb_puts(&jb, ",\"total_size\":");
            jb_printf(&jb, "%lld", (long long)grp->total_size);
            jb_puts(&jb, ",\"item_count\":");
            jb_printf(&jb, "%d", grp->item_count);
            jb_puts(&jb, ",\"items\":[");
            int show_n = grp->item_count < 25 ? grp->item_count : 25;
            int iem = 0;
            for (int k = 0; k < show_n; k++) {
                int32_t nidx = grp->items[k];
                if (nidx < 0 || nidx >= tree->node_count || tree->nodes[nidx].is_deleted) continue;
                const DDFileNode *cn = &tree->nodes[nidx];
                char full_p[512], age[48];
                dd_node_build_path(tree, nidx, full_p, sizeof(full_p));
                dd_format_relative_age(cn->modified_stamp, age, sizeof(age));
                bool staged = dd_queue_contains_path(&st->cleanup_queue, full_p);
                if (iem > 0) jb_puts(&jb, ",");
                jb_puts(&jb, "{\"id\":");
                jb_printf(&jb, "%d", (int)nidx);
                jb_puts(&jb, ",\"name\":");
                jb_str(&jb, dd_node_name(tree, nidx));
                jb_puts(&jb, ",\"path\":");
                jb_str(&jb, full_p);
                jb_puts(&jb, ",\"size\":");
                jb_printf(&jb, "%lld", (long long)cn->size_on_disk);
                jb_puts(&jb, ",\"age\":");
                jb_str(&jb, age);
                jb_puts(&jb, ",\"is_dir\":");
                jb_puts(&jb, cn->is_directory ? "true" : "false");
                jb_puts(&jb, ",\"staged\":");
                jb_puts(&jb, staged ? "true" : "false");
                jb_puts(&jb, "}");
                iem++;
            }
            jb_puts(&jb, "]}");
        }
        jb_puts(&jb, "]}");

        int32_t cur = st->current_folder;
        if (cur < 0 || cur >= tree->node_count) cur = 0;
        const DDFileNode *cur_n = &tree->nodes[cur];
        char cur_p[512];
        dd_node_build_path(tree, cur, cur_p, sizeof(cur_p));
        jb_puts(&jb, ",\"current_folder\":{\"id\":");
        jb_printf(&jb, "%d", (int)cur);
        jb_puts(&jb, ",\"name\":");
        jb_str(&jb, dd_node_name(tree, cur));
        jb_puts(&jb, ",\"path\":");
        jb_str(&jb, cur_p);
        jb_puts(&jb, ",\"size\":");
        jb_printf(&jb, "%lld", (long long)cur_n->size_on_disk);
        jb_puts(&jb, ",\"parent_id\":");
        jb_printf(&jb, "%d", (int)cur_n->parent_idx);
        jb_puts(&jb, ",\"child_total\":");
        jb_printf(&jb, "%d", cur_n->folder_idx >= 0 ? tree->folders[cur_n->folder_idx].child_count : 0);
        jb_puts(&jb, "}");

        int32_t chain[64];
        int clen = 0;
        int32_t walk = cur;
        while (walk >= 0 && clen < 64) { chain[clen++] = walk; walk = tree->nodes[walk].parent_idx; }
        jb_puts(&jb, ",\"breadcrumbs\":[");
        for (int i = clen - 1; i >= 0; i--) {
            if (i < clen - 1) jb_puts(&jb, ",");
            jb_puts(&jb, "{\"id\":");
            jb_printf(&jb, "%d", (int)chain[i]);
            jb_puts(&jb, ",\"name\":");
            jb_str(&jb, dd_node_name(tree, chain[i]));
            jb_puts(&jb, "}");
        }
        jb_puts(&jb, "]");

        jb_puts(&jb, ",\"children\":[");
        if (cur_n->folder_idx >= 0) {
            const DDFolderExtra *cfe = &tree->folders[cur_n->folder_idx];
            int lim = cfe->child_count < 500 ? cfe->child_count : 500;
            int cem = 0;
            for (int i = 0; i < lim; i++) {
                int32_t cidx = cfe->children[i];
                const DDFileNode *cn = &tree->nodes[cidx];
                if (cn->is_deleted) continue;
                const char *nm = dd_node_name(tree, cidx);
                DDFileCategory cat = dd_node_dominant_category(tree, cidx);
                char full_p[512], age[48];
                dd_node_build_path(tree, cidx, full_p, sizeof(full_p));
                dd_format_relative_age(cn->modified_stamp, age, sizeof(age));
                bool prot = dd_is_protected_path(full_p, nm, NULL);
                bool staged = !prot && dd_queue_contains_path(&st->cleanup_queue, full_p);
                int items = (cn->is_directory && cn->folder_idx >= 0)
                    ? (int)(tree->folders[cn->folder_idx].file_count + tree->folders[cn->folder_idx].folder_count)
                    : 0;
                if (cem > 0) jb_puts(&jb, ",");
                jb_puts(&jb, "{\"id\":");
                jb_printf(&jb, "%d", (int)cidx);
                jb_puts(&jb, ",\"name\":");
                jb_str(&jb, nm);
                jb_puts(&jb, ",\"path\":");
                jb_str(&jb, full_p);
                jb_puts(&jb, ",\"size\":");
                jb_printf(&jb, "%lld", (long long)cn->size_on_disk);
                jb_puts(&jb, ",\"is_dir\":");
                jb_puts(&jb, cn->is_directory ? "true" : "false");
                jb_puts(&jb, ",\"cat\":");
                jb_printf(&jb, "%d", (int)cat);
                jb_puts(&jb, ",\"cat_name\":");
                jb_str(&jb, dd_category_name(cat));
                jb_puts(&jb, ",\"age\":");
                jb_str(&jb, age);
                jb_puts(&jb, ",\"items\":");
                jb_printf(&jb, "%d", items);
                jb_puts(&jb, ",\"protected\":");
                jb_puts(&jb, prot ? "true" : "false");
                jb_puts(&jb, ",\"staged\":");
                jb_puts(&jb, staged ? "true" : "false");
                jb_puts(&jb, "}");
                cem++;
            }
        }
        jb_puts(&jb, "]");

        jb_puts(&jb, ",\"sunburst\":");
        jb_sunburst_node(&jb, tree, cur, 0, 1);
    }

    jb_puts(&jb, ",\"queue\":{\"count\":");
    jb_printf(&jb, "%d", st->cleanup_queue.count);
    jb_puts(&jb, ",\"version\":");
    jb_printf(&jb, "%u", (unsigned int)st->cleanup_queue.version);
    jb_puts(&jb, ",\"total_size\":");
    jb_printf(&jb, "%lld", (long long)st->cleanup_queue.total_size);
    jb_puts(&jb, ",\"items\":[");
    for (int i = 0; i < st->cleanup_queue.count && i < 200; i++) {
        const DDCleanupItem *qi = &st->cleanup_queue.items[i];
        if (i > 0) jb_puts(&jb, ",");
        jb_puts(&jb, "{\"index\":");
        jb_printf(&jb, "%d", i);
        jb_puts(&jb, ",\"name\":");
        jb_str(&jb, qi->name);
        jb_puts(&jb, ",\"path\":");
        jb_str(&jb, qi->path);
        jb_puts(&jb, ",\"size\":");
        jb_printf(&jb, "%lld", (long long)qi->size);
        jb_puts(&jb, ",\"reason\":");
        jb_str(&jb, qi->reason);
        jb_puts(&jb, "}");
    }
    jb_puts(&jb, "]}");

    jb_puts(&jb, ",\"duplicates\":{\"scanning\":");
    jb_puts(&jb, st->duplicates.scanning ? "true" : "false");
    jb_puts(&jb, ",\"has_run\":");
    jb_puts(&jb, st->duplicates.has_run ? "true" : "false");
    jb_puts(&jb, ",\"pass\":");
    jb_printf(&jb, "%d", st->duplicates.pass_num);
    jb_puts(&jb, ",\"done\":");
    jb_printf(&jb, "%d", st->duplicates.progress_done);
    jb_puts(&jb, ",\"total\":");
    jb_printf(&jb, "%d", st->duplicates.progress_total);
    jb_puts(&jb, ",\"group_count\":");
    jb_printf(&jb, "%d", st->duplicates.group_count);
    jb_puts(&jb, ",\"reclaimable\":");
    jb_printf(&jb, "%lld", (long long)st->duplicates.total_reclaimable);
    jb_puts(&jb, ",\"groups\":[");
    int dlim = st->duplicates.group_count < 40 ? st->duplicates.group_count : 40;
    for (int g = 0; g < dlim; g++) {
        const DDDuplicateGroup *dg = &st->duplicates.groups[g];
        if (g > 0) jb_puts(&jb, ",");
        jb_puts(&jb, "{\"index\":");
        jb_printf(&jb, "%d", g);
        jb_puts(&jb, ",\"file_size\":");
        jb_printf(&jb, "%lld", (long long)dg->file_size);
        jb_puts(&jb, ",\"wasted\":");
        jb_printf(&jb, "%lld", (long long)dg->wasted_bytes);
        jb_puts(&jb, ",\"hash\":");
        jb_str(&jb, dg->hash_hex);
        jb_puts(&jb, ",\"copies\":[");
        for (int j = 0; j < dg->count; j++) {
            if (j > 0) jb_puts(&jb, ",");
            bool stg = dd_queue_contains_path(&st->cleanup_queue, dg->paths[j]);
            jb_puts(&jb, "{\"path\":");
            jb_str(&jb, dg->paths[j]);
            jb_puts(&jb, ",\"staged\":");
            jb_puts(&jb, stg ? "true" : "false");
            jb_puts(&jb, "}");
        }
        jb_puts(&jb, "]}");
    }
    jb_puts(&jb, "]}");

    jb_puts(&jb, ",\"apps\":{\"loading\":");
    jb_puts(&jb, (st->app_store.loading || st->app_store.pending_result != NULL) ? "true" : "false");
    jb_puts(&jb, ",\"loaded\":");
    jb_puts(&jb, st->app_store.loaded ? "true" : "false");
    jb_puts(&jb, ",\"count\":");
    jb_printf(&jb, "%d", st->app_store.count);
    jb_puts(&jb, ",\"grand_total\":");
    jb_printf(&jb, "%lld", (long long)st->app_store.grand_total);
    jb_puts(&jb, ",\"items\":[");
    int alim = st->app_store.count < 200 ? st->app_store.count : 200;
    for (int i = 0; i < alim; i++) {
        const DDInstalledApp *ap = &st->app_store.apps[i];
        if (i > 0) jb_puts(&jb, ",");
        bool stg = dd_queue_contains_path(&st->cleanup_queue, ap->bundle_path);
        jb_puts(&jb, "{\"index\":");
        jb_printf(&jb, "%d", i);
        jb_puts(&jb, ",\"name\":");
        jb_str(&jb, ap->name);
        jb_puts(&jb, ",\"bundle_id\":");
        jb_str(&jb, ap->bundle_id);
        jb_puts(&jb, ",\"path\":");
        jb_str(&jb, ap->bundle_path);
        jb_puts(&jb, ",\"total_size\":");
        jb_printf(&jb, "%lld", (long long)ap->total_size);
        jb_puts(&jb, ",\"leftovers_size\":");
        jb_printf(&jb, "%lld", (long long)ap->leftovers_size);
        jb_puts(&jb, ",\"leftover_count\":");
        jb_printf(&jb, "%d", ap->leftover_count);
        jb_puts(&jb, ",\"has_icon\":");
        jb_puts(&jb, (ap->icon_path[0] != '\0') ? "true" : "false");
        jb_puts(&jb, ",\"staged\":");
        jb_puts(&jb, stg ? "true" : "false");
        jb_puts(&jb, "}");
    }
    jb_puts(&jb, "]}}");

    bridge_unlock(b);
    return jb.buf;
}

char *dd_web_bridge_action_json(DDWebBridge *b, const char *action, const char *arg1, int arg2) {
    if (!b || !action) return NULL;
    bridge_lock(b);
    DDAppState *st = &b->st;
    JsonBuf jb;
    jb_init(&jb);
    jb_puts(&jb, "{\"ok\":true");

    if (strcmp(action, "scan") == 0 && arg1 && arg1[0]) {
        dd_app_start_scan(st, arg1);
    } else if (strcmp(action, "scan_home") == 0) {
        char home[512];
        dd_get_home_dir(home, sizeof(home));
        dd_app_start_scan(st, home);
    } else if (strcmp(action, "scan_pick") == 0) {
        char picked[512];
        bridge_unlock(b);
        bool ok = dd_pick_folder_dialog(picked, sizeof(picked));
        bridge_lock(b);
        if (ok && picked[0]) dd_app_start_scan(st, picked);
    } else if (strcmp(action, "rescan") == 0 && st->tree) {
        char root[512];
        snprintf(root, sizeof(root), "%s", st->tree->root_path);
        dd_app_start_scan(st, root);
    } else if (strcmp(action, "cancel_scan") == 0) {
        dd_scanner_cancel(st->scanner);
        dd_scanner_get_progress(st->scanner, &st->scan_progress);
    } else if (strcmp(action, "navigate") == 0) {
        wb_set_folder(st, arg2);
    } else if (strcmp(action, "nav_back") == 0) {
        if (st->tree && st->current_folder > 0) {
            int32_t p = st->tree->nodes[st->current_folder].parent_idx;
            if (p >= 0) wb_set_folder(st, p);
        }
    } else if (strcmp(action, "stage_node") == 0) {
        if (st->tree && arg2 >= 0 && arg2 < st->tree->node_count) {
            char p[512];
            dd_node_build_path(st->tree, arg2, p, sizeof(p));
            const char *nm = dd_node_name(st->tree, arg2);
            if (!dd_is_protected_path(p, nm, NULL)) {
                if (dd_queue_contains_path(&st->cleanup_queue, p)) {
                    dd_queue_unstage_path(&st->cleanup_queue, p);
                } else {
                    dd_queue_stage(&st->cleanup_queue, p, nm, st->tree->nodes[arg2].size_on_disk,
                                   (arg1 && arg1[0]) ? arg1 : "Selected", arg2);
                }
            }
        }
    } else if (strcmp(action, "stage_safe") == 0 && st->tree) {
        for (int g = 0; g < st->quick_wins.group_count; g++) {
            if (!st->quick_wins.groups[g].is_safe_auto) continue;
            const DDQuickWinGroup *grp = &st->quick_wins.groups[g];
            for (int k = 0; k < grp->item_count; k++) {
                int32_t nidx = grp->items[k];
                if (nidx < 0 || nidx >= st->tree->node_count) continue;
                char p[512];
                dd_node_build_path(st->tree, nidx, p, sizeof(p));
                const char *nm = dd_node_name(st->tree, nidx);
                if (!dd_is_protected_path(p, nm, NULL) && !dd_queue_contains_path(&st->cleanup_queue, p)) {
                    dd_queue_stage(&st->cleanup_queue, p, nm, st->tree->nodes[nidx].size_on_disk, grp->title, nidx);
                }
            }
        }
    } else if (strcmp(action, "stage_group") == 0 && st->tree) {
        if (arg2 >= 0 && arg2 < st->quick_wins.group_count) {
            const DDQuickWinGroup *grp = &st->quick_wins.groups[arg2];
            bool all_stg = (grp->item_count > 0);
            for (int k = 0; k < grp->item_count; k++) {
                char p[512];
                dd_node_build_path(st->tree, grp->items[k], p, sizeof(p));
                if (!dd_queue_contains_path(&st->cleanup_queue, p)) { all_stg = false; break; }
            }
            for (int k = 0; k < grp->item_count; k++) {
                int32_t nidx = grp->items[k];
                char p[512];
                dd_node_build_path(st->tree, nidx, p, sizeof(p));
                const char *nm = dd_node_name(st->tree, nidx);
                if (all_stg) {
                    dd_queue_unstage_path(&st->cleanup_queue, p);
                } else if (!dd_is_protected_path(p, nm, NULL) && !dd_queue_contains_path(&st->cleanup_queue, p)) {
                    dd_queue_stage(&st->cleanup_queue, p, nm, st->tree->nodes[nidx].size_on_disk, grp->title, nidx);
                }
            }
        }
    } else if (strcmp(action, "unstage_index") == 0) {
        dd_queue_remove_at(&st->cleanup_queue, arg2);
    } else if (strcmp(action, "clear_queue") == 0) {
        dd_queue_clear(&st->cleanup_queue);
    } else if (strcmp(action, "unstage_path") == 0 && arg1 && arg1[0]) {
        dd_queue_unstage_path(&st->cleanup_queue, arg1);
    } else if (strcmp(action, "commit_trash") == 0) {
        if (arg2 > 0 && (uint32_t)arg2 != st->cleanup_queue.version) {
            jb_printf(&jb, ",\"stale\":true,\"trashed_count\":0,\"failed_count\":0,\"freed_bytes\":0,\"error\":\"Queue changed while open. Please review again.\"");
        } else if (st->cleanup_queue.count > 0) {
            int count = st->cleanup_queue.count;
            char (*paths)[512] = (char (*)[512])calloc((size_t)count, 512);
            if (paths) {
                for (int i = 0; i < count; i++) snprintf(paths[i], 512, "%s", st->cleanup_queue.items[i].path);
                DDTrashResult res;
                dd_trash_move_paths(paths, count, &res);
                if (st->tree && res.trashed_path_count > 0) {
                    dd_tree_prune_paths(st->tree, paths, res.trashed_path_count, &st->current_folder, &st->selected_node);
                    dd_quick_wins_compute_for(st->tree, st->current_folder, &st->quick_wins);
                }
                dd_duplicates_prune(&st->duplicates, paths, res.trashed_path_count);
                dd_apps_prune(&st->app_store, paths, res.trashed_path_count);
                for (int i = st->cleanup_queue.count - 1; i >= 0; i--) {
                    bool removed = false;
                    for (int p = 0; p < res.trashed_path_count; p++) {
                        if (wb_path_within(st->cleanup_queue.items[i].path, paths[p])) { removed = true; break; }
                    }
                    if (removed) dd_queue_remove_at(&st->cleanup_queue, i);
                }
                free(paths);
                jb_printf(&jb, ",\"trashed_count\":%d,\"failed_count\":%d,\"freed_bytes\":%lld",
                          res.trashed_count, res.failed_count, (long long)res.freed_bytes);
            }
        }
    } else if (strcmp(action, "reveal_node") == 0) {
        if (st->tree && arg2 >= 0 && arg2 < st->tree->node_count) {
            char p[512];
            dd_node_build_path(st->tree, arg2, p, sizeof(p));
            dd_reveal_in_file_manager(p);
        }
    } else if (strcmp(action, "reveal_path") == 0 && arg1 && arg1[0]) {
        dd_reveal_in_file_manager(arg1);
    } else if (strcmp(action, "dup_scan") == 0 && st->tree) {
        dd_duplicates_start(st->tree, st->current_folder, &st->duplicates);
    } else if (strcmp(action, "dup_keep_one") == 0) {
        int gi = arg2 >> 16;
        int ki = arg2 & 0xFFFF;
        if (gi >= 0 && gi < st->duplicates.group_count) {
            const DDDuplicateGroup *dg = &st->duplicates.groups[gi];
            if (ki >= 0 && ki < dg->count) {
                dd_queue_unstage_path(&st->cleanup_queue, dg->paths[ki]);
                for (int j = 0; j < dg->count; j++) {
                    if (j != ki) dd_queue_stage(&st->cleanup_queue, dg->paths[j], NULL, dg->file_size, "Duplicate", dg->node_indices[j]);
                }
            }
        }
    } else if (strcmp(action, "dup_keep_newest") == 0) {
        for (int gi = 0; gi < st->duplicates.group_count; gi++) {
            const DDDuplicateGroup *dg = &st->duplicates.groups[gi];
            int newest_j = 0;
            double newest_ts = -1.0;
            for (int j = 0; j < dg->count; j++) {
                int32_t nidx = dg->node_indices[j];
                double ts = (st->tree && nidx >= 0 && nidx < st->tree->node_count) ? st->tree->nodes[nidx].modified_stamp : 0.0;
                if (ts > newest_ts) { newest_ts = ts; newest_j = j; }
            }
            dd_queue_unstage_path(&st->cleanup_queue, dg->paths[newest_j]);
            for (int j = 0; j < dg->count; j++) {
                if (j != newest_j) dd_queue_stage(&st->cleanup_queue, dg->paths[j], NULL, dg->file_size, "Duplicate", dg->node_indices[j]);
            }
        }
    } else if (strcmp(action, "apps_load") == 0) {
        if (!st->app_store.loading) dd_apps_start_load(&st->app_store);
    } else if (strcmp(action, "stage_app") == 0) {
        if (arg2 >= 0 && arg2 < st->app_store.count) {
            const DDInstalledApp *ap = &st->app_store.apps[arg2];
            if (dd_queue_contains_path(&st->cleanup_queue, ap->bundle_path)) {
                dd_queue_unstage_path(&st->cleanup_queue, ap->bundle_path);
                for (int l = 0; l < ap->leftover_count; l++) {
                    dd_queue_unstage_path(&st->cleanup_queue, ap->leftovers[l].path);
                }
            } else {
                char r1[160];
                snprintf(r1, sizeof(r1), "App: %s", ap->name);
                dd_queue_stage(&st->cleanup_queue, ap->bundle_path, ap->name, ap->bundle_size, r1, -1);
                for (int l = 0; l < ap->leftover_count; l++) {
                    char rl[160];
                    snprintf(rl, sizeof(rl), "%s: %s", ap->name, ap->leftovers[l].category);
                    dd_queue_stage(&st->cleanup_queue, ap->leftovers[l].path, NULL, ap->leftovers[l].size, rl, -1);
                }
            }
        }
#ifndef _WIN32
    } else if (strcmp(action, "win_min") == 0 && g_f_idle_add) {
        g_f_idle_add(idle_win_min, NULL);
    } else if (strcmp(action, "win_max") == 0 && g_f_idle_add) {
        g_f_idle_add(idle_win_max, NULL);
    } else if (strcmp(action, "win_close") == 0 && g_f_idle_add) {
        g_f_idle_add(idle_win_close, NULL);
#endif
    }

    jb_puts(&jb, "}");
    bridge_unlock(b);
    return jb.buf;
}

bool dd_web_bridge_get_app_icon_path(DDWebBridge *b, int app_index, char *out_buf, int cap) {
    if (!b || !out_buf || cap <= 1 || app_index < 0) return false;
    bool ok = false;
    bridge_lock(b);
    if (app_index < b->st.app_store.count) {
        const char *p = b->st.app_store.apps[app_index].icon_path;
        if (p && p[0]) {
            snprintf(out_buf, (size_t)cap, "%s", p);
            ok = true;
        }
    }
    bridge_unlock(b);
    return ok;
}

void dd_web_bridge_free_str(char *s) {
    free(s);
}

#ifndef _WIN32
typedef void (*gtk_init_fn)(int *, char ***);
typedef void *(*gtk_window_new_fn)(int);
typedef void (*gtk_window_set_title_fn)(void *, const char *);
typedef void (*gtk_window_set_default_size_fn)(void *, int, int);
typedef int (*gtk_window_set_icon_from_file_fn)(void *, const char *, void **);
typedef void (*gtk_container_add_fn)(void *, void *);
typedef void (*gtk_widget_show_all_fn)(void *);
typedef void (*gtk_main_fn)(void);
typedef void (*gtk_main_quit_fn)(void);
typedef unsigned long (*g_signal_connect_data_fn)(void *, const char *, void (*)(void), void *, void *, int);
typedef void *(*webkit_web_view_new_fn)(void);
typedef void (*webkit_web_view_load_uri_fn)(void *, const char *);
typedef void *(*webkit_web_view_get_settings_fn)(void *);
typedef void (*webkit_settings_set_bool_fn)(void *, int);

bool dd_webview_available(void) {
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) {
        return false;
    }
    void *gtk = dlopen("libgtk-3.so.0", RTLD_LAZY);
    if (!gtk) return false;
    void *wk = dlopen("libwebkit2gtk-4.1.so.0", RTLD_LAZY);
    if (!wk) wk = dlopen("libwebkit2gtk-4.0.so.37", RTLD_LAZY);
    if (!wk) { dlclose(gtk); return false; }
    int (*f_init_check)(int *, char ***) = (int (*)(int *, char ***))dlsym(gtk, "gtk_init_check");
    int argc = 0;
    char **argv = NULL;
    bool ok = (f_init_check != NULL && f_init_check(&argc, &argv));
    dlclose(wk);
    dlclose(gtk);
    return ok;
}

int dd_run_webview_window(const char *url, const char *title, int width, int height) {
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) {
        setenv("DISPLAY", ":0", 1);
    }
    void *gtk = dlopen("libgtk-3.so.0", RTLD_LAZY);
    if (!gtk) return -1;
    void *wk = dlopen("libwebkit2gtk-4.1.so.0", RTLD_LAZY);
    if (!wk) wk = dlopen("libwebkit2gtk-4.0.so.37", RTLD_LAZY);
    if (!wk) { dlclose(gtk); return -1; }

    gtk_init_fn f_init = (gtk_init_fn)dlsym(gtk, "gtk_init");
    gtk_window_new_fn f_win_new = (gtk_window_new_fn)dlsym(gtk, "gtk_window_new");
    gtk_window_set_title_fn f_set_title = (gtk_window_set_title_fn)dlsym(gtk, "gtk_window_set_title");
    gtk_window_set_default_size_fn f_set_size = (gtk_window_set_default_size_fn)dlsym(gtk, "gtk_window_set_default_size");
    gtk_window_set_icon_from_file_fn f_set_icon = (gtk_window_set_icon_from_file_fn)dlsym(gtk, "gtk_window_set_icon_from_file");
    gtk_container_add_fn f_add = (gtk_container_add_fn)dlsym(gtk, "gtk_container_add");
    gtk_widget_show_all_fn f_show = (gtk_widget_show_all_fn)dlsym(gtk, "gtk_widget_show_all");
    gtk_main_fn f_main = (gtk_main_fn)dlsym(gtk, "gtk_main");
    gtk_main_quit_fn f_quit = (gtk_main_quit_fn)dlsym(gtk, "gtk_main_quit");
    g_signal_connect_data_fn f_sig = (g_signal_connect_data_fn)dlsym(gtk, "g_signal_connect_data");

    webkit_web_view_new_fn f_wv_new = (webkit_web_view_new_fn)dlsym(wk, "webkit_web_view_new");
    webkit_web_view_load_uri_fn f_wv_load = (webkit_web_view_load_uri_fn)dlsym(wk, "webkit_web_view_load_uri");
    webkit_web_view_get_settings_fn f_wv_settings = (webkit_web_view_get_settings_fn)dlsym(wk, "webkit_web_view_get_settings");
    webkit_settings_set_bool_fn f_smooth = (webkit_settings_set_bool_fn)dlsym(wk, "webkit_settings_set_enable_smooth_scrolling");

    if (!f_init || !f_win_new || !f_set_title || !f_set_size || !f_add || !f_show || !f_main || !f_quit || !f_sig || !f_wv_new || !f_wv_load) {
        dlclose(wk);
        dlclose(gtk);
        return -1;
    }

    int argc = 0;
    char **argv = NULL;
    int (*f_init_check)(int *, char ***) = (int (*)(int *, char ***))dlsym(gtk, "gtk_init_check");
    if (!f_init_check || !f_init_check(&argc, &argv)) {
        dlclose(wk);
        dlclose(gtk);
        return -1;
    }

    void *win = f_win_new(0); // GTK_WINDOW_TOPLEVEL
    g_gtk_win = win;
    void (*f_set_dec)(void *, int) = (void (*)(void *, int))dlsym(gtk, "gtk_window_set_decorated");
    g_f_iconify = (void (*)(void *))dlsym(gtk, "gtk_window_iconify");
    g_f_maximize = (void (*)(void *))dlsym(gtk, "gtk_window_maximize");
    g_f_unmaximize = (void (*)(void *))dlsym(gtk, "gtk_window_unmaximize");
    g_f_is_maximized = (int (*)(void *))dlsym(gtk, "gtk_window_is_maximized");
    g_f_close = (void (*)(void *))dlsym(gtk, "gtk_window_close");
    g_f_idle_add = (unsigned int (*)(int (*)(void *), void *))dlsym(gtk, "g_idle_add");
    if (f_set_dec) f_set_dec(win, 0);
    f_set_title(win, title ? title : "DiskDive");
    f_set_size(win, width > 640 ? width : 1380, height > 480 ? height : 880);
    if (f_set_icon) {
        f_set_icon(win, "Packaging/Icon/diskdive.png", NULL);
    }

    void *wv = f_wv_new();
    if (f_wv_settings && f_smooth) {
        void *settings = f_wv_settings(wv);
        if (settings) f_smooth(settings, 1);
    }
    typedef struct { double red, green, blue, alpha; } DDGdkRGBA;
    typedef void (*webkit_set_bg_fn)(void *, const DDGdkRGBA *);
    webkit_set_bg_fn f_set_bg = (webkit_set_bg_fn)dlsym(wk, "webkit_web_view_set_background_color");
    if (f_set_bg) {
        DDGdkRGBA bg = { 22.0 / 255.0, 22.0 / 255.0, 23.0 / 255.0, 1.0 };
        f_set_bg(wv, &bg);
    }

    f_add(win, wv);
    f_sig(win, "destroy", (void (*)(void))f_quit, NULL, NULL, 0);
    f_wv_load(wv, url);
    f_show(win);
    f_main();

    return 0;
}
#else
bool dd_webview_available(void) {
    return false;
}

int dd_run_webview_window(const char *url, const char *title, int width, int height) {
    (void)url; (void)title; (void)width; (void)height;
    return -1;
}
#endif
