#!/bin/bash
# A small ffmpeg that only turns files into GIFs (,gif): no network, just what people send in Discord. From Debian's own source (its signature is checked by apt).
set -e; OUT=${OUT:-$(cd "$(dirname "$0")" && pwd)/out}; mkdir -p "$OUT/ffmpeg-small" "$OUT/ffmpeg-src"; cd "$OUT/ffmpeg-src"
grep -rqs '^Types:.*deb-src' /etc/apt/sources.list.d || sudo sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/*.sources; sudo apt-get update -qq; ls -d ffmpeg-*/ >/dev/null 2>&1 || apt-get source -qq ffmpeg; cd ffmpeg-*/
./configure --disable-everything --disable-autodetect --disable-network --disable-doc --disable-debug --enable-small --disable-ffplay --disable-ffprobe --extra-ldflags=-static --enable-zlib --enable-protocol=file --enable-demuxer=mov,matroska,gif,image2,image_png_pipe,image_jpeg_pipe,image_webp_pipe,avi \
  --enable-decoder=h264,hevc,vp8,vp9,av1,mpeg4,mjpeg,png,gif,webp --enable-parser=h264,hevc,vp8,vp9,av1,mpeg4video,mjpeg,png --enable-encoder=gif,png --enable-muxer=gif,image2 --enable-filter=scale,fps,palettegen,paletteuse,format,null,copy > /dev/null
make -j"$(nproc)" ffmpeg > /dev/null 2>&1; strip ffmpeg; cp ffmpeg "$OUT/ffmpeg-small/"; ls -la "$OUT/ffmpeg-small"
