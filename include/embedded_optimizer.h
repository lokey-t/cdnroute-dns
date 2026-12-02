#ifndef EMBEDDED_OPTIMIZER_H
#define EMBEDDED_OPTIMIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool optimizer_attach(bool quiet);
void optimizer_detach(void);
bool optimizer_address(const char *host, unsigned type, unsigned char *raw, unsigned *ttl);

static inline bool optimizer_wire_question(const uint8_t *request, size_t end)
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
