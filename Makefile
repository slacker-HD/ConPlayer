# =====================================================================
# NMAKE - ConPlayer
#   nmake                          -> build\x64\debug\conplayer.exe
#   nmake ARCH=x86                 -> build\x86\debug\conplayer.exe
#   nmake CONFIG=release           -> build\x64\release\conplayer.exe
#   nmake ARCH=x86 CONFIG=release  -> build\x86\release\conplayer.exe
# =====================================================================

!IF "$(ARCH)" == "x86"
ARCH_DIR = x86
!ELSE
ARCH_DIR = x64
!ENDIF
SUBSYS = /SUBSYSTEM:CONSOLE

!IF "$(CONFIG)" == "release"
CONFIG_DIR = release
OPT_FLAGS     = /O1 /DNDEBUG /GF /Gw
EXTRA_LDFLAGS = /FIXED /OPT:ICF=2
PDB_CFLAGS   =
PDB_LDFLAGS  =
!ELSE
CONFIG_DIR = debug
OPT_FLAGS  = /Od /Zi
PDB_CFLAGS = /Fd$(OUTDIR)\conplayer.pdb
PDB_LDFLAGS = /PDB:$(OUTDIR)\conplayer.pdb
!ENDIF

OUTDIR = build\$(ARCH_DIR)\$(CONFIG_DIR)
EXE    = $(OUTDIR)\conplayer.exe
RES    = $(OUTDIR)\conplayer.res

SRCS = app.c app_view.c app_play.c app_ui.c base.c tui.c player.c playlist.c lrc.c lyrics_dl.c meta.c wiki.c config.c http.c json.c lang.c
HDRS = app.h app_view.h app_play.h app_ui.h base.h tui.h player.h playlist.h lrc.h lyrics_dl.h meta.h wiki.h config.h http.h json.h lang.h version.h
RCS  = conplayer.rc
ICOS = conplayer.ico

BASE_CFLAGS = /nologo /TC /W4 /wd4100 /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0600 /DWINVER=0x0600 /GS- /Gy /Zc:inline
MY_CFLAGS   = $(BASE_CFLAGS) $(OPT_FLAGS)
LIBS = kernel32.lib user32.lib winmm.lib

all: $(EXE)

$(EXE): $(SRCS) $(HDRS) $(RCS) $(ICOS) Makefile
	@if not exist "$(OUTDIR)" mkdir "$(OUTDIR)"
	@rc /nologo /i . /fo $(RES) $(RCS)
	@cl.exe $(MY_CFLAGS) $(PDB_CFLAGS) /Fo$(OUTDIR)\ /Fe$(EXE) $(SRCS) /link $(PDB_LDFLAGS) $(SUBSYS) /ENTRY:EntryPoint /OPT:REF /OPT:ICF /MERGE:.rdata=.text /MERGE:.00cfg=.text $(EXTRA_LDFLAGS) $(LIBS) $(RES)
	@echo [$(ARCH_DIR)\$(CONFIG_DIR)] built $(EXE)

clean:
	@if exist build rmdir /S /Q build
	@del /Q *.obj *.pdb *.ilk *.idb *.exp *.lib 2>nul
	@echo cleaned.
