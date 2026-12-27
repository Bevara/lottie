/*
 *  Draws a Lottie animation with ThorVG, on white.
 *
 *  The size is that of the animation when its longer side is between 512 and
 *  1920 pixels, and is brought to the nearer of the two otherwise: these are
 *  drawings, often made for an icon, and lose nothing by being enlarged. Both
 *  sides are even, which video encoders ask for.
 *
 *  This file sees ThorVG and nothing of GPAC, so that it can also be built
 *  natively and compared with another player.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <thorvg.h>

#include "lottie_file.h"
#include "lottie_play.h"

#define MIN_SIDE	512
#define MAX_SIDE	1920
/* an animation that would last hours is a damaged one */
#define MAX_COUNT	216000

struct LottiePlay
{
	LottieFile file;
	tvg::Animation *animation;
	tvg::SwCanvas *canvas;
	uint32_t *pixels;
	int width, height, drawn;
	bool engine;
};

/* the pictures that a dotLottie archive keeps beside the animation */
static bool give_picture(tvg::Paint *paint, const char *src, void *user)
{
	const LottiePlay *p = (const LottiePlay *)user;
	size_t size = 0;
	unsigned char *data;
	const char *type;
	bool ok = false;
	if (!src || paint->type() != tvg::Type::Picture)
		return false;
	data = lottie_file_picture(&p->file, src, &size);
	if (!data)
		return false;
	type = size > 8 && !memcmp(data, "\x89PNG", 4) ? "png" : size > 3 && data[0] == 0xFF && data[1] == 0xD8 ? "jpg" : NULL;
	if (type)
		ok = ((tvg::Picture *)paint)->load((const char *)data, (uint32_t)size, type, nullptr, true) == tvg::Result::Success;
	free(data);
	return ok;
}

extern "C" LottiePlay *lottie_open(const unsigned char *data, size_t size, LottieInfo *info)
{
	LottiePlay *p = (LottiePlay *)calloc(1, sizeof(LottiePlay));
	tvg::Picture *picture;
	float w = 0, h = 0, total, seconds, longer;
	double scale = 1;
	if (!p)
		return NULL;
	p->drawn = -1;
	if (lottie_file_open(&p->file, data, size))
		goto refused;
	if (tvg::Initializer::init(0) != tvg::Result::Success)
		goto refused;
	p->engine = true;
	p->canvas = tvg::SwCanvas::gen();
	p->animation = tvg::Animation::gen();
	if (!p->canvas || !p->animation)
		goto refused;
	picture = p->animation->picture();
	picture->resolver(give_picture, p);
	if (picture->load(p->file.json, (uint32_t)p->file.json_size, "lottie", nullptr, false) != tvg::Result::Success)
		goto refused;
	picture->size(&w, &h);
	total = p->animation->totalFrame();
	seconds = p->animation->duration();
	if (!(w >= 1 && w <= 32768 && h >= 1 && h <= 32768) || !(total > 0 && total <= MAX_COUNT) || !(seconds > 0))
		goto refused;

	longer = w > h ? w : h;
	if (longer < MIN_SIDE)
		scale = MIN_SIDE / longer;
	else if (longer > MAX_SIDE)
		scale = MAX_SIDE / longer;
	p->width = (int)lrint(w * scale / 2) * 2;
	p->height = (int)lrint(h * scale / 2) * 2;
	if (p->width < 2)
		p->width = 2;
	if (p->height < 2)
		p->height = 2;
	p->pixels = (uint32_t *)malloc((size_t)p->width * p->height * 4);
	if (!p->pixels)
		goto refused;
	picture->size((float)p->width, (float)p->height);
	if (p->canvas->target(p->pixels, (uint32_t)p->width, (uint32_t)p->width, (uint32_t)p->height, tvg::ColorSpace::ABGR8888) != tvg::Result::Success
		|| p->canvas->add(picture) != tvg::Result::Success)
		goto refused;

	info->own_width = w;
	info->own_height = h;
	info->width = p->width;
	info->height = p->height;
	info->rate = (double)total / seconds;
	info->count = (int)ceil(total - 0.01);
	return p;

refused:
	lottie_close(p);
	return NULL;
}

extern "C" int lottie_draw(LottiePlay *p, int index, unsigned char *rgb)
{
	const size_t n = (size_t)p->width * p->height;
	size_t i;
	/* what is drawn already does not count as a new picture, and is an error
	 * for ThorVG; so is the first one, where an animation starts */
	if (p->animation->frame((float)index) == tvg::Result::Success)
		p->canvas->update();
	p->canvas->draw(true);
	if (p->canvas->sync() != tvg::Result::Success)
		return -1;
	/* the colours are multiplied by the alpha already */
	for (i = 0; i < n; i++)
	{
		const uint32_t c = p->pixels[i], white = 255 - (c >> 24);
		const uint32_t r = (c & 255) + white, g = (c >> 8 & 255) + white, b = (c >> 16 & 255) + white;
		rgb[i * 3] = (unsigned char)(r > 255 ? 255 : r);
		rgb[i * 3 + 1] = (unsigned char)(g > 255 ? 255 : g);
		rgb[i * 3 + 2] = (unsigned char)(b > 255 ? 255 : b);
	}
	return 0;
}

extern "C" void lottie_close(LottiePlay *p)
{
	if (!p)
		return;
	/* the canvas holds the picture of the animation */
	delete p->canvas;
	delete p->animation;
	if (p->engine)
		tvg::Initializer::term();
	free(p->pixels);
	lottie_file_close(&p->file);
	free(p);
}
