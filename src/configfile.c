#define _POSIX_C_SOURCE 200809L      /* mkdir() under -std=c99 */
#include "configfile.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir((p), 0755)
#endif

static int fail(char *err, size_t cap, const char *fmt, const char *arg)
{
    if (err && cap) snprintf(err, cap, fmt, arg ? arg : "");
    return -1;
}

int config_dir_path(char *out, size_t cap)
{
    const char *e;
    int n;
    if ((e = getenv("SLIDELAB_CONFIG_DIR")) && *e) n = snprintf(out, cap, "%s", e);
    else if ((e = getenv("XDG_CONFIG_HOME")) && *e) n = snprintf(out, cap, "%s/slidelab", e);
    else if ((e = getenv("HOME")) && *e) n = snprintf(out, cap, "%s/.config/slidelab", e);
    else return -1;
    return n >= 0 && (size_t)n < cap ? 0 : -1;
}

int config_file_path(const char *dir, const char *name, char *out, size_t cap)
{
    char base[600];
    int n;
    if (dir) snprintf(base, sizeof base, "%s", dir);
    else if (config_dir_path(base, sizeof base) != 0) return -1;
    n = snprintf(out, cap, "%s/%s", base, name);
    return n >= 0 && (size_t)n < cap ? 0 : -1;
}

char *config_read_text(const char *path, long max_bytes, int *err_missing)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    if (err_missing) *err_missing = 0;
    if (!f) { if (err_missing) *err_missing = (errno == ENOENT); return NULL; }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0 || len > max_bytes) { fclose(f); return NULL; }
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) { free(buf); fclose(f); return NULL; }
    buf[len] = '\0';
    fclose(f);
    return buf;
}

static int make_dirs(const char *path)
{
    char tmp[700];
    size_t i, n = strlen(path);
    if (n >= sizeof tmp) return -1;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (MKDIR(tmp) != 0 && errno != EEXIST) return -1;
            tmp[i] = '/';
        }
    }
    return 0;
}

int config_write_text(const char *path, const char *text, char *err, size_t errcap)
{
    char tmp[720];
    FILE *f;
    int ok;
    if (strlen(path) + 5 >= sizeof tmp) return fail(err, errcap, "path too long%s", NULL);
    if (strchr(path, '/') && make_dirs(path) != 0) return fail(err, errcap, "cannot create directory for %s", path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return fail(err, errcap, "cannot write %s", tmp);
    ok = fputs(text, f) >= 0;
    if (fclose(f) != 0) ok = 0;                 /* always close, also after a failed write */
    if (!ok) { remove(tmp); return fail(err, errcap, "write error %s", tmp); }
#ifdef _WIN32
    remove(path);
#endif
    if (rename(tmp, path) != 0) { remove(tmp); return fail(err, errcap, "cannot replace %s", path); }
    return 0;
}
