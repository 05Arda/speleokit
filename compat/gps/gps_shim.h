/* What the original GPS module (Walls32/wallgps: wallgps.c, garmin.c, gpsutil.c) needs from Windows. */
#ifndef GPS_SHIM_H
#define GPS_SHIM_H
#include "walls_compat.h"
#include "win32_shim.h"
#undef fopen
FILE *gps_fopen(const char *name, const char *mode);   /* text mode writes CR-LF */
#define fopen gps_fopen
#undef MAX_PATH
#include <time.h>
#include <trx_str.h>
#define CDECL
#define DLLExport
#define MAX_PATH 4096
#define __time64_t long long
#define BYTESIZE 8
#define ONESTOPBIT 0
#define NOPARITY 0
#define _tzset tzset
#define _strdup strdup
#define getopt gps_getopt   /* gps.h declares its own */
struct _timeb { long long time; unsigned short millitm; };
static inline void _ftime(struct _timeb *t) { struct timespec s; clock_gettime(CLOCK_REALTIME, &s); t->time = s.tv_sec; t->millitm = (unsigned short)(s.tv_nsec / 1000000); }
/* wallgps.c asks these; src/gps_port.c takes the answers from a receiver (garmin.c) or from a file. */
#ifdef GPS_MAIN
#define getID source_getID
#define getGPSTime source_getGPSTime
#define getWaypoints source_getWaypoints
#define getTrack source_getTrack
#endif
#endif
