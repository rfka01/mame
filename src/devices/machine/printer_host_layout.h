// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Layout of a printer with a view of the computer's screen

    A layout can only name a screen by its tag or by its index among all
    screens of the system.  The computer's screen has no common tag
    (":screen", ":screen0", a video card's screen in an ISA slot ...),
    and the printer's own screens may come first, so the printer's layout
    names it as screen index 0 and this fills in the index of the first
    screen that does not belong to the printer.  Without such a screen
    (the printer on its own) the views with the computer's screen are
    left out.

    Usage: in device_add_mconfig, set(layout_xxx) and
    config.set_default_layout(layout()); in device_config_complete,
    complete(*this).

***************************************************************************/

#ifndef MAME_MACHINE_PRINTER_HOST_LAYOUT_H
#define MAME_MACHINE_PRINTER_HOST_LAYOUT_H

#pragma once

#include <vector>


class printer_host_layout
{
public:
	printer_host_layout() : m_layout{ 0, 0, internal_layout::compression::NONE, nullptr } { }

	void set(internal_layout const &layout) { m_layout = layout; }
	internal_layout const &layout() const { return m_layout; }

	// fill in the computer's screen for "<screen index=\"0\">"
	void complete(device_t &printer);

private:
	internal_layout m_layout;
	std::vector<u8> m_data;
};

#endif // MAME_MACHINE_PRINTER_HOST_LAYOUT_H
