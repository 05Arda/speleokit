# Corrections to the LRUD handling of Walls32/wall-srv.cpp, applied to a copy while building.

# 1. A bisector LRUD waited in lruddat for the next shot. Until then a wall shot, an LRUD-only line or #UNITS LRUD= erased it,
#    a vertical shot made Walls drop it, and any other shot was averaged in even if it started somewhere else.
#    Now it is handed over at once, marked; src/engine.cpp finds the direction when it knows all shots of the survey.
/^static BOOL bGenUTM, bUseDates/i\
int walls_lrud_bisect; /* CORRECTED: 1 bisector at the To station, 2 at the From station */
s/bLrudPending = 3;/walls_lrud_bisect = u->lrudmeth == LRUD_FB ? 2 : 1; \/\/ CORRECTED/
s/if (u->lrudmeth == LRUD_FB) {/if (walls_lrud_bisect = 2, u->lrudmeth == LRUD_FB) { \/\/ CORRECTED/
s/^\(\t*\)lruddat.az = get_az_bisector(lruddat.az, get_lrud_degrees(pLastTo->az));/\1; \/\/ CORRECTED/

# 2. Up and down were dropped where left and right are both zero.
s/if (lruddat.az == LRUD_BLANK && (lruddat.dim\[0\] || lruddat.dim\[1\])) {/const BOOL given = lruddat.az != LRUD_BLANK; if (!given) { \/\/ CORRECTED/

# 3. A facing azimuth given as fifth value is a compass reading like any other: it needs declination and grid convergence.
/if (!bLrudPending && lruddat.az != LRUD_BLANK) {/i\
	if (given) { /* CORRECTED */ double f = fmod(lruddat.az + u->declination - (bGenUTM ? u->gridnorth : 0), 360.0); lruddat.az = (float)(f < 0 ? f + 360 : f); }

# 4. Wall shots have a variable of their own, and one measured from the wall to the station has its height turned around too.
/memcpy(lruddat.nam, pVec->nam\[iSpray\]/,/srv_CB(FCN_LRUD/{
s/lruddat/spray/g
s/memcpy(spray.nam/static SRV_LRUD spray; spray.lineno = nLines; \/* CORRECTED *\/ &/
s/if (iSpray) az -= PI;/if (iSpray) { az -= PI; z = -z; } \/\/ CORRECTED/
}
