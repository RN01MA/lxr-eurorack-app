/*
 * masterDrive.c
 *
 * LXRE_MX master drive, see masterDrive.h.
 *
 * Curve g(u), unity slope at 0, ceiling 1.0 at |u| = 15/8, C2 smooth knee:
 *   v = u * 8/15,  s(v) = (15v - 10v^3 + 3v^5) / 8  (|v| < 1),  s = sign(v) beyond
 * Asymmetry: f(x) = g(x + b) - g(b), b = 0.45 fixed.
 * 1st order ADAA: y = (G(u) - G(u0)) / (u - u0) - g(b). In the polynomial
 * part the quotient is evaluated as a symmetric polynomial in v, v0 (exact,
 * no division, no float cancellation; measured error < -109 dBFS).
 * Drive: pre = 1 + drive/127 * 4.5, make-up = pre^-0.823 / g'(b) (level kept
 * within about +-0.25 dB on generated kits).
 *
 * GPLv3, part of LXRE_MX.
 */

#include "Soundengine/DSPAudio/masterDrive.h"
#include "Soundengine/config.h"
#include "stm32f7xx_hal.h"
#include <math.h>

#define MD_A		(8.f/15.f)		// u -> v
#ifndef MD_BIAS
#define MD_BIAS		0.45f			// asymmetry (u domain)
#endif
#ifndef MD_K
#define MD_K		4.5f			// pre gain at drive 127 = 1 + K
#endif
#ifndef MD_MAKEUP
#define MD_MAKEUP	0.823f			// make-up exponent (fitted on generated kits)
#endif
#ifndef MD_LIFT_DB
#define MD_LIFT_DB	0.f				// level lift at drive 127 (dB), 0 = level kept
#endif
#define MD_DC_R		0.99929f		// DC blocker pole, ~5 Hz at 44.14 kHz

typedef struct
{
	float v0;			// previous shaper input (v domain)
	float dcX, dcY;		// DC blocker
} MdChannel;

static MdChannel md_ch[2][2];		// [pair][L/R]
static uint8_t md_drive = 0;
static float md_pre = 1.f, md_out = 1.f, md_vb = 0.f, md_gb = 0.f;

static inline float md_s(float v)
{
	if(v >= 1.f) return 1.f;
	if(v <= -1.f) return -1.f;
	const float v2 = v*v;
	return v * (15.f - v2*(10.f - 3.f*v2)) * 0.125f;
}

static inline float md_S(float v)			// antiderivative of s, S(0) = 0
{
	const float av = fabsf(v);
	if(av >= 1.f) return 0.6875f + (av - 1.f);
	const float v2 = v*v;
	return v2 * (7.5f - v2*(2.5f - 0.5f*v2)) * 0.125f;
}

// (S(v) - S(v0)) / (v - v0)
static inline float md_quot(float v, float v0)
{
	if(fabsf(v) < 1.f && fabsf(v0) < 1.f)
	{
		const float s1 = v + v0;
		const float q2 = v*v + v0*v0;
		const float pr = v*v0;
		const float p3 = s1 * q2;					// (v^4 - v0^4) / (v - v0)
		const float p5 = s1 * (q2*q2 - pr*pr);		// (v^6 - v0^6) / (v - v0)
		return (7.5f*s1 - 2.5f*p3 + 0.5f*p5) * 0.125f;
	}
	if(v >= 1.f && v0 >= 1.f) return 1.f;
	if(v <= -1.f && v0 <= -1.f) return -1.f;
	const float dv = v - v0;
	if(fabsf(dv) < 1e-4f) return md_s(0.5f*(v + v0));
	return (md_S(v) - md_S(v0)) / dv;
}

static void md_setDrive(uint8_t drive)
{
	if(md_drive == 0 && drive != 0)
	{
		// coming out of bypass: start from silence (no click from stale state)
		for(int p=0; p<2; p++) for(int c=0; c<2; c++)
		{
			md_ch[p][c].v0 = MD_BIAS * MD_A;
			md_ch[p][c].dcX = md_ch[p][c].dcY = 0.f;
		}
	}
	md_drive = drive;
	if(!drive) return;
	md_pre = 1.f + drive * (MD_K / 127.f);
	md_vb = MD_BIAS * MD_A;
	md_gb = md_s(md_vb);
	const float vb2 = md_vb*md_vb;
	const float slope = MD_A * (15.f - 30.f*vb2 + 15.f*vb2*vb2) * 0.125f;	// g'(b)
	md_out = powf(md_pre, -MD_MAKEUP) / slope * 32768.f * powf(10.f, MD_LIFT_DB * (drive / 127.f) / 20.f);
}

IN_ITCM_RAM void masterDrive_process(const int32_t* acc, int16_t* out, uint32_t frames, uint8_t pair, uint8_t drive)
{
	if(pair == 0 && drive != md_drive) md_setDrive(drive);		// once per block (pair 0 runs first)
	const uint32_t n = frames * 2;

	if(!md_drive)
	{
		for(uint32_t i=0; i<n; i++) out[i] = (int16_t)__SSAT(acc[i], 16);
		return;
	}

	const float in = md_pre * MD_A / 32768.f;
	const float vb = md_vb, gb = md_gb, og = md_out;
	MdChannel* ch = md_ch[pair & 1];
	for(uint32_t i=0; i<n; i++)
	{
		MdChannel* c = &ch[i & 1];
		const float v = (float)acc[i] * in + vb;
		const float y = (md_quot(v, c->v0) - gb) * og;
		c->v0 = v;
		const float o = y - c->dcX + MD_DC_R * c->dcY;
		c->dcX = y; c->dcY = o;
		out[i] = (int16_t)__SSAT((int32_t)o, 16);
	}
}
