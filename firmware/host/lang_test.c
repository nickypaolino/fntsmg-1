/* every text in the table, translated by fg_tr (whole, by parts and by pieces), in the three languages */
#include <stdio.h>
#include <string.h>
#include "fg_lang.h"
uint32_t fg_now(void) { return 0; }
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
int main(void)
{
    static const char *T[] = {"KICK", "SLOT 3", "SYNTH A · PATTERN 12", "\1SNARE", "SNARE · \1SNARE", "3 CLAPS", "1 OF 4", "SAW·SQR",
        "HOLD = OVERWRITE", "1/16 TRIPLET", "-2 OCT 127", "DEST 2", "SAMPLE · KICKS", "DIDN'T FIT IN 8 KB", "LOCK · 3 7", "SOMETHING NOT IN THE TABLE"};
    for (int l = 0; l < 3; l++) { fg_lang = (uint8_t)l; for (unsigned i = 0; i < sizeof T / sizeof *T; i++) { char o[44]; fg_tr(T[i], o, sizeof o); printf("%s%s", i ? " | " : "", o); } printf("\n"); }
    /* that no translation goes over 43 bytes (the screen buffer) */
    FILE *f = fopen("../../motores/tools/lang.tsv", "r"); char ln[512]; int bad = 0;
    while (fgets(ln, sizeof ln, f)) { if (ln[0] == '#') continue; char *a = strtok(ln, "\t\n"), *b = strtok(0, "\t\n"), *c = strtok(0, "\t\n");
        char key[64], en[64]; unsigned k = 0, e = 0;                                    /* the key's "\3x" tag is written as backslash-3-letter */
        for (const char *p = a; *p && k < 60; p++) { if (p[0] == '\\' && p[1] == '3') { key[k++] = 3; en[e + 0] = 0; p++; if (p[1]) { key[k++] = *++p; } } else { key[k++] = *p; en[e++] = *p; } }
        key[k] = en[e] = 0;
        for (int l = 0; l < 3; l++) { fg_lang = (uint8_t)l; char o[64]; fg_tr(key, o, sizeof o); const char *want = l == 0 ? b : l == 1 ? en : c; if (strcmp(o, want)) { printf("BAD «%s» -> «%s» (wanted «%s»)\n", a, o, want); bad++; } if (strlen(want) > 43) { printf("TOO LONG %s\n", want); bad++; } } }
    printf(bad ? "FAILURES %d\n" : "the whole table is fine\n", bad);
    return bad;
}
