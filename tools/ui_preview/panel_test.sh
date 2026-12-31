#!/bin/sh
# panel_test.sh - runs the page as a panel (slide, scrolling, closing) on the desktop with the real LVGL.
#   NANOAPPS=/path/to/NanoApps tools/ui_preview/build_host_lvgl.sh      # once
#   NANOAPPS=/path/to/NanoApps tools/ui_preview/panel_test.sh
# Pictures go to build/hostlv/out/panel.*.png.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
N="${NANOAPPS:-$ROOT/.nanoapps-compatible}"
H="${HOSTLV:-$ROOT/build/hostlv}"
[ -f "$H/liblvhost.a" ] || { echo "run tools/ui_preview/build_host_lvgl.sh first" >&2; exit 1; }
A="$ROOT/app/aap_ctl"
mkdir -p "$H/out"
cc -O1 -Wall -Wno-unused-function -DAAP_UI_PREVIEW -DHB_LV_RELOC -DLV_CONF_INCLUDE_SIMPLE \
   -I "$HERE/panel_shim" -I "$ROOT/integration/compatible/sdk" -I "$N" -I "$N/sdk" -I "$N/lvgl" -I "$A" \
   -o "$H/panel_test" "$HERE/panel_test.c" "$A/aap_panel.c" "$A/aap_ui.c" "$A/aap_models.c" "$A/aap_art.c" \
   "$A/aap_icons.c" "$A/aap_font_14.c" "$A/aap_font_16.c" "$A/aap_font_20.c" "$A/aap_snap.c" "$A/aap_present.c" \
   "$H/liblvhost.a"
rm -f "$H"/out/panel.*
rc=0; "$H/panel_test" "$H/out/panel" || rc=$?
for f in "$H"/out/panel.*.ppm; do python3 -I "$HERE/ppm2png.py" "$f" "${f%.ppm}.png" 1; rm "$f"; done
exit $rc
