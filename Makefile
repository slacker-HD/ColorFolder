# =====================================================================
# NMAKE - ColorFolder: no CRT.
#   x86 builds: Windows 2000 through Windows 11 (single binary)
#   x64 builds: Windows XP x64 through Windows 11
#   nmake                          -> build\x64\debug\colorfolder.exe
#   nmake ARCH=x86                 -> build\x86\debug\colorfolder.exe
#   nmake CONFIG=release           -> build\x64\release\colorfolder.exe
#   nmake ARCH=x86 CONFIG=release  -> build\x86\release\colorfolder.exe
# =====================================================================

!IF "$(ARCH)" == "x86"
ARCH_DIR = x86
# Link with 5.01 to avoid LNK4010, then patch the PE OS/subsystem versions to
# 5.00 and clear modern DllCharacteristics on the EXE and embedded DLL so the
# Windows 2000 loader accepts them. XP+ features are selected at runtime via
# Util_IsWin2000(), so this same binary keeps full functionality on XP~Win11.
SUBSYS   = /SUBSYSTEM:WINDOWS,5.01
# x86 needs Win2000-compatible imports, registry flags, fonts and UX paths.
LEGACY_CFLAGS = /DCF_WIN2000
PATCH_SUBSYS = @python -c "import struct,sys;p=sys.argv[1];d=bytearray(open(p,'rb').read());pe=struct.unpack_from('<I',d,0x3C)[0];o=pe+24;struct.pack_into('<HHHH',d,o+40,5,0,5,0);struct.pack_into('<HH',d,o+48,5,0);struct.pack_into('<H',d,o+70,0);open(p,'wb').write(d)"
!ELSE
ARCH_DIR = x64
SUBSYS   = /SUBSYSTEM:WINDOWS
# x64 never runs on Win2000: omit all legacy compatibility code.
LEGACY_CFLAGS =
PATCH_SUBSYS = @rem
!ENDIF

!IF "$(CONFIG)" == "release"
CONFIG_DIR = release
!IF "$(ARCH)" == "x86"
OPT_FLAGS     = /O1 /DNDEBUG /GL /GF /Gw
EXTRA_LDFLAGS = /LTCG /FIXED /OPT:ICF=2
!ELSE
OPT_FLAGS     = /O1 /DNDEBUG /GL /GF /Gw
EXTRA_LDFLAGS = /LTCG /FIXED /MERGE:.pdata=.text /OPT:ICF=2
!ENDIF
!ELSE
CONFIG_DIR = debug
OPT_FLAGS  = /Od /Zi
!ENDIF

!IF "$(CONFIG)" == "release"
PDB_CFLAGS   =
PDB_LDFLAGS  =
EXT_PDB_CFLAGS =
EXT_PDB_LDFLAGS =
EXT_EXTRA_LDFLAGS = /LTCG /OPT:ICF=2
!ELSE
PDB_CFLAGS   = /Fd$(OUTDIR)\colorfolder.pdb
PDB_LDFLAGS  = /PDB:$(OUTDIR)\colorfolder.pdb
EXT_PDB_CFLAGS = /Fd$(EXTDIR)\shellex.pdb
EXT_PDB_LDFLAGS = /PDB:$(EXTDIR)\shellex.pdb
EXT_EXTRA_LDFLAGS =
!ENDIF

OUTDIR = build\$(ARCH_DIR)\$(CONFIG_DIR)
EXTDIR = $(OUTDIR)\shellex
EXE    = $(OUTDIR)\colorfolder.exe
# Intermediate DLL lives in the shellex/ obj directory; it is embedded into
# colorfolder.exe and never shipped as a standalone file.
DLL    = $(EXTDIR)\colorfolder_shell.dll
RES    = $(OUTDIR)\main.res

SRCS = main.c config.c ui.c grid.c theme.c folder.c shell.c dlg.c about.c util.c lang.c
HDRS = main.h resource.h config.h ui.h grid.h theme.h folder.h shell.h shellext.h dlg.h about.h util.h lang.h icons.h
RCS  = main.rc
ICOS = icons\main.ico icons\f1_*.ico icons\f2_*.ico swatches\s*.ico
EXT_SRCS = shellex.c util.c lang.c

BASE_CFLAGS = /nologo /TC /W4 /wd4100 /wd4204 /utf-8 /DUNICODE /D_UNICODE /GS- /Gy /Zc:inline
MY_CFLAGS   = $(BASE_CFLAGS) $(OPT_FLAGS) $(LEGACY_CFLAGS)
LIBS = user32.lib kernel32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib comctl32.lib comdlg32.lib ole32.lib

all: $(DLL) $(EXE)

# Embed the Win2000/XP/Vista shell extension DLL as an RCDATA resource so the
# distributable is a single colorfolder.exe; --install extracts it only on those OSes.
$(EXE): $(SRCS) $(HDRS) $(RCS) $(ICOS) app.manifest $(DLL) Makefile
	@if not exist "$(OUTDIR)" mkdir "$(OUTDIR)"
	@copy /Y $(RCS) $(OUTDIR)\main_embedded.rc >nul
	@echo.>> $(OUTDIR)\main_embedded.rc
	@echo IDR_SHELLEXT RCDATA "$(EXTDIR:\=/)/colorfolder_shell.dll">> $(OUTDIR)\main_embedded.rc
	@rc /nologo /i . /fo $(RES) $(OUTDIR)\main_embedded.rc
	@cl.exe $(MY_CFLAGS) $(PDB_CFLAGS) /Fo$(OUTDIR)\ /Fe$(EXE) $(SRCS) /link $(PDB_LDFLAGS) $(SUBSYS) /ENTRY:EntryPoint /OPT:REF /OPT:ICF /MERGE:.rdata=.text /MERGE:.00cfg=.text $(EXTRA_LDFLAGS) $(LIBS) $(RES)
	$(PATCH_SUBSYS) "$(EXE)"
	@echo [$(ARCH_DIR)\$(CONFIG_DIR)] built $(EXE)

$(DLL): $(EXT_SRCS) $(HDRS) Makefile
	@if not exist "$(EXTDIR)" mkdir "$(EXTDIR)"
	@cl.exe $(MY_CFLAGS) $(EXT_PDB_CFLAGS) /Fo$(EXTDIR)\ /Fe$(DLL) $(EXT_SRCS) /link $(EXT_PDB_LDFLAGS) $(SUBSYS) /ENTRY:DllEntry /DLL /DYNAMICBASE /EXPORT:DllGetClassObject,PRIVATE /EXPORT:DllCanUnloadNow,PRIVATE /EXPORT:DllRegisterServer,PRIVATE /EXPORT:DllUnregisterServer,PRIVATE /OPT:REF /OPT:ICF /MERGE:.rdata=.text /MERGE:.00cfg=.text $(EXT_EXTRA_LDFLAGS) user32.lib kernel32.lib gdi32.lib advapi32.lib shell32.lib shlwapi.lib ole32.lib
	$(PATCH_SUBSYS) "$(DLL)"
	@echo [$(ARCH_DIR)\$(CONFIG_DIR)] built $(DLL)

clean:
	@if exist build rmdir /S /Q build
	@del /Q *.obj *.pdb *.ilk *.idb *.exp *.lib 2>nul
	@echo cleaned.
