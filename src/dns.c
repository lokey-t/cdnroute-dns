#include "optimizer.h"
#include "cdn_policy.h"
#include "embedded_optimizer.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

bool valid_host(const char *host)
{
    size_t length = strlen(host), label = 0;
    if (length == 0 || length >= HOST_SIZE) return false;
    for (size_t i = 0; i < length; ++i) {
        char c = host[i];
        if (c == '.') {
            if (!label || host[i - 1] == '-') return false;
            label = 0;
        } else {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                  (c == '-' && label)) || ++label > 63) return false;
        }
    }
    return label && host[length - 1] != '-';
}

bool cdn_host(const char *host)
{
    return valid_host(host) && steam_cdn_domain(host);
}

const char *region_for(const char *host)
{
    if (strncmp(host, "cache", 5) || !steam_cdn_suffix(host, ".steamcontent.com")) return "Unknown";
    const char *dash = strchr(host, '-');
    if (!dash) return "Unknown";
    static const struct { const char *code, *region; } locations[] = {
        {"tpe", "Taiwan"}, {"hkg", "Hong Kong"}, {"tyo", "Japan"}, {"nrt", "Japan"},
        {"kix", "Japan"}, {"seo", "South Korea"}, {"sel", "South Korea"}, {"icn", "South Korea"},
        {"sgp", "Singapore"}, {"sin", "Singapore"}, {"bkk", "Thailand"},
        {"mnl", "Philippines"}, {"kul", "Malaysia"}, {"bom", "India"},
        {"maa", "India"}, {"del", "India"}, {"cgk", "Indonesia"}, {"jkt", "Indonesia"}
    };
    for (size_t i = 0; i < sizeof(locations) / sizeof(*locations); ++i)
        if (!strncmp(dash + 1, locations[i].code, 3) &&
            (isdigit((unsigned char)dash[4]) || dash[4] == '.')) return locations[i].region;
    return "Unknown";
}

bool public_address(int family, const void *raw)
{
    const unsigned char *a = raw;
    if (family == AF_INET) {
        return a[0] != 0 && a[0] != 10 && a[0] != 127 && a[0] < 224 &&
               !(a[0] == 100 && a[1] >= 64 && a[1] < 128) &&
               !(a[0] == 169 && a[1] == 254) &&
               !(a[0] == 172 && (a[1] & 240) == 16) &&
               !(a[0] == 192 && (a[1] == 168 || (a[1] == 0 && (a[2] == 0 || a[2] == 2)))) &&
               !(a[0] == 198 && (a[1] == 18 || a[1] == 19 || (a[1] == 51 && a[2] == 100))) &&
               !(a[0] == 203 && a[1] == 0 && a[2] == 113);
    }
    return family == AF_INET6 && (a[0] & 224) == 32 &&
           !(a[0] == 32 && a[1] == 1 && a[2] == 13 && a[3] == 184);
}

static unsigned u16(const unsigned char *p)
{
    return ((unsigned)p[0] << 8) | p[1];
}

static int name_at(const unsigned char *p, size_t size, size_t *offset, char *out)
{
    size_t cur = *offset, used = 0, resume = 0;
    for (int jumps = 0; cur < size;) {
        unsigned n = p[cur++];
        if (!n) {
            out[used] = 0;
            *offset = resume ? resume : cur;
            return valid_host(out) ? 0 : -1;
        }
        if ((n & 0xc0) == 0xc0) {
            if (cur == size || ++jumps > 16) return -1;
            if (!resume) resume = cur + 1;
            cur = ((n & 63) << 8) | p[cur];
            continue;
        }
        if (n > 63 || cur + n > size || used + n + (used != 0) >= HOST_SIZE) return -1;
        if (used) out[used++] = '.';
        for (unsigned i = 0; i < n; ++i) {
            unsigned c = p[cur++];
            if (c <= 32 || c >= 127 || c == '.') return -1;
            out[used++] = (char)tolower((int)c);
        }
    }
    return -1;
}

static int address_records(const unsigned char *packet, size_t length, unsigned id,
                           const char *host, unsigned type, size_t offsets[MAX_NODES])
{
    if ((type != 1 && type != 28) || length < 12 || u16(packet) != id ||
        (u16(packet + 2) & 0xfa00) != 0x8000 ||
        (u16(packet + 2) & 15) != 0 || u16(packet + 4) != 1) return -1;
    char name[HOST_SIZE], current[HOST_SIZE];
    size_t start = 12;
    if (name_at(packet, length, &start, name) || strcmp(host, name) ||
        start + 4 > length || u16(packet + start) != type || u16(packet + start + 2) != 1) return -1;
    start += 4;
    strcpy(current, name);
    int count = 0;
    unsigned records = u16(packet + 6);
    for (int depth = 0; depth < 12; ++depth) {
        char target[HOST_SIZE] = "";
        size_t offset = start;
        for (unsigned r = 0; r < records; ++r) {
            if (name_at(packet, length, &offset, name) || offset + 10 > length) return -1;
            unsigned kind = u16(packet + offset), class = u16(packet + offset + 2);
            unsigned size = u16(packet + offset + 8);
            offset += 10;
            if (offset + size > length) return -1;
            if (class == 1 && !strcmp(name, current)) {
                if (kind == 5) {
                    size_t end = offset;
                    if (target[0] || name_at(packet, length, &end, target) || end != offset + size)
                        return -1;
                } else if (kind == type) {
                    if (size != (type == 1 ? 4u : 16u) || count == MAX_NODES) return -1;
                    offsets[count++] = offset;
                }
            }
            offset += size;
        }
        if (count || !target[0]) return count && target[0] ? -1 : count;
        strcpy(current, target);
    }
    return -1;
}

int dns_answers(const unsigned char *packet, size_t length, unsigned id,
                const char *host, unsigned type, char (*ips)[IP_SIZE], int capacity)
{
    size_t offsets[MAX_NODES];
    int records = address_records(packet, length, id, host, type, offsets);
    if (records < 0) return -1;
    int family = type == 1 ? AF_INET : AF_INET6;
    int count = 0;
    for (int i = 0; i < records && count < capacity; ++i) {
        const unsigned char *address = packet + offsets[i];
        char ip[IP_SIZE];
        if (!public_address(family, address) || !inet_ntop(family, address, ip, sizeof(ip))) continue;
        bool duplicate = false;
        for (int j = 0; j < count; ++j) if (!strcmp(ips[j], ip)) duplicate = true;
        if (!duplicate) strcpy(ips[count++], ip);
    }
    return count;
}

bool optimizer_prioritize_answer(uint8_t *packet, size_t length, unsigned id, const char *host,
                                 unsigned type, const unsigned char *preferred)
{
    size_t offsets[MAX_NODES];
    int records = address_records(packet, length, id, host, type, offsets);
    if (records < 2) return false;
    int family = type == 1 ? AF_INET : AF_INET6;
    size_t size = type == 1 ? 4 : 16;
    uint8_t *first = packet + offsets[0];
    uint8_t *match = NULL;
    for (int i = 0; i < records; ++i) {
        uint8_t *address = packet + offsets[i];
        /* Swap only addresses in the same RRset with equal TTLs. */
        if (!public_address(family, address) || memcmp(first - 6, address - 6, 4)) return false;
        if (!match && !memcmp(address, preferred, size)) match = address;
    }
    if (!match || match == first) return false;
    unsigned char original[16];
    memcpy(original, first, size);
    memcpy(first, match, size);
    memcpy(match, original, size);
    return true;
}

bool dns_doh_matches(const unsigned char *packet, size_t length, const char *host, unsigned type)
{
    if (length < 12 || u16(packet) != 0 || (u16(packet + 2) & 0xfa00) != 0x8000 ||
        u16(packet + 4) != 1) return false;
    unsigned rcode = u16(packet + 2) & 15;
    if (rcode != 0 && rcode != 3) return false;
    char name[HOST_SIZE];
    size_t offset = 12;
    if (name_at(packet, length, &offset, name) || strcmp(name, host) || offset + 4 > length ||
        u16(packet + offset) != type || u16(packet + offset + 2) != 1) return false;
    size_t offsets[MAX_NODES];
    return rcode == 3 || address_records(packet, length, 0, host, type, offsets) >= 0;
}

size_t dns_query_packet(unsigned char *data, const char *host, unsigned id, unsigned type)
{
    memset(data, 0, 12);
    data[0] = (unsigned char)(id >> 8);
    data[1] = (unsigned char)id;
    data[2] = 1;
    data[5] = 1;
    size_t used = 12;
    while (*host) {
        const char *dot = strchr(host, '.');
        if (!dot) dot = host + strlen(host);
        size_t n = (size_t)(dot - host);
        data[used++] = (unsigned char)n;
        memcpy(data + used, host, n);
        used += n;
        host = *dot ? dot + 1 : dot;
    }
    data[used++] = 0;
    data[used++] = 0;
    data[used++] = (unsigned char)type;
    data[used++] = 0;
    data[used++] = 1;
    return used;
}

static int send_query(const char *resolver, const unsigned char *query, size_t size)
{
    struct sockaddr_in v4 = {0};
    struct sockaddr_in6 v6 = {0};
    struct sockaddr *address;
    socklen_t length;
    int family;
    if (inet_pton(AF_INET, resolver, &v4.sin_addr) == 1) {
        v4.sin_family = family = AF_INET;
        v4.sin_port = htons(53);
#ifdef OPT_PS5
        v4.sin_len = sizeof(v4);
#endif
        address = (struct sockaddr *)&v4;
        length = sizeof(v4);
    } else {
        if (inet_pton(AF_INET6, resolver, &v6.sin6_addr) != 1) return -1;
        v6.sin6_family = family = AF_INET6;
        v6.sin6_port = htons(53);
#ifdef OPT_PS5
        v6.sin6_len = sizeof(v6);
#endif
        address = (struct sockaddr *)&v6;
        length = sizeof(v6);
    }
    int fd = socket(family, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    if (net_nonblock(fd) || connect(fd, address, length) || send(fd, query, size, 0) != (ssize_t)size) {
        close(fd);
        return -1;
    }
    return fd;
}

static int lookup_resolvers(const Config *cfg, const char *primary, const char *host, int family,
                            char (*ips)[IP_SIZE], int capacity, const atomic_bool *cancel)
{
    unsigned char query[272], packet[4096];
    uint16_t id;
    if (random_bytes(&id, sizeof(id))) return 0;
    unsigned type = family == AF_INET ? 1 : 28;
    size_t size = dns_query_packet(query, host, id, type);
    struct pollfd fds[MAX_RESOLVERS];
    int resolver_count = primary ? 1 : cfg->dns_count;
    int open_fds = 0, count = 0;
    for (int i = 0; i < resolver_count; ++i) {
        int fd = send_query(primary ? primary : cfg->dns[i], query, size);
        fds[i] = (struct pollfd){ .fd = fd, .events = POLLIN };
        if (fd >= 0) ++open_fds;
    }
    int64_t until = monotonic_ms() + 1200;
    while (open_fds && count < capacity && !atomic_load(cancel) && monotonic_ms() < until) {
        int rc = poll(fds, (nfds_t)resolver_count, 100);
        if (rc < 0 && errno != EINTR) break;
        if (rc <= 0) continue;
        for (int i = 0; i < resolver_count; ++i) {
            if (!fds[i].revents || fds[i].fd < 0) continue;
            ssize_t n = recv(fds[i].fd, packet, sizeof(packet), 0);
            char found[MAX_NODES][IP_SIZE];
            int got = n > 0 ? dns_answers(packet, (size_t)n, id, host, type, found, MAX_NODES) : -1;
            if (got < 0 && (fds[i].revents & POLLIN)) continue;
            close(fds[i].fd);
            fds[i].fd = -1;
            --open_fds;
            for (int j = 0; j < got && count < capacity; ++j) {
                bool duplicate = false;
                for (int k = 0; k < count; ++k) if (!strcmp(ips[k], found[j])) duplicate = true;
                if (!duplicate) strcpy(ips[count++], found[j]);
            }
        }
    }
    for (int i = 0; i < resolver_count; ++i) if (fds[i].fd >= 0) close(fds[i].fd);
    return count;
}

int dns_lookup(const Config *cfg, const char *host, int family,
               char (*ips)[IP_SIZE], int capacity, const atomic_bool *cancel)
{
    if (!valid_host(host) || capacity <= 0 || atomic_load(cancel)) return 0;
    if (cfg->steam_doh && steam_protected_dns(host)) {
        uint8_t reply[4096];
        const char *via;
        unsigned type = family == AF_INET ? 1 : 28;
        size_t length = steam_doh_query(cfg, host, type, 0, reply, sizeof(reply), cancel, &via);
        if (length) {
            int count = dns_answers(reply, length, 0, host, type, ips, capacity);
            return count > 0 ? count : 0;
        }
        if (atomic_load(cancel)) return 0;
    }
    if (cfg->steam_primary_dns[0] && steam_download_dns(host)) {
        int count = lookup_resolvers(cfg, cfg->steam_primary_dns, host, family, ips, capacity, cancel);
        if (count || atomic_load(cancel)) return count;
    }
    return lookup_resolvers(cfg, NULL, host, family, ips, capacity, cancel);
}
