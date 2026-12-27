/*
 *  The three forms of a Lottie file: the JSON text itself, the same compressed
 *  with gzip (Telegram's .tgs), and the dotLottie archive - see lottie_file.c.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifndef _LOTTIE_FILE_H_
#define _LOTTIE_FILE_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
	const unsigned char *data; /* the file, which must stay in place */
	size_t size;
	char *json;                /* the animation, followed by a zero */
	size_t json_size;
	int archive;
} LottieFile;

/* 0, or -1 when there is no animation to read. lottie_file_close() is to be
 * called whatever the result. */
int lottie_file_open(LottieFile *f, const unsigned char *data, size_t size);
/* A picture of the archive, by the name the animation gives it: a copy to be
 * freed, or NULL. */
unsigned char *lottie_file_picture(const LottieFile *f, const char *name, size_t *size);
void lottie_file_close(LottieFile *f);

#ifdef __cplusplus
}
#endif

#endif
