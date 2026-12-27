/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / Lottie filter, based on ThorVG
 *  (https://github.com/thorvg/thorvg).
 *
 *  Takes a whole animation and outputs its pictures one by one, raw RGB on
 *  white, at the rate of the animation. They are drawn only as the filters that
 *  follow ask for them, so that a page can play the animation while it is
 *  drawn. See lottie_play.cpp for the drawing and lottie_file.c for the three
 *  forms of a file.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>

#include "lottie_play.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;
	LottiePlay *play;
	LottieInfo info;
	u32 next, timescale, duration;
	/* where the player asked to start, in pictures once the file is open */
	Double start;
	Bool stopped;
} GF_LottieCtx;

static void lottiedec_close(GF_LottieCtx *ctx)
{
	lottie_close(ctx->play);
	ctx->play = NULL;
	ctx->next = 0;
}

static GF_Err lottiedec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_LottieCtx *ctx = (GF_LottieCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		lottiedec_close(ctx);
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	/* the size and the rate are plausible values until the file is read: the
	 * graph is resolved before that */
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(512));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(512));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(512 * 3));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_TIMESCALE, &PROP_UINT(30000));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_FPS, &PROP_FRAC_INT(30, 1));

	return GF_OK;
}

static GF_Err lottiedec_open(GF_LottieCtx *ctx, const u8 *data, u32 size)
{
	ctx->play = lottie_open(data, size, &ctx->info);
	if (!ctx->play)
	{
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[Lottie] not a Lottie animation, or a damaged one\n"));
		return GF_NON_COMPLIANT_BITSTREAM;
	}
	/* a rate such as 29.97 is kept to a thousandth. Up to 960 pictures per
	 * second, a unit of time is longer than a microsecond, which the video
	 * encoder of the browser cannot tell apart. */
	ctx->duration = 1000;
	ctx->timescale = (u32)(ctx->info.rate * 1000 + 0.5);
	if ((ctx->info.rate > 960) || !ctx->timescale)
	{
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[Lottie] rate of %g pictures per second\n", ctx->info.rate));
		return GF_NOT_SUPPORTED;
	}
	GF_LOG(GF_LOG_INFO, GF_LOG_CODEC, ("[Lottie] %gx%g drawn as %dx%d, %d pictures, %g per second\n", ctx->info.own_width, ctx->info.own_height, ctx->info.width, ctx->info.height, ctx->info.count, ctx->info.rate));

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(ctx->info.width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(ctx->info.height));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(ctx->info.width * 3));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_TIMESCALE, &PROP_UINT(ctx->timescale));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_FPS, &PROP_FRAC_INT(ctx->timescale, ctx->duration));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_NB_FRAMES, &PROP_UINT(ctx->info.count));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_DURATION, &PROP_FRAC64_INT((s64)ctx->info.count * ctx->duration, ctx->timescale));
	return GF_OK;
}

static GF_Err lottiedec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck;
	u8 *output;
	GF_LottieCtx *ctx = (GF_LottieCtx *)gf_filter_get_udta(filter);

	if (ctx->stopped)
		return GF_EOS;
	/* the packet is the whole file, kept until the last picture is drawn */
	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	if (!ctx->play)
	{
		u32 size;
		const u8 *data = gf_filter_pck_get_data(pck, &size);
		GF_Err e = data ? lottiedec_open(ctx, data, size) : GF_IO_ERR;
		if (e)
		{
			lottiedec_close(ctx);
			gf_filter_pid_drop_packet(ctx->ipid);
			gf_filter_pid_set_eos(ctx->opid);
			return e;
		}
	}
	if (ctx->start >= 0)
	{
		ctx->next = (u32)(ctx->start * ctx->info.rate + 0.001);
		ctx->start = -1;
	}
	if (ctx->next >= (u32)ctx->info.count)
	{
		/* kept open: the player may ask to start again */
		gf_filter_pid_set_eos(ctx->opid);
		return GF_EOS;
	}
	if (gf_filter_pid_would_block(ctx->opid))
		return GF_OK;

	dst_pck = gf_filter_pck_new_alloc(ctx->opid, (u32)ctx->info.width * ctx->info.height * 3, &output);
	if (!dst_pck)
		return GF_OUT_OF_MEM;
	if (lottie_draw(ctx->play, (int)ctx->next, output))
	{
		gf_filter_pck_discard(dst_pck);
		return GF_OUT_OF_MEM;
	}
	gf_filter_pck_set_cts(dst_pck, (u64)ctx->next * ctx->duration);
	gf_filter_pck_set_duration(dst_pck, ctx->duration);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);
	ctx->next++;
	gf_filter_post_process_task(filter);
	return GF_OK;
}

static Bool lottiedec_process_event(GF_Filter *filter, const GF_FilterEvent *evt)
{
	GF_LottieCtx *ctx = (GF_LottieCtx *)gf_filter_get_udta(filter);
	if (evt->base.type == GF_FEVT_PLAY)
	{
		const Bool again = ctx->play ? GF_TRUE : GF_FALSE;
		const Double start = evt->play.start_range > 0 ? evt->play.start_range : 0;
		/* the order to play from the start may come once the first pictures have
		 * left: they are not to be sent twice */
		if ((start > 0) || ctx->stopped || (again && (ctx->next >= (u32)ctx->info.count)))
			ctx->start = start;
		ctx->stopped = GF_FALSE;
		if (again)
			gf_filter_post_process_task(filter);
		/* the file is here already: its source has nothing to do again */
		return again;
	}
	if (evt->base.type == GF_FEVT_STOP)
	{
		ctx->stopped = GF_TRUE;
		return ctx->play ? GF_TRUE : GF_FALSE;
	}
	return GF_FALSE;
}

static void lottiedec_finalize(GF_Filter *filter)
{
	lottiedec_close((GF_LottieCtx *)gf_filter_get_udta(filter));
}

/* An object that has layers and a frame rate, within its first bytes: the order
 * of the keys is free, but both, or two others that nothing else has, come
 * before the layers in the files of every tool. */
static const char *lottiedec_probe_data(const u8 *data, u32 size, GF_FilterProbeScore *score)
{
	u32 i, end = size < 2048 ? size : 2048, seen = 0;
	for (i = 0; i < end && (data[i] == ' ' || data[i] == '\t' || data[i] == '\r' || data[i] == '\n' || data[i] == 0xEF || data[i] == 0xBB || data[i] == 0xBF); i++)
		;
	if (i >= end || data[i] != '{')
		return NULL;
	for (; i + 9 < end; i++)
	{
		if (data[i] != '"')
			continue;
		if (!memcmp(data + i, "\"fr\"", 4))
			seen |= 1;
		else if (!memcmp(data + i, "\"ip\"", 4))
			seen |= 2;
		else if (!memcmp(data + i, "\"op\"", 4))
			seen |= 4;
		else if (!memcmp(data + i, "\"layers\"", 8))
			seen |= 8;
	}
	if ((seen & 6) != 6 || !(seen & 9))
		return NULL;
	*score = GF_FPROBE_MAYBE_SUPPORTED;
	return "video/lottie+json";
}

static const GF_FilterCapability LottieDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "json|lottie|tgs"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "video/lottie+json|application/zip+dotlottie|application/x-tgsticker"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister LottieDecoderRegister = {
	.name = "lottiedec",
	GF_FS_SET_DESCRIPTION("Lottie animations")
		GF_FS_SET_HELP("This filter draws Lottie animations, in their three forms - JSON (.json), dotLottie (.lottie) and Telegram stickers (.tgs) - with ThorVG.")
			.private_size = sizeof(GF_LottieCtx),
	SETCAPS(LottieDecCaps),
	.configure_pid = lottiedec_configure_pid,
	.process = lottiedec_process,
	.process_event = lottiedec_process_event,
	.probe_data = lottiedec_probe_data,
	.finalize = lottiedec_finalize,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE lottiedec_register(GF_FilterSession *session)
{
	return &LottieDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_lottiedec(void)
{
	gf_filter_auto_register("lottiedec", lottiedec_register);
}
