/* This file is part of libschrift.
 *
 * © 2019-2022 Thomas Oltmann and contributors
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.

	GD/C edited/improved, for PIC32, 20/1/25->26 GO TRUMP GO GO WW3 GO!!!

	https://handmade.network/forums/articles/t/7330-implementing_a_font_reader_and_rasterizer_from_scratch%252C_part_1__ttf_font_reader.
 * */

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "schrift.h"

#define SCHRIFT_VERSION "0.10.6"

#define FILE_MAGIC_ONE             0x00010000		// truetype, secondo wiki c'è uno 0 in più... https://en.wikipedia.org/wiki/List_of_file_signatures
#define FILE_MAGIC_TWO             0x4F54544F		// opentype
#define FILE_MAGIC_THREE           0x74727565		// cos'è??

#define HORIZONTAL_KERNING         0x01
#define MINIMUM_KERNING            0x02
#define CROSS_STREAM_KERNING       0x04
#define OVERRIDE_KERNING           0x08

#define POINT_IS_ON_CURVE          0x01
#define X_CHANGE_IS_SMALL          0x02
#define Y_CHANGE_IS_SMALL          0x04
#define REPEAT_FLAG                0x08
#define X_CHANGE_IS_ZERO           0x10
#define X_CHANGE_IS_POSITIVE       0x10
#define Y_CHANGE_IS_ZERO           0x20
#define Y_CHANGE_IS_POSITIVE       0x20

#define OFFSETS_ARE_LARGE          0x001
#define ACTUAL_XY_OFFSETS          0x002
#define GOT_A_SINGLE_SCALE         0x008
#define THERE_ARE_MORE_COMPONENTS  0x020
#define GOT_AN_X_AND_Y_SCALE       0x040
#define GOT_A_SCALE_MATRIX         0x080

/* macros */
#define MIN(a,b)  ((a) < (b) ? (a) : (b))
#define SIGN(x)   (((x) > 0) - ((x) < 0))


enum MAPPING { SrcROM, SrcMapping, SrcUser };

/* structs */
typedef struct Point   Point;
typedef struct Line    Line;
typedef struct Curve   Curve;
typedef struct Cell    Cell;
typedef struct Outline Outline;
typedef struct Raster  Raster;

struct Point { FixedPoint x, y; };
struct Line  { uint_least16_t beg, end; };
struct Curve { uint_least16_t beg, end, ctrl; };
struct Cell  { FixedPoint4 area, cover; };

struct Outline {
	Point *points;
	Curve *curves;
	Line  *lines;
	uint_least16_t numPoints;
	uint_least16_t capPoints;
	uint_least16_t numCurves;
	uint_least16_t capCurves;
	uint_least16_t numLines;
	uint_least16_t capLines;
	};

struct Raster {
	Cell *cells;
	uint16_t width;
	uint16_t height;
	};

struct _SFT_Font {
	const uint8_t *memory;
	uint_fast32_t size;
	SUPERFILE     file;
	
	uint_least16_t unitsPerEm;
	int_least16_t  locaFormat;
	uint_least16_t numLongHmtx;
  
  enum MAPPING  source;
	};


//#define static			// che cazzo vuole porcodio??
#define inline 

/* function declarations */
/* generic utility functions */
static void *reallocarray(void *optr, size_t nmemb, size_t size);
static inline int32_t fast_floor(FixedPoint x);
static inline int32_t fast_ceil (FixedPoint x);
/* file loading */
static int8_t map_file  (SFT_Font *font, const char *filename);
static int8_t map_fileROM(SFT_Font *font, const unsigned char fontimage[],uint32_t size);
static int8_t init_font (SFT_Font *font);
/* simple mathematical operations */
static Point midpoint(Point a, Point b);
static void transform_points(uint16_t numPts, Point *points, FixedPoint trf[6]);
static void clip_points(uint16_t numPts, Point *points, int16_t width, int16_t height);
/* 'outline' data structure management */
static int8_t init_outline(Outline *outl);
static void free_outline(Outline *outl);
static int8_t grow_points(Outline *outl);
static int8_t grow_curves(Outline *outl);
static int8_t grow_lines (Outline *outl);
/* TTF parsing utilities */
static inline int8_t is_safe_offset(SFT_Font *font, uint_fast32_t offset, uint_fast32_t margin);
static void *csearch(const void *key, const void *bbase,
	size_t nmemb, size_t size, int (*compar)(const void *, const void *));
static int  cmpu16(const void *a, const void *b);
static int  cmpu32(const void *a, const void *b);
static inline uint_least8_t  getu8 (SFT_Font *font, uint_fast32_t offset);
static inline int_least8_t   geti8 (SFT_Font *font, uint_fast32_t offset);
static inline uint_least16_t getu16(SFT_Font *font, uint_fast32_t offset);
static inline int_least16_t  geti16(SFT_Font *font, uint_fast32_t offset);
static inline uint_least32_t getu32(SFT_Font *font, uint_fast32_t offset);
static int8_t gettable(SFT_Font *font, uint32_t tag, uint_fast32_t *offset);
/* codepoint to glyph id translation */
static int  cmap_fmt4(SFT_Font *font, uint_fast32_t table, SFT_UChar charCode, uint_fast32_t *glyph);
static int  cmap_fmt6(SFT_Font *font, uint_fast32_t table, SFT_UChar charCode, uint_fast32_t *glyph);
static int8_t glyph_id(SFT_Font *font, SFT_UChar charCode, uint_fast32_t *glyph);
/* glyph metrics lookup */
static int8_t hor_metrics(SFT_Font *font, uint_fast32_t glyph, int16_t *advanceWidth, int16_t *leftSideBearing);
static int8_t glyph_bbox(const SFT *sft, uint_fast32_t outline, int16_t box[4]);
/* decoding outlines */
static int8_t outline_offset(SFT_Font *font, uint_fast32_t glyph, uint_fast32_t *offset);
static int8_t simple_flags(SFT_Font *font, uint_fast32_t *offset, uint_fast16_t numPts, uint8_t *flags);
static int8_t simple_points(SFT_Font *font, uint_fast32_t offset, uint_fast16_t numPts, uint8_t *flags, Point *points);
static int8_t decode_contour(uint8_t *flags, uint_fast16_t basePoint, uint_fast16_t count, Outline *outl);
static int8_t simple_outline(SFT_Font *font, uint_fast32_t offset, uint16_t numContours, Outline *outl);
static int8_t compound_outline(SFT_Font *font, uint_fast32_t offset, int8_t recDepth, Outline *outl);
static int8_t decode_outline(SFT_Font *font, uint_fast32_t offset, int8_t recDepth, Outline *outl);
/* tesselation */
static bool is_flat(Outline *outl, Curve curve);
static int8_t tesselate_curve(Curve curve, Outline *outl);
static int8_t tesselate_curves(Outline *outl);
/* silhouette rasterization */
static void draw_line(Raster buf, Point origin, Point goal);
static void draw_lines(Outline *outl, Raster buf);
/* post-processing */
static void post_process(HDC hDC, GFX_COLOR f, GFX_COLOR b, uint16_t x, uint16_t y, Raster buf);
/* glyph rendering */
static int  render_outline(HDC hDC, GFX_COLOR f, GFX_COLOR b, uint16_t x, uint16_t y, 
  Outline *outl, FixedPoint transform[6], SFT_Image image);

/* function implementations */

const char *sft_version(void) {
	return SCHRIFT_VERSION;
	}

static SFT_Font theFont;

/* Loads a font from a user-supplied memory range. */
SFT_Font *sft_loadmem(const void *mem, size_t size) {
  SFT_Font *font=&theFont;

	if(size > UINT32_MAX)
		return NULL;
	font->memory = mem;
	font->size   = (uint_fast32_t)size;
	font->source = SrcUser;
	if(init_font(font) < 0) {
		sft_freefont(font);
		return NULL;
		}
	return font;
	}

/* Loads a font from the file system. To do so, it has to map the entire font into memory. */
SFT_Font *sft_loadfile(char const *filename) {
  SFT_Font *font=&theFont;

	if(map_file(font, filename) < 0) {
		return NULL;
		}
	if(init_font(font) < 0) {
		sft_freefont(font);
		return NULL;
		}
  font->source=SrcMapping;
	return font;
	}

SFT_Font *sft_loadfileROM(const unsigned char fontimage[],uint32_t size) {
  SFT_Font *font=&theFont;

	font->size   = (uint_fast32_t)size;
	if(map_fileROM(font, fontimage, size) < 0) {
		return NULL;
		}
	if(init_font(font) < 0) {
		sft_freefont(font);
		return NULL;
		}
  font->source=SrcROM;
  return font;
	}

void sft_freefont(SFT_Font *font) {

	if(!font) 
		return;

	/* Only unmap if we mapped it ourselves. */
	if(font->source == SrcMapping)
    SuperFileClose(&font->file);
  font->source=-1;    // boh tanto per
	}

int sft_lmetrics(const SFT *sft, SFT_LMetrics *metrics) {
	double factor;
	uint_fast32_t hhea;

	memset(metrics, 0, sizeof *metrics);
	if(gettable(sft->font, HHEA_TAG, &hhea) < 0)
		return -1;
	if(!is_safe_offset(sft->font, hhea, 36))
		return -1;
	factor = sft->yScale.n / sft->font->unitsPerEm;
	metrics->ascender.n  = geti16(sft->font, hhea+4) * factor;
	metrics->descender.n = geti16(sft->font, hhea+6) * factor;
	metrics->lineGap.n   = geti16(sft->font, hhea+8) * factor;
	return 0;
	}

int sft_lookup(const SFT *sft, SFT_UChar codepoint, SFT_Glyph *glyph) {
	return glyph_id(sft->font, codepoint, glyph);
	}

int sft_gmetrics(const SFT *sft, SFT_Glyph glyph, SFT_GMetrics *metrics) {
	int16_t adv, lsb;
	FixedPoint xScale;
	uint_fast32_t outline;
	int16_t bbox[4];

	xScale.n = sft->xScale.n / sft->font->unitsPerEm;

	memset(metrics, 0, sizeof(*metrics));

	if(hor_metrics(sft->font, glyph, &adv, &lsb) < 0)
		return -1;
	metrics->advanceWidth.n  = adv * xScale.n;
	metrics->leftSideBearing.n = lsb * xScale.n + sft->xOffset.n;

	if(outline_offset(sft->font, glyph, &outline) < 0)
		return -1;
	if(!outline)
		return 0;
	if(glyph_bbox(sft, outline, bbox) < 0)
		return -1;
	metrics->minWidth  = bbox[2] - bbox[0] + 1;
	metrics->minHeight = bbox[3] - bbox[1] + 1;
	metrics->yOffset   = sft->flags & SFT_DOWNWARD_Y ? -bbox[3] : bbox[1];

	return 0;
	}

int sft_kerning(const SFT *sft, SFT_Glyph leftGlyph, SFT_Glyph rightGlyph,
            SFT_Kerning *kerning) {
	void *match;
	uint_fast32_t offset;
	unsigned int numTables, numPairs, length, format, flags;
	int value;
	uint8_t key[4];

	memset(kerning, 0, sizeof *kerning);

	if(gettable(sft->font, KERN_TAG, &offset) < 0)
		return 0;

	/* Read kern table header. */
	if(!is_safe_offset(sft->font, offset, 4))
		return -1;
	if(getu16(sft->font, offset) != 0)
		return 0;
	numTables = getu16(sft->font, offset + 2);
	offset += 4;

	while(numTables > 0) {
		/* Read subtable header. */
		if(!is_safe_offset(sft->font, offset, 6))
			return -1;
		length = getu16(sft->font, offset + 2);
		format = getu8 (sft->font, offset + 4);
		flags  = getu8 (sft->font, offset + 5);
		offset += 6;

		if(format == 0 && (flags & HORIZONTAL_KERNING) && !(flags & MINIMUM_KERNING)) {

			/* Read format 0 header. */
			if(!is_safe_offset(sft->font, offset, 8))
				return -1;
			numPairs = getu16(sft->font, offset);
			offset += 8;

			/* Look up character code pair via binary search. */
			key[0] = HIBYTE(leftGlyph);
			key[1] = LOBYTE(leftGlyph);
			key[2] = HIBYTE(rightGlyph);
			key[3] = LOBYTE(rightGlyph);
			if((match = bsearch(key, sft->font->memory + offset, numPairs, 6, cmpu32))) {
				value = geti16(sft->font, (uint_fast32_t)((uint8_t*) match - sft->font->memory + 4));
				if(flags & CROSS_STREAM_KERNING)
					kerning->yShift.n += value;
				else
					kerning->xShift.n += value;
				}

			}

		offset += length;
		numTables--;
		}

	kerning->xShift.n = kerning->xShift.n / sft->font->unitsPerEm;		// VERIFICARE! non l'ho vista usare...
	kerning->xShift.n = FIXED_MULT(kerning->xShift.n, sft->xScale.n);
	kerning->yShift.n = kerning->yShift.n / sft->font->unitsPerEm;
	kerning->yShift.n = FIXED_MULT(kerning->yShift.n, sft->yScale.n);

	return 0;
	}

int sft_render(HDC hDC, const SFT *sft, SFT_Glyph glyph, SFT_Image image, 
  uint16_t x, uint16_t y, GFX_COLOR f, GFX_COLOR b) {
	uint_fast32_t outline;
	FixedPoint transform[6];
	int16_t bbox[4];
	Outline outl;


	if(outline_offset(sft->font, glyph, &outline) < 0)
		return -1;
	if(!outline)
		return 0;
	if(glyph_bbox(sft, outline, bbox) < 0)
		return -1;

	/* Set up the transformation matrix such that the transformed bounding boxes min corner lines
	 *	up with the (0, 0) point. */
	transform[0].n = sft->xScale.n / sft->font->unitsPerEm;
	transform[1].n = 0;
	transform[2].n = 0;
	transform[4].n = sft->xOffset.n - MAKE_INT_FIXED(bbox[0]);
	if(sft->flags & SFT_DOWNWARD_Y) {
		transform[3].n = -sft->yScale.n / sft->font->unitsPerEm;
		transform[5].n = MAKE_INT_FIXED(bbox[3]) - sft->yOffset.n;
		} 
	else {
		transform[3].n = +sft->yScale.n / sft->font->unitsPerEm;
		transform[5].n = sft->yOffset.n - MAKE_INT_FIXED(bbox[1]);
		}
	
	memset(&outl, 0, sizeof(outl));
	if(init_outline(&outl) < 0)
		goto failure;

	if(decode_outline(sft->font, outline, 0, &outl) < 0)
		goto failure;
	if(render_outline(hDC, x,y, f,b, &outl, transform, image) < 0)
		goto failure;

	free_outline(&outl);
	return 0;

failure:
	free_outline(&outl);
	return -1;
	}

/* This is sqrt(SIZE_MAX+1), as s1*s2 <= SIZE_MAX
 * if both s1 < MUL_NO_OVERFLOW and s2 < MUL_NO_OVERFLOW */
#define MUL_NO_OVERFLOW	((size_t)1 << (sizeof(size_t)*4))

/* OpenBSD's reallocarray() standard libary function.
 * A wrapper for realloc() that takes two size args like calloc().
 * Useful because it eliminates common integer overflow bugs. */
static void *reallocarray(void *optr, size_t nmemb, size_t size) {

	if((nmemb >= MUL_NO_OVERFLOW || size >= MUL_NO_OVERFLOW) &&
	    nmemb > 0 && SIZE_MAX / nmemb < size) {
		errno = ENOMEM;
		return NULL;
		}
	return realloc(optr, size * nmemb);
	}

/* (TODO maybe we should use long here instead of int. */
static inline int32_t fast_floor(FixedPoint x) {
	int32_t i = (int32_t)x.mantissa;

	return i - (MAKE_INT_FIXED(i) > x.n);
	}

static inline int32_t fast_ceil(FixedPoint x) {
	int32_t i = (int32_t)x.mantissa;

	return i + (MAKE_INT_FIXED(i) < x.n);
	}

static int8_t map_file(SFT_Font *font, const char *filename) {
	uint32_t low;

	font->memory  = NULL;

  if(SuperFileOpen(&font->file,filename,OPEN_READ,TYPE_TEXT | SHARE_READ)) {
    low=SuperFileSize(&font->file,filename);
  	font->size = (size_t)low;
  	return 0;
    }
  
  return -1;
	}

static int8_t map_fileROM(SFT_Font *font, const unsigned char fileimg[],uint32_t size) {
	uint32_t low;

	font->memory  = NULL;

	low = size;

 	font->size = (size_t)low;
	font->memory=fileimg;

	return 0;
	}



static int8_t init_font(SFT_Font *font) {
	uint_fast32_t scalerType, head, hhea;

	if(!is_safe_offset(font, 0, 12))
		return -1;
	/* Check for a compatible scalerType (magic number). */
	scalerType = getu32(font, 0);
	if(scalerType != FILE_MAGIC_ONE && scalerType != FILE_MAGIC_TWO && scalerType != FILE_MAGIC_THREE)
		return -1;

	if(gettable(font, HEAD_TAG, &head) < 0)
		return -1;
	if(!is_safe_offset(font, head, 54))
		return -1;
	font->unitsPerEm = getu16(font, head+18);
	font->locaFormat = geti16(font, head+50);
	
	if(gettable(font, HHEA_TAG, &hhea) < 0)
		return -1;
	if(!is_safe_offset(font, hhea, 36))
		return -1;
	font->numLongHmtx = getu16(font, hhea + 34);

	return 0;
	}

static Point midpoint(Point a, Point b) {
	Point pt;

//	return (Point) {
//		0.5 * (a.x + b.x),
//		0.5 * (a.y + b.y)
//	};
	pt.x.n=(a.x.n + b.x.n)/2;
	pt.y.n=(a.y.n + b.y.n)/2;
	return pt;
	}

/* Applies an affine linear transformation matrix to a set of points. */
static void transform_points(uint16_t numPts, Point *points, FixedPoint trf[6]) {

	while(numPts--) {
/* piciu		points[i] = (Point) {
			pt.x * trf[0] + pt.y * trf[2] + trf[4],
			pt.x * trf[1] + pt.y * trf[3] + trf[5]
			}*/
		points->x.n = FIXED_MULT(points->x.n, trf[0].n) + FIXED_MULT(points->y.n, trf[2].n) + trf[4].n;
		points->y.n = FIXED_MULT(points->x.n, trf[1].n) + FIXED_MULT(points->y.n, trf[3].n) + trf[5].n;
		points++;
		}
	}

FixedPoint fast_nextafter(FixedPoint x, FixedPoint y) {    // (è nel C99... ev. https://codebrowser.dev/glibc/glibc/math/s_nextafter.c.html
	if(y.n>x.n)
		x.n+=1;
	else if(y.n<x.n)
		x.n-=1;
  return x;
  }
static void clip_points(uint16_t numPts, Point *points, int16_t width, int16_t height) {

	while(numPts--) {
		if(points->x.n < MAKE_INT_FIXED(0)) {
			points->x.n = 0;
			}
		else if(points->x.n >= MAKE_INT_FIXED(width)) {
			FixedPoint n,n2;
			n2.n=MAKE_INT_FIXED(0);
			n.n=MAKE_INT_FIXED(width);
			points->x = fast_nextafter(n, n2);
			}
		if(points->y.n < MAKE_INT_FIXED(0)) {
			points->y.n = 0;
			}
		else if(points->y.n >= MAKE_INT_FIXED(height)) {
			FixedPoint n,n2;
			n2.n=MAKE_INT_FIXED(0);
			n.n=MAKE_INT_FIXED(height);
			points->y = fast_nextafter(n,n2);
			}
		points++;
		}
	}

static int8_t init_outline(Outline *outl) {

	/* TODO Smaller initial allocations */
#warning FARE FISSE e rimuovere malloc...
	outl->numPoints = 0;
	outl->capPoints = 64;
	if(!(outl->points = malloc(outl->capPoints * sizeof(*outl->points))))
		return -1;
	outl->numCurves = 0;
	outl->capCurves = 64;
	if(!(outl->curves = malloc(outl->capCurves * sizeof(*outl->curves))))
		return -1;
	outl->numLines = 0;
	outl->capLines = 64;
	if(!(outl->lines = malloc(outl->capLines * sizeof(*outl->lines))))
		return -1;
	return 0;
	}

static void free_outline(Outline *outl) {

	free(outl->points);
	free(outl->curves);
	free(outl->lines);
	}

static int8_t grow_points(Outline *outl) {
	void *mem;
	uint_fast16_t cap;

	assert(outl->capPoints);
	/* Since we use uint_fast16_t for capacities, we have to be extra careful not to trigger integer overflow. */
	if(outl->capPoints > UINT16_MAX / 2)
		return -1;
	cap = (uint_fast16_t)(2U * outl->capPoints);
	if(!(mem = reallocarray(outl->points, cap, sizeof *outl->points)))
		return -1;
	outl->capPoints = (uint_least16_t)cap;
	outl->points    = mem;
	return 0;
	}

static int8_t grow_curves(Outline *outl) {
	void *mem;
	uint_fast16_t cap;

	assert(outl->capCurves);
	if(outl->capCurves > UINT16_MAX / 2)
		return -1;
	cap = (uint_fast16_t)(2U * outl->capCurves);
	if(!(mem = reallocarray(outl->curves, cap, sizeof *outl->curves)))
		return -1;
	outl->capCurves = (uint_least16_t)cap;
	outl->curves    = mem;
	return 0;
	}

static int8_t grow_lines(Outline *outl) {
	void *mem;
	uint_fast16_t cap;

	assert(outl->capLines);
	if(outl->capLines > UINT16_MAX / 2)
		return -1;
	cap = (uint_fast16_t) (2U * outl->capLines);
	if(!(mem = reallocarray(outl->lines, cap, sizeof *outl->lines)))
		return -1;
	outl->capLines = (uint_least16_t)cap;
	outl->lines    = mem;
	return 0;
	}

static inline int8_t is_safe_offset(SFT_Font *font, uint_fast32_t offset, uint_fast32_t margin) {

	if(offset > font->size) 
		return 0;
	if((font->size-offset) < margin) 
		return 0;
	return 1;
	}

/* Like bsearch(), but returns the next highest element if key could not be found. */
static void *csearch(const void *key, const void *bbase,
	size_t nmemb, size_t size, int (*compar)(const void *, const void *)) {
	const uint8_t *bytes = bbase, *sample;
	size_t low = 0, high = nmemb - 1, mid;

	if(!nmemb) 
		return NULL;
	while(low != high) {
		mid = low + (high - low) / 2;
		sample = bytes + mid * size;
		if(compar(key, sample) > 0) {
			low = mid + 1;
			} 
		else {
			high = mid;
			}
		}
	return (uint8_t*)bytes + low * size;
	}

/* Used as a comparison function for [bc]search(). */
static int cmpu16(const void *a, const void *b) {
	return memcmp(a, b, 2);
	}

/* Used as a comparison function for [bc]search(). */
static int cmpu32(const void *a, const void *b) {
	return /**(uint32_t*)a - *(uint32_t*)b*/ memcmp(a, b, 4);
	}

static inline uint_least8_t getu8(SFT_Font *font, uint_fast32_t offset) {

	assert(offset + 1 <= font->size);
  
  if(font->source==SrcMapping) {
    uint8_t bbase;
    SuperFileRead(&font->file,&bbase,1);
  	return bbase;
    }
  else {
    return *(font->memory + offset);
    }
	}

static inline int_least8_t geti8(SFT_Font *font, uint_fast32_t offset) {

	return (int_least8_t)getu8(font, offset);
	}

static inline uint_least16_t getu16(SFT_Font *font, uint_fast32_t offset) {
  
	assert(offset + 2 <= font->size);
  
  if(font->source==SrcMapping) {
    uint16_t bbase;
    SuperFileRead(&font->file,&bbase,2);
  	return MAKEWORD(HIBYTE(bbase),LOBYTE(bbase));
    }
  else {
    const uint8_t *bbase = font->memory + offset;
  	return MAKEWORD(bbase[1],bbase[0]);
    }
	}

static inline int16_t geti16(SFT_Font *font, uint_fast32_t offset) {
	return (int_least16_t)getu16(font, offset);
	}

static inline uint32_t getu32(SFT_Font *font, uint_fast32_t offset) {
  assert(offset + 4 <= font->size);
  
  if(font->source==SrcMapping) {
    uint32_t bbase;
    SuperFileRead(&font->file,&bbase,4);
    return MAKELONG(MAKEWORD(HIBYTE(HIWORD(bbase)),LOBYTE(HIWORD(bbase))),
        MAKEWORD(HIBYTE(LOWORD(bbase)),LOBYTE(LOWORD(bbase))));
    }
  else {
    const uint8_t *bbase = font->memory + offset;
    return MAKELONG(MAKEWORD(bbase[3],bbase[2]),MAKEWORD(bbase[1],bbase[0]));
    }
  }

static int8_t gettable(SFT_Font *font, uint32_t tag, uint_fast32_t *offset) {
	void *match;
	unsigned int numTables;

	/* No need to bounds-check access to the first 12 bytes - this gets already checked by init_font(). */
	numTables = getu16(font, 4);
	if(!is_safe_offset(font, 12, (uint_fast32_t)numTables * 16))
		return -1;
	if(!(match = bsearch(&tag, font->memory+12, numTables, 16, cmpu32)))
		return -1;
	*offset = getu32(font, (uint_fast32_t)((uint8_t *)match - font->memory + 8));
	return 0;
	}

static int cmap_fmt4(SFT_Font *font, uint_fast32_t table, SFT_UChar charCode, SFT_Glyph *glyph) {
	const uint8_t *segPtr;
	uint_fast32_t segIdxX2;
	uint_fast32_t endCodes, startCodes, idDeltas, idRangeOffsets, idOffset;
	uint_fast16_t segCountX2, idRangeOffset, startCode, shortCode, idDelta, id;
	uint8_t key[2] = { HIBYTE(charCode), LOBYTE(charCode) };

	/* cmap format 4 only supports the Unicode BMP. */
	if(charCode > 0xFFFF) {
		*glyph = 0;
		return 0;
		}
	shortCode = (uint_fast16_t)charCode;
	if(!is_safe_offset(font, table, 8))
		return -1;
	segCountX2 = getu16(font, table);
	if((segCountX2 & 1) || !segCountX2)
		return -1;

	/* Find starting positions of the relevant arrays. */
	endCodes       = table + 8;
	startCodes     = endCodes + segCountX2 + 2;
	idDeltas       = startCodes + segCountX2;
	idRangeOffsets = idDeltas + segCountX2;
	if(!is_safe_offset(font, idRangeOffsets, segCountX2))
		return -1;

	/* Find the segment that contains shortCode by binary searching over
	 * the highest codes in the segments. */
	segPtr = csearch(key, font->memory + endCodes, segCountX2 / 2, 2, cmpu16);
	segIdxX2 = (uint_fast32_t)(segPtr - (font->memory + endCodes));

	/* Look up segment info from the arrays & short circuit if the spec requires. */
	if((startCode = getu16(font, startCodes + segIdxX2)) > shortCode)
		return 0;
	idDelta = getu16(font, idDeltas + segIdxX2);
	if(!(idRangeOffset = getu16(font, idRangeOffsets + segIdxX2))) {
		/* Intentional integer under- and overflow. */
		*glyph = (shortCode + idDelta) & 0xFFFF;
		return 0;
		}

	/* Calculate offset into glyph array and determine ultimate value. */
	idOffset = idRangeOffsets + segIdxX2 + idRangeOffset + 2U * (unsigned int) (shortCode - startCode);
	if(!is_safe_offset(font, idOffset, 2))
		return -1;
	id = getu16(font, idOffset);

	/* Intentional integer under- and overflow. */
	*glyph = id ? (id + idDelta) & 0xFFFF : 0;
	return 0;
	}

static int cmap_fmt6(SFT_Font *font, uint_fast32_t table, SFT_UChar charCode, SFT_Glyph *glyph) {
	unsigned int firstCode, entryCount;

	/* cmap format 6 only supports the Unicode BMP. */
	if(charCode > 0xFFFF) {
		*glyph = 0;
		return 0;
		}
	if(!is_safe_offset(font, table, 4))
		return -1;
	firstCode  = getu16(font, table);
	entryCount = getu16(font, table+2);
	if(!is_safe_offset(font, table, 4+2*entryCount))
		return -1;
	if(charCode < firstCode)
		return -1;
	charCode -= firstCode;
	if(!(charCode < entryCount))
		return -1;
	*glyph = getu16(font, table+4+2*charCode);

	return 0;
	}

static int cmap_fmt12_13(SFT_Font *font, uint_fast32_t table, SFT_UChar charCode, SFT_Glyph *glyph, int which) {
	uint32_t len, numEntries;
	uint_fast32_t i;

	*glyph = 0;

    /* check that the entire header is present */
	if(!is_safe_offset(font, table, 16))
		return -1;

	len = getu32(font, table + 4);

	/* A minimal header is 16 bytes */
	if(len < 16)
		return -1;

	if(!is_safe_offset(font, table, len))
		return -1;

	numEntries = getu32(font, table+12);

	for(i=0; i < numEntries; i++) {
		uint32_t firstCode, lastCode, glyphOffset;
		firstCode = getu32(font, table + (i*12)+16);
		lastCode = getu32(font, table + (i*12)+16+4);
		if(charCode < firstCode || charCode > lastCode)
			continue;
		glyphOffset = getu32(font, table + (i*12)+16+8);
		if(which == 12)
			*glyph = (charCode-firstCode) + glyphOffset;
		else
			*glyph = glyphOffset;
		return 0;
		}

	return 0;
	}

/* Maps Unicode code points to glyph indices. */
static int8_t glyph_id(SFT_Font *font, SFT_UChar charCode, SFT_Glyph *glyph) {
	uint_fast32_t cmap, entry, table;
	unsigned int idx, numEntries;
	int type, format;
	
	*glyph = 0;

	if(gettable(font, CMAP_TAG, &cmap) < 0)
		return -1;

	if(!is_safe_offset(font, cmap, 4))
		return -1;
	numEntries = getu16(font, cmap + 2);

	if(!is_safe_offset(font, cmap, 4 + numEntries * 8))
		return -1;

	/* First look for a 'full repertoire'/non-BMP map. */
	for(idx=0; idx < numEntries; idx++) {
		entry = cmap+4 + idx*8;
		type = getu16(font, entry) * 0100 + getu16(font, entry + 2);
		/* Complete unicode map */
		if(type == 0004 || type == 0312) {
			table = cmap + getu32(font, entry + 4);
			if(!is_safe_offset(font, table, 8))
				return -1;
			/* Dispatch based on cmap format. */
			format = getu16(font, table);
			switch(format) {
				case 12:
					return cmap_fmt12_13(font, table, charCode, glyph, 12);
					break;
				default:
					return -1;
					break;
				}
			}
		}

	/* If no 'full repertoire' cmap was found, try looking for a BMP map. */
	for(idx=0; idx < numEntries; idx++) {
		entry = cmap + 4 + idx * 8;
		type = getu16(font, entry) * 0100 + getu16(font, entry + 2);
		/* Unicode BMP */
		if(type == 0003 || type == 0301) {
			table = cmap + getu32(font, entry + 4);
			if(!is_safe_offset(font, table, 6))
				return -1;
			/* Dispatch based on cmap format. */
			switch(getu16(font, table)) {
				case 4:
					return cmap_fmt4(font, table+6, charCode, glyph);
					break;
				case 6:
					return cmap_fmt6(font, table+6, charCode, glyph);
					break;
				default:
					return -1;
					break;
				}
			}
		}

	return -1;
	}

static int8_t hor_metrics(SFT_Font *font, SFT_Glyph glyph, int16_t *advanceWidth, int16_t *leftSideBearing) {
	uint_fast32_t hmtx, offset, boundary;

	if(gettable(font, HMTX_TAG, &hmtx) < 0)
		return -1;
	if(glyph < font->numLongHmtx) {
		/* glyph is inside long metrics segment. */
		offset = hmtx + 4*glyph;
		if(!is_safe_offset(font, offset, 4))
			return -1;
		*advanceWidth = getu16(font, offset);
		*leftSideBearing = geti16(font, offset + 2);
		return 0;
		} 
	else {
		/* glyph is inside short metrics segment. */
		boundary = hmtx + 4U * (uint_fast32_t) font->numLongHmtx;
		if(boundary < 4)
			return -1;
		
		offset = boundary - 4;
		if(!is_safe_offset(font, offset, 4))
			return -1;
		*advanceWidth = getu16(font, offset);
		
		offset = boundary + 2 * (glyph - font->numLongHmtx);
		if(!is_safe_offset(font, offset, 2))
			return -1;
		*leftSideBearing = geti16(font, offset);
		return 0;
		}
	}

static int8_t glyph_bbox(const SFT *sft, uint_fast32_t outline, int16_t box[4]) {
	FixedPoint xScale, yScale, ft;

	/* Read the bounding box from the font file verbatim. */
	if(!is_safe_offset(sft->font, outline, 10))
		return -1;
	box[0] = geti16(sft->font, outline+2);
	box[1] = geti16(sft->font, outline+4);
	box[2] = geti16(sft->font, outline+6);
	box[3] = geti16(sft->font, outline+8);
	if(box[2] <= box[0] || box[3] <= box[1])
		return -1;

	/* Transform the bounding box into SFT coordinate space. */
	xScale.n = sft->xScale.n / sft->font->unitsPerEm;
	yScale.n = sft->yScale.n / sft->font->unitsPerEm;
	ft.n = (xScale.n * box[0]) + sft->xOffset.n;
	box[0] = fast_floor(ft);
	ft.n = (yScale.n * box[1]) + sft->yOffset.n;
	box[1] = fast_floor(ft);
	ft.n = (xScale.n * box[2]) + sft->xOffset.n;
	box[2] = fast_ceil(ft);
	ft.n = (yScale.n * box[3]) + sft->yOffset.n;
	box[3] = fast_ceil(ft);
	return 0;
	}

/* Returns the offset into the font that the glyph's outline is stored at. */
static int8_t outline_offset(SFT_Font *font, SFT_Glyph glyph, uint_fast32_t *offset) {
	uint_fast32_t loca, glyf;
	uint_fast32_t bbase, this, next;

	if(gettable(font, LOCA_TAG, &loca) < 0)		// non va se opentype... vedere...
		return -1;
	if(gettable(font, GLYF_TAG, &glyf) < 0)
		return -1;

	if(font->locaFormat == 0) {
		bbase = loca + 2*glyph;

		if(!is_safe_offset(font, bbase, 4))
			return -1;
		
		this = 2U * (uint_fast32_t) getu16(font, bbase);
		next = 2U * (uint_fast32_t) getu16(font, bbase + 2);
		} 
	else {
		bbase = loca + 4*glyph;

		if(!is_safe_offset(font, bbase, 8))
			return -1;

		this = getu32(font, bbase);
		next = getu32(font, bbase + 4);
		}

	*offset = this == next ? 0 : glyf + this;
	return 0;
	}

/* For a 'simple' outline, determines each point of the outline with a set of flags. */
static int8_t simple_flags(SFT_Font *font, uint_fast32_t *offset, uint_fast16_t numPts, uint8_t *flags) {
	uint_fast32_t off = *offset;
	uint_fast16_t i;
	uint8_t value = 0, repeat = 0;

	for(i=0; i < numPts; i++) {
		if(repeat) {
			repeat--;
			} 
		else {
			if(!is_safe_offset(font, off, 1))
				return -1;
			value = getu8(font, off++);
			if(value & REPEAT_FLAG) {
				if(!is_safe_offset(font, off, 1))
					return -1;
				repeat = getu8(font, off++);
				}
			}
		flags[i] = value;
		}
	*offset = off;
	return 0;
	}

/* For a 'simple' outline, decodes both X and Y coordinates for each point of the outline. */
static int8_t simple_points(SFT_Font *font, uint_fast32_t offset, uint_fast16_t numPts, 
  uint8_t *flags, Point *points) {
	long accum, value, bit;
	uint_fast16_t i;

	accum = 0L;
	for(i=0; i < numPts; i++) {
		if(flags[i] & X_CHANGE_IS_SMALL) {
			if(!is_safe_offset(font, offset, 1))
				return -1;
			value = (long)getu8(font, offset++);
			bit = !!(flags[i] & X_CHANGE_IS_POSITIVE);
			accum -= (value ^ -bit) + bit;
			} 
		else if(!(flags[i] & X_CHANGE_IS_ZERO)) {
			if(!is_safe_offset(font, offset, 2))
				return -1;
			accum += geti16(font, offset);
			offset += 2;
			}
		points[i].x.n = accum*FIXED_POINT_ONE;
		}

	accum = 0L;
	for(i=0; i < numPts; i++) {
		if(flags[i] & Y_CHANGE_IS_SMALL) {
			if(!is_safe_offset(font, offset, 1))
				return -1;
			value = (long)getu8(font, offset++);
			bit = !!(flags[i] & Y_CHANGE_IS_POSITIVE);
			accum -= (value ^ -bit) + bit;
			} 
		else if(!(flags[i] & Y_CHANGE_IS_ZERO)) {
			if(!is_safe_offset(font, offset, 2))
				return -1;
			accum += geti16(font, offset);
			offset += 2;
			}
		points[i].y.n = accum*FIXED_POINT_ONE;
		}

	return 0;
	}

static int8_t decode_contour(uint8_t *flags, uint_fast16_t basePoint, uint_fast16_t count, 
  Outline *outl) {
	uint_fast16_t i;
	uint_least16_t looseEnd, beg, ctrl, center, cur;
	bool gotCtrl;

	/* Skip contours with less than two points, since the following algorithm can't handle them and
	 * they should appear invisible either way (because they don't have any area). */
	if(count < 2) 
		return 0;

	assert(basePoint <= UINT16_MAX - count);

	if(flags[0] & POINT_IS_ON_CURVE) {
		looseEnd = (uint_least16_t)basePoint++;
		flags++;
		count--;
		} 
	else if(flags[count-1] & POINT_IS_ON_CURVE) {
		looseEnd = (uint_least16_t)(basePoint + --count);
		} 
	else {
		if(outl->numPoints >= outl->capPoints && grow_points(outl) < 0)
			return -1;

		looseEnd = outl->numPoints;
		outl->points[outl->numPoints++] = midpoint(outl->points[basePoint],
			outl->points[basePoint+count-1]);
		}

	beg = looseEnd;
	gotCtrl = FALSE;
	for(i=0; i < count; i++) {
		/* cur can't overflow because we ensure that basePoint + count < 0xFFFF before calling decode_contour(). */
		cur = (uint_least16_t)(basePoint + i);
		/* NOTE clang-analyzer will often flag this and another piece of code because it thinks that flags and
		 * outl->points + basePoint don't always get properly initialized -- even when you explicitly loop over both
		 * and set every element to zero (but not when you use memset). This is a known clang-analyzer bug:
		 * http://clang-developers.42468.n3.nabble.com/StaticAnalyzer-False-positive-with-loop-handling-td4053875.html */
		if(flags[i] & POINT_IS_ON_CURVE) {
			if(gotCtrl) {
				if(outl->numCurves >= outl->capCurves && grow_curves(outl) < 0)
					return -1;
//				outl->curves[outl->numCurves++] = (Curve) { beg, cur, ctrl };
				outl->curves[outl->numCurves].beg = beg;
				outl->curves[outl->numCurves].ctrl = ctrl;
				outl->curves[outl->numCurves++].end = cur;
				} 
			else {
				if(outl->numLines >= outl->capLines && grow_lines(outl) < 0)
					return -1;
//				outl->lines[outl->numLines++] = (Line) { beg, cur };
				outl->lines[outl->numLines].beg=beg;
				outl->lines[outl->numLines++].end=cur;
				}
			beg = cur;
			gotCtrl = FALSE;
			} 
		else {
			if(gotCtrl) {
				center = outl->numPoints;
				if(outl->numPoints >= outl->capPoints && grow_points(outl) < 0)
					return -1;
				outl->points[center] = midpoint(outl->points[ctrl], outl->points[cur]);
				outl->numPoints++;

				if(outl->numCurves >= outl->capCurves && grow_curves(outl) < 0)
					return -1;
//				outl->curves[outl->numCurves++] = (Curve) { beg, center, ctrl };
				outl->curves[outl->numCurves].beg = beg;
				outl->curves[outl->numCurves].ctrl = ctrl;
				outl->curves[outl->numCurves++].end = center;

				beg = center;
				}
			ctrl = cur;
			gotCtrl = TRUE;
			}
		}
	if(gotCtrl) {
		if(outl->numCurves >= outl->capCurves && grow_curves(outl) < 0)
			return -1;
//		outl->curves[outl->numCurves++] = (Curve) { beg, looseEnd, ctrl };
		outl->curves[outl->numCurves].beg = beg;
		outl->curves[outl->numCurves].ctrl = ctrl;
		outl->curves[outl->numCurves++].end = looseEnd;
		} 
	else {
		if(outl->numLines >= outl->capLines && grow_lines(outl) < 0)
			return -1;
//		outl->lines[outl->numLines++] = (Line) { beg, looseEnd };
		outl->lines[outl->numLines].beg=beg;
		outl->lines[outl->numLines++].end=looseEnd;
		}

	return 0;
	}

static int8_t simple_outline(SFT_Font *font, uint_fast32_t offset, uint16_t numContours, Outline *outl) {
	uint_fast16_t numPts;
	uint16_t i;
	uint_fast16_t basePoint = outl->numPoints;
	uint_fast16_t beg = 0;
	uint_fast16_t endPts[16];
	uint8_t flags[128];

	assert(numContours > 0);

	if(!is_safe_offset(font, offset, numContours * 2 + 2))
		goto failure;
	numPts = getu16(font, offset + (numContours - 1) * 2);
	if(numPts >= UINT16_MAX)
		goto failure;
	numPts++;
	if(outl->numPoints > UINT16_MAX - numPts)
		goto failure;

	while(outl->capPoints < basePoint+numPts) {
		if(grow_points(outl) < 0)
			goto failure;
		}
	
	for(i=0; i < numContours; i++) {
		endPts[i] = getu16(font, offset);
		offset += 2;
		}
	/* Ensure that endPts are never falling.
	 * Falling endPts have no sensible interpretation and most likely only occur in malicious input.
	 * Therefore, we bail, should we ever encounter such input. */
	for(i=0; i < numContours-1; i++) {
		if(endPts[i+1] < endPts[i]+1)
			goto failure;
		}
	offset += 2U + getu16(font, offset);

	if(simple_flags(font, &offset, numPts, flags) < 0)
		goto failure;
	if(simple_points(font, offset, numPts, flags, outl->points + basePoint) < 0)
		goto failure;
	outl->numPoints = (uint_least16_t)(outl->numPoints + numPts);

	beg = 0;
	for(i=0; i < numContours; i++) {
		uint_fast16_t count = endPts[i] - beg+1;
		if(decode_contour(flags+beg, basePoint+beg, count, outl) < 0)
			goto failure;
		beg = endPts[i] + 1;
		}

	return 0;

failure:
	return -1;
	}

static int8_t compound_outline(SFT_Font *font, uint_fast32_t offset, int8_t recDepth, Outline *outl) {
	FixedPoint local[6];
	uint_fast32_t outline;
	uint16_t flags,glyph,basePoint;

	/* Guard against infinite recursion (compound glyphs that have themselves as component). */
	if(recDepth >= 4)
		return -1;
	do {
		memset(local, 0, sizeof(local));
		if(!is_safe_offset(font, offset, 4))
			return -1;
		flags = getu16(font, offset);
		glyph = getu16(font, offset + 2);
		offset += 4;

		/* We don't implement point matching, and neither does stb_truetype for that matter. */
		if(!(flags & ACTUAL_XY_OFFSETS))
			return -1;

		/* Read additional X and Y offsets (in FUnits) of this component. */
		if(flags & OFFSETS_ARE_LARGE) {
			if(!is_safe_offset(font, offset, 4))
				return -1;
			local[4].mantissa = geti16(font, offset);
			local[5].mantissa = geti16(font, offset+2);
			offset += 4;
			} 
		else {
			if(!is_safe_offset(font, offset, 2))
				return -1;
			local[4].mantissa = geti8(font, offset);
			local[5].mantissa = geti8(font, offset+1);
			offset += 2;
			}
		if(flags & GOT_A_SINGLE_SCALE) {
			if(!is_safe_offset(font, offset, 2))
				return -1;
			local[0].mantissa = geti16(font, offset);
			local[0].n /= 16384;
			local[3] = local[0];
			offset += 2;
			} 
		else if(flags & GOT_AN_X_AND_Y_SCALE) {
			if(!is_safe_offset(font, offset, 4))
				return -1;
			local[0].mantissa = geti16(font, offset+0);
			local[0].n /= 16384;
			local[3].mantissa = geti16(font, offset+2);
			local[3].n /= 16384;
			offset += 4;
			} 
		else if(flags & GOT_A_SCALE_MATRIX) {
			if(!is_safe_offset(font, offset, 8))
				return -1;
			local[0].mantissa = geti16(font, offset+0);
			local[0].n /= 16384;
			local[1].mantissa = geti16(font, offset+2);
			local[1].n /= 16384;
			local[2].mantissa = geti16(font, offset+4);
			local[2].n /= 16384;
			local[3].mantissa = geti16(font, offset+6);
			local[3].n /= 16384;
			offset += 8;
			} 
		else {
			local[0].mantissa = 1;
			local[3].mantissa = 1;
			}

		/* At this point, Apple's spec more or less tells you to scale the matrix by its own L1 norm.
		 * But stb_truetype scales by the L2 norm. And FreeType2 doesn't scale at all.
		 * Furthermore, Microsoft's spec doesn't even mention anything like this.
		 * It's almost as if nobody ever uses this feature anyway. */
		if(outline_offset(font, glyph, &outline) < 0)
			return -1;
		if(outline) {
			basePoint = outl->numPoints;
			if(decode_outline(font, outline, recDepth + 1, outl) < 0)
				return -1;
			transform_points(outl->numPoints-basePoint, outl->points+basePoint, local);
			}
		} while(flags & THERE_ARE_MORE_COMPONENTS);

	return 0;
	}

static int8_t decode_outline(SFT_Font *font, uint_fast32_t offset, int8_t recDepth, Outline *outl) {
	int numContours;

	if(!is_safe_offset(font, offset, 10))
		return -1;
	numContours = geti16(font, offset);
	if(numContours > 0) {
		/* Glyph has a 'simple' outline consisting of a number of contours. */
		return simple_outline(font, offset+10, (unsigned int)numContours, outl);
		} 
	else if(numContours < 0) {
		/* Glyph has a compound outline combined from mutiple other outlines. */
		return compound_outline(font, offset+10, recDepth, outl);
		} 
	else {
		return 0;
		}
	}

/* A heuristic to tell whether a given curve can be approximated closely enough by a line. */
static bool is_flat(Outline *outl, Curve curve) {
	/*const*/ FixedPoint maxArea2,area2;
	Point a = outl->points[curve.beg];
	Point b = outl->points[curve.ctrl];
	Point c = outl->points[curve.end];
	Point g;
	Point h;

	g.x.n = b.x.n-a.x.n;
	g.y.n = b.y.n-a.y.n;
	h.x.n = c.x.n-a.x.n;
	h.y.n = c.y.n-a.y.n;
	maxArea2.n = MAKE_INT_FIXED(2);
	area2.n = abs(FIXED_MULT(g.x.n,h.y.n) - FIXED_MULT(h.x.n,g.y.n));
	return area2.n <= maxArea2.n;
	}

static int8_t tesselate_curve(Curve curve, Outline *outl) {

	/* From my tests I can conclude that this stack barely reaches a top height
	 * of 4 elements even for the largest font sizes I'm willing to support. And
	 * as space requirements should only grow logarithmically, I think 10 is
	 * more than enough. */
#define STACK_SIZE 10
	Curve stack[STACK_SIZE];
	uint8_t top = 0;

	for(;;) {
		if(is_flat(outl, curve) || top >= STACK_SIZE) {
			if(outl->numLines >= outl->capLines && grow_lines(outl) < 0)
				return -1;
		//	outl->lines[outl->numLines++] = (Line) { curve.beg, curve.end };
			outl->lines[outl->numLines].beg=curve.beg;
			outl->lines[outl->numLines++].end=curve.end;
			if(top == 0) 
				break;
			curve = stack[--top];
			} 
		else {
			uint_least16_t ctrl0 = outl->numPoints;
			uint_least16_t ctrl1;
			uint_least16_t pivot;
			if(outl->numPoints >= outl->capPoints && grow_points(outl) < 0)
				return -1;
			outl->points[ctrl0] = midpoint(outl->points[curve.beg], outl->points[curve.ctrl]);
			outl->numPoints++;

			ctrl1 = outl->numPoints;
			if(outl->numPoints >= outl->capPoints && grow_points(outl) < 0)
				return -1;
			outl->points[ctrl1] = midpoint(outl->points[curve.ctrl], outl->points[curve.end]);
			outl->numPoints++;

			pivot = outl->numPoints;
			if(outl->numPoints >= outl->capPoints && grow_points(outl) < 0)
				return -1;
			outl->points[pivot] = midpoint(outl->points[ctrl0], outl->points[ctrl1]);
			outl->numPoints++;

//			stack[top++] = (Curve) { curve.beg, pivot, ctrl0 };
			stack[top].beg = curve.beg;
			stack[top].ctrl = ctrl0;
			stack[top++].end = pivot;
//			curve = (Curve) { pivot, curve.end, ctrl1 };
			curve.beg = pivot;
			curve.end = curve.end;
			curve.ctrl = ctrl1;
			}
		}
	return 0;
#undef STACK_SIZE
	}

static int8_t tesselate_curves(Outline *outl) {
	unsigned int i;

	for(i=0; i < outl->numCurves; i++) {
		if(tesselate_curve(outl->curves[i], outl) < 0)
			return -1;
		}
	return 0;
	}

/* Draws a line into the buffer. Uses a custom 2D raycasting algorithm to do so. */
static void draw_line(Raster buf, Point origin, Point goal) {
	Point delta;
	Point nextCrossing;
	Point crossingIncr;
	FixedPoint halfDeltaX;
	FixedPoint prevDistance, nextDistance;
	FixedPoint xAverage, yDifference;
	struct { uint16_t x, y; } pixel;
	struct { int8_t x, y; } dir;
	int16_t step, numSteps = 0;
	Cell * /*restrict*/ cptr;
	FixedPoint ft;

	prevDistance.n = 0;

	delta.x.n = goal.x.n - origin.x.n;
	delta.y.n = goal.y.n - origin.y.n;
	dir.x = SIGN(delta.x.n);
	dir.y = SIGN(delta.y.n);

	if(!dir.y)
		return;
	
	crossingIncr.x.n = dir.x ? abs(FIXED_DIV(FIXED_POINT_ONE, delta.x.n)) : FIXED_POINT_ONE;
	crossingIncr.y.n = abs(FIXED_DIV(FIXED_POINT_ONE, delta.y.n));

	if(!dir.x) {
		pixel.x = fast_floor(origin.x);
		nextCrossing.x.n = MAKE_INT_FIXED(100);
		} 
	else {
		if(dir.x > 0) {
			pixel.x = fast_floor(origin.x);
			ft.n=MAKE_INT_FIXED(pixel.x);
			ft.n = origin.x.n - ft.n;
			nextCrossing.x.n = FIXED_MULT(ft.n, crossingIncr.x.n);
			nextCrossing.x.n = crossingIncr.x.n - nextCrossing.x.n;
			numSteps += fast_ceil(goal.x) - fast_floor(origin.x) - 1;
			} 
		else {
			pixel.x = fast_ceil(origin.x) - 1;
			ft.n=MAKE_INT_FIXED(pixel.x);
			ft.n = origin.x.n - ft.n;
			nextCrossing.x.n = FIXED_MULT(ft.n, crossingIncr.x.n);
			numSteps += fast_ceil(origin.x) - fast_floor(goal.x) - 1;
			}
		}

	if(dir.y > 0) {
		pixel.y = fast_floor(origin.y);
		ft.n=MAKE_INT_FIXED(pixel.y);
		ft.n = origin.y.n - ft.n;
		nextCrossing.y.n = FIXED_MULT(ft.n, crossingIncr.y.n);
		nextCrossing.y.n = crossingIncr.y.n - nextCrossing.y.n;
		numSteps += fast_ceil(goal.y) - fast_floor(origin.y) - 1;
		} 
	else {
		pixel.y = fast_ceil(origin.y) - 1;
		ft.n=MAKE_INT_FIXED(pixel.y);
		ft.n = origin.y.n - ft.n;
		nextCrossing.y.n = FIXED_MULT(ft.n, crossingIncr.y.n);
		numSteps += fast_ceil(origin.y) - fast_floor(goal.y) - 1;
		}

	nextDistance.n = MIN(nextCrossing.x.n, nextCrossing.y.n);
	halfDeltaX.n = delta.x.n/2;

	for(step=0; step < numSteps; step++) {
		int8_t alongX;
		xAverage.n = origin.x.n + FIXED_MULT((prevDistance.n + nextDistance.n), halfDeltaX.n);
		yDifference.n = nextDistance.n - prevDistance.n;
		yDifference.n = FIXED_MULT(yDifference.n, delta.y.n);
		cptr = &buf.cells[pixel.y*buf.width + pixel.x];
		cptr->cover.n += yDifference.n >> FIXED_32_TO_8;
//		cptr->cover.mantissa += yDifference.mantissa >> 0; cptr->cover.decimale += ((signed int)yDifference.decimale) >> FIXED_32_TO_8;
//		if(cptr->cover.mantissa == 0xfe) 			cptr->cover.mantissa=0xff;
		xAverage.n -= MAKE_INT_FIXED(pixel.x);
		ft.n=FIXED_MULT((FIXED_POINT_ONE - xAverage.n),yDifference.n);
//		cptr->area.mantissa += ft.mantissa >> 0; cptr->area.decimale += ((signed int)ft.decimale) >> FIXED_32_TO_8;
//		if(cptr->area.mantissa == 0xe) cptr->area.mantissa =0xf;
		cptr->area.n += ft.n >> FIXED_32_TO_8;
		prevDistance = nextDistance;
		alongX = nextCrossing.x.n < nextCrossing.y.n;
		pixel.x += alongX ? dir.x : 0;
		pixel.y += alongX ? 0 : dir.y;

		nextCrossing.x.n += alongX ? crossingIncr.x.n : 0;
		nextCrossing.y.n += alongX ? 0 : crossingIncr.y.n;
		nextDistance.n = MIN(nextCrossing.x.n, nextCrossing.y.n);
		}

	xAverage.n = origin.x.n + FIXED_MULT((prevDistance.n + FIXED_POINT_ONE), halfDeltaX.n);
	yDifference.n = FIXED_POINT_ONE - prevDistance.n;
	yDifference.n = FIXED_MULT(yDifference.n, delta.y.n);
	cptr = &buf.cells[pixel.y*buf.width + pixel.x];
#warning a volte pixely diventa negativo... verificare anche in windows
	cptr->cover.n += yDifference.n >> FIXED_32_TO_8;
//	cptr->cover.mantissa += yDifference.mantissa >> 0; cptr->cover.decimale += ((signed int)yDifference.decimale) >> FIXED_32_TO_8;
//	if(cptr->cover.mantissa == 0xe) cptr->cover.mantissa=0xf;
	xAverage.n -= MAKE_INT_FIXED(pixel.x);
	ft.n=FIXED_MULT((FIXED_POINT_ONE - xAverage.n),yDifference.n);
//	cptr->area.mantissa += ft.mantissa >> 0; cptr->area.decimale += ((signed int)ft.decimale) >> FIXED_32_TO_8;
//	if(cptr->area.mantissa == 0xe) cptr->area.mantissa =0xf;
		cptr->area.n += ft.n >> FIXED_32_TO_8;
	}


static void draw_lines(Outline *outl, Raster buf) {
	unsigned int i;

	for(i=0; i < outl->numLines; i++) {
		Line  line   = outl->lines[i];
		Point origin = outl->points[line.beg];
		Point goal   = outl->points[line.end];
		draw_line(buf, origin, goal);
		}
	}

/* Integrate the values in the buffer to arrive at the final image. */
static void post_process2(HDC hDC, GFX_COLOR f, GFX_COLOR b, uint16_t x, uint16_t y, Raster buf) {
	Cell *cell;
	FixedPoint4 accum;
	int16_t value;
	unsigned int i,j;

	cell     = buf.cells;
	for(j=0; j<buf.height; j++) {
		accum.n=0;
		for(i=0; i<buf.width; i++) {
			value  = abs(accum.n + cell->area.n);
			value  = MIN(value, 1 << FRACT_BITS4);

			value  = (value * 255) + (1 << (FRACT_BITS4-1));

			SetPixel(hDC,x+i,y+j,(value >> FRACT_BITS4) > 128 ? f : b);
      // FINIRE con rampa/tonalità antialiasing...
			accum.n += cell->cover.n;
//			if(accum.mantissa==-2)
	//			accum.mantissa=-1;

			cell++;
			}
		}
	}

static int render_outline(HDC hDC, GFX_COLOR f, GFX_COLOR b, uint16_t x, uint16_t y, 
  Outline *outl, FixedPoint transform[6], SFT_Image image) {
	Raster buf;
	unsigned int numPixels;
	
	numPixels = (unsigned int)image.width * (unsigned int)image.height;

	Cell cells[128*128];
#warning OCCHIO RIDURRE...
	memset(cells, 0, numPixels*sizeof(*cells));
	buf.cells  = cells;
	buf.width  = image.width;
	buf.height = image.height;

	transform_points(outl->numPoints, outl->points, transform);

	clip_points(outl->numPoints, outl->points, image.width, image.height);

	if(tesselate_curves(outl) < 0) {
		return -1;
		}

	draw_lines(outl, buf);
	post_process2(hDC, f,b, x,y, buf);

	return 0;
	}

