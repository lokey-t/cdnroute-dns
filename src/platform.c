#include "optimizer.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#ifdef OPT_PS5
#include <stdint.h>
#include <sys/sysctl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
extern int sceNetInit(void);
extern int sceNetSetsockopt(int s, int, int, const void *, uint32_t);
extern int sceKernelSendNotificationRequest(int, void *, size_t, int);
#endif

int platform_start(void)
{
#ifdef OPT_PS5
    return sceNetInit();
#else
    return 0;
#endif
}

bool network_received(uint64_t *bytes)
{
    *bytes = 0;
#ifdef OPT_PS5
    struct ifaddrs *addresses = NULL;
    if (getifaddrs(&addresses) != 0) return false;
    bool found = false;
    for (const struct ifaddrs *i = addresses; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_LINK || !i->ifa_data ||
            !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
        const struct if_data *data = i->ifa_data;
        *bytes += data->ifi_ibytes;
        found = true;
    }
    freeifaddrs(addresses);
    return found;
#else
    return false;
#endif
}

int net_nonblock(int fd)
{
#ifdef OPT_PS5
    const int enabled = 1;
    return sceNetSetsockopt(fd, 0xffff, 0x1200, &enabled, sizeof(enabled));
#else
    int flags = fcntl(fd, F_GETFL);
    return flags < 0 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
}

void platform_notify(const char *message)
{
#ifdef OPT_PS5
    struct { char reserved[45]; char message[3075]; } request = {0};
    snprintf(request.message, sizeof(request.message), "%s", message);
    (void)sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
#else
    (void)message;
#endif
}

int64_t monotonic_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int64_t unix_s(void)
{
    return (int64_t)time(NULL);
}

int random_bytes(void *output, size_t size)
{
    unsigned char *out = output;
#ifdef OPT_PS5
    /* The SDK's arc4random seeds from the same kernel entropy source. */
    int mib[] = { CTL_KERN, KERN_ARND };
    while (size) {
        size_t n = size < 256 ? size : 256;
        size_t requested = n;
        if (sysctl(mib, 2, out, &n, NULL, 0) || n != requested) break;
        size -= n;
        out += n;
    }
    if (!size) return 0;
#endif
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    while (size) {
        ssize_t n = read(fd, out, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        size -= (size_t)n;
        out += n;
    }
    close(fd);
    return size ? -1 : 0;
}
