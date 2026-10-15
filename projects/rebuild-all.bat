@echo off
setlocal
set DK=/opt/devkitpro
set PATH=%DK%/tools/bin;%DK%/devkitA64/bin;%PATH%

echo === rebuild m3-c-fh1-shader-test ===
docker run --rm -v E:\AI\FH1_SWITCH:/work -w /work/projects/m3-c-fh1-shader-test ac-switch-builder-llvm18:latest bash build.sh
copy /Y E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test\build\m3-c-fh1-shader-test.nro E:\Eden\user\sdmc\switch\

echo === rebuild hello-switch ===
docker run --rm -v E:\AI\FH1_SWITCH:/work -w /work/projects/switch-pinyon-host/hello-switch ac-switch-builder-llvm18:latest bash build-loop.sh
copy /Y E:\AI\FH1_SWITCH\projects\switch-pinyon-host\hello-switch\build\hello.nro E:\Eden\user\sdmc\switch\hello-switch.nro

echo === rebuild pinyon_host ===
docker run --rm -v E:\AI\FH1_SWITCH:/work -w /work/projects/switch-pinyon-host/host ac-switch-builder-llvm18:latest bash build.sh
copy /Y E:\AI\FH1_SWITCH\projects\switch-pinyon-host\host\build\pinyon_host.nro E:\Eden\user\sdmc\switch\pinyon_host.nro

echo === verify ===
powershell -Command "Get-ChildItem 'E:\Eden\user\sdmc\switch\*.nro' | Select-Object Name,Length,LastWriteTime | Format-Table -AutoSize"
endlocal