#include "optimizer.h"
#include "cdn_policy.h"

#include <math.h>
#include <string.h>

static bool eligible(const Node *node)
{
    return node->attempts == TRIALS && node->successes >= 2 && node->rate > 0 &&
           node->error != CURLE_PEER_FAILED_VERIFICATION && node->error != CURLE_SSL_CACERT_BADFILE;
}

void score_nodes(Node *nodes, int count)
{
    for (int i = 0; i < count; ++i) {
        Node *node = &nodes[i];
        if (!eligible(node)) continue;
        double fastest = node->rate, lowest = fmax(node->ttfb, 1);
        for (int j = 0; j < count; ++j) {
            if (nodes[j].family != node->family || strcmp(nodes[j].host, node->host) ||
                !eligible(&nodes[j])) continue;
            fastest = fmax(fastest, nodes[j].rate);
            lowest = fmin(lowest, fmax(nodes[j].ttfb, 1));
        }
        node->score = 100 * (0.60 * node->rate / fastest + 0.20 * node->successes / TRIALS +
                             0.10 * lowest / fmax(node->ttfb, 1) + 0.10 * node->stability);
    }
}

bool choose_group(Group *out, const Group *old, const Node *nodes, int count,
                  int64_t now, int cooldown)
{
    out->count = 0;
    out->selected = 0;
    out->manual = false;
    out->unavailable = false;
    out->slow_count = 0;
    out->switched = now;
    for (int i = 0; i < count; ++i) {
        const Node *node = &nodes[i];
        if (node->score <= 0 || node->family != out->family || strcmp(node->host, out->host)) continue;
        int at = 0;
        while (at < out->count && (out->nodes[at].score > node->score ||
               (out->nodes[at].score == node->score && strcmp(out->nodes[at].ip, node->ip) < 0))) ++at;
        if (at == KEEP_NODES) continue;
        if (out->count < KEEP_NODES) ++out->count;
        memmove(out->nodes + at + 1, out->nodes + at, (size_t)(out->count - at - 1) * sizeof(Node));
        out->nodes[at] = *node;
    }
    if (old && old->count && !old->unavailable && out->count) {
        const Node *active = &old->nodes[old->selected];
        for (int i = 0; i < out->count; ++i) {
            if (strcmp(out->nodes[i].ip, active->ip)) continue;
            if (old->manual || !i || (now - old->switched < cooldown) ||
                out->nodes[0].score < out->nodes[i].score + 5) {
                out->selected = i;
                out->manual = old->manual;
                out->switched = old->switched;
            }
            break;
        }
    }
    return out->count > 0;
}

cJSON *node_json(const Node *node)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "host", node->host);
    cJSON_AddStringToObject(json, "provider", github_cdn_domain(node->host) ? "GitHub" : "Steam");
    cJSON_AddStringToObject(json, "ip", node->ip);
    cJSON_AddStringToObject(json, "region", node->region ? node->region : "Unknown");
    cJSON_AddNumberToObject(json, "tcp_ms", node->tcp);
    cJSON_AddNumberToObject(json, "tls_ms", node->tls);
    cJSON_AddNumberToObject(json, "ttfb_ms", node->ttfb);
    cJSON_AddNumberToObject(json, "http_ms", node->http);
    cJSON_AddNumberToObject(json, "mbps", node->rate);
    cJSON_AddNumberToObject(json, "success_rate", node->attempts ? (double)node->successes / node->attempts : 0);
    cJSON_AddNumberToObject(json, "attempts", node->attempts);
    cJSON_AddNumberToObject(json, "score", node->score);
    cJSON_AddNumberToObject(json, "stability", node->stability);
    cJSON_AddNumberToObject(json, "error", node->error);
    return json;
}
