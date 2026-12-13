/* The on-screen texts in three languages. The interface source is written in English; fg_tr translates just before
 * drawing (fg_box_draw.c text()): first the whole text, if that fails each part between "·" and, inside each part,
 * each piece without digits ("SLOT 3" -> "RANURA 3"). English draws the source as it is. A part that starts with "\1"
 * is not translated (names of engines, sounds and samples) and the mark isn't drawn. A "\3x" tag at the end of a word
 * tells apart two source texts that read the same in English but not in Spanish or Portuguese; it isn't drawn either.
 * The table comes from motores/tools/lang.tsv (tools/gen_lang.py). */
#pragma once
#include <stdint.h>

enum { FG_ES, FG_EN, FG_PT, FG_LANGS };
extern uint8_t fg_lang;
extern const char *const FG_LANG_NAME[FG_LANGS];
void fg_tr(const char *s, char *out, unsigned cap);
/* the text of a table entry in the current language (for the app: META); 0 if it isn't there */
const char *fg_tr_word(const char *s);
