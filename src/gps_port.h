// GPS data for the original Walls module that writes the project (Walls32/wallgps/wallgps.c).
#ifndef SPELEOKIT_GPS_PORT_H
#define SPELEOKIT_GPS_PORT_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char type;                       /* W waypoint, N first point of a track, T further point */
    char name[41], comment[51];
    double lat, lon;
    float up;                        /* above 1e24: unknown */
    int year, month, day, hour, minute, second;   /* UTC; month 0: unknown */
} GpsPoint;
typedef struct {
    const char *port;                /* serial device, or 0 to take points */
    const GpsPoint *points;
    int count;
    int waypoints, tracks, csv;      /* what to write */
    int trackBreak;                  /* metres */
    const char *nearName;            /* only what lies within nearDistance metres of this waypoint, or 0 */
    int nearDistance;
} GpsSource;
const char *gps_project(const char *wpj, const GpsSource *source);   /* 0, or what went wrong */
#ifdef __cplusplus
}
#endif
#endif
