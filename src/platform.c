/* C runtime functions that MSVC supplies and glibc does not, plus the IGRF resource. */
#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>

extern unsigned char walls_igrf_bin[];
void *walls_find_resource(int id) { (void)id; return walls_igrf_bin; }

char *_strupr(char *s) { for (char *p = s; *p; p++) *p = (char)toupper((unsigned char)*p); return s; }
char *_strlwr(char *s) { for (char *p = s; *p; p++) *p = (char)tolower((unsigned char)*p); return s; }

static const char *unix_path(const char *name)
{
    static char buf[1024];
    size_t n = strlen(name);
    if (n >= sizeof(buf) || !strchr(name, '\\')) return name;
    for (size_t i = 0; i <= n; i++) buf[i] = name[i] == '\\' ? '/' : name[i];
    return buf;
}
int walls_open(const char *name, int flags, int mode) { return open(unix_path(name), flags, mode); }
int walls_remove(const char *name) { return remove(unix_path(name)); }
