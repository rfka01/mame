// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    IBM CGA composite output, see cga_comp.h

***************************************************************************/

#include "emu.h"
#include "cga_comp.h"

#include <algorithm>
#include <cmath>
#include <numbers>


namespace {

// Composite level of the colour generator measured on an IBM CGA by reenigne
// (Andrew Jenner), indexed by left colour (bits 7-5), right colour (bits 4-2)
// and carrier phase (bits 1-0), on a scale where 0-252 spans black to white
// before the intensity bit is added.
const uint8_t measured_chroma[256] =
{
	  2,   2,   2,   2, 114, 174,   4,   3,   2,   1, 133, 135,   2, 113, 150,   4,
	133,   2,   1,  99, 151, 152,   2,   1,   3,   2,  96, 136, 151, 152, 151, 152,
	  2,  56,  62,   4, 111, 250, 118,   4,   0,  51, 207, 137,   1, 171, 209,   5,
	140,  50,  54, 100, 133, 202,  57,   4,   2,  50, 153, 149, 128, 198, 198, 135,
	 32,   1,  36,  81, 147, 158,   1,  42,  33,   1, 210, 254,  34, 109, 169,  77,
	177,   2,   0, 165, 189, 154,   3,  44,  33,   0,  91, 197, 178, 142, 144, 192,
	  4,   2,  61,  67, 117, 151, 112,  83,   4,   0, 249, 255,   3, 107, 249, 117,
	147,   1,  50, 162, 143, 141,  52,  54,   3,   0, 145, 206, 124, 123, 192, 193,
	 72,  78,   2,   0, 159, 208,   4,   0,  53,  58, 164, 159,  37, 159, 171,   1,
	248, 117,   4,  98, 212, 218,   5,   2,  54,  59,  93, 121, 176, 181, 134, 130,
	  1,  61,  31,   0, 160, 255,  34,   1,   1,  58, 197, 166,   0, 177, 194,   2,
	162, 111,  34,  96, 205, 253,  32,   1,   1,  57, 123, 125, 119, 188, 150, 112,
	 78,   4,   0,  75, 166, 180,  20,  38,  78,   1, 143, 246,  42, 113, 156,  37,
	252,   4,   1, 188, 175, 129,   1,  37, 118,   4,  88, 249, 202, 150, 145, 200,
	 61,  59,  60,  60, 228, 252, 117,  77,  60,  58, 248, 251,  81, 212, 254, 107,
	198,  59,  58, 169, 250, 251,  81,  80, 100,  58, 154, 250, 251, 252, 252, 252,
};

// measured level added by the intensity bit, indexed by the left and right bits
const float measured_intensity[4] = { 77.175381f, 88.654656f, 166.564623f, 174.228438f };

// weights of chroma, intensity, red, green and blue in the composite output of the 1983 card
constexpr float NEW_CHROMA = 0.29f / 0.72f, NEW_I = 0.32f / 0.28f, NEW_R = 0.10f / 0.28f, NEW_G = 0.22f / 0.28f, NEW_B = 0.07f / 0.28f;

// monitor settings, matched to pictures of real hardware (8088 MPH)
constexpr float HUE_OLD = 176.0f, HUE_NEW = 178.0f;   // degrees
constexpr float HUE_80COLUMN_TEXT = 10.0f;            // the 80 column text dot clock shifts the hue a little
constexpr float SAT_OLD = 0.25f, SAT_NEW = 0.20f;
constexpr float NEW_CONTRAST = 1.2f, NEW_BRIGHTNESS = -0.1f;

// luma and chroma are separated over one carrier cycle of four samples
constexpr float WEIGHT[5] = { 0.5f, 1.0f, 1.0f, 1.0f, 0.5f };
constexpr float CARRIER_COS[4] = { 1.0f, 0.0f, -1.0f, 0.0f };
constexpr float CARRIER_SIN[4] = { 0.0f, 1.0f, 0.0f, -1.0f };

inline void demodulate(const float *s, int phase, float &y, float &i, float &q)
{
	y = i = q = 0.0f;
	for (int j = -2; j <= 2; j++)
	{
		float const v = s[j] * WEIGHT[j + 2];
		y += v;
		i += v * CARRIER_COS[(phase + j) & 3];
		q += v * CARRIER_SIN[(phase + j) & 3];
	}
	y *= 0.25f;
	i *= 0.5f;
	q *= 0.5f;
}

inline uint32_t pack(float r, float g, float b)
{
	auto const c = [] (float v) { return uint32_t(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f)); };
	return 0xff000000 | (c(r) << 16) | (c(g) << 8) | c(b);
}

} // anonymous namespace


void cga_composite_filter::update(uint8_t mode, bool burst, bool new_cga)
{
	if (m_valid && (mode == m_mode) && (burst == m_burst) && (new_cga == m_new))
		return;
	m_valid = true;
	m_mode = mode;
	m_burst = burst;
	m_new = new_cga;

	for (int left = 0; left < 16; left++)
	{
		for (int right = 0; right < 16; right++)
		{
			int lc = left, rc = right;
			if (BIT(mode, 2))
			{
				// B/W bit: the colour generator gives a steady "on" for colours 1-7
				lc = (left & 8) | ((left & 7) ? 7 : 0);
				rc = (right & 8) | ((right & 7) ? 7 : 0);
			}
			for (int phase = 0; phase < 4; phase++)
			{
				float const c = measured_chroma[((lc & 7) << 5) | ((rc & 7) << 2) | phase];
				auto const bits = [left, right] (int bit) { return measured_intensity[BIT(left, bit) | (BIT(right, bit) << 1)]; };
				float v;
				if (!new_cga)
					v = c + bits(3);
				else
					v = c * NEW_CHROMA + bits(3) * NEW_I + bits(2) * NEW_R + bits(1) * NEW_G + bits(0) * NEW_B;
				m_level[left][right][phase] = v;
			}
		}
	}

	// black and white levels, and the colour reference from a field of colour 6
	float const black = m_level[0][0][0];
	float const white = m_level[15][15][0];
	float span = white - black;
	m_black = black;
	if (new_cga)
	{
		span /= NEW_CONTRAST;
		m_black = black - NEW_BRIGHTNESS * span;
	}
	m_scale = 1.0f / span;

	float s[5];
	for (int j = 0; j < 5; j++)
		s[j] = m_level[6][6][j & 3];
	float y, i, q;
	demodulate(&s[2], 2, y, i, q);
	m_ref_angle = atan2f(q, i);
	m_ref_gain = 1.0f / hypotf(i, q);
}

void cga_composite_filter::process(const uint8_t *rgbi, int count, uint8_t border, uint32_t *out)
{
	// sample x + 2 lies on the edge between dots x and x + 1 (carrier phase x & 3)
	m_signal.resize(count + 4);
	border &= 0x0f;
	for (int x = -2; x < count + 2; x++)
	{
		uint8_t const l = (x < 0 || x >= count) ? border : (rgbi[x] & 0x0f);
		uint8_t const r = (x + 1 < 0 || x + 1 >= count) ? border : (rgbi[x + 1] & 0x0f);
		m_signal[x + 2] = m_level[l][r][x & 3];
	}

	float const hue = (m_new ? HUE_NEW : HUE_OLD) + (((m_mode & 0x03) == 0x01) ? HUE_80COLUMN_TEXT : 0.0f);
	float const hue_rad = hue * std::numbers::pi_v<float> / 180.0f;
	float const sat = (m_new ? SAT_NEW : SAT_OLD) * m_ref_gain;

	for (int x = 0; x < count; x++)
	{
		float y, i, q;
		demodulate(&m_signal[x + 2], x & 3, y, i, q);
		float const luma = (y - m_black) * m_scale;
		if (!m_burst)
		{
			// without a colour burst the monitor's colour killer also drops the chroma trap,
			// so the picture keeps the full bandwidth: each dot from its own two edges
			float const *const e = &m_signal[x + 2];
			float const sharp = 0.5f * (e[-1] + e[0]);
			float const l = (sharp - m_black) * m_scale;
			*out++ = pack(l, l, l);
			continue;
		}

		// the monitor turns the chroma so that the burst lands on its reference
		float const angle = m_ref_angle - atan2f(q, i) + hue_rad;
		float const amp = hypotf(i, q) * sat;
		float const u = amp * cosf(angle);
		float const v = amp * sinf(angle);
		*out++ = pack(luma + 1.140f * v, luma - 0.395f * u - 0.581f * v, luma + 2.032f * u);
	}
}
