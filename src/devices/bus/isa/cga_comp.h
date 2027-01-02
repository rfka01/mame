// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    IBM CGA composite output

    The composite signal is built one sample per 14.318 MHz dot clock from
    levels measured on a real card: the colour generator's output depends on
    the colours on both sides of a dot edge and on the carrier phase there,
    which decides the artifact colours of patterns that change colour every
    dot or two.  The levels are the measurements published by reenigne
    (Andrew Jenner).  The monitor side separates luma and chroma over one
    carrier cycle and takes its colour reference from colour 6, which is what
    the CGA sends as colour burst.

***************************************************************************/

#ifndef MAME_BUS_ISA_CGA_COMP_H
#define MAME_BUS_ISA_CGA_COMP_H

#pragma once

#include <vector>


class cga_composite_filter
{
public:
	// mode: CGA mode register (3D8h); burst: the monitor gets a colour burst;
	// new_cga: card part 1504910 (1983), whose composite output also mixes in R, G and B
	void update(uint8_t mode, bool burst, bool new_cga);

	// rgbi: one RGBI colour per dot clock, rgbi[0] at carrier phase 0; border: the
	// colour before and after; out: one pixel per dot clock
	void process(const uint8_t *rgbi, int count, uint8_t border, uint32_t *out);

private:
	float m_level[16][16][4];   // signal for left colour, right colour, carrier phase
	float m_black = 0.0f, m_scale = 1.0f;
	float m_ref_angle = 0.0f, m_ref_gain = 0.0f;
	bool m_burst = false;
	uint8_t m_mode = 0;
	bool m_new = false, m_valid = false;
	std::vector<float> m_signal;
};

#endif // MAME_BUS_ISA_CGA_COMP_H
