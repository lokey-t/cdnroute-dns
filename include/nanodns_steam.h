#ifndef NANODNS_STEAM_H
#define NANODNS_STEAM_H

#include <arpa/inet.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cdn_policy.h"

#ifndef STEAM_RULE_PATH
#define STEAM_RULE_PATH "/data/steam-cdn-optimizer/active.rules"
#endif

/* New file descriptors see a whole file after each rename. Invalid or expired
 * rules fall through to nanoDNS's existing upstream behavior. */
static bool steam_rule_lookup(const char *domain, unsigned qtype, unsigned char *raw,
                              unsigned *ttl)
{
    if ((qtype != 1 && qtype != 28) || !steam_cdn_domain(domain)) return false;
    time_t now = time(NULL);
    if (now <= 1600000000) return false;
    int fd = open(STEAM_RULE_PATH, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size > 24576) {
        close(fd);
        return false;
    }
    FILE *file = fdopen(fd, "r");
    if (!file) {
        close(fd);
        return false;
    }
    bool found = false;
    char line[360];
    while (fgets(line, sizeof(line), file)) {
        char date[24], name[254], ip[46], extra, *end;
        if (!strchr(line, '\n') ||
            sscanf(line, "%23[0-9] %253s %45s %c", date, name, ip, &extra) != 3 ||
            strcmp(name, domain)) continue;
        errno = 0;
        long long expires = strtoll(date, &end, 10);
        if (errno || *end || expires <= now || expires - now > 90000) continue;
        if (inet_pton(qtype == 1 ? AF_INET : AF_INET6, ip, raw) != 1) continue;
        if ((qtype == 1 && (raw[0] == 0 || raw[0] == 127 || raw[0] >= 224)) ||
            (qtype == 28 && (raw[0] & 224) != 32)) continue;
        *ttl = expires - now < 15 ? (unsigned)(expires - now) : 15;
        found = true;
        break;
    }
    fclose(file);
    return found;
}

static bool steam_wire_question(const uint8_t *request, size_t end)
{
    size_t at = 12;
    while (at + 4 < end) {
        unsigned n = request[at++];
        if (n == 0) return at + 4 == end;
        if (n > 63 || at + n + 4 >= end) return false;
        at += n;
    }
    return false;
}

#endif
