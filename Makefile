# Builds the original Walls engine sources (unmodified) into a command line tool.
# Needs clang with 32-bit (multilib) support: the engine is 32-bit x86 code.
CC      = clang
CXX     = clang++
# The original Walls sources: the submodule walls/, or the parent directory if this is a folder inside them.
R       = $(if $(wildcard walls/Walls32/wall-srv.cpp),walls,..)
B       = build

# The engine uses MSVC inline assembly that addresses registers and stack freely.
COMMON  = -m32 -O2 -fms-extensions -fasm-blocks -fomit-frame-pointer -fno-pic -fno-strict-aliasing \
          -fno-stack-protector -I$(B)/gen -Icompat -idirafter $(B)/alias -include walls_compat.h
# Warnings inside the old engine sources are not actionable without editing them.
QUIET   = -w -Wno-incompatible-pointer-types -Wno-incompatible-function-pointer-types \
          -Wno-int-conversion -Wno-implicit-function-declaration -Wno-implicit-int
# -fcommon: MSVC merges tentative definitions shared between C files (e.g. M in wallnet).
CFLAGS  = $(COMMON) -std=gnu89 -fcommon
CXXFLAGS= $(COMMON) -std=gnu++14

HDRS     = $(wildcard compat/*.h)

ENGINE_C = $(addprefix trx_str/,cfg julian mergekey stcext trxbins trxcap trxstrcmpc trxstrcmpp trx_rev trx_str) \
           $(basename $(patsubst $(R)/%,%,$(wildcard $(R)/dbf_file/*.c $(R)/trx_file/*.c $(R)/Walls32/wallnet/*.c))) \
           $(addprefix trx_csh/,cshalloc csherrc dos_io) \
           $(addprefix Walls32/gpslib/,datum dms latlong tm ups utm)
ENGINE_CXX = Walls32/wallnet/wnetlnk Walls32/wall-srv Walls32/wallmag


# Export and import modules. Each was a DLL, so their entry points share names: give every module its own.
MODULES   = wall-exp wall-shp wallsvg wall-wrl wallisef wallcss utility
MODOBJS   = $(MODULES:%=$(B)/mod/%.o)
ZLIB      = adler32 compress crc32 deflate gzclose gzlib gzread gzwrite inffast inflate inftrees trees zutil
EXPAT     = xmlparse xmlrole xmltok
GEOREF    = datum dms latlong tm ups utm
LIBOBJS   = $(ZLIB:%=$(B)/zlib/%.o) $(EXPAT:%=$(B)/expat/%.o) $(GEOREF:%=$(B)/georef/%.o)
WIN32     = -Icompat/mfc -I$(R)/expatlib_2010-10-10 -I$(R)/zlib-1.2.8 -DXML_STATIC -include windows.h

# Export and report code of the application itself. It is written against MFC views; compat/review/review_shim.h
# replaces those, so every application header these files include is an empty stub in $(B)/review.
REVIEW    = Gradient expshp expwrl expsef lrudshp hull2d plotlrud seglist ntfile seghier
REVOBJS   = $(REVIEW:%=$(B)/review/%.o)
STUBS     = stdafx walls prjdoc prjview segview plotview compview compile expavdlg svgadv ExpSvgDlg SvgProc magdlg \
            expsefd statdlg filebuf listdlg dragdrop
REVFLAGS  = -fms-compatibility -fms-compatibility-version=19 -fgnuc-version=4.2.1 $(COMMON) -Icompat/mfc -Icompat/review \
            -include windows.h -include review_shim.h

OBJS = $(ENGINE_C:%=$(B)/c/%.o) $(ENGINE_CXX:%=$(B)/cxx/%.o) $(B)/platform.o $(B)/win32_shim.o $(B)/model_data.o \
       $(MODOBJS) $(LIBOBJS) $(REVOBJS) $(B)/gps/gps.o

APP = $(addprefix $(B)/app/,project.o engine.o main.o review.o output.o export.o kml.o edit.o geo.o shape.o halls.o smooth.o natural.o settings.o formations.o survex.o map.o sheet.o detail.o style.o cuts.o cutplaces.o cutfill.o model.o render.o gps.o)

$(B)/speleokit: $(APP) $(OBJS)
	$(CXX) -m32 -static -pthread -o $@ $(APP) $(OBJS)

$(B)/mod/wall-exp.o: SRC = $(R)/Walls32/wallexp/wall-exp.cpp
$(B)/mod/wall-shp.o: SRC = $(R)/Walls32/wallshp/wall-shp.cpp
$(B)/mod/wallsvg.o:  SRC = $(R)/Walls32/wallsvg/wallsvg.cpp
$(B)/mod/wall-wrl.o: SRC = $(R)/Walls32/wall-wrl.cpp
$(B)/mod/wallisef.o: SRC = $(R)/Walls32/wallsef/wallisef.cpp
$(B)/mod/wallcss.o:  SRC = $(R)/Walls32/wallcss/wallcss.cpp
$(B)/mod/utility.o:  SRC = $(R)/Walls32/wallcss/utility.cpp
$(B)/mod/wall-exp.o: MODNAME = sefexp
$(B)/mod/wall-shp.o: MODNAME = shp
$(B)/mod/wallsvg.o:  MODNAME = svg
$(B)/mod/wall-wrl.o: MODNAME = wrl
$(B)/mod/wallisef.o: MODNAME = sefimp
$(B)/mod/wallcss.o:  MODNAME = css
$(B)/mod/utility.o:  MODNAME = util
# Compiled from a copy next to which no MFC stdafx.h exists. FIX only adds casts: MSVC converts string
# literals to char* and void* where the C++ standard does not. wall-wrl.cpp also needs a standard va_list.
$(B)/mod/%.o: FIX = -e ''
# wall-exp.cpp has its own variant of the wall-srv.cpp parser: hide everything but its entry point.
$(B)/mod/wall-exp.o: LOCALIZE = objcopy --keep-global-symbol=sefexp_Export $@
$(B)/mod/wallisef.o: FIX = -e 's/bookname : "PROJECT"/bookname : (char *)"PROJECT"/' \
  -e 's/dirnest ? "8" : "3"/(char *)(dirnest ? "8" : "3")/' -e 's/cfg_argv\[1\] : "";/cfg_argv[1] : (char *)"";/'
$(B)/mod/wall-wrl.o: FIX = -e 's/LPSTR marker = .*;/va_list marker; va_start(marker, format);/'
# Walls unloads wallsvg.dll after each use; its variables get their own sections so that they can be reset.
$(B)/mod/wallsvg.o: FIX = -e '1i\#pragma clang section bss="svgbss" data="svgdata"' -e 's/SHP_STATUSMSG, "")/SHP_STATUSMSG, (LPVOID)"")/' \
  -e 's/^static SVG_VIEWFORMAT \*pSVG;/& extern double walls_profile;/' -e 's/OUTS(" Plan: ");/OUTS(walls_profile >= 0 ? " Profile: " : " Plan: ");/' \
  -e 's/OUTS(fltstr(pSVG->view, 6));/OUTS(fltstr(walls_profile >= 0 ? walls_profile : pSVG->view, 6));/' \
  -e 's/strstr(refbuf, " Plan: ")/strstr(refbuf, walls_profile >= 0 ? " Profile: " : " Plan: ")/' -e 's/sscanf(p + 7, "%lf Scale/sscanf(strchr(p, 0x3a) + 1, "%lf Scale/' \
  -e 's/^\t*mrgViewA \*= U_DEGREES;/if (walls_profile >= 0) { if (fabs(mrgViewA - walls_profile) > 0.01) return SVG_ERR_REFFORMAT; mrgViewA = 0; }\n&/'
# As in the release build of Walls, ASSERT does nothing in the code that came from the application and its DLLs.
$(MODOBJS) $(REVOBJS): COMMON += -DNDEBUG
$(MODOBJS): Makefile $(B)/alias/.stamp $(B)/gen/trx_type.h $(wildcard compat/*.h compat/mfc/*.h)
	@mkdir -p $(@D) $(B)/gen
	tr -d '\r' < $(SRC) | sed $(FIX) > $(B)/gen/$(notdir $(SRC))
	@test $$(grep -c walls_profile $(B)/gen/$(notdir $(SRC))) = $(if $(filter svg,$(MODNAME)),5,0) || { echo "the changes to $(notdir $(SRC)) do not fit this version"; exit 1; }
	$(CXX) $(WIN32) -fms-compatibility -fms-compatibility-version=19 -fgnuc-version=4.2.1 $(COMMON) -std=gnu++98 $(QUIET) $(if $(filter css util,$(MODNAME)),-DWALLS_MODULE_UTILITY -I$(R)/Walls32/wallcss) \
	  -I$(dir $(SRC)) -DExport=$(MODNAME)_Export -DErrMsg=$(MODNAME)_ErrMsg -DImport=$(MODNAME)_Import \
	  -c $(B)/gen/$(notdir $(SRC)) -o $@
	$(LOCALIZE)

# Only a part of two files is free of drawing code.
$(B)/review/plotlrud.o: CUT = /^static apfcn_v PlotFan/,$$d
$(B)/review/seghier.o:  CUT = /^void CSegListNode::InitHorzExtent/,$$d
$(B)/review/seghier.o:  CUT += ; s/pNode->Title() : ""/pNode->Title() : (char *)""/
# Walls copies prefixes of up to 26 characters into fields of 10: use a version that keeps to the field.
$(B)/review/expshp.o:   CUT = s/CSegView::GetPrefix(/getShortPrefix(/; s/pData = EXP_/pData = (LPVOID)EXP_/
# Profile views: stations get their place on the page as coordinates, and up and down are drawn instead of left and right.
$(B)/review/expshp.o:   CUT += ; s/memcpy(xyz, pPLT->xyz, 3 \* sizeof(double));/& if (bProfile) profileCoords(xyz);/; \
  s/VERIFY(!ixSEG.GetRec(&lrud, ixSEG.SizRec()));/& if (bProfile) { if (profileLrud(lrud, xy, pL)) break; continue; }/
$(B)/review/expshp.o:   MUST = profileCoords profileLrud
# The colors, without the code that draws them on the screen.
$(B)/review/Gradient.o: CUT = s/"Gradient.h"/"gradient.h"/; /^void CGradient::Make8BitPalette/,/^}/d; /^void CGradient::MakePalette/,/^}/d; /^void CGradient::FillRect/,/^}/d
$(B)/review/%.o: $(R)/Walls32/%.cpp Makefile $(B)/alias/.stamp $(B)/gen/trx_type.h $(wildcard compat/*.h compat/mfc/*.h compat/review/*.h)
	@mkdir -p $(@D)
	@for h in $(STUBS); do : > $(@D)/$$h.h; done
	sed '$(CUT)' $< > $(@D)/$*.cpp
	@for w in $(MUST); do grep -q $$w $(@D)/$*.cpp || { echo "the changes to $*.cpp do not fit this version"; exit 1; }; done
	$(CXX) $(REVFLAGS) -std=gnu++98 $(QUIET) -c $(@D)/$*.cpp -o $@

$(B)/app/review.o: src/review.cpp src/review.h src/app.h $(B)/gen/strings.inc $(B)/alias/.stamp $(B)/gen/trx_type.h \
                   $(wildcard compat/*.h compat/mfc/*.h compat/review/*.h)
	@mkdir -p $(@D)
	$(CXX) $(REVFLAGS) -std=gnu++14 -w -c $< -o $@

# Messages and report formats: the string table of the Walls resource file.
$(B)/gen/strings.inc: $(R)/Walls32/Walls.rc $(R)/Walls32/resource.h src/strings.awk
	@mkdir -p $(@D)
	tr -d '\r' < $(R)/Walls32/resource.h | cat - $(R)/Walls32/Walls.rc | tr -d '\r' | awk -f src/strings.awk > $@

$(B)/gen/viewer.inc: src/viewer.html
	@mkdir -p $(@D)
	(printf 'R"~~~('; cat $<; printf ')~~~"\n') > $@
$(B)/app/model.o: $(B)/gen/viewer.inc

# The GPS download: one object in which only the entry point is visible. Changes: no signal handlers; % in project names;
# tracks were dated a day early; southern hemisphere: northings count from -10000 km and the zone is negative, as elsewhere in Walls.
$(B)/gps/gps.o: $(addprefix $(R)/Walls32/wallgps/,wallgps.c garmin.c gpsutil.c gps.h) src/gps_port.c src/gps_port.h Makefile $(wildcard compat/gps/*.h) $(B)/alias/.stamp $(B)/gen/trx_type.h
	@mkdir -p $(@D)
	for f in wallgps garmin gpsutil; do tr -d '\r' < $(R)/Walls32/wallgps/$$f.c | sed -e '/^\tsignal(SIG/d' -e 's/fprintf(fpprj, buf);/fputs(buf, fpprj);/' \
	  -e 's/PrjWrite(PRJ_CFG_NAME, buf);/PrjWrite(PRJ_CFG_NAME, "%s", buf);/' -e 's/\*y = 10000000.0 - \*y;/*y = 10000000.0 + *y;/' \
	  -e 's/jb - jd - (30.6001 \* je)/jb - jd - (long)(30.6001 * je)/' \
	  -e 's/^\t\tatoi(zoneList\[z\]),/\t\t(zd->la.bNeg ? -1 : 1) * atoi(zoneList[z]),/' > $(@D)/$$f.c; done
	@test $$(cat $(@D)/wallgps.c $(@D)/gpsutil.c | grep -c 'bNeg ? -1\|fputs(buf, fpprj)\|NAME, "%s"\|10000000.0 + \|(long)(30.6001\|signal(') = 5 || { echo 'the changes to wallgps.c do not fit this version'; exit 1; }
	cp src/gps_port.c $(@D)/port.c
	for f in wallgps garmin gpsutil port; do $(CC) $(CFLAGS) $(QUIET) -Icompat/gps -idirafter $(R)/Walls32/wallgps -Isrc -include gps_shim.h $$([ $$f = wallgps ] && echo -DGPS_MAIN) \
	  -DImport=gps_Import -DErrMsg=gps_ErrMsg -c $(@D)/$$f.c -o $(@D)/$$f.part || exit 1; done
	ld -r -m elf_i386 -d -o $@ $(@D)/wallgps.part $(@D)/garmin.part $(@D)/gpsutil.part $(@D)/port.part
	objcopy --keep-global-symbol=gps_project $@

$(B)/zlib/%.o: $(R)/zlib-1.2.8/%.c
	@mkdir -p $(@D)
	$(CC) -m32 -O2 -fno-pic -w -DHAVE_UNISTD_H -D_LARGEFILE64_SOURCE=1 -c $< -o $@

$(B)/expat/%.o: $(R)/expatlib_2010-10-10/%.c
	@mkdir -p $(@D)
	$(CC) -m32 -O2 -fno-pic -w -std=gnu89 -DXML_STATIC -DHAVE_MEMMOVE -DXML_NS -DXML_DTD -Icompat/expat -DXML_CONTEXT_BYTES=1024 -DVERSION='"expat_2.0.1"' -DBYTEORDER=1234 -c $< -o $@

$(B)/georef/%.o: $(R)/libgeoref/%.cpp $(B)/alias/.stamp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(QUIET) -c $< -o $@

$(B)/app/render.o $(B)/app/gps.o: CXXFLAGS += -idirafter $(R)/expatlib_2010-10-10 -DXML_STATIC

$(B)/win32_shim.o: src/win32_shim.cpp $(wildcard compat/*.h)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Wall -c $< -o $@

$(B)/app/%.o: src/%.cpp src/app.h src/output.h src/help.h src/review.h src/shape.h src/natural.h src/sheet.h src/formations.h src/cuts.h src/gps_port.h $(B)/alias/.stamp $(B)/gen/trx_type.h $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Wno-writable-strings -c $< -o $@

# On Windows PASCAL is __stdcall, and the inline assembly relies on it (callbacks pop their own
# arguments). The header's non-MSVC branch leaves it empty, so build a corrected copy of it.
$(B)/gen/trx_type.h: $(R)/inc/trx_type.h
	@mkdir -p $(@D)
	sed 's/^#define pascal[[:space:]]*$$/#define pascal __attribute__((stdcall))/' $< > $@

# Lower-case aliases for headers, because the sources were written on a case-insensitive filesystem.
# Never write through these links: they point at the original files.
$(B)/alias/.stamp:
	@mkdir -p $(B)/alias
	@for f in $(R)/inc/*.h $(R)/trx_file/*.h $(R)/dbf_file/*.h $(R)/Walls32/*.h $(R)/Walls32/wallnet/*.h $(R)/Walls32/gpslib/*.h; do \
	  n=$$(basename "$$f" | tr A-Z a-z); [ "$$n" = stdafx.h ] || ln -sfn "$$(realpath "$$f")" "$(B)/alias/$$n"; done
	@touch $@

$(B)/c/%.o: $(R)/%.c $(B)/alias/.stamp $(B)/gen/trx_type.h $(HDRS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(QUIET) -c $< -o $@

# The database files can have Windows separators in their names.
$(B)/c/trx_csh/dos_io.o: CFLAGS += -Dopen=walls_open -Dremove=walls_remove

$(B)/cxx/%.o: $(R)/%.cpp $(B)/alias/.stamp $(B)/gen/trx_type.h $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(QUIET) -c $< -o $@

# The parser with corrections to its LRUD handling, see src/wall-srv.sed.
$(B)/cxx/Walls32/wall-srv.o: $(R)/Walls32/wall-srv.cpp src/wall-srv.sed $(B)/alias/.stamp $(B)/gen/trx_type.h $(HDRS)
	@mkdir -p $(@D) $(B)/gen
	tr -d '\r' < $< | sed -f src/wall-srv.sed > $(B)/gen/wall-srv.cpp
	@test $$(grep -c 'CORRECTED' $(B)/gen/wall-srv.cpp) = 9 || { echo 'src/wall-srv.sed does not fit this version of wall-srv.cpp'; exit 1; }
	$(CXX) $(CXXFLAGS) -idirafter $(R)/Walls32 $(QUIET) -c $(B)/gen/wall-srv.cpp -o $@

# wallmag.cpp includes "stdafx.h": compile it through a link so compat/stdafx.h is found, not the MFC one.
$(B)/cxx/Walls32/wallmag.o: $(R)/Walls32/wallmag.cpp $(B)/alias/.stamp $(B)/gen/trx_type.h $(HDRS)
	@mkdir -p $(@D) $(B)/link
	ln -sfn $(abspath $<) $(B)/link/wallmag.cpp
	$(CXX) $(CXXFLAGS) $(QUIET) -c $(B)/link/wallmag.cpp -o $@

$(B)/platform.o: src/platform.c
	@mkdir -p $(@D)
	$(CC) -m32 -O2 -fno-pic -Wall -c $< -o $@

$(B)/model_data.o: src/model_data.S $(R)/Walls32/res/igrf.bin $(R)/Walls32/wallsvg/res/wallsvg.xml
	@mkdir -p $(@D)
	$(CC) -m32 -I$(R) -c $< -o $@

# Independent parts; -j runs them side by side.
test: test-main test-sheet test-kml test-facts test-cuts
test-main: $(B)/speleokit
	tests/run.sh $(B)/speleokit
test-sheet: $(B)/speleokit
	tests/sheet.sh $(B)/speleokit
test-kml: $(B)/speleokit
	tests/kml.sh $(B)/speleokit
test-facts: $(B)/speleokit
	tests/facts.sh $(B)/speleokit
test-cuts: $(B)/speleokit
	tests/cuts.sh $(B)/speleokit
.PHONY: test test-main test-sheet test-kml test-facts test-cuts
