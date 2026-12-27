/*
 *  A Lottie animation, drawn picture by picture - see lottie_play.cpp.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifndef _LOTTIE_PLAY_H_
#define _LOTTIE_PLAY_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LottiePlay LottiePlay;

typedef struct
{
	float own_width, own_height; /* what the animation asks for */
	int width, height;           /* what is drawn, both even */
	double rate;                 /* pictures per second */
	int count;
} LottieInfo;

/* NULL when the file is not an animation that can be drawn. The data must stay
 * in place until lottie_close(). */
LottiePlay *lottie_open(const unsigned char *data, size_t size, LottieInfo *info);
/* width * height * 3 bytes, on white. 0, or -1. */
int lottie_draw(LottiePlay *p, int index, unsigned char *rgb);
void lottie_close(LottiePlay *p);

#ifdef __cplusplus
}
#endif

#endif
