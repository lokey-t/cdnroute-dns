#include "optimizer.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static volatile sig_atomic_t quit;

static void on_signal(int number)
{
    (void)number;
    quit = 1;
}

static void *scheduler(void *context)
{
    App *app = context;
    uint64_t previous = 0;
    int64_t sampled_at = 0, busy_until = 0;
    bool known = false;
    while (!atomic_load(&app->stopping)) {
        pthread_mutex_lock(&app->mutex);
        Config cfg = app->config;
        int64_t now = monotonic_ms();
        if (now - sampled_at >= 1000) {
            uint64_t received;
            bool available = network_received(&received);
            if (available && known && received >= previous &&
                received - previous > (uint64_t)(now - sampled_at) * 262)
                busy_until = now + 15000;
            previous = received;
            known = available;
            sampled_at = now;
            app->traffic_known = known;
        }
        app->network_busy = now < busy_until;
        bool scan = !app->paused && (app->requested ||
                    (cfg.automatic && !app->network_busy && now >= app->next_scan));
        bool health = !app->paused && !app->network_busy && cfg.overlay &&
                      now >= app->next_health && app->group_count;
        if (scan || health) {
            atomic_store(&app->cancel, false);
            app->running = true;
            if (scan) {
                app->requested = false;
                strcpy(app->phase, "discovering");
            } else {
                strcpy(app->phase, "health check");
            }
        }
        pthread_mutex_unlock(&app->mutex);

        if (scan || health) {
            if (scan) optimizer_scan(app, &cfg);
            else optimizer_health(app, &cfg, probe);
            pthread_mutex_lock(&app->mutex);
            now = monotonic_ms();
            known = false;
            if (scan) app->next_scan = now + (int64_t)app->config.interval_s * 1000;
            app->next_health = now + (int64_t)app->config.health_s * 1000;
            app->running = false;
            strcpy(app->phase, "idle");
            pthread_mutex_unlock(&app->mutex);
        }
        struct timespec delay = { .tv_nsec = 200000000 };
        nanosleep(&delay, NULL);
    }
    return NULL;
}

static int initialize_token(App *app)
{
    char path[600];
    state_path(app, "access-token.txt", path, sizeof(path));
    unsigned char bytes[32];
    if (random_bytes(bytes, sizeof(bytes))) return -1;
    for (size_t i = 0; i < sizeof(bytes); ++i) snprintf(app->token + 2 * i, 3, "%02x", bytes[i]);
    return atomic_write(path, app->token, 64);
}

int main(int argc, char **argv)
{
    static App app = { .mutex = PTHREAD_MUTEX_INITIALIZER, .log_mutex = PTHREAD_MUTEX_INITIALIZER };
    const char *data = DEFAULT_DATA;
#ifndef OPT_PS5
    if (argc == 2) data = argv[1];
#else
    (void)argc; (void)argv;
#endif
    if (strlen(data) >= sizeof(app.data)) return 1;
    strcpy(app.data, data);
    umask(0077);
#ifdef OPT_PS5
    /* The data folder can be browsed. Token and state files use mkstemp's 0600. */
    umask(0022);
#endif
    int lock = state_open(&app);
    if (lock < 0) {
        fprintf(stderr, "Data directory unavailable or an optimizer instance is already running: %s\n", strerror(errno));
        return 2;
    }
    if (overlay_publish(&app) || config_load(&app) || initialize_token(&app)) {
        log_event(&app, "Unable to initialize configuration, lock state, or access token.");
        close(lock);
        return 1;
    }
    if (platform_start() || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        log_event(&app, "Unable to initialize networking.");
        close(lock);
        return 1;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);
    strcpy(app.phase, "idle");
    app.next_scan = monotonic_ms() + 3000;
    log_event(&app, "Steam CDN Optimizer Started");
    if (app.config.notifications) platform_notify("Steam CDN Optimizer Started");

    pthread_t web, worker;
    if (pthread_create(&web, NULL, web_run, &app) != 0) {
        curl_global_cleanup();
        close(lock);
        return 1;
    }
    bool scheduled = pthread_create(&worker, NULL, scheduler, &app) == 0;
    while (scheduled && !quit && !atomic_load(&app.stopping)) {
        struct timespec delay = { .tv_nsec = 200000000 };
        nanosleep(&delay, NULL);
    }
    atomic_store(&app.stopping, true);
    atomic_store(&app.cancel, true);
    if (scheduled) pthread_join(worker, NULL);
    pthread_join(web, NULL);
    if (overlay_publish(&app)) log_event(&app, "Failed to clear overlay. Rules will expire.");
    log_event(&app, "Steam CDN Optimizer stopped.");
    curl_global_cleanup();
    close(lock);
    return !scheduled || app.web_failed;
}
