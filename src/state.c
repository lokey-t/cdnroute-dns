#include "optimizer.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

void state_path(const App *app, const char *name, char *out, size_t size)
{
    snprintf(out, size, "%s/%s", app->data, name);
}

static int ensure_directory(const char *path)
{
    struct stat st;
    if (mkdir(path, 0755) == 0) return 0;
    if (errno == EEXIST && lstat(path, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    return -1;
}

int state_open(App *app)
{
    char path[600];
    if (ensure_directory(app->data) < 0) return -1;
    state_path(app, "backup", path, sizeof(path));
    if (ensure_directory(path) < 0) return -1;
    state_path(app, "instance.lock", path, sizeof(path));
    int fd = open(path, O_NOFOLLOW | O_CREAT | O_RDWR, 0600);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int atomic_write(const char *path, const void *data, size_t size)
{
    char tmp[768];
    if (snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path) >= (int)sizeof(tmp)) return -1;
    int fd = mkstemp(tmp);
    if (fd < 0) return -1;
    const char *cursor = data;
    bool ok = true;
    while (size) {
        ssize_t n = write(fd, cursor, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        cursor += n;
        size -= (size_t)n;
    }
    if (ok && fsync(fd) != 0) ok = false;
    if (close(fd) != 0) ok = false;
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

char *read_file(const char *path, size_t max, size_t *length)
{
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uint64_t)st.st_size > max) {
        close(fd);
        return NULL;
    }
    size_t size = (size_t)st.st_size;
    char *data = malloc(size + 1);
    if (!data) { close(fd); return NULL; }
    size_t left = size;
    while (left) {
        ssize_t n = read(fd, data + size - left, left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { free(data); close(fd); return NULL; }
        left -= (size_t)n;
    }
    close(fd);
    data[size] = 0;
    if (length) *length = size;
    return data;
}

cJSON *json_read(const char *path, size_t max)
{
    size_t size;
    char *data = read_file(path, max, &size);
    if (!data) return NULL;
    cJSON *value = memchr(data, 0, size) ? NULL : cJSON_ParseWithLengthOpts(data, size + 1, NULL, 1);
    free(data);
    return value;
}

int json_write(const App *app, const char *name, const cJSON *value)
{
    char path[600];
    state_path(app, name, path, sizeof(path));
    char *data = cJSON_PrintUnformatted(value);
    if (!data) return -1;
    int rc = atomic_write(path, data, strlen(data));
    cJSON_free(data);
    return rc;
}

void log_event(App *app, const char *format, ...)
{
    char path[600], old[600];
    state_path(app, "optimizer.log", path, sizeof(path));
    state_path(app, "optimizer.log.1", old, sizeof(old));
    pthread_mutex_lock(&app->log_mutex);
    struct stat st;
    if (lstat(path, &st) == 0 && st.st_size >= 128 * 1024) (void)rename(path, old);
    int fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0600);
    FILE *file = fd < 0 ? NULL : fdopen(fd, "a");
    if (file) {
        va_list args;
        fprintf(file, "%lld ", (long long)unix_s());
        va_start(args, format);
        vfprintf(file, format, args);
        va_end(args);
        fputc('\n', file);
        fclose(file);
    } else if (fd >= 0) {
        close(fd);
    }
    pthread_mutex_unlock(&app->log_mutex);
}
