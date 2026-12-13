/* The user's samples (YOURS) in flash: an index sector and the data behind it, in 4 KB sectors.
 * The index is a log: each entry is written whole with its mark at the end, and a new entry for the
 * same place wins over the previous one (which is voided afterwards). A cut halfway leaves the old sample or the new one,
 * never a broken one. When the log fills up, it's rewritten with what's still alive.
 * The platform provides the flash (fg_usr_io_t); the data is touched from there with ptr() (XIP on the FM-1). */
#pragma once
#include <stdint.h>
#include "fg_samp.h"

typedef struct {
    int (*rd)(uint32_t off, void *d, uint32_t n);
    int (*er)(uint32_t off);                       /* erases the 4 KB sector starting at off */
    int (*pr)(uint32_t off, const void *s, uint32_t n);
    const uint8_t *(*ptr)(uint32_t off);
    uint32_t base, size;                           /* the zone: the index at base, the data from base + 4096 */
} fg_usr_io_t;

typedef struct {
    uint32_t magic;                                /* FGU_ENT alive, 0 voided, 0xFFFFFFFF free (the end of the log) */
    uint8_t k, root, loop, rsv;
    uint32_t off, bytes, crc, len, rate, loop_s, loop_e;   /* off: from the start of the data */
    char name[12];
} fg_usr_ent_t;                                    /* 48 bytes */

enum { FGU_OK, FGU_FUERA = -1, FGU_OCUPADO = -2, FGU_NO_CABE = -3, FGU_CRC = -4, FGU_FLASH = -5, FGU_FORMATO = -6, FGU_VACIO = -7 };

void fg_usr_init(const fg_usr_io_t *io);           /* reads the index and fills fg_usr[] */
uint32_t fg_usr_total(void);                       /* bytes for data */
uint32_t fg_usr_free(void);
uint32_t fg_usr_gen(void);                         /* changes with every sample written or deleted */
const fg_usr_ent_t *fg_usr_entry(unsigned k);      /* 0 if that place is empty */
/* write one: begin sets the space aside (if it doesn't fit: FGU_NO_CABE and *room = the largest gap), data goes in order,
 * end checks the CRC and writes the entry; end(0) cancels */
int fg_usr_begin(const fg_usr_ent_t *e, uint32_t *room);
int fg_usr_data(uint32_t from, const uint8_t *d, uint32_t n);
int fg_usr_end(int apply);
int fg_usr_delete(unsigned k);
int fg_usr_read(unsigned k, uint32_t from, uint8_t *d, uint32_t n);
