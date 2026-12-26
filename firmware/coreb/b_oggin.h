/* b_oggin.h -- an Ogg stream handed to its decoder without its tags (b_oggin.c). */
#ifndef ENCORE_B_OGGIN_H
#define ENCORE_B_OGGIN_H
#include <stdint.h>
void b_oggin_open(void);                         /* at a track's open, before the first read */
uint32_t b_oggin_read(void *out, uint32_t n);    /* as b_in_read; 0 = the end */
#endif
