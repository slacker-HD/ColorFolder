# =====================================================================
# NMAKE - ColorFolder: no CRT, Windows XP compatible.
#   nmake                          -> build\x64\debug\colorfolder.exe
#   nmake ARCH=x86                 -> build\x86\debug\colorfolder.exe
#   nmake CONFIG=release           -> build\x64\release\colorfolder.exe
#   nmake ARCH=x86 CONFIG=release  -> build\x86\release\colorfolder.exe
# =====================================================================

!IF "$(ARCH)" == "x86"
ARCH_DIR = x86
SUBSYS   = /SUBSYSTEM:WINDOWS,5.01
!ELSE
ARCH_DIR = x64
SUBSYS   = /SUBSYSTEM:WINDOWS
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

OUTDIR = build\$(ARCH_DIR)\$(CONFIG_DIR)
EXTDIR = $(OUTDIR)\shellex
EXE    = $(OUTDIR)\colorfolder.exe
# Intermediate DLL lives in the shellex/ obj directory; it is embedded into
# colorfolder.exe and never shipped as a standalone file.
DLL    = $(EXTDIR)\colorfolder_shell.dll
RES    = $(OUTDIR)\main.res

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

SRCS = main.c config.c ui.c grid.c theme.c folder.c shell.c dlg.c about.c util.c lang.c
HDRS = main.h resource.h config.h ui.h grid.h theme.h folder.h shell.h shellext.h dlg.h about.h util.h lang.h icons.h
RCS  = main.rc
ICOS = icons\main.ico
EXT_SRCS = shellex.c util.c lang.c

BASE_CFLAGS = /nologo /TC /W4 /wd4100 /wd4204 /utf-8 /DUNICODE /D_UNICODE /GS- /Gy /Zc:inline
MY_CFLAGS   = $(BASE_CFLAGS) $(OPT_FLAGS)
LIBS = user32.lib kernel32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib comctl32.lib comdlg32.lib ole32.lib

all: $(DLL) $(EXE)

# Embed the XP/Vista shell extension DLL as an RCDATA resource so the
# distributable is a single colorfolder.exe; --install extracts it on XP.
$(EXE): $(SRCS) $(HDRS) $(RCS) $(ICOS) app.manifest $(DLL) Makefile
	@if not exist "$(OUTDIR)" mkdir "$(OUTDIR)"
	@copy /Y $(RCS) $(OUTDIR)\main_embedded.rc >nul
	@echo.>> $(OUTDIR)\main_embedded.rc
	@echo IDR_SHELLEXT RCDATA "$(EXTDIR:\=/)/colorfolder_shell.dll">> $(OUTDIR)\main_embedded.rc
	@rc /nologo /i . /fo $(RES) $(OUTDIR)\main_embedded.rc
	@cl.exe $(MY_CFLAGS) $(PDB_CFLAGS) /Fo$(OUTDIR)\ /Fe$(EXE) $(SRCS) /link $(PDB_LDFLAGS) $(SUBSYS) /ENTRY:EntryPoint /OPT:REF /OPT:ICF /MERGE:.rdata=.text /MERGE:.00cfg=.text $(EXTRA_LDFLAGS) $(LIBS) $(RES)
	@echo [$(ARCH_DIR)\$(CONFIG_DIR)] built $(EXE)

$(DLL): $(EXT_SRCS) $(HDRS) Makefile
	@if not exist "$(EXTDIR)" mkdir "$(EXTDIR)"
	@cl.exe $(MY_CFLAGS) $(EXT_PDB_CFLAGS) /Fo$(EXTDIR)\ /Fe$(DLL) $(EXT_SRCS) /link $(EXT_PDB_LDFLAGS) $(SUBSYS) /ENTRY:DllEntry /DLL /DYNAMICBASE /EXPORT:DllGetClassObject,PRIVATE /EXPORT:DllCanUnloadNow,PRIVATE /EXPORT:DllRegisterServer,PRIVATE /EXPORT:DllUnregisterServer,PRIVATE /OPT:REF /OPT:ICF /MERGE:.rdata=.text /MERGE:.00cfg=.text $(EXT_EXTRA_LDFLAGS) user32.lib kernel32.lib gdi32.lib advapi32.lib shell32.lib shlwapi.lib ole32.lib
	@echo [$(ARCH_DIR)\$(CONFIG_DIR)] built $(DLL)

clean:
	@if exist build rmdir /S /Q build
	@del /Q *.obj *.pdb *.ilk *.idb *.exp *.lib 2>nul
	@echo cleaned.
