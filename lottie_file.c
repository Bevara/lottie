/*
 *  Opens a Lottie file: JSON text, gzip (.tgs, the animated stickers of
 *  Telegram) or dotLottie (.lottie), a ZIP archive that holds a manifest, one
 *  or several animations and their pictures. Of an archive, the animation shown
 *  is the first one of the manifest, or the first one of the archive.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#include <stdlib.h>
#include <string.h>

#include "lottie_file.h"

/* what an animation, or a picture, may take once decompressed */
#define MAX_OUT	((size_t)128 << 20)

/* ---- deflate (RFC 1951) ---- */

typedef struct
{
	const unsigned char *in, *end;
	unsigned int bits;
	int nb, over; /* over: bits asked for after the end */
	unsigned char *out;
	size_t len, cap, max;
} Inflate;

typedef struct
{
	unsigned short count[16], symbol[288];
} Codes;

static unsigned int take(Inflate *s, int n)
{
	unsigned int v;
	while (s->nb < n)
	{
		if (s->in < s->end)
			s->bits |= (unsigned int)*s->in++ << s->nb;
		else
			s->over = 1;
		s->nb += 8;
	}
	v = s->bits & ((1u << n) - 1);
	s->bits >>= n;
	s->nb -= n;
	return v;
}

/* 0 when the lengths make a code that is not over-subscribed */
static int codes_build(Codes *h, const unsigned char *length, int n)
{
	unsigned short at[16];
	int i, left = 1;
	memset(h->count, 0, sizeof(h->count));
	for (i = 0; i < n; i++)
		h->count[length[i]]++;
	h->count[0] = 0;
	for (i = 1; i < 16; i++)
		if ((left = left * 2 - h->count[i]) < 0)
			return -1;
	at[1] = 0;
	for (i = 1; i < 15; i++)
		at[i + 1] = at[i] + h->count[i];
	for (i = 0; i < n; i++)
		if (length[i])
			h->symbol[at[length[i]]++] = (unsigned short)i;
	return 0;
}

static int decode(Inflate *s, const Codes *h)
{
	int code = 0, first = 0, index = 0, l;
	for (l = 1; l < 16; l++)
	{
		int count = h->count[l];
		code |= (int)take(s, 1);
		if (code - count < first)
			return h->symbol[index + code - first];
		index += count;
		first = (first + count) << 1;
		code <<= 1;
	}
	return -1;
}

static int room(Inflate *s, size_t n)
{
	unsigned char *p;
	size_t cap = s->cap;
	if (n > s->max - s->len)
		return -1;
	if (s->len + n < cap)
		return 0;
	while (cap <= s->len + n)
		cap = cap ? cap * 2 : 65536;
	p = realloc(s->out, cap);
	if (!p)
		return -1;
	s->out = p;
	s->cap = cap;
	return 0;
}

static int inflate_codes(Inflate *s, const Codes *lit, const Codes *dist)
{
	static const unsigned short lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
	static const unsigned char lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
	static const unsigned short dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
	for (;;)
	{
		int c = decode(s, lit);
		if (c < 0 || s->over)
			return -1;
		if (c == 256)
			return 0;
		if (c < 256)
		{
			if (room(s, 1))
				return -1;
			s->out[s->len++] = (unsigned char)c;
		}
		else
		{
			size_t n, back;
			int d;
			if ((c -= 257) >= 29)
				return -1;
			n = lbase[c] + take(s, lext[c]);
			d = decode(s, dist);
			if (d < 0 || d >= 30)
				return -1;
			back = dbase[d] + take(s, d < 2 ? 0 : d / 2 - 1);
			if (back > s->len || room(s, n))
				return -1;
			for (; n; n--, s->len++)
				s->out[s->len] = s->out[s->len - back];
		}
	}
}

/* The whole stream, followed by a zero, to be freed; NULL when it is damaged. */
static unsigned char *inflate_all(const unsigned char *in, size_t size, size_t *out_size)
{
	static const unsigned char order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
	Inflate s;
	unsigned char length[320];
	Codes lit, dist;
	int last;
	memset(&s, 0, sizeof(s));
	s.in = in;
	s.end = in + size;
	s.max = MAX_OUT;
	do
	{
		int type, i, n, nl, nd;
		last = (int)take(&s, 1);
		type = (int)take(&s, 2);
		if (type == 0)
		{
			s.bits = 0;
			s.nb = 0;
			if (s.end - s.in < 4)
				goto damaged;
			n = s.in[0] | (s.in[1] << 8);
			if ((n ^ 0xFFFF) != (s.in[2] | (s.in[3] << 8)) || s.end - s.in - 4 < n || room(&s, (size_t)n))
				goto damaged;
			memcpy(s.out + s.len, s.in + 4, (size_t)n);
			s.len += (size_t)n;
			s.in += 4 + n;
			continue;
		}
		if (type == 3)
			goto damaged;
		if (type == 1)
		{
			for (i = 0; i < 288; i++)
				length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
			codes_build(&lit, length, 288);
			memset(length, 5, 30);
			codes_build(&dist, length, 30);
		}
		else
		{
			nl = (int)take(&s, 5) + 257;
			nd = (int)take(&s, 5) + 1;
			n = (int)take(&s, 4) + 4;
			if (nl > 286 || nd > 30)
				goto damaged;
			memset(length, 0, sizeof(length));
			for (i = 0; i < n; i++)
				length[order[i]] = (unsigned char)take(&s, 3);
			if (codes_build(&lit, length, 19))
				goto damaged;
			for (i = 0; i < nl + nd;)
			{
				int c = decode(&s, &lit), v = 0, k;
				if (c < 0 || s.over)
					goto damaged;
				if (c < 16)
				{
					length[i++] = (unsigned char)c;
					continue;
				}
				if (c == 16)
				{
					if (!i)
						goto damaged;
					v = length[i - 1];
				}
				k = c == 16 ? 3 + (int)take(&s, 2) : c == 17 ? 3 + (int)take(&s, 3) : 11 + (int)take(&s, 7);
				if (i + k > nl + nd)
					goto damaged;
				while (k--)
					length[i++] = (unsigned char)v;
			}
			if (codes_build(&lit, length, nl) || codes_build(&dist, length + nl, nd))
				goto damaged;
		}
		if (inflate_codes(&s, &lit, &dist))
			goto damaged;
	} while (!last);
	if (s.over || room(&s, 1))
		goto damaged;
	s.out[s.len] = 0;
	*out_size = s.len;
	return s.out;
damaged:
	free(s.out);
	return NULL;
}

/* ---- the archive ---- */

static size_t u16(const unsigned char *p) { return p[0] | (size_t)p[1] << 8; }
static size_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

typedef struct
{
	const char *name; /* not terminated */
	size_t len;
	const unsigned char *head; /* in the directory */
} Entry;

/* Goes through the directory: *at is 0 at first. Returns 0 at the end. */
static int next_entry(const LottieFile *f, size_t *at, Entry *e)
{
	const unsigned char *d = f->data;
	size_t i, size;
	if (!*at)
	{
		if (f->size < 22)
			return 0;
		for (i = f->size - 22;; i--)
		{
			if (!memcmp(d + i, "PK\5\6", 4))
				break;
			if (!i || f->size - i > 22 + 65535)
				return 0;
		}
		*at = u32(d + i + 16);
	}
	if (*at > f->size || f->size - *at < 46 || memcmp(d + *at, "PK\1\2", 4))
		return 0;
	e->head = d + *at;
	e->name = (const char *)e->head + 46;
	e->len = u16(e->head + 28);
	size = 46 + e->len + u16(e->head + 30) + u16(e->head + 32);
	if (f->size - *at < size)
		return 0;
	*at += size;
	return 1;
}

static unsigned char *read_entry(const LottieFile *f, const Entry *e, size_t *size)
{
	const unsigned char *h;
	const size_t at = u32(e->head + 42), packed = u32(e->head + 20), method = u16(e->head + 10);
	size_t start;
	unsigned char *out;
	if ((u16(e->head + 8) & 1) || at > f->size || f->size - at < 30)
		return NULL;
	h = f->data + at;
	start = 30 + u16(h + 26) + u16(h + 28);
	if (memcmp(h, "PK\3\4", 4) || f->size - at < start || f->size - at - start < packed)
		return NULL;
	if (method == 8)
		return inflate_all(h + start, packed, size);
	if (method || packed > MAX_OUT)
		return NULL;
	out = malloc(packed + 1);
	if (!out)
		return NULL;
	memcpy(out, h + start, packed);
	out[packed] = 0;
	*size = packed;
	return out;
}

static int ends_with(const Entry *e, const char *s, size_t n)
{
	return e->len >= n && !memcmp(e->name + e->len - n, s, n);
}

/* an animation of the archive: animations/NAME.json, or a/NAME.json since the
 * second version of the format */
static int is_animation(const Entry *e)
{
	return ends_with(e, ".json", 5) && ((e->len > 11 && !memcmp(e->name, "animations/", 11)) || (e->len > 2 && !memcmp(e->name, "a/", 2)));
}

static char *read_animation(const LottieFile *f, size_t *size)
{
	Entry e, first;
	size_t at = 0, n;
	char id[256] = "";
	first.head = NULL;
	while (next_entry(f, &at, &e))
	{
		if (is_animation(&e) && !first.head)
			first = e;
		if (e.len == 13 && !memcmp(e.name, "manifest.json", 13))
		{
			/* the first "id" that follows "animations" */
			char *m = (char *)read_entry(f, &e, &n), *p = m ? strstr(m, "\"animations\"") : NULL;
			size_t k = 0;
			if (p && (p = strstr(p, "\"id\"")) && (p = strchr(p, ':')) && (p = strchr(p, '"')))
				for (p++; *p && *p != '"' && k < sizeof(id) - 6; p++)
					id[k++] = *p;
			if (k)
				memcpy(id + k, ".json", 6);
			else
				id[0] = 0;
			free(m);
		}
	}
	if (id[0])
		for (at = 0, n = strlen(id); next_entry(f, &at, &e);)
			if (is_animation(&e) && ends_with(&e, id, n) && e.name[e.len - n - 1] == '/')
				return (char *)read_entry(f, &e, size);
	return first.head ? (char *)read_entry(f, &first, size) : NULL;
}

unsigned char *lottie_file_picture(const LottieFile *f, const char *name, size_t *size)
{
	const char *base = strrchr(name, '/');
	size_t at = 0, n;
	Entry e;
	base = base ? base + 1 : name;
	n = strlen(base);
	if (!f->archive || !n)
		return NULL;
	while (next_entry(f, &at, &e))
		if (ends_with(&e, base, n) && (e.len == n || e.name[e.len - n - 1] == '/'))
			return read_entry(f, &e, size);
	return NULL;
}

/* ---- */

int lottie_file_open(LottieFile *f, const unsigned char *data, size_t size)
{
	size_t i;
	memset(f, 0, sizeof(*f));
	f->data = data;
	f->size = size;
	if (size > 4 && !memcmp(data, "PK\3\4", 4))
	{
		f->archive = 1;
		f->json = read_animation(f, &f->json_size);
	}
	else if (size > 18 && data[0] == 0x1F && data[1] == 0x8B && data[2] == 8)
	{
		const int flags = data[3];
		i = 10;
		if (flags & 4)
			i += 2 + u16(data + 10);
		if (flags & 8) /* the name of the file, then a comment */
			for (; i < size && data[i++];)
				;
		if (flags & 16)
			for (; i < size && data[i++];)
				;
		if (flags & 2)
			i += 2;
		if (i < size)
			f->json = (char *)inflate_all(data + i, size - i, &f->json_size);
	}
	else if (size < MAX_OUT)
	{
		f->json = malloc(size + 1);
		if (f->json)
		{
			memcpy(f->json, data, size);
			f->json[size] = 0;
			f->json_size = size;
		}
	}
	if (!f->json)
		return -1;
	/* a byte order mark, which the parser does not skip */
	if (f->json_size >= 3 && !memcmp(f->json, "\xEF\xBB\xBF", 3))
		memset(f->json, ' ', 3);
	for (i = 0; i < f->json_size && (f->json[i] == ' ' || f->json[i] == '\n' || f->json[i] == '\r' || f->json[i] == '\t'); i++)
		;
	return i < f->json_size && f->json[i] == '{' && strstr(f->json, "\"layers\"") ? 0 : -1;
}

void lottie_file_close(LottieFile *f)
{
	free(f->json);
	f->json = NULL;
}
