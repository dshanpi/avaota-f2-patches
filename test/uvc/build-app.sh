#!/bin/bash
# Run from the SDK root after the normal Tina build.
set -eu
src=$(cd "$(dirname "$0")" && pwd)
sdk=$PWD
stage=$sdk/out/v861/avaota_f2/openwrt/staging_dir
export STAGING_DIR=$stage/target
cc=$stage/toolchain/bin/riscv32-unknown-linux-musl-
lib=$STAGING_DIR/usr/lib
cd platform/allwinner/eyesee-mpp/middleware/sun252iw1/sample
make -f tina.mk -f - TARGET=sample_takePicture LINUX_USER_HEADERS="$sdk/out/v861/kernel/build/user_headers" SRC="$src" CC="${cc}gcc" uvc_obj <<'MK'
uvc_obj:
	$(CC) $(LOCAL_CFLAGS) -Os -ffunction-sections -fdata-sections -c $(SRC)/camera.c -o $(SRC)/camera.o
MK
"${cc}gcc" -Os -s -Wl,--gc-sections -o "$src/f2-uvc" "$src/camera.o" \
 -L"$lib" -L"$lib/eyesee-mpp" -Wl,-rpath-link,"$lib" -Wl,--start-group \
 "$lib"/eyesee-mpp/*.a "$lib"/libisp_*.a -lvencoder -lgdc -lvenc_common -lvenc_base -lvenc_jpeg -lvenc_h264 -lvenc_h265 \
 -lISP -lVE -lMemAdapter -lcdc_base -lawion -liniparser -lz \
 -lvdecoder -lvideoengine -lawmjpegplus -lsbm -lfbm -laftertreatment -lscaledown -law_decrypt \
 -Wl,--end-group -llog -lasound -lstdc++ -lm -lpthread -ldl
ls -l "$src/f2-uvc"
