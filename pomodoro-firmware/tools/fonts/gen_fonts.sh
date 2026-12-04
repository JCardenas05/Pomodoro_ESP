#!/usr/bin/env bash
# Genera las fuentes LVGL de Focus_ESP (Inter + iconos Lucide) en main/gui/fonts/.
#
#   tools/fonts/gen_fonts.sh
#
# Descarga Inter y Lucide a tools/fonts/.cache (fuera de git), crea ahí un venv con fontTools
# y convierte con lv_font_conv 1.5.2 (vía npx). Requiere node, python3, curl y unzip.
# Inter: SIL OFL 1.1 (https://github.com/rsms/inter). Lucide: ISC/MIT (https://lucide.dev).
# Las licencias se copian junto a los .c generados.
set -euo pipefail

INTER_VERSION=4.1
LUCIDE_VERSION=1.87.0
LV_FONT_CONV="npx --yes lv_font_conv@1.5.2"

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$(cd "$HERE/../../main/gui" && pwd)/fonts"
CACHE="$HERE/.cache"
mkdir -p "$OUT" "$CACHE"

# ---------- Descarga y herramientas ----------
if [ ! -f "$CACHE/inter/extras/ttf/Inter-Regular.ttf" ]; then
    mkdir -p "$CACHE/inter"
    curl -sSL -o "$CACHE/inter.zip" \
        "https://github.com/rsms/inter/releases/download/v$INTER_VERSION/Inter-$INTER_VERSION.zip"
    unzip -qo "$CACHE/inter.zip" -d "$CACHE/inter"
fi
if [ ! -f "$CACHE/lucide/package/font/lucide.ttf" ]; then
    mkdir -p "$CACHE/lucide"
    curl -sSL "https://registry.npmjs.org/lucide-static/-/lucide-static-$LUCIDE_VERSION.tgz" \
        | tar xz -C "$CACHE/lucide"
fi
if [ ! -x "$CACHE/venv/bin/python" ]; then
    python3 -m venv "$CACHE/venv"
    "$CACHE/venv/bin/pip" install -q fonttools
fi
PREP="$CACHE/venv/bin/python $HERE/prep_fonts.py"
TTF="$CACHE/inter/extras/ttf"

# Convierte y deja en el comentario de cabecera rutas relativas al repo
convert() {   # nombre ttf tamaño rango
    local name=$1 ttf=$2 size=$3 range=$4
    echo "  $name"
    $LV_FONT_CONV --bpp 4 --format lvgl --no-compress --lv-include lvgl.h \
        --size "$size" --font "$ttf" -r "$range" -o "$OUT/$name.c"
    sed -i "s|$CACHE/|tools/fonts/.cache/|g; s|$HERE/../../||g; s|$OUT/|main/gui/fonts/|g" "$OUT/$name.c"
}
# Notas:
#  - 4 bpp sin compresión: con 16 MB de flash sobra espacio (~650 KB en total) y el render es
#    más rápido (la compresión RLE de LVGL descomprime cada glifo en cada dibujado).
#  - LVGL 9 elige el glifo solo por codepoint: los dígitos de texto son proporcionales
#    (como en iOS); el temporizador usa los tabulares (ver prep_fonts.py).

# ---------- Inter ----------
# ASCII + Latin-1 (á é í ó ú ñ ü ¿ ¡ ·) + – — ‘ ’ “ ” • … €
# (Las comillas tipográficas son frecuentes en textos escritos en Notion desde el móvil.)
TEXT="0x20-0x7E,0xA0-0xFF,0x2013-0x2014,0x2018-0x2019,0x201C-0x201D,0x2022,0x2026,0x20AC"

echo "Inter:"
convert inter_12_medium    "$TTF/Inter-Medium.ttf"        12 "$TEXT"
convert inter_14_regular   "$TTF/Inter-Regular.ttf"       14 "$TEXT"
convert inter_16_semibold  "$TTF/Inter-SemiBold.ttf"      16 "$TEXT"
convert inter_20_semibold  "$TTF/Inter-SemiBold.ttf"      20 "$TEXT"
convert inter_28_bold      "$TTF/InterDisplay-Bold.ttf"   28 "$TEXT"   # Display: óptica para tamaños grandes

# Temporizador: solo dígitos tabulares y ":" centrado
$PREP tabular "$TTF/InterDisplay-Medium.ttf" "$CACHE/InterDisplay-Medium-tnum.ttf"
convert inter_48_digits    "$CACHE/InterDisplay-Medium-tnum.ttf" 48 "0x30-0x3A"

# ---------- Iconos Lucide ----------
# Mantener en sync con los TH_ICON_* de main/gui/theme.h.
# Codepoints de lucide-static (font/codepoints.json).
ICONS=(
    0xe1ae  # wifi
    0xe1af  # wifi-off
    0xe06c  # check
    0xe226  # circle-check
    0xe059  # bell
    0xe03a  # alarm-clock
    0xe1ee  # alarm-clock-plus   (posponer)
    0xe087  # clock
    0xe063  # calendar
    0xe13c  # play
    0xe12e  # pause
    0xe06f  # chevron-right
    0xe06e  # chevron-left       (volver)
    0xe167  # square             (detener)
    0xe4c3  # list-todo          (todas las tareas)
    0xe1e0  # timer              (enfoque)
    0xe096  # coffee             (descanso)
    0xe145  # refresh-cw
    0xe193  # triangle-alert
    0xe154  # settings
    0xe053  # battery
    0xe056  # battery-low
    0xe057  # battery-medium
    0xe055  # battery-full
    0xe054  # battery-charging
    0xe178  # sun                (brillo)
    0xe299  # sun-dim            (atenuar)
    0xe11d  # monitor            (apagar pantalla)
    0xe360  # flip-vertical-2    (voltear para pausar)
    0xe11c  # minus
    0xe13d  # plus
    0xe3ac  # battery-warning
    0xe186  # thermometer        (temperatura)
    0xe0f7  # inbox              (General)
    0xe234  # graduation-cap     (Estudios)
    0xe062  # briefcase          (Trabajo)
    0xe0f5  # house              (Hogar)
    0xe19f  # user               (Personal)
    0xe36e  # heart-pulse        (Salud)
    0xe0df  # gamepad-2          (Ocio)
    0xe204  # wallet             (Finanzas)
)
ICON_RANGE=$(IFS=,; echo "${ICONS[*]}")

# lucide.ttf trae ligaduras (GSUB) ilegibles para lv_font_conv: se quitan antes
$PREP strip-layout "$CACHE/lucide/package/font/lucide.ttf" "$CACHE/lucide-nolayout.ttf"

echo "Lucide:"
for size in 14 16 20 32; do
    convert "lucide_$size" "$CACHE/lucide-nolayout.ttf" "$size" "$ICON_RANGE"
done

cp "$CACHE/inter/LICENSE.txt" "$OUT/LICENSE-Inter-OFL.txt"
cp "$CACHE/lucide/package/LICENSE" "$OUT/LICENSE-Lucide.txt"
echo "Listo: $OUT"
