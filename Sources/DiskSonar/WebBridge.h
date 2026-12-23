#ifndef DISKSONAR_WEB_BRIDGE_H
#define DISKSONAR_WEB_BRIDGE_H

#include <stdint.h>
#include <stdbool.h>

typedef struct DDWebBridge DDWebBridge;

DDWebBridge *dd_web_bridge_create(void);
void dd_web_bridge_destroy(DDWebBridge *b);

void dd_web_bridge_start_scan(DDWebBridge *b, const char *path);
char *dd_web_bridge_get_state_json(DDWebBridge *b);
char *dd_web_bridge_action_json(DDWebBridge *b, const char *action, const char *arg1, int arg2);
bool dd_web_bridge_get_app_icon_path(DDWebBridge *b, int app_index, char *out_buf, int cap);
void dd_web_bridge_free_str(char *s);

// Opens a native GTK3 + WebKitGTK window pointing to url on Linux.
// Returns 0 on normal close, or -1 if WebKitGTK is unavailable.
bool dd_webview_available(void);
int dd_run_webview_window(const char *url, const char *title, int width, int height);

#endif
