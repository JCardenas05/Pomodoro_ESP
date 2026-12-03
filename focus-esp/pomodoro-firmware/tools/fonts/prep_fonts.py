"""Preprocesado de TTF antes de lv_font_conv (lo llama gen_fonts.sh con el venv de fontTools).

lv_font_conv elige glifos solo por codepoint y no aplica features OpenType, así que:

  tabular <in.ttf> <out.ttf>
      Remapea 0-9 a sus variantes tabulares (zero.tf…) y ":" a colon.case.tf
      (centrado a la altura de las cifras). Para el temporizador: el ancho no cambia
      al pasar de 11:11 a 10:00.

  strip-layout <in.ttf> <out.ttf>
      Borra GSUB/GPOS/GDEF sin parsearlas. lucide.ttf trae ligaduras que ni
      lv_font_conv ni fontTools pueden leer.
"""
import sys

from fontTools.ttLib import TTFont

DIGITS = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"]


def tabular(src: str, dst: str) -> None:
    font = TTFont(src)
    glyphs = set(font.getGlyphOrder())
    remap = {0x30 + i: f"{name}.tf" for i, name in enumerate(DIGITS)}
    remap[0x3A] = "colon.case.tf"
    missing = [g for g in remap.values() if g not in glyphs]
    if missing:
        sys.exit(f"Faltan glifos en {src}: {missing}")
    for table in font["cmap"].tables:
        if table.isUnicode():
            for cp, glyph in remap.items():
                if cp in table.cmap:
                    table.cmap[cp] = glyph
    font.save(dst)


def strip_layout(src: str, dst: str) -> None:
    font = TTFont(src, lazy=True)
    for tag in ("GSUB", "GPOS", "GDEF"):
        if tag in font.reader:
            del font.reader.tables[tag]
    font.save(dst)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("tabular", "strip-layout"):
        sys.exit(__doc__)
    {"tabular": tabular, "strip-layout": strip_layout}[sys.argv[1]](sys.argv[2], sys.argv[3])
