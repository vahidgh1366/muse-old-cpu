/*
 * Muse for Ubuntu — an independent desktop window for https://muse.ai
 *
 * Unofficial community build. Not affiliated with Meta.
 * Native GTK3 + WebKitGTK: no Chrome, no Edge, no Electron.
 * The session (cookies/local storage) is kept in the user's own
 * ~/.local/share/muse-ubuntu directory. The network proxy follows the
 * Ubuntu/GNOME system proxy settings; when none is configured, a local
 * proxy client (v2ray/xray/clash on 127.0.0.1) is detected automatically
 * so no manual proxy setup is needed.
 */
#define _POSIX_C_SOURCE 200809L
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <gio/gio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define APP_ID "io.github.vahidgh1366.MuseUbuntu"
#define APP_NAME "Muse"
#define APP_VERSION "1.1.4"
#define HOME_URL "https://muse.ai"

static GtkApplication *g_app = NULL;
static GtkWidget *g_window = NULL;
static WebKitWebView *g_view = NULL;
static WebKitWebContext *g_context = NULL;
static char *g_start_url = NULL;
static char *g_proxy_uri = NULL; /* auto-detected local proxy, if any */

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static gboolean host_matches(const char *host, const char *domain)
{
    size_t hl, dl;
    if (!host || !domain)
        return FALSE;
    hl = strlen(host);
    dl = strlen(domain);
    if (hl == dl)
        return g_ascii_strcasecmp(host, domain) == 0;
    if (hl > dl && host[hl - dl - 1] == '.')
        return g_ascii_strcasecmp(host + hl - dl, domain) == 0;
    return FALSE;
}

/* Hosts that must stay inside the app window (the app itself + sign-in). */
static gboolean uri_stays_inside(const char *uri)
{
    static const char *const inside[] = {
        "muse.ai", "meta.ai", "meta.com", "facebook.com",
        "instagram.com", "google.com", "googleusercontent.com",
        "apple.com", "microsoftonline.com", "live.com",
        "microsoft.com", "github.com", "localhost", "127.0.0.1",
        "stripe.com", "stripe.network", "recaptcha.net",
        "hcaptcha.com", "cloudflare.com", NULL
    };
    GUri *parsed;
    const char *host;
    gboolean ok = FALSE;
    int i;

    if (!uri)
        return FALSE;
    if (g_str_has_prefix(uri, "about:") || g_str_has_prefix(uri, "blob:") ||
        g_str_has_prefix(uri, "data:") || g_str_has_prefix(uri, "file:"))
        return TRUE;

    parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, NULL);
    if (!parsed)
        return FALSE;
    host = g_uri_get_host(parsed);
    for (i = 0; inside[i]; i++) {
        if (host_matches(host, inside[i])) {
            ok = TRUE;
            break;
        }
    }
    g_uri_unref(parsed);
    return ok;
}

static void open_external(const char *uri)
{
    GError *error = NULL;
    if (!gtk_show_uri_on_window(GTK_WINDOW(g_window), uri,
                                GDK_CURRENT_TIME, &error)) {
        g_warning("Could not open %s: %s", uri,
                  error ? error->message : "unknown error");
        g_clear_error(&error);
    }
}

/* ------------------------------------------------------------------ */
/* System proxy (GNOME settings -> environment, before WebKit starts)  */
/* ------------------------------------------------------------------ */

static void set_proxy_env(const char *lower, const char *upper,
                          const char *host, int port, const char *scheme)
{
    char *value;
    if (!host || !*host || port <= 0)
        return;
    if (g_getenv(lower) || g_getenv(upper))
        return; /* explicit environment wins */
    value = g_strdup_printf("%s://%s:%d", scheme, host, port);
    g_setenv(lower, value, TRUE);
    g_setenv(upper, value, TRUE);
    g_free(value);
}

/* Returns TRUE when a proxy is already configured (environment or
 * GNOME manual/auto), so auto-detection must not override it. */
static gboolean apply_system_proxy(void)
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema;
    GSettings *proxy;
    char *mode;
    gboolean configured = FALSE;

    if (g_getenv("http_proxy") || g_getenv("https_proxy") ||
        g_getenv("all_proxy") || g_getenv("HTTP_PROXY") ||
        g_getenv("HTTPS_PROXY") || g_getenv("ALL_PROXY"))
        configured = TRUE;

    if (!source)
        return configured;
    schema = g_settings_schema_source_lookup(source,
                                             "org.gnome.system.proxy", TRUE);
    if (!schema)
        return configured;
    g_settings_schema_unref(schema);

    proxy = g_settings_new("org.gnome.system.proxy");
    mode = g_settings_get_string(proxy, "mode");

    if (g_strcmp0(mode, "manual") == 0) {
        GSettings *http = g_settings_new("org.gnome.system.proxy.http");
        GSettings *https = g_settings_new("org.gnome.system.proxy.https");
        GSettings *socks = g_settings_new("org.gnome.system.proxy.socks");
        char *h;
        char **ignore;
        int p;

        h = g_settings_get_string(http, "host");
        p = g_settings_get_int(http, "port");
        if (h && *h && p > 0)
            configured = TRUE;
        set_proxy_env("http_proxy", "HTTP_PROXY", h, p, "http");
        g_free(h);
        h = g_settings_get_string(https, "host");
        p = g_settings_get_int(https, "port");
        if (h && *h && p > 0)
            configured = TRUE;
        set_proxy_env("https_proxy", "HTTPS_PROXY", h, p, "http");
        g_free(h);
        h = g_settings_get_string(socks, "host");
        p = g_settings_get_int(socks, "port");
        if (h && *h && p > 0) {
            configured = TRUE;
            /* WebKit's default resolver does not always honour a
             * SOCKS-only GNOME setting, so pass it explicitly. */
            if (!g_proxy_uri)
                g_proxy_uri = g_strdup_printf("socks5://%s:%d", h, p);
        }
        set_proxy_env("all_proxy", "ALL_PROXY", h, p, "socks5");
        g_free(h);

        ignore = g_settings_get_strv(proxy, "ignore-hosts");
        if (ignore && ignore[0] && !g_getenv("no_proxy")) {
            char *joined = g_strjoinv(",", ignore);
            g_setenv("no_proxy", joined, TRUE);
            g_setenv("NO_PROXY", joined, TRUE);
            g_free(joined);
        }
        g_strfreev(ignore);
        g_object_unref(http);
        g_object_unref(https);
        g_object_unref(socks);
    } else if (g_strcmp0(mode, "auto") == 0) {
        configured = TRUE; /* PAC: WebKit's default resolver handles it */
    }
    g_free(mode);
    g_object_unref(proxy);
    return configured;
}

/* ------------------------------------------------------------------ */
/* Local proxy auto-detection (v2ray/xray/clash on 127.0.0.1)          */
/*                                                                     */
/* When no system proxy is configured, probe the usual local proxy     */
/* ports and verify each candidate really proxies to muse.ai:443     */
/* (HTTP CONNECT or SOCKS5 handshake). No manual setup needed: just    */
/* start the proxy client and open Muse.                               */
/* ------------------------------------------------------------------ */

static int connect_local(int port, int timeout_ms)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    struct timeval tv;
    if (fd < 0)
        return -1;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static gboolean send_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = send(fd, p, len, 0);
        if (n <= 0)
            return FALSE;
        p += n;
        len -= (size_t)n;
    }
    return TRUE;
}

static gboolean probe_http_proxy(int port)
{
    static const char req[] =
        "CONNECT muse.ai:443 HTTP/1.1\r\nHost: muse.ai:443\r\n\r\n";
    char buf[256];
    ssize_t n;
    int fd = connect_local(port, 900);
    gboolean ok = FALSE;
    if (fd < 0)
        return FALSE;
    if (send_all(fd, req, sizeof(req) - 1)) {
        n = recv(fd, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = '\0';
            ok = strstr(buf, " 200") != NULL;
        }
    }
    close(fd);
    return ok;
}

static gboolean probe_socks5_proxy(int port)
{
    static const unsigned char greeting[] = {0x05, 0x01, 0x00};
    /* CONNECT muse.ai:443, domain form */
    static const unsigned char request[] = {
        0x05, 0x01, 0x00, 0x03, 0x07, 'm', 'u', 's', 'e', '.', 'a', 'i',
        0x01, 0xBB
    };
    unsigned char buf[64];
    ssize_t n;
    int fd = connect_local(port, 900);
    gboolean ok = FALSE;
    if (fd < 0)
        return FALSE;
    if (send_all(fd, greeting, sizeof(greeting)) &&
        (n = recv(fd, buf, sizeof(buf), 0)) >= 2 &&
        buf[0] == 0x05 && buf[1] == 0x00 &&
        send_all(fd, request, sizeof(request)) &&
        (n = recv(fd, buf, sizeof(buf), 0)) >= 2 &&
        buf[0] == 0x05 && buf[1] == 0x00)
        ok = TRUE;
    close(fd);
    return ok;
}

static void autodetect_local_proxy(void)
{
    /* v2ray/xray: socks 10808, http 10809. clash: 7890/7891.
     * nekoray/sing-box: 2080. v2rayA: 20171. */
    static const struct { int port; gboolean socks; } candidates[] = {
        {10808, TRUE}, {10809, FALSE}, {7890, FALSE}, {7891, TRUE},
        {2080, TRUE}, {20171, FALSE}, {1080, TRUE}, {0, FALSE}
    };
    int i;
    for (i = 0; candidates[i].port; i++) {
        gboolean ok = candidates[i].socks
            ? probe_socks5_proxy(candidates[i].port)
            : probe_http_proxy(candidates[i].port);
        if (ok) {
            g_proxy_uri = g_strdup_printf("%s://127.0.0.1:%d",
                candidates[i].socks ? "socks5" : "http",
                candidates[i].port);
            if (g_getenv("MUSE_UBUNTU_DEBUG"))
                g_printerr("[muse-ubuntu] local proxy detected: %s\n",
                           g_proxy_uri);
            return;
        }
    }
    if (g_getenv("MUSE_UBUNTU_DEBUG"))
        g_printerr("[muse-ubuntu] no local proxy detected, direct\n");
}

/* ------------------------------------------------------------------ */
/* Window state                                                        */
/* ------------------------------------------------------------------ */

static char *state_file_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "muse-ubuntu",
                            "state.ini", NULL);
}

static void load_window_state(int *width, int *height, gboolean *maximized)
{
    char *path = state_file_path();
    GKeyFile *kf = g_key_file_new();
    *width = 1180;
    *height = 800;
    *maximized = FALSE;
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        int w = g_key_file_get_integer(kf, "window", "width", NULL);
        int h = g_key_file_get_integer(kf, "window", "height", NULL);
        if (w >= 480 && w <= 7680)
            *width = w;
        if (h >= 360 && h <= 4320)
            *height = h;
        *maximized = g_key_file_get_boolean(kf, "window", "maximized", NULL);
    }
    g_key_file_free(kf);
    g_free(path);
}

static void save_window_state(GtkWindow *window)
{
    char *path = state_file_path();
    char *dir = g_path_get_dirname(path);
    GKeyFile *kf = g_key_file_new();
    int w = 1180, h = 800;
    gboolean maximized = gtk_window_is_maximized(window);

    if (!maximized)
        gtk_window_get_size(window, &w, &h);
    else {
        /* keep the last un-maximized size */
        gboolean dummy;
        load_window_state(&w, &h, &dummy);
    }
    g_key_file_set_integer(kf, "window", "width", w);
    g_key_file_set_integer(kf, "window", "height", h);
    g_key_file_set_boolean(kf, "window", "maximized", maximized);
    g_mkdir_with_parents(dir, 0700);
    g_key_file_save_to_file(kf, path, NULL);
    g_key_file_free(kf);
    g_free(dir);
    g_free(path);
}

/* ------------------------------------------------------------------ */
/* Downloads                                                           */
/* ------------------------------------------------------------------ */

static void on_download_finished(WebKitDownload *download, gpointer data)
{
    const char *dest = webkit_download_get_destination(download);
    GNotification *note;
    char *body;
    (void)data;
    body = g_strdup_printf("Saved to %s", dest ? dest : "~/Downloads");
    note = g_notification_new("Muse — download finished");
    g_notification_set_body(note, body);
    g_application_send_notification(G_APPLICATION(g_app),
                                    "muse-download", note);
    g_object_unref(note);
    g_free(body);
}

static void on_download_started(WebKitWebContext *context,
                                WebKitDownload *download, gpointer data)
{
    WebKitURIRequest *request = webkit_download_get_request(download);
    const char *uri = request ? webkit_uri_request_get_uri(request) : NULL;
    const char *slash = uri ? strrchr(uri, '/') : NULL;
    char *name = NULL;
    char *dest;
    const char *downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    (void)context;
    (void)data;

    if (slash && slash[1]) {
        char *clean = g_strdup(slash + 1);
        char *q = strchr(clean, '?');
        if (q)
            *q = '\0';
        name = g_uri_unescape_string(clean, NULL);
        g_free(clean);
    }
    if (!name || !*name) {
        g_free(name);
        name = g_strdup("muse-download");
    }
    if (!downloads)
        downloads = g_get_home_dir();
    dest = g_build_filename(downloads, name, NULL);
    /* WebKit wants a URI for the destination. */
    {
        char *dest_uri = g_filename_to_uri(dest, NULL, NULL);
        if (dest_uri) {
            webkit_download_set_destination(download, dest_uri);
            g_free(dest_uri);
        }
    }
    g_signal_connect(download, "finished",
                     G_CALLBACK(on_download_finished), NULL);
    g_free(name);
    g_free(dest);
}

/* ------------------------------------------------------------------ */
/* Web view signals                                                    */
/* ------------------------------------------------------------------ */

static gboolean on_decide_policy(WebKitWebView *view,
                                 WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type,
                                 gpointer data)
{
    WebKitNavigationPolicyDecision *nav;
    WebKitNavigationAction *action;
    WebKitURIRequest *request;
    const char *uri;
    (void)view;
    (void)data;

    if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
        type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION)
        return FALSE; /* let WebKit handle responses etc. */

    nav = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
    action = webkit_navigation_policy_decision_get_navigation_action(nav);

    /* Only explicit link clicks are sent to the system browser.
     * Everything else — redirects, form submits, and sub-frame loads
     * such as payment/captcha iframes (js.stripe.com) — must stay
     * inside; intercepting those breaks the page and can leave it
     * white and hanging. */
    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
        webkit_navigation_action_get_navigation_type(action) !=
            WEBKIT_NAVIGATION_TYPE_LINK_CLICKED)
        return FALSE;
    request = webkit_navigation_action_get_request(action);
    uri = request ? webkit_uri_request_get_uri(request) : NULL;
    if (!uri)
        return FALSE;
    if (g_getenv("MUSE_UBUNTU_DEBUG")) {
        GUri *parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, NULL);
        g_printerr("[muse-ubuntu] navigation type=%d host=%s inside=%d\n",
                   (int)type,
                   parsed ? g_uri_get_host(parsed) : "?",
                   uri_stays_inside(uri));
        if (parsed)
            g_uri_unref(parsed);
    }

    if (uri_stays_inside(uri)) {
        if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
            /* target=_blank to our own/auth pages: same window. */
            webkit_web_view_load_uri(g_view, uri);
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
        return FALSE; /* normal navigation inside */
    }

    /* Everything else (links in chats, files, mailto:, ...) goes to the
     * system's default app/browser, like a real desktop app. */
    if (g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://") ||
        g_str_has_prefix(uri, "mailto:") || g_str_has_prefix(uri, "tel:"))
        open_external(uri);
    webkit_policy_decision_ignore(decision);
    return TRUE;
}

static GtkWidget *on_create(WebKitWebView *view,
                            WebKitNavigationAction *action, gpointer data)
{
    /* window.open() popups (sign-in flows): a real child window that
     * shares the same session, closed by the page when done. */
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    WebKitWebView *child = WEBKIT_WEB_VIEW(
        webkit_web_view_new_with_related_view(view));
    (void)action;
    (void)data;
    gtk_window_set_title(GTK_WINDOW(window), APP_NAME);
    gtk_window_set_default_size(GTK_WINDOW(window), 560, 720);
    gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(g_window));
    gtk_container_add(GTK_CONTAINER(window), GTK_WIDGET(child));
    g_signal_connect(child, "decide-policy",
                     G_CALLBACK(on_decide_policy), NULL);
    g_signal_connect_swapped(child, "close",
                             G_CALLBACK(gtk_widget_destroy), window);
    gtk_widget_show_all(window);
    return GTK_WIDGET(child);
}

static gboolean on_permission_request(WebKitWebView *view,
                                      WebKitPermissionRequest *request,
                                      gpointer data)
{
    (void)view;
    (void)data;
    if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(request) ||
        WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(request) ||
        WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(request)) {
        webkit_permission_request_allow(request);
    } else {
        webkit_permission_request_deny(request);
    }
    return TRUE;
}

static int g_crash_reloads = 0;
static gint64 g_last_crash_us = 0;

static gboolean reload_after_crash(gpointer data)
{
    webkit_web_view_reload(WEBKIT_WEB_VIEW(data));
    return G_SOURCE_REMOVE;
}

static gboolean reset_crash_counter(gpointer data)
{
    (void)data;
    /* Page stayed alive a full minute: earlier crashes are history. */
    g_crash_reloads = 0;
    return G_SOURCE_REMOVE;
}

static void on_web_process_terminated(WebKitWebView *view,
                                      WebKitWebProcessTerminationReason reason,
                                      gpointer data)
{
    (void)data;
    g_printerr("[muse-ubuntu] web process terminated, reason=%d\n",
               (int)reason);
    /* A crashed web process leaves a white, unclickable page.
     * Reload automatically a few times instead of hanging. */
    {
        gint64 now = g_get_monotonic_time();
        static const guint delays_ms[] = {2000, 5000, 10000};
        if (now - g_last_crash_us > 120 * G_USEC_PER_SEC)
            g_crash_reloads = 0;
        g_last_crash_us = now;
        if (g_crash_reloads < 3) {
            guint delay = delays_ms[g_crash_reloads];
            g_crash_reloads++;
            g_printerr("[muse-ubuntu] reload %d/3 in %ums\n",
                       g_crash_reloads, delay);
            g_timeout_add(delay, reload_after_crash, view);
        } else {
            g_printerr("[muse-ubuntu] crash loop: not reloading again\n");
        }
    }
}

static guint g_load_watchdog = 0;
static gboolean g_watchdog_reloaded = FALSE;

static void watchdog_reload_cb(GObject *source, GAsyncResult *result,
                               gpointer data)
{
    (void)source;
    (void)result;
    webkit_web_view_reload_bypass_cache(WEBKIT_WEB_VIEW(data));
}

static gboolean load_watchdog_cb(gpointer data)
{
    g_load_watchdog = 0;
    if (!g_watchdog_reloaded) {
        WebKitWebsiteDataManager *manager =
            webkit_web_context_get_website_data_manager(g_context);
        g_watchdog_reloaded = TRUE;
        g_printerr("[muse-ubuntu] load stalled 90s (stuck connecting?), "
                   "clearing cache/service-workers and reloading\n");
        /* Keep cookies/local storage/IndexedDB (the session); drop
         * only caches and service-worker registrations, which can
         * pin the page on "Connecting" after an update. */
        webkit_website_data_manager_clear(manager,
            WEBKIT_WEBSITE_DATA_DISK_CACHE |
            WEBKIT_WEBSITE_DATA_MEMORY_CACHE |
            WEBKIT_WEBSITE_DATA_OFFLINE_APPLICATION_CACHE |
            WEBKIT_WEBSITE_DATA_SERVICE_WORKER_REGISTRATIONS,
            0, NULL, watchdog_reload_cb, data);
    }
    return G_SOURCE_REMOVE;
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent event,
                            gpointer data)
{
    (void)data;
    if (g_getenv("MUSE_UBUNTU_DEBUG"))
        g_printerr("[muse-ubuntu] load event=%d uri=%s\n", (int)event,
                   webkit_web_view_get_uri(view));
    if (event == WEBKIT_LOAD_STARTED && !g_load_watchdog)
        g_load_watchdog = g_timeout_add_seconds(90, load_watchdog_cb, view);
    if (event == WEBKIT_LOAD_FINISHED) {
        if (g_load_watchdog) {
            g_source_remove(g_load_watchdog);
            g_load_watchdog = 0;
        }
        g_timeout_add_seconds(60, reset_crash_counter, NULL);
    }
}

static gboolean on_load_failed(WebKitWebView *view,
                               WebKitLoadEvent event,
                               const char *failing_uri,
                               GError *error, gpointer data)
{
    char *html;
    (void)event;
    (void)data;
    if (error && error->code == WEBKIT_NETWORK_ERROR_CANCELLED)
        return FALSE;
    html = g_strdup_printf(
        "<!DOCTYPE html><html lang=\"fa\" dir=\"rtl\"><head>"
        "<meta charset=\"utf-8\"><title>Muse</title><style>"
        "body{font-family:sans-serif;background:#16181d;color:#eee;"
        "display:flex;align-items:center;justify-content:center;"
        "height:100vh;margin:0}div{text-align:center;max-width:480px;"
        "padding:24px}button{background:#e60012;color:#fff;border:0;"
        "border-radius:10px;padding:12px 28px;font-size:16px;cursor:pointer}"
        "p{color:#bbb;line-height:1.9}</style></head><body><div>"
        "<h2>اتصال به Muse برقرار نشد</h2>"
        "<p>اینترنت یا پروکسی سیستم را بررسی کن و دوباره تلاش کن.<br>"
        "<small dir=\"ltr\">%s</small></p>"
        "<button onclick=\"location.href='%s'\">تلاش دوباره</button>"
        "</div></body></html>",
        error ? error->message : "network error",
        failing_uri ? failing_uri : HOME_URL);
    webkit_web_view_load_alternate_html(view, html,
                                        failing_uri ? failing_uri : HOME_URL,
                                        NULL);
    g_free(html);
    return TRUE;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event,
                             gpointer data)
{
    guint key = gdk_keyval_to_lower(event->keyval);
    gboolean ctrl = (event->state & GDK_CONTROL_MASK) != 0;
    gboolean shift = (event->state & GDK_SHIFT_MASK) != 0;
    gboolean alt = (event->state & GDK_MOD1_MASK) != 0;
    double zoom;
    (void)widget;
    (void)data;

    if (ctrl && key == GDK_KEY_r) {
        if (shift)
            webkit_web_view_reload_bypass_cache(g_view);
        else
            webkit_web_view_reload(g_view);
        return TRUE;
    }
    if (key == GDK_KEY_F5) {
        webkit_web_view_reload(g_view);
        return TRUE;
    }
    if (alt && key == GDK_KEY_Left) {
        if (webkit_web_view_can_go_back(g_view))
            webkit_web_view_go_back(g_view);
        return TRUE;
    }
    if (alt && key == GDK_KEY_Right) {
        if (webkit_web_view_can_go_forward(g_view))
            webkit_web_view_go_forward(g_view);
        return TRUE;
    }
    if (ctrl && (key == GDK_KEY_plus || key == GDK_KEY_equal ||
                 key == GDK_KEY_KP_Add)) {
        zoom = webkit_web_view_get_zoom_level(g_view) * 1.1;
        if (zoom <= 3.0)
            webkit_web_view_set_zoom_level(g_view, zoom);
        return TRUE;
    }
    if (ctrl && (key == GDK_KEY_minus || key == GDK_KEY_KP_Subtract)) {
        zoom = webkit_web_view_get_zoom_level(g_view) / 1.1;
        if (zoom >= 0.3)
            webkit_web_view_set_zoom_level(g_view, zoom);
        return TRUE;
    }
    if (ctrl && key == GDK_KEY_0) {
        webkit_web_view_set_zoom_level(g_view, 1.0);
        return TRUE;
    }
    if (key == GDK_KEY_F11) {
        GdkWindow *gdkwin = gtk_widget_get_window(g_window);
        if (gdkwin && (gdk_window_get_state(gdkwin) &
                       GDK_WINDOW_STATE_FULLSCREEN))
            gtk_window_unfullscreen(GTK_WINDOW(g_window));
        else
            gtk_window_fullscreen(GTK_WINDOW(g_window));
        return TRUE;
    }
    if (ctrl && key == GDK_KEY_q) {
        save_window_state(GTK_WINDOW(g_window));
        if (g_view)
            gtk_widget_destroy(GTK_WIDGET(g_view));
        g_application_quit(G_APPLICATION(g_app));
        return TRUE;
    }
    if (ctrl && key == GDK_KEY_h) {
        webkit_web_view_load_uri(g_view, HOME_URL);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_delete_event(GtkWidget *widget, GdkEvent *event,
                                gpointer data)
{
    (void)event;
    (void)data;
    save_window_state(GTK_WINDOW(widget));
    /* Destroy the web view first so the web process exits cleanly
     * instead of lingering ("WebProcess didn't exit as expected"). */
    if (g_view) {
        gtk_widget_destroy(GTK_WIDGET(g_view));
        g_view = NULL;
    }
    return FALSE;
}

/* ------------------------------------------------------------------ */
/* App                                                                 */
/* ------------------------------------------------------------------ */

static WebKitWebView *create_main_view(void)
{
    char *data_dir = g_build_filename(g_get_user_data_dir(),
                                      "muse-ubuntu", NULL);
    char *cache_dir = g_build_filename(g_get_user_cache_dir(),
                                       "muse-ubuntu", NULL);
    char *cookie_file = g_build_filename(data_dir, "cookies.sqlite", NULL);
    WebKitWebsiteDataManager *manager;
    WebKitCookieManager *cookies;
    WebKitSettings *settings;
    WebKitWebView *view;

    g_mkdir_with_parents(data_dir, 0700);
    g_mkdir_with_parents(cache_dir, 0700);

    manager = webkit_website_data_manager_new(
        "base-data-directory", data_dir,
        "base-cache-directory", cache_dir, NULL);
    if (g_proxy_uri) {
        WebKitNetworkProxySettings *proxy_settings =
            webkit_network_proxy_settings_new(g_proxy_uri, NULL);
        webkit_website_data_manager_set_network_proxy_settings(
            manager, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, proxy_settings);
        webkit_network_proxy_settings_free(proxy_settings);
    } else {
        webkit_website_data_manager_set_network_proxy_settings(
            manager, WEBKIT_NETWORK_PROXY_MODE_DEFAULT, NULL);
    }
    cookies = webkit_website_data_manager_get_cookie_manager(manager);
    webkit_cookie_manager_set_accept_policy(
        cookies, WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS);
    webkit_cookie_manager_set_persistent_storage(
        cookies, cookie_file, WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);

    g_context = webkit_web_context_new_with_website_data_manager(manager);
    g_object_unref(manager);
    /* Light cache: the full browser cache model keeps a lot in RAM
     * and on old 8 GB machines the whole system starts swapping and
     * hangs. Cookies/local storage still persist in the data dir. */
    webkit_web_context_set_cache_model(g_context,
                                       WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
    {
        WebKitMemoryPressureSettings *mp =
            webkit_memory_pressure_settings_new();
        webkit_memory_pressure_settings_set_memory_limit(mp, 1024);
        webkit_memory_pressure_settings_set_kill_threshold(mp, 0.95);
        webkit_memory_pressure_settings_set_strict_threshold(mp, 0.75);
        webkit_memory_pressure_settings_set_conservative_threshold(mp, 0.5);
        webkit_website_data_manager_set_memory_pressure_settings(mp);
        webkit_memory_pressure_settings_free(mp);
    }
    g_signal_connect(g_context, "download-started",
                     G_CALLBACK(on_download_started), NULL);

    /* Media/WebRTC off by default: on old hardware the PipeWire/
     * GStreamer path hangs the web process (and the whole system).
     * Voice/video can be re-enabled with MUSE_UBUNTU_MEDIA=1. */
    gboolean media = g_strcmp0(g_getenv("MUSE_UBUNTU_MEDIA"), "1") == 0;
    settings = webkit_settings_new_with_settings(
        "enable-media-stream", media,
        "enable-mediasource", media,
        "enable-webrtc", media,
        /* No autoplay/inline media unless media is enabled: the
         * avatar MP4s otherwise start a GStreamer VA-API pipeline
         * on the old nouveau GPU, whose channel then gets killed
         * (CTXSW_TIMEOUT) and the page goes white — verified live
         * on a GT 710, 2026-12-19. */
        "media-playback-requires-user-gesture", !media,
        "media-playback-allows-inline", media,
        "enable-page-cache", TRUE,
        "enable-offline-web-application-cache", TRUE,
        "enable-html5-database", TRUE,
        "enable-dns-prefetching", FALSE,
        "enable-xss-auditor", FALSE,
        "enable-spatial-navigation", FALSE,
        "enable-fullscreen", FALSE,
        "enable-encrypted-media", FALSE,
        "enable-mock-capture-devices", FALSE,
        "enable-developer-extras", FALSE,
        "enable-smooth-scrolling", FALSE,
        "enable-webgl", FALSE,
        "enable-accelerated-2d-canvas", FALSE,
        "javascript-can-open-windows-automatically", TRUE,
        "allow-file-access-from-file-urls", FALSE,
        NULL);
    /* A plain desktop-Chrome user agent: some sign-in providers reject
     * unknown embedded-webview agents. The engine stays WebKitGTK. */
    webkit_settings_set_user_agent(
        settings,
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    /* Software rendering: on old GPUs (e.g. GeForce GT 710 with the
     * nouveau driver) WebKitGTK's accelerated compositing can leave a
     * white, unclickable page after sign-in. A chat window does not
     * need GPU acceleration. */
    webkit_settings_set_hardware_acceleration_policy(
        settings, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);

    /* Lite rendering for old hardware: software painting a glassy,
     * animated page saturates a Phenom-class CPU and even the mouse
     * and keyboard stutter. Kill animations, transitions, backdrop
     * blur and filters in the page; the chat stays fully usable.
     * Disable with MUSE_UBUNTU_FULL_FX=1. */
    WebKitUserContentManager *content =
        webkit_user_content_manager_new();
    if (g_strcmp0(g_getenv("MUSE_UBUNTU_FULL_FX"), "1") != 0) {
        WebKitUserStyleSheet *lite = webkit_user_style_sheet_new(
            "*{animation:none!important;transition:none!important;"
            "backdrop-filter:none!important;-webkit-backdrop-filter:none!important;"
            "filter:none!important;box-shadow:none!important;text-shadow:none!important;"
            "will-change:auto!important;background-attachment:scroll!important;"
            "scroll-behavior:auto!important}"
            "video{display:none!important}"
            "img,video,canvas{image-rendering:auto!important}",
            WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
            WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
        webkit_user_content_manager_add_style_sheet(content, lite);
        webkit_user_style_sheet_unref(lite);
    }
    if (g_strcmp0(g_getenv("MUSE_UBUNTU_FULL_FX"), "1") != 0) {
        /* Cap requestAnimationFrame at ~20fps: a heavy chat page
         * repainting at 60fps in software saturates a Phenom-class
         * CPU and even the mouse stutters. Typing/streaming stay
         * responsive at 20fps. */
        WebKitUserScript *lite_js = webkit_user_script_new(
            "(function(){var raf=window.requestAnimationFrame.bind(window);"
            "var last=0;window.requestAnimationFrame=function(cb){"
            "return raf(function(t){if(t-last>=100){last=t;cb(t);}"
            "else{setTimeout(function(){raf(function(t2){last=t2;cb(t2);});},100);}});};"
            /* Avatar/ambient videos decode H.264 in software and peg an
             * old CPU even when the chat is idle; pause them in lite
             * mode (MUSE_UBUNTU_FULL_FX=1 restores them). */
            "function pauseVids(){document.querySelectorAll('video').forEach("
            "function(v){try{v.pause();v.removeAttribute('autoplay');"
            "v.removeAttribute('src');v.load();v.remove();}catch(e){}});}"
            "setInterval(pauseVids,2000);"
            "try{new MutationObserver(pauseVids).observe(document.documentElement,"
            "{childList:true,subtree:true});}catch(e){}"
            "document.addEventListener('play',function(e){"
            "if(e.target&&e.target.tagName==='VIDEO'){try{e.target.pause();}catch(x){}}},true);"
            "})();",
            WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
            WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
        webkit_user_content_manager_add_script(content, lite_js);
        webkit_user_script_unref(lite_js);
        /* Preserve typed text across a web-process crash/reload:
         * save composer text to localStorage as it is typed and
         * restore it into an empty composer after reload. */
        WebKitUserScript *draft_js = webkit_user_script_new(
            "(function(){try{var K='muse-ubuntu-draft';"
            "function save(){var els=document.querySelectorAll("
            "'textarea,[contenteditable=\"true\"]');var v='';"
            "els.forEach(function(e){var t=e.value||e.innerText||'';"
            "if(t.length>v.length)v=t;});"
            "if(v)localStorage.setItem(K,v);}"
            "document.addEventListener('input',save,true);"
            "setInterval(save,3000);"
            "function restore(){var v=localStorage.getItem(K);if(!v)return;"
            "var els=document.querySelectorAll("
            "'textarea,[contenteditable=\"true\"]');"
            "els.forEach(function(e){var cur=e.value||e.innerText||'';"
            "if(!cur.trim()){if(e.value!==undefined)e.value=v;"
            "else e.innerText=v;"
            "e.dispatchEvent(new Event('input',{bubbles:true}));}});}"
            "setTimeout(restore,1500);setTimeout(restore,4000);"
            "}catch(e){}})();",
            WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
            WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, NULL, NULL);
        webkit_user_content_manager_add_script(content, draft_js);
        webkit_user_script_unref(draft_js);
    }
    view = WEBKIT_WEB_VIEW(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "web-context", g_context,
        "settings", settings,
        "user-content-manager", content,
        NULL));
    g_object_unref(content);
    g_object_unref(settings);

    g_signal_connect(view, "decide-policy",
                     G_CALLBACK(on_decide_policy), NULL);
    g_signal_connect(view, "create", G_CALLBACK(on_create), NULL);
    g_signal_connect(view, "permission-request",
                     G_CALLBACK(on_permission_request), NULL);
    g_signal_connect(view, "load-failed",
                     G_CALLBACK(on_load_failed), NULL);
    g_signal_connect(view, "web-process-terminated",
                     G_CALLBACK(on_web_process_terminated), NULL);
    g_signal_connect(view, "load-changed",
                     G_CALLBACK(on_load_changed), NULL);

    g_free(data_dir);
    g_free(cache_dir);
    g_free(cookie_file);
    return view;
}

static void on_activate(GtkApplication *app, gpointer data)
{
    int width, height;
    gboolean maximized;
    (void)data;

    if (g_window) {
        gtk_window_present(GTK_WINDOW(g_window));
        return;
    }

    apply_system_proxy();
    if (!g_proxy_uri && !g_getenv("https_proxy") && !g_getenv("HTTPS_PROXY") &&
        !g_getenv("all_proxy") && !g_getenv("ALL_PROXY"))
        autodetect_local_proxy();

    g_window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(g_window), APP_NAME);
    gtk_window_set_icon_name(GTK_WINDOW(g_window), "muse-ubuntu");
    load_window_state(&width, &height, &maximized);
    gtk_window_set_default_size(GTK_WINDOW(g_window), width, height);
    if (maximized)
        gtk_window_maximize(GTK_WINDOW(g_window));

    g_view = create_main_view();
    gtk_container_add(GTK_CONTAINER(g_window), GTK_WIDGET(g_view));

    g_signal_connect(g_window, "key-press-event",
                     G_CALLBACK(on_key_press), NULL);
    g_signal_connect(g_window, "delete-event",
                     G_CALLBACK(on_delete_event), NULL);

    gtk_widget_show_all(g_window);
    webkit_web_view_load_uri(g_view, g_start_url ? g_start_url : HOME_URL);
}

int main(int argc, char **argv)
{
    int i, status;

    for (i = 1; i < argc; i++) {
        if (g_strcmp0(argv[i], "--version") == 0 ||
            g_strcmp0(argv[i], "-v") == 0) {
            g_print("Muse for Ubuntu %s (unofficial)\n", APP_VERSION);
            return 0;
        }
        if (g_strcmp0(argv[i], "--help") == 0 ||
            g_strcmp0(argv[i], "-h") == 0) {
            g_print(
                "Muse for Ubuntu %s — independent desktop window for "
                "https://muse.ai\n"
                "Unofficial build, not affiliated with Meta.\n\n"
                "Usage: muse-ubuntu [URL]\n"
                "  --version   print version\n"
                "  --help      this help\n\n"
                "Shortcuts: Ctrl+R reload, Ctrl+Shift+R hard reload, "
                "Alt+Left/Right back/forward,\n"
                "Ctrl+Plus/Minus/0 zoom, Ctrl+H home, F11 fullscreen, "
                "Ctrl+Q quit.\n"
                "Proxy: follows Ubuntu Settings > Network > Proxy.\n",
                APP_VERSION);
            return 0;
        }
        if (g_str_has_prefix(argv[i], "http://") ||
            g_str_has_prefix(argv[i], "https://")) {
            g_start_url = argv[i];
        }
    }

    /* Must be set before WebKit starts its web process. Respect any
     * value the user set explicitly. */
    if (!g_getenv("WEBKIT_DISABLE_DMABUF_RENDERER"))
        g_setenv("WEBKIT_DISABLE_DMABUF_RENDERER", "1", TRUE);
    if (!g_getenv("WEBKIT_DISABLE_COMPOSITING_MODE"))
        g_setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", TRUE);
    /* XWayland instead of native Wayland: on old GPUs the Wayland
     * surface can come back white and unclickable after minimize /
     * restore. Respect an explicit user choice. */
    if (!g_getenv("GDK_BACKEND"))
        g_setenv("GDK_BACKEND", "x11", TRUE);
    /* Force Mesa software rendering: the old GPU/driver path is what
     * leaves the page white. */
    if (!g_getenv("LIBGL_ALWAYS_SOFTWARE"))
        g_setenv("LIBGL_ALWAYS_SOFTWARE", "1", TRUE);
    /* WebKit's bubblewrap sandbox cannot run as root; the web process
     * then dies repeatedly and the page stays white. When the app is
     * run as root, disable the sandbox so it can work at all. */
    if (getuid() == 0 &&
        !g_getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS"))
        g_setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", TRUE);
    /* Old CPUs (e.g. Phenom X3 8450): no SSSE3/SSE4.1. JavaScriptCore's
     * baseline JIT emits instructions this CPU does not have, so the
     * web process dies with "trap invalid opcode" in
     * libjavascriptcoregtk every minute or two and the page goes white
     * and reloads (verified live on a Phenom X3, 2026-12-19). On such
     * CPUs the JIT must be fully off; the interpreter plus the lite
     * CSS / rAF cap is what keeps the page usable. On CPUs with SSSE3
     * keep the baseline JIT and disable only DFG/FTL. */
    {
        gboolean has_ssse3 = FALSE;
        char *cpuinfo = NULL;
        if (g_file_get_contents("/proc/cpuinfo", &cpuinfo, NULL, NULL)) {
            has_ssse3 = strstr(cpuinfo, " ssse3") != NULL;
            g_free(cpuinfo);
        }
        if (!has_ssse3) {
            /* No SSSE3: the whole JIT must stay off. Baseline JIT
             * dies with invalid opcode, and LLInt does too —
             * tested live on a Phenom X3 2026-12-19: useJIT=1
             * with Baseline/DFG/FTL/RegExp/DOM JIT off still
             * crashed in libjavascriptcoregtk at 06:30. Only the
             * CLoop interpreter (useJIT=0) is safe here; it is
             * slow, so the lite CSS, video removal and VA-API
             * block below carry the smoothness. */
            if (!g_getenv("JSC_useJIT"))
                g_setenv("JSC_useJIT", "0", TRUE);
            if (!g_getenv("JSC_useRegExpJIT"))
                g_setenv("JSC_useRegExpJIT", "0", TRUE);
            if (!g_getenv("JSC_useDOMJIT"))
                g_setenv("JSC_useDOMJIT", "0", TRUE);
        }
    }
    if (!g_getenv("JSC_useDFGJIT"))
        g_setenv("JSC_useDFGJIT", "0", TRUE);
    if (!g_getenv("JSC_useFTLJIT"))
        g_setenv("JSC_useFTLJIT", "0", TRUE);
    /* No hardware video decode: GStreamer's VA-API elements on
     * the nouveau driver (GT 710) hang the GPU channel
     * (CTXSW_TIMEOUT, channel killed) and the page goes white,
     * even with LIBGL_ALWAYS_SOFTWARE — VA bypasses GL. Demote
     * the VA/GL elements so any media falls back to software.
     * Verified live 2026-12-19. */
    if (!g_getenv("GST_PLUGIN_FEATURE_RANK"))
        g_setenv("GST_PLUGIN_FEATURE_RANK",
                 "vah264dec:NONE,vampeg2dec:NONE,vapostproc:NONE,"
                 "vacompositor:NONE,vadeinterlace:NONE,"
                 "glimagesink:NONE,glupload:NONE,glcolorconvert:NONE",
                 TRUE);
    if (!g_getenv("LIBVA_DRIVER_NAME"))
        g_setenv("LIBVA_DRIVER_NAME", "none", TRUE);

    /* NOTE: do not lower priority (nice) and do not disable
     * concurrent JIT/GC here. v1.1.1 did both and the page then
     * effectively never finished loading on a Phenom-class CPU:
     * stop-the-world GC plus a deprioritised web process starved
     * the boot sequence. Smoothness comes from the lite CSS and
     * the rAF cap instead. */

    g_set_application_name(APP_NAME);
    g_app = gtk_application_new(APP_ID, (GApplicationFlags)0);
    g_signal_connect(g_app, "activate", G_CALLBACK(on_activate), NULL);
    status = g_application_run(G_APPLICATION(g_app), 1, argv);
    g_object_unref(g_app);
    return status;
}
