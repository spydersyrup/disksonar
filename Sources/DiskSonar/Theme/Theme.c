#include "Theme.h"
#include "../Utils/Utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#endif

DDColor dd_color_hex(uint32_t rgb, double alpha) {
    DDColor c;
    c.r = ((rgb >> 16) & 0xFF) / 255.0;
    c.g = ((rgb >> 8) & 0xFF) / 255.0;
    c.b = (rgb & 0xFF) / 255.0;
    c.a = alpha;
    return c;
}

DDColor dd_color_shade(DDColor base, double factor) {
    DDColor c = base;
    if (factor >= 0.0) {
        c.r = c.r + (1.0 - c.r) * factor;
        c.g = c.g + (1.0 - c.g) * factor;
        c.b = c.b + (1.0 - c.b) * factor;
    } else {
        double f = 1.0 + factor;
        if (f < 0.0) f = 0.0;
        c.r *= f;
        c.g *= f;
        c.b *= f;
    }
    return c;
}

void dd_theme_init(DDTheme *t, bool is_dark) {
    memset(t, 0, sizeof(*t));
    t->is_dark = is_dark;

    if (!is_dark) {
        t->background     = dd_color_hex(0xF4F5F7, 1.0); /* Crisp modern cool-neutral canvas & rail */
        t->panel          = dd_color_hex(0xFAFBFD, 1.0); /* Elevated soft chrome */
        t->card           = dd_color_hex(0xFFFFFF, 1.0); /* Pure white floating cards */
        t->border         = dd_color_hex(0xE6E8EE, 1.0); /* Whisper-thin hairline */
        t->control_border = dd_color_hex(0xDCE0E8, 1.0);
        t->divider        = dd_color_hex(0xECEEF2, 1.0);
        t->chip           = dd_color_hex(0xECEEF3, 1.0); /* Modern soft tonal button surface */
        t->track          = dd_color_hex(0xE6E8EF, 1.0);
        t->text           = dd_color_hex(0x0F172A, 1.0); /* Crisp ink */
        t->text_secondary = dd_color_hex(0x475569, 1.0);
        t->text_tertiary  = dd_color_hex(0x8892A4, 1.0);
        t->ink            = dd_color_hex(0x111827, 1.0); /* Deep charcoal primary CTA */
        t->on_ink         = dd_color_hex(0xFFFFFF, 1.0);
        t->used           = dd_color_hex(0xEF4444, 1.0);
        t->used_text      = dd_color_hex(0xDC2626, 1.0);
        t->free_col       = dd_color_hex(0x10B981, 1.0); /* Fresh emerald */
        t->free_text      = dd_color_hex(0x059669, 1.0);
        t->focus_ring     = dd_color_hex(0x2563EB, 1.0); /* Crisp modern cobalt */
    } else {
        t->background     = dd_color_hex(0x0B0D11, 1.0); /* Deep obsidian canvas */
        t->panel          = dd_color_hex(0x111318, 1.0);
        t->card           = dd_color_hex(0x161920, 1.0); /* Elevated carbon card */
        t->border         = dd_color_hex(0x232732, 1.0);
        t->control_border = dd_color_hex(0x2C3140, 1.0);
        t->divider        = dd_color_hex(0x1E222C, 1.0);
        t->chip           = dd_color_hex(0x20242F, 1.0); /* Soft tonal button surface */
        t->track          = dd_color_hex(0x222633, 1.0);
        t->text           = dd_color_hex(0xF8FAFC, 1.0);
        t->text_secondary = dd_color_hex(0x94A3B8, 1.0);
        t->text_tertiary  = dd_color_hex(0x64748B, 1.0);
        t->ink            = dd_color_hex(0xF8FAFC, 1.0);
        t->on_ink         = dd_color_hex(0x0B0D11, 1.0);
        t->used           = dd_color_hex(0xF43F5E, 1.0);
        t->used_text      = dd_color_hex(0xFB7185, 1.0);
        t->free_col       = dd_color_hex(0x34D399, 1.0);
        t->free_text      = dd_color_hex(0x34D399, 1.0);
        t->focus_ring     = dd_color_hex(0x3B82F6, 1.0); /* Luminous cobalt */
    }

    if (!is_dark) {
        t->pastel_text_primary   = dd_color_hex(0xFFFFFF, 1.0);
        t->pastel_text_secondary = dd_color_hex(0xF1F5F9, 1.0);
    } else {
        t->pastel_text_primary   = dd_color_hex(0xFFFFFF, 1.0);
        t->pastel_text_secondary = dd_color_hex(0xE2E8F0, 1.0);
    }

    /* Modern luminous categorical palette */
    t->folder_families[0] = dd_color_hex(0x3B82F6, 1.0); /* Cobalt */
    t->folder_families[1] = dd_color_hex(0x10B981, 1.0); /* Emerald */
    t->folder_families[2] = dd_color_hex(0x8B5CF6, 1.0); /* Violet */
    t->folder_families[3] = dd_color_hex(0xF59E0B, 1.0); /* Amber */
    t->folder_families[4] = dd_color_hex(0xF43F5E, 1.0); /* Coral */
    t->folder_families[5] = dd_color_hex(0x0EA5E9, 1.0); /* Sky */
    t->folder_families[6] = dd_color_hex(0x6366F1, 1.0); /* Indigo */
    t->folder_families[7] = dd_color_hex(0x14B8A6, 1.0); /* Teal */

    t->categories[CAT_VIDEO]     = dd_color_hex(0x6366F1, 1.0); /* Indigo */
    t->categories[CAT_AUDIO]     = dd_color_hex(0xEC4899, 1.0); /* Rose */
    t->categories[CAT_IMAGE]     = dd_color_hex(0xF43F5E, 1.0); /* Coral */
    t->categories[CAT_DOCUMENT]  = dd_color_hex(0xF59E0B, 1.0); /* Amber */
    t->categories[CAT_DEVELOPER] = dd_color_hex(0x10B981, 1.0); /* Emerald */
    t->categories[CAT_ARCHIVE]   = dd_color_hex(0x0EA5E9, 1.0); /* Sky */
    t->categories[CAT_APPS]      = dd_color_hex(0x8B5CF6, 1.0); /* Violet */
    t->categories[CAT_SYSTEM]    = dd_color_hex(0x64748B, 1.0); /* Slate */
    t->categories[CAT_OTHER]     = dd_color_hex(0x3B82F6, 1.0); /* Cobalt */

    t->age_buckets[0] = dd_color_hex(0x10B981, 1.0);
    t->age_buckets[1] = dd_color_hex(0x06B6D4, 1.0);
    t->age_buckets[2] = dd_color_hex(0x3B82F6, 1.0);
    t->age_buckets[3] = dd_color_hex(0x6366F1, 1.0);
    t->age_buckets[4] = dd_color_hex(0x8B5CF6, 1.0);
    t->age_buckets[5] = dd_color_hex(0xEC4899, 1.0);
}

static void get_settings_path(char *buf, size_t cap) {
    char dir[512];
    dd_get_data_dir("config", dir, sizeof(dir));
    snprintf(buf, cap, "%s/settings.conf", dir);
}

static bool detect_system_light_mode(void) {
#ifdef _WIN32
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER,
        "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD val = 0, sz = sizeof(val);
        if (RegQueryValueExA(hKey, "AppsUseLightTheme", NULL, NULL, (LPBYTE)&val, &sz) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return val != 0;
        }
        RegCloseKey(hKey);
    }
    return false;
#else
    const char *gtk_theme = getenv("GTK_THEME");
    if (gtk_theme && (strstr(gtk_theme, ":light") || strstr(gtk_theme, "-light"))) return true;
    return false;
#endif
}

void dd_settings_load(DDSettings *s) {
    memset(s, 0, sizeof(*s));
    s->is_dark = false; /* Clean Warm Light default */
    (void)detect_system_light_mode;
    s->has_theme_pref = false;

    char path[512];
    get_settings_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[600];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (strncmp(line, "theme=", 6) == 0) {
            s->has_theme_pref = true;
            s->is_dark = (strcmp(line + 6, "dark") == 0);
        } else if (strncmp(line, "recent=", 7) == 0 && s->recent_count < 5) {
            const char *p = line + 7;
            if (*p && strcmp(p, ".") != 0) {
                snprintf(s->recent_paths[s->recent_count], sizeof(s->recent_paths[0]), "%s", p);
                s->recent_count++;
            }
        }
    }
    fclose(f);
}

void dd_settings_save(const DDSettings *s) {
    char path[512], content[4096];
    get_settings_path(path, sizeof(path));
    size_t pos = 0;
    content[0] = '\0';
    if (s->has_theme_pref) {
        pos += (size_t)snprintf(content + pos, sizeof(content) - pos, "theme=%s\n", s->is_dark ? "dark" : "light");
    }
    for (int i = 0; i < s->recent_count && pos + 600 < sizeof(content); i++) {
        pos += (size_t)snprintf(content + pos, sizeof(content) - pos, "recent=%s\n", s->recent_paths[i]);
    }
    dd_write_file_atomic(path, content);
}

void dd_settings_add_recent(DDSettings *s, const char *path) {
    if (!path || !*path) return;
    int existing = -1;
    for (int i = 0; i < s->recent_count; i++) {
        if (strcmp(s->recent_paths[i], path) == 0) {
            existing = i;
            break;
        }
    }
    if (existing == 0) {
        dd_settings_save(s);
        return;
    }
    int limit = (existing > 0) ? existing : (s->recent_count < 5 ? s->recent_count : 4);
    if (existing < 0 && s->recent_count < 5) {
        s->recent_count++;
    }
    for (int i = limit; i > 0; i--) {
        snprintf(s->recent_paths[i], sizeof(s->recent_paths[0]), "%s", s->recent_paths[i - 1]);
    }
    snprintf(s->recent_paths[0], sizeof(s->recent_paths[0]), "%s", path);
    dd_settings_save(s);
}
