#ifndef SLIDELAB_CONFIGFILE_H
#define SLIDELAB_CONFIGFILE_H
#include <stddef.h>

/* Shared plumbing for small per-user files (calibration, settings, key bindings). No SDL. */

/* Directory for user files: $SLIDELAB_CONFIG_DIR, else $XDG_CONFIG_HOME/slidelab, else ~/.config/slidelab.
 * Returns 0, or -1 if none can be determined or it does not fit. */
int   config_dir_path(char *out, size_t cap);

/* "<dir>/<name>", dir NULL = config_dir_path(). Returns 0, or -1 on failure / truncation. */
int   config_file_path(const char *dir, const char *name, char *out, size_t cap);

/* Whole file into a NUL-terminated malloc'd buffer (caller frees). NULL if missing/unreadable/too big
 * (*err_missing = 1 when the file simply does not exist). */
char *config_read_text(const char *path, long max_bytes, int *err_missing);

/* Creates parent directories, writes "<path>.tmp", then renames over path. Returns 0 or -1 (err filled). */
int   config_write_text(const char *path, const char *text, char *err, size_t errcap);
#endif
