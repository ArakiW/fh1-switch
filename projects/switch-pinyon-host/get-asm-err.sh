#!/usr/bin/env bash
cd /work/.local/rexglue-sdk/out/build/switch-attempt-step0r
# clean build to capture single error
ninja -t clean thirdparty/CMakeFiles/libavutil.dir/FFmpeg/libavutil/aarch64/float_dsp_neon.S.o 2>/dev/null
ninja thirdparty/CMakeFiles/libavutil.dir/FFmpeg/libavutil/aarch64/float_dsp_neon.S.o 2>&1 | head -40