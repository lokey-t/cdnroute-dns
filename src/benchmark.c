#include "optimizer.h"
#include "cdn_policy.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    size_t seen, cap;
    unsigned char prefix[16];
    bool cutoff, type_ok, range_ok, sha_ok, sha_seen;
    int tcp_ms;
    int64_t started;
    bool tcp_timeout;
    CURL *curl;
    const char *sha;
    bool github, raw;
    const atomic_bool *cancel;
} Transfer;

static size_t receive(char *data, size_t size, size_t count, void *arg)
{
    Transfer *transfer = arg;
    size_t bytes = size * count;
    size_t room = transfer->cap - transfer->seen;
    if (transfer->seen < sizeof(transfer->prefix)) {
        size_t prefix = sizeof(transfer->prefix) - transfer->seen;
        if (prefix > bytes) prefix = bytes;
        memcpy(transfer->prefix + transfer->seen, data, prefix);
    }
    transfer->seen += bytes < room ? bytes : room;
    if (bytes > room) {
        transfer->cutoff = true;
        return 0;
    }
    return bytes;
}

static bool header_value(const char *line, size_t n, const char *name,
                         const char **value, size_t *length)
{
    size_t key = strlen(name);
    if (n <= key || strncasecmp(line, name, key) || line[key] != ':') return false;
    line += key + 1;
    n -= key + 1;
    while (n && (*line == ' ' || *line == '\t')) { ++line; --n; }
    while (n && (line[n - 1] == '\r' || line[n - 1] == '\n' ||
                 line[n - 1] == ' ' || line[n - 1] == '\t')) --n;
    *value = line;
    *length = n;
    return true;
}

static size_t headers(char *line, size_t size, size_t count, void *arg)
{
    Transfer *t = arg;
    size_t n = size * count, len;
    const char *value;
    if (n >= 5 && !memcmp(line, "HTTP/", 5)) {
        t->range_ok = t->type_ok = t->sha_ok = t->sha_seen = false;
    } else if (header_value(line, n, "Content-Type", &value, &len)) {
        const char *allowed[] = { "application/octet-stream",
                                  t->github ? "application/zip" : "application/x-steam-chunk" };
        if (t->raw && len >= 10 && !strncasecmp(value, "text/plain", 10) &&
            (len == 10 || value[10] == ';')) t->type_ok = true;
        for (size_t i = 0; i < sizeof(allowed) / sizeof(*allowed); ++i)
            if (strlen(allowed[i]) == len && !strncasecmp(value, allowed[i], len)) t->type_ok = true;
    } else if (header_value(line, n, "Content-Range", &value, &len) && len < 80) {
        char field[80], tail;
        unsigned long long last, total;
        memcpy(field, value, len);
        field[len] = 0;
        t->range_ok = sscanf(field, "bytes 0-%llu/%llu%c", &last, &total, &tail) == 2 &&
                      last < total && last == t->cap - 1;
    } else if (t->sha && header_value(line, n, "x-content-sha", &value, &len)) {
        t->sha_seen = true;
        t->sha_ok = len == 40 && !strncasecmp(value, t->sha, 40);
    }
    return n;
}

static int probe_progress(void *arg, curl_off_t total, curl_off_t current,
                          curl_off_t up_total, curl_off_t up_now)
{
    (void)total; (void)current; (void)up_total; (void)up_now;
    Transfer *t = arg;
    curl_off_t tcp = 0;
    curl_easy_getinfo(t->curl, CURLINFO_CONNECT_TIME_T, &tcp);
    if ((!tcp && monotonic_ms() - t->started >= t->tcp_ms) ||
        tcp > (curl_off_t)t->tcp_ms * 1000) t->tcp_timeout = true;
    return t->tcp_timeout || atomic_load(t->cancel);
}

bool probe_endpoint(const Config *cfg, const Node *node, unsigned port, size_t bytes, bool screening,
           const atomic_bool *cancel, Trial *out)
{
    static const unsigned char default_prefix[] = {
        0xDB, 0xBC, 0x08, 0xC6, 0x3F, 0x0A, 0xBC, 0x0A,
        0x17, 0x55, 0x1D, 0x9A, 0x20, 0xD5, 0xF0, 0xC4
    };
    bool github = github_cdn_domain(node->host);
    bool raw = !strcmp(node->host, GITHUB_RAW);
    const char *path = cfg->path;
    if (raw) path = "/unicode-org/unicodetools/013a5971c6dd7b2129a4048a58a0db38d289f2dd/"
                    "unicodetools/data/ucd/16.0.0/UnicodeData.txt";
    if (!strcmp(node->host, GITHUB_ARCHIVE))
        path = "/ps5-payload-dev/sdk/zip/4122b714c7e7a9449d403812b9d640bf7a55af3f";
    else if (!strcmp(node->host, GITHUB_RELEASE)) path = cfg->github_release_path;
    memset(out, 0, sizeof(*out));
    if (!path[0]) { out->error = CURLE_URL_MALFORMAT; return false; }
    const char *sha = github ? NULL : strrchr(path, '/') + 1;
    char url[HOST_SIZE + sizeof(cfg->github_release_path) + 20], range[36];
    snprintf(url, sizeof(url), "https://%s:%u%s", node->host, port, path);
    snprintf(range, sizeof(range), "0-%zu", bytes - 1);
    struct curl_slist *resolve;
    CURL *curl = http_open(cfg, url, node->host, node->ip, port, &resolve, cancel);
    if (!curl) { out->error = CURLE_FAILED_INIT; return false; }
    Transfer t = { .cap = bytes, .curl = curl, .cancel = cancel, .tcp_ms = cfg->tcp_ms,
                   .sha = sha, .github = github, .raw = raw };
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, probe_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &t);
    curl_easy_setopt(curl, CURLOPT_RANGE, range);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &t);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, headers);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &t);
    t.started = monotonic_ms();
    CURLcode rc = curl_easy_perform(curl);
    curl_off_t tcp = 0, tls = 0, start = 0, end = 0;
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME_T, &tcp);
    curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME_T, &tls);
    curl_easy_getinfo(curl, CURLINFO_STARTTRANSFER_TIME_T, &start);
    curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME_T, &end);
    bool known = sha && !strcmp(sha, "664e2e318c697aa4f47e4bf517c0b9d682fb43d8");
    bool correct_body = raw ? !memcmp(t.prefix, "0000;<control>;C", 16) :
                        github ? !memcmp(t.prefix, "PK\x03\x04", 4) :
                        known ? !memcmp(default_prefix, t.prefix, sizeof(default_prefix)) : t.sha_ok;
    bool success = !t.tcp_timeout && tcp <= (curl_off_t)cfg->tcp_ms * 1000 &&
                   (rc == CURLE_OK || (rc == CURLE_WRITE_ERROR && t.cutoff && status == 200)) &&
                   (status == 200 || (status == 206 && t.range_ok)) &&
                   t.type_ok && (!t.sha_seen || t.sha_ok) && t.seen == bytes && correct_body;
    out->error = success ? 0 : t.tcp_timeout || tcp > (curl_off_t)cfg->tcp_ms * 1000 ?
                 CURLE_OPERATION_TIMEDOUT : rc != CURLE_OK ? (int)rc : 1000 + (int)status;
    if (success) {
        out->tcp = (double)tcp / 1000;
        out->tls = (double)(tls > tcp ? tls - tcp : 0) / 1000;
        out->ttfb = (double)start / 1000;
        out->http = (double)(start > tls ? start - tls : 0) / 1000;
        double seconds = fmax((double)(end - start) / 1000000, 0.001);
        out->rate = screening ? 0 : (double)bytes / seconds / 1000000;
    }
    curl_easy_cleanup(curl);
    curl_slist_free_all(resolve);
    return success;
}

bool probe(const Config *cfg, const Node *node, size_t bytes, bool screening,
           const atomic_bool *cancel, Trial *out)
{
    return probe_endpoint(cfg, node, 443, bytes, screening, cancel, out);
}

typedef struct {
    const Config *cfg;
    Node *nodes;
    const atomic_bool *cancel;
    int jobs[MAX_NODES], length;
    atomic_int next;
    bool screen;
} Work;

static void *measure(void *arg)
{
    Work *work = arg;
    for (;;) {
        int job = atomic_fetch_add(&work->next, 1);
        if (job >= work->length || atomic_load(work->cancel)) break;
        Node *node = &work->nodes[work->jobs[job]];
        Trial t;
        if (work->screen) {
            if (probe(work->cfg, node, SAMPLE_MIN, true, work->cancel, &t))
                node->screening = fmax(0.001, t.ttfb);
            node->error = t.error;
            continue;
        }
        double sum_squared = 0;
        int tls_error = 0;
        for (int i = 0; i < TRIALS && !atomic_load(work->cancel); ++i) {
            ++node->attempts;
            if (!probe(work->cfg, node, (size_t)work->cfg->sample_bytes, false, work->cancel, &t)) {
                node->error = t.error;
                if (t.error == CURLE_PEER_FAILED_VERIFICATION || t.error == CURLE_SSL_CACERT_BADFILE)
                    tls_error = t.error;
                continue;
            }
            ++node->successes;
            node->tcp += t.tcp;
            node->tls += t.tls;
            node->ttfb += t.ttfb;
            node->http += t.http;
            node->rate += t.rate;
            sum_squared += t.rate * t.rate;
        }
        if (tls_error) node->error = tls_error;
        int n = node->successes;
        if (n) {
            node->tcp /= n;
            node->tls /= n;
            node->ttfb /= n;
            node->http /= n;
            node->rate /= n;
        }
        if (n > 1 && node->rate > 0) {
            double variance = fmax(0, sum_squared / n - node->rate * node->rate);
            node->stability = 1 / (1 + sqrt(variance) / node->rate);
        }
    }
    return NULL;
}

static void run(Work *work)
{
    pthread_t pool[8];
    int threads = 0;
    atomic_init(&work->next, 0);
    while (threads + 1 < work->cfg->workers && threads + 1 < work->length &&
           pthread_create(&pool[threads], NULL, measure, work) == 0) ++threads;
    measure(work);
    for (int i = 0; i < threads; ++i) pthread_join(pool[i], NULL);
}

void benchmark(const Config *cfg, Node *nodes, int count, const atomic_bool *cancel)
{
    Work work = { .cfg = cfg, .nodes = nodes, .cancel = cancel, .screen = true };
    int remaining = cfg->budget_bytes;
    int cost = cfg->sample_bytes * TRIALS;
    for (int i = 0; i < count && remaining >= SAMPLE_MIN + cost; ++i) {
        work.jobs[work.length++] = i;
        remaining -= SAMPLE_MIN;
    }
    run(&work);
    work.length = 0;
    work.screen = false;
    bool queued[MAX_NODES] = {0};
    for (int round = 0; round < KEEP_NODES && remaining >= cost; ++round) {
        bool round_seen[MAX_NODES] = {0};
        for (int i = 0; i < count && remaining >= cost; ++i) {
            if (round_seen[i]) continue;
            int best = -1;
            for (int j = i; j < count; ++j) {
                if (nodes[i].family != nodes[j].family || strcmp(nodes[i].host, nodes[j].host)) continue;
                round_seen[j] = true;
                if (!queued[j] && nodes[j].screening > 0 &&
                    (best < 0 || nodes[j].screening < nodes[best].screening)) best = j;
            }
            if (best >= 0) {
                queued[best] = true;
                work.jobs[work.length++] = best;
                remaining -= cost;
            }
        }
    }
    run(&work);
    score_nodes(nodes, count);
}
