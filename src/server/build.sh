#!/bin/bash
# Builds paint for a Linux server (x86-64), on Debian 13: ./build.sh test   a test copy in out/test, with the bot's self-test
#                                                         ./build.sh        out/paint-server: the program and all it needs, for any Linux
# Needs: clang lld libc++-dev libc++abi-dev patchelf libcurl4-openssl-dev libssl-dev libcairo2-dev libpango1.0-dev libwebp-dev libturbojpeg0-dev fonts-inter fonts-noto-core fonts-droid-fallback fonts-noto-color-emoji, and ffmpeg-small (ffmpeg.sh) for ,gif
set -e; cd "$(dirname "$0")"; SRC=$PWD/..; OUT=${OUT:-$PWD/out}; T=$OUT/$([ "$1" = test ] && echo test || echo obj); mkdir -p "$T/inc/wrl"
for h in windows winhttp wincrypt d2d1 d2d1_3 dwrite wincodec shlwapi shellapi shlobj d3d11_4 dxgi1_6 mfapi mfidl mferror mftransform mfreadwrite strmif wrl/client; do echo '#include "win.h"' > "$T/inc/$h.h"; done
P=$(pkg-config --cflags --libs pangocairo libwebp libcurl libcrypto); FLAGS="-std=c++20 -stdlib=libc++ -DPAINT -I$T/inc -I$PWD -I$SRC -Wno-everything $([ "$1" = test ] && echo '-O0 -g1 -DTD_SELFTEST' || echo '-O2 -ffunction-sections -fdata-sections')"
for f in "$SRC/bot.cpp" "$SRC/botconf.cpp" "$SRC/log.cpp" "$PWD/win.cpp" "$PWD/main.cpp"; do clang++ $FLAGS $P -Wno-unused-command-line-argument -c "$f" -o "$T/$(basename "$f" .cpp).o" & J="$J $!"; done; for j in $J; do wait $j; done
clang++ -stdlib=libc++ -fuse-ld=lld -Wl,--gc-sections "$T"/{bot,botconf,log,win,main}.o -o "$T/paint-server" $P -lturbojpeg -lpthread
if [ "$1" = test ]; then echo "built $T/paint-server"; exit; fi
D=$OUT/paint-server; rm -rf "$D"; mkdir -p "$D/lib" "$D/fonts" "$D/cache"; strip -o "$D/paint-server" "$T/paint-server"
ldd "$D/paint-server" | awk '$3 ~ /^\// {print $3}' | while read -r l; do cp -L "$l" "$D/lib/"; done; cp -L /lib64/ld-linux-x86-64.so.2 "$D/lib/"; cp -L /lib/x86_64-linux-gnu/libnss_dns.so.2 /lib/x86_64-linux-gnu/libnss_files.so.2 /lib/x86_64-linux-gnu/libresolv.so.2 "$D/lib/" 2>/dev/null || true; strip --strip-unneeded "$D"/lib/*.so* 2>/dev/null || true
cp /usr/share/fonts/truetype/noto/NotoSans-{Regular,Bold}.ttf /usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf /usr/share/fonts/truetype/noto/NotoColorEmoji.ttf "$D/fonts/"; find /usr/share/fonts -iname 'Inter*Regular.*' -o -iname 'Inter*SemiBold.*' -o -iname 'Inter*-Bold.*' -o -iname 'Inter.ttc' | grep -vi 'italic\|display' | xargs -I{} cp {} "$D/fonts/"
cp /etc/ssl/certs/ca-certificates.crt "$D/lib/ca.pem"; cp start.sh fonts.conf "$D/"; cp entry.cpp "$D/main.cpp"; [ -f "$OUT/ffmpeg-small/ffmpeg" ] && cp "$OUT/ffmpeg-small/ffmpeg" "$D/"; chmod +x "$D/start.sh" "$D/paint-server"; du -sh "$D" | cut -f1
