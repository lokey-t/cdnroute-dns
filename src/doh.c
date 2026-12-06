#include "optimizer.h"
#include "cdn_policy.h"

#include <string.h>
#include <strings.h>

#define DNS_MESSAGE_TYPE "application/dns-message"

typedef struct {
    uint8_t *data;
    size_t size, capacity;
} DnsReply;

static size_t receive_reply(char *data, size_t size, size_t count, void *context)
{
    DnsReply *reply = context;
    size_t bytes = size * count;
    if (bytes > reply->capacity - reply->size) return 0;
    memcpy(reply->data + reply->size, data, bytes);
    reply->size += bytes;
    return bytes;
}

size_t doh_exchange(const Config *cfg, const char *server, const char *ip, unsigned port,
                    const char *host, unsigned type, unsigned id, uint8_t *reply,
                    size_t capacity, const atomic_bool *cancel)
{
    if ((type != 1 && type != 28) || !valid_host(host) || atomic_load(cancel)) return 0;
    uint8_t query[272];
    size_t length = dns_query_packet(query, host, 0, type);
    char url[HOST_SIZE + 32];
    snprintf(url, sizeof(url), "https://%s:%u/dns-query", server, port);
    struct curl_slist *addresses;
    CURL *curl = http_open(cfg, url, server, ip, port, &addresses, cancel);
    if (!curl) return 0;

    DnsReply body = { .data = reply, .capacity = capacity };
    struct curl_slist *headers = curl_slist_append(NULL, "Content-Type: " DNS_MESSAGE_TYPE);
    struct curl_slist *accept = headers ? curl_slist_append(headers, "Accept: " DNS_MESSAGE_TYPE) : NULL;
    bool accepted = false;
    if (accept) {
        headers = accept;
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)length);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, (const char *)query);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1400L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1500L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_reply);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
        if (curl_easy_perform(curl) == CURLE_OK) {
            long status = 0;
            char *mime = NULL;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &mime);
            accepted = status == 200 && mime && !strcasecmp(mime, DNS_MESSAGE_TYPE) &&
                       dns_doh_matches(reply, body.size, host, type);
        }
    }
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);
    curl_slist_free_all(addresses);
    if (!accepted) return 0;
    reply[0] = (uint8_t)(id >> 8);
    reply[1] = (uint8_t)id;
    return body.size;
}

size_t steam_doh_query(const Config *cfg, const char *host, unsigned type, unsigned id, uint8_t *reply,
                       size_t capacity, const atomic_bool *cancel, const char **via)
{
    if (!cfg->steam_doh || !steam_protected_dns(host)) return 0;
    static const struct { const char *name, *ip; } resolvers[] = {
        {"doh.pub", "1.12.12.12"},
        {"dns.alidns.com", "223.5.5.5"}
    };
    for (size_t i = 0; i < sizeof(resolvers) / sizeof(*resolvers) && !atomic_load(cancel); ++i) {
        size_t length = doh_exchange(cfg, resolvers[i].name, resolvers[i].ip, 443, host,
                                     type, id, reply, capacity, cancel);
        if (length) {
            *via = resolvers[i].name;
            return length;
        }
    }
    return 0;
}
