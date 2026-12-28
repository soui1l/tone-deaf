#!/bin/sh
# Starts paint's server copy with the libraries, fonts and certificates that came with it, whatever Linux this is.
H=$(cd "$(dirname "$0")" && pwd)
export PAINT_HOME="$H" PAINT_START="$H/start.sh" PAINT_CA="$H/lib/ca.pem" FONTCONFIG_FILE="$H/fonts.conf" LC_ALL=C.UTF-8 TMPDIR="${TMPDIR:-/tmp}"
chmod 600 "$H/paint.ini" 2>/dev/null
cd "$H" && chmod +x paint-server ffmpeg start.sh lib/ld-linux-x86-64.so.2 2>/dev/null
exec "$H/lib/ld-linux-x86-64.so.2" --library-path "$H/lib" "$H/paint-server" "$@"
