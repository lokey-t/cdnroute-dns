#include "optimizer.h"
#include "embedded_optimizer.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static App app = { .mutex = PTHREAD_MUTEX_INITIALIZER, .log_mutex = PTHREAD_MUTEX_INITIALIZER };
#ifdef NANODNS_OPTIMIZER
static pthread_t service;
static bool attached, quiet_mode;
static atomic_bool serving;
static char primary_dns[IP_SIZE];
static pthread_mutex_t doh_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t doh_idle = PTHREAD_COND_INITIALIZER;
static unsigned doh_active;
#else
static volatile sig_atomic_t quit;

static void on_signal(int number)
{
    (void)number;
    quit = 1;
}
#endif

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

static int run_service(const char *data)
{
    if (strlen(data) >= sizeof(app.data)) return 1;
    strcpy(app.data, data);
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
    atomic_store(&app.steam_doh_enabled, app.config.steam_doh);
#ifndef NANODNS_OPTIMIZER
    if (platform_start()) {
        close(lock);
        return 1;
    }
#else
    if (quiet_mode) app.config.notifications = false;
    strcpy(app.config.steam_primary_dns, primary_dns);
#endif
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        log_event(&app, "Unable to initialize networking.");
        close(lock);
        return 1;
    }
    strcpy(app.phase, "idle");
    app.next_scan = monotonic_ms() + 3000;
    log_event(&app, CDNROUTE_NAME " optimizer started");
    if (app.config.notifications) platform_notify(CDNROUTE_NAME " optimizer started");

    pthread_t web, worker;
    if (pthread_create(&web, NULL, web_run, &app) != 0) {
        curl_global_cleanup();
        close(lock);
        return 1;
    }
    bool scheduled = pthread_create(&worker, NULL, scheduler, &app) == 0;
#ifdef NANODNS_OPTIMIZER
    atomic_store(&serving, scheduled);
#endif
    while (scheduled && !atomic_load(&app.stopping)) {
#ifndef NANODNS_OPTIMIZER
        if (quit) break;
#endif
        struct timespec delay = { .tv_nsec = 200000000 };
        nanosleep(&delay, NULL);
    }
#ifdef NANODNS_OPTIMIZER
    pthread_mutex_lock(&doh_mutex);
    atomic_store(&serving, false);
    while (doh_active) pthread_cond_wait(&doh_idle, &doh_mutex);
    pthread_mutex_unlock(&doh_mutex);
#endif
    atomic_store(&app.stopping, true);
    atomic_store(&app.cancel, true);
    if (scheduled) pthread_join(worker, NULL);
    pthread_join(web, NULL);
    if (overlay_publish(&app)) log_event(&app, "Failed to clear overlay. Rules will expire.");
    log_event(&app, CDNROUTE_NAME " optimizer stopped.");
    curl_global_cleanup();
    close(lock);
    return !scheduled || app.web_failed;
}

#ifdef NANODNS_OPTIMIZER
static void *run_embedded(void *unused)
{
    (void)unused;
    (void)run_service(DEFAULT_DATA);
    return NULL;
}

bool optimizer_attach(bool quiet, const char *upstream)
{
    quiet_mode = quiet;
    if (strlen(upstream) < sizeof(primary_dns)) strcpy(primary_dns, upstream);
    signal(SIGPIPE, SIG_IGN);
    attached = pthread_create(&service, NULL, run_embedded, NULL) == 0;
    return attached;
}

void optimizer_detach(void)
{
    if (!attached) return;
    atomic_store(&app.stopping, true);
    atomic_store(&app.cancel, true);
    pthread_join(service, NULL);
}

bool optimizer_address(const char *host, unsigned type, unsigned char *raw, unsigned *ttl)
{
    return atomic_load(&serving) && optimizer_rule_address(&app, host, type, raw, ttl);
}

bool optimizer_steam_doh_enabled(void)
{
    return atomic_load(&serving) && !atomic_load(&app.stopping) && atomic_load(&app.steam_doh_enabled);
}

size_t optimizer_steam_doh_query(const char *host, unsigned type, unsigned id, uint8_t *reply,
                                 size_t capacity, const char **via)
{
    pthread_mutex_lock(&doh_mutex);
    if (!optimizer_steam_doh_enabled()) {
        pthread_mutex_unlock(&doh_mutex);
        return 0;
    }
    ++doh_active;
    pthread_mutex_unlock(&doh_mutex);

    pthread_mutex_lock(&app.mutex);
    Config cfg = app.config;
    pthread_mutex_unlock(&app.mutex);
    size_t length = steam_doh_query(&cfg, host, type, id, reply, capacity, &app.stopping, via);
    if (!optimizer_steam_doh_enabled()) length = 0;

    pthread_mutex_lock(&doh_mutex);
    if (!--doh_active) pthread_cond_signal(&doh_idle);
    pthread_mutex_unlock(&doh_mutex);
    return length;
}
#else
int main(int argc, char **argv)
{
    umask(0077);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);
    return run_service(argc == 2 ? argv[1] : DEFAULT_DATA);
}
#endif
