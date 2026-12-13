/* Replaces the MFC precompiled header for wallmag.cpp. */
#include "walls_compat.h"
#include "resource.h"
/* inc/gpslib.h has its extern "C" commented out; declare the C linkage before it is included. */
extern "C" {
int translate(int fromWGS84, double *latitude, double *longitude);
int DegToUTMZone(double lat, double lon);
int DegToUTMUPS(double lat, double lon, int *zone, double *x, double *y, double *conv);
int UTMUPStoDeg(int zone, double x, double y, double *lat, double *lon, double *conv);
}
