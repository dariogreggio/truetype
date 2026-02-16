/* This file is part of libschrift.
 *
 * Â© 2019-2022 Thomas Oltmann and contributors
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 * 
	GD/C edited/improved, for PIC32, 20/1/25 -> 2026 GO TRUMP GO GO WW3 GO!!!
*/

#ifndef SCHRIFT_H
#define SCHRIFT_H 1

#include <xc.h>
#include "pc_pic_cpu.h"
#include "breakthrough.h"

#include "fat_sd/FSIO.h"
#if defined(USA_USB_HOST_MSD)
#include "../harmony_pic32mz/usb_host_msd.h"
#include "../harmony_pic32mz/usb_host_scsi.h"
#endif
#include "fat_ide/idefsio.h"
#include "superfile.h"


#include <stddef.h> /* size_t */
#include <stdint.h> /* uint_fast32_t, uint_least32_t */


#define FRACT_BITS 12		// con meno fa schifo e si schianta, con più non esce nulla
typedef union __attribute__((__packed__)) FIXED_POINT_12_20 {
	struct __attribute__((__packed__)) {
		unsigned int decimale:FRACT_BITS;			//0..9999(4095)
/*		union {
			struct {		// non va.. si sposta tutto, vabbe'
				signed int mantissa_parz:19;
				unsigned char sign:1;
				};*/
			signed int mantissa:(32-FRACT_BITS);			//0.. 
			//};
		};
	int32_t n;
	} FixedPoint;
#define FRACT_BITS4 6		// così va benone perché Cell va da 0 a 1! (tranne alcuni caratteri, specie se hanno pixel nella prima colonna, come 1 e 7... verificare ancora
typedef union __attribute__((__packed__)) FIXED_POINT_4_4 {
	struct __attribute__((__packed__)) {
		unsigned char decimale:FRACT_BITS4;			//0..99(15)
		signed char mantissa:(8-FRACT_BITS4);			//0.. 
		};
	int8_t n;		// con 16 era perfetto ma non voglio!
	} FixedPoint4;
#define FIXED_32_TO_8 (FRACT_BITS-FRACT_BITS4)
#define MAKE_FIXED_FLOAT4(x) (((float)(x)) / (1 << FRACT_BITS4))


// https://stackoverflow.com/questions/79677/whats-the-best-way-to-do-fixed-point-math
typedef int32_t INT_FIXED;
#define FIXED_POINT_ONE (1 << FRACT_BITS)
#define MAKE_INT_FIXED(x) ((x) << FRACT_BITS)
#define MAKE_FLOAT_FIXED(x) ((INT_FIXED)((x) * FIXED_POINT_ONE))
#define MAKE_FIXED_INT(x) ((x) >> FRACT_BITS)
#define MAKE_FIXED_FLOAT(x) (((float)(x)) / FIXED_POINT_ONE)

#define FIXED_MULT(x,y) ((x)*(y) >> FRACT_BITS)
#define FIXED_DIV(x,y) (((x) << FRACT_BITS) / (y))



#define SFT_DOWNWARD_Y 0x01

typedef struct _SFT				SFT;
typedef struct _SFT_Font		SFT_Font;
typedef uint_least32_t			SFT_UChar; /* Guaranteed to be compatible with char32_t. */
typedef uint_fast32_t			SFT_Glyph;
typedef struct _SFT_LMetrics	SFT_LMetrics;
typedef struct _SFT_GMetrics	SFT_GMetrics;
typedef struct _SFT_Kerning		SFT_Kerning;
typedef struct _SFT_Image		SFT_Image;

struct __attribute__((__packed__)) _SFT {
	SFT_Font *font;
	FixedPoint xScale;
	FixedPoint yScale;
	FixedPoint xOffset;
	FixedPoint yOffset;
	uint16_t   flags;
	};

struct __attribute__((__packed__)) _SFT_LMetrics {
	FixedPoint ascender;
	FixedPoint descender;
	FixedPoint lineGap;
	};

struct __attribute__((__packed__)) _SFT_GMetrics {
	FixedPoint advanceWidth;
	FixedPoint leftSideBearing;
	int16_t yOffset;
	int16_t minWidth;
	int16_t minHeight;
	};

struct __attribute__((__packed__)) _SFT_Kerning {
	FixedPoint xShift;
	FixedPoint yShift;
	};

struct __attribute__((__packed__)) _SFT_Image {
	void *pixels;
	int16_t width;
	int16_t height;
	};

#define FONT_TAG(a, b, c, d) (d<<24 | c<<16 | b<<8 | a)
#define GLYF_TAG FONT_TAG('g', 'l', 'y', 'f')
#define LOCA_TAG FONT_TAG('l', 'o', 'c', 'a')
#define HEAD_TAG FONT_TAG('h', 'e', 'a', 'd')
#define CMAP_TAG FONT_TAG('c', 'm', 'a', 'p')
#define HHEA_TAG FONT_TAG('h', 'h', 'e', 'a')
#define KERN_TAG FONT_TAG('k', 'e', 'r', 'n')
#define HMTX_TAG FONT_TAG('h', 'm', 't', 'x')

const char *sft_version(void);

SFT_Font *sft_loadmem (const void *mem, size_t size);
SFT_Font *sft_loadfile(const char *filename);
SFT_Font *sft_loadfileROM(const unsigned char fontimage[],uint32_t size);
void      sft_freefont(SFT_Font *font);

int sft_lmetrics(const SFT *sft, SFT_LMetrics *metrics);
int sft_lookup  (const SFT *sft, SFT_UChar codepoint, SFT_Glyph *glyph);
int sft_gmetrics(const SFT *sft, SFT_Glyph glyph, SFT_GMetrics *metrics);
int sft_kerning (const SFT *sft, SFT_Glyph leftGlyph, SFT_Glyph rightGlyph,
                 SFT_Kerning *kerning);
int sft_render (HDC hDC, const SFT *sft, SFT_Glyph glyph, SFT_Image image, 
    uint16_t x, uint16_t y, GFX_COLOR f, GFX_COLOR b);


extern unsigned char TT1238M_TTF[0x350c],FEDST_TTF[0x4a30],ARCHITRN_TTF[0x7ffc],BORDU_TTF[0x8088],
        STAGECOA_TTF[0x8ccc] /*,TT1238M_OTF[0x7f88]*/;


#endif

