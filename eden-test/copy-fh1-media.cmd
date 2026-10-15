@echo off
REM ============================================================================
REM  copy-fh1-media.cmd -- put the Forza Horizon 1 game content on the SD card.
REM
REM  WHY YOU HAVE TO RUN THIS
REM  -----------------------
REM  The emulator now boots the game correctly. The guest gets all the way to
REM  enumerating its own content and then stops:
REM
REM    VFS: entry not found for 'game:\media\zipmanifest.xml'
REM    XamShowDirtyDiscErrorUI called! user_index=0
REM    FATAL: Disc Read Error
REM
REM  The SD card's media\ folder is empty (0 files). The source has 2,404 files
REM  totalling 6.95 GiB. A recursive copy that size is blocked by this machine's
REM  security policy for automated tools, so it has to be started by hand.
REM
REM  This is EXPECTED and is the only thing between the current state and the
REM  game loading its content. Nothing else is broken.
REM
REM  It is resumable: re-running skips files already copied (robocopy /Z).
REM  Verify with:  dir /s "E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\media" | find /c /v ""
REM ============================================================================

setlocal
set "SRC=E:\AI\FH1_SWITCH\.local\game\base2\media"
set "DST=E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\media"

echo.
echo  Source : %SRC%
echo  Target : %DST%
echo.

if not exist "%SRC%" (
  echo  ERROR: source not found: %SRC%
  pause
  exit /b 1
)

if not exist "%DST%" mkdir "%DST%"

echo  Copying. This is 6.95 GiB over 2,404 files and will take a while.
echo  Robocopy exit codes 0-7 are all success. 8 and above are real failures.
echo.

robocopy "%SRC%" "%DST%" /E /Z /R:2 /W:2 /MT:8 /NFL /NDL /NP /ETA
set RC=%ERRORLEVEL%

echo.
if %RC% LSS 8 (
  echo  DONE. Robocopy reported %RC%, which is success.
) else (
  echo  WARNING: robocopy reported %RC% - some files may not have copied.
  echo  Re-run this file; it resumes and only copies what is missing.
)

echo.
echo  Now check that zipmanifest.xml is there:
if exist "%DST%\zipmanifest.xml" (
  echo    FOUND  %DST%\zipmanifest.xml
) else (
  echo    STILL MISSING - the manifest is at the top level of media\
  echo    and is the first file the guest looks for.
)

echo.
echo  Leave the emulator closed while this runs.
pause
