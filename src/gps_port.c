// The two sources of GPS data: a Garmin receiver on a serial port (replaces winasync.c), or points read from a file.
#include "gps.h"
#include <errno.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include "gps_port.h"
#undef getID
#undef getGPSTime
#undef getWaypoints
#undef getTrack

typedef struct { int uTrkDist, uLimitDist; char name[16]; } GPS_AREA;
int PASCAL gps_Import(LPCSTR wpj, GPS_AREA *area, UINT flags, LPFN_GPS_CB cb);
LPSTR PASCAL gps_ErrMsg(int code);
extern char gps_errmsg[128];
extern BOOL bWptAlt, bTrkAlt;
void byebye(INTTYP rt);
void set_record_icon(void);
void get_datetime_str(void);
void getID(void);
void getGPSTime(void);
void getWaypoints(void);
void getTrack(void);

static const GpsSource *src;
static int fd = -1;
static struct termios saved;

static void failed(void) { snprintf(gps_errmsg, 128, "%.90s: %s", src->port, strerror(errno)); byebye(-1); }
int AsyncInit(int port)
{
    if (!src->port) return 0;
    fd = open(src->port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) failed();
    if (tcgetattr(fd, &saved)) { int e = errno; close(fd); errno = e; failed(); }
    return 0;
}
void AsyncSet(int baud, int size, int stop, int parity)   // always 9600 baud, 8N1
{
    struct termios t;
    if (!src->port) return;
    t = saved;
    cfmakeraw(&t);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_cflag &= ~(CSTOPB | CRTSCTS);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    cfsetspeed(&t, B9600);
    if (tcsetattr(fd, TCSANOW, &t)) failed();
    tcflush(fd, TCIOFLUSH);
}
void AsyncStop(void)
{
    if (fd < 0) return;
    tcsetattr(fd, TCSANOW, &saved);
    close(fd);
    fd = -1;
}
void AsyncOut(unsigned char *msg, int count)
{
    while (count > 0) {
        int n = write(fd, msg, count);
        if (n < 0 && errno == EAGAIN) { struct pollfd p = {fd, POLLOUT, 0}; if (poll(&p, 1, 3000) > 0) continue; }
        if (n <= 0) byebye(GPS_ERR_PORTOUT);
        msg += n;
        count -= n;
    }
}
int AsyncInStat(void)
{
    struct pollfd p = {fd, POLLIN, 0};
    if (poll(&p, 1, 20) <= 0) return 0;
    if (p.revents & POLLIN) return 1;
    snprintf(gps_errmsg, 128, "%.90s: the connection was lost", src->port);
    byebye(-1);
    return 0;
}
int AsyncIn(void) { unsigned char c = 0; return read(fd, &c, 1) == 1 ? c : 1000; }
int AsyncOutStat(void) { return 0; }

void source_getID(void)
{
    int i;
    if (src->port) { getID(); return; }
    bWptAlt = bTrkAlt = 0;
    for (i = 0; i < src->count; i++) if (src->points[i].up < 1e24f) { if (src->points[i].type == 'W') bWptAlt = 1; else bTrkAlt = 1; }
}
void source_getGPSTime(void)
{
    time_t t = time(NULL);
    struct tm *u = gmtime(&t);
    if (src->port) { getGPSTime(); return; }
    record.year = u->tm_year + 1900; record.monthn = u->tm_mon + 1; record.dayofmonth = u->tm_mday;
    record.ht = u->tm_hour; record.mt = u->tm_min; record.st = u->tm_sec;
    get_datetime_str();
}
static void points(int waypoints)
{
    int i;
    for (i = 0; i < src->count; i++) {
        const GpsPoint *p = src->points + i;
        if ((p->type == 'W') != waypoints) continue;
        set_record_icon();
        record.type = p->type;
        strcpy(record.ident, p->name);
        strcpy(record.comment, p->comment);
        record.la = p->lat;
        record.lo = p->lon;
        record.altitude = p->up < 1e24f ? p->up : NO_ALTITUDE;
        record.year = p->year; record.monthn = p->month; record.dayofmonth = p->day;
        record.ht = p->hour; record.mt = p->minute; record.st = p->second;
        if (waypoints) push_waypoint();
        else push_track();
    }
}
void source_getWaypoints(void) { if (src->port) getWaypoints(); else points(1); }
void source_getTrack(void) { if (src->port) getTrack(); else points(0); }

static int PASCAL progress(LPCSTR msg) { return 0; }

const char *gps_project(const char *wpj, const GpsSource *source)
{
    GPS_AREA area;
    int e;
    src = source;
    memset(&area, 0, sizeof(area));
    area.uTrkDist = source->trackBreak;
    area.uLimitDist = source->nearName ? source->nearDistance : -1;
    if (source->nearName) strncpy(area.name, source->nearName, 15);
    e = gps_Import(wpj, &area, (source->waypoints ? 16 : 0) + (source->tracks ? 32 : 0) + (source->csv ? 128 : 0), progress);
    return e ? gps_ErrMsg(e) : 0;
}
