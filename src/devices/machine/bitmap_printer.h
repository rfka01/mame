// license:BSD-3-Clause
// copyright-holders: Golden Child
/*
   bitmap printer (dot printer)

    *   provides a page bitmap to draw on
    *   reads and writes pixels (representing printer dots)
    *   function to save the bitmap
    *   updates the bitmap to screen and draws the printhead
    *   printhead position given in m_xpos and m_ypos
    *   also provides a cr_stepper and a pf_stepper
    *   moving the cr_stepper/pf_stepper will update m_xpos/m_ypos according to ratio specified
    *   paper supply, one setting for all printers that offers what the mechanism
        can take: never runs out (the printer sees endless paper, each new single
        sheet starts like a loaded one; a tray is always full), sheet feeder, one
        sheet at a time, out of paper
    *   single sheets with a paper sensor and the distance from the sensor to the
        print line
    *   the paper screen keeps the physical proportions of the paper (width,
        visible height, horizontal and vertical resolution); set_paper_view()
        sets the visible height in inches; printers with a dot style are shown
        with full-size dots, the dot view is rebuilt only when the page changed
        or scrolled
    *   set_paper_texture() lets a printer draw its paper under the dots of
        the PDF pages
    *   a page of an endless roll starts at its first ink and is one paper
        length long; ink printed before the first paper feed is kept
    *   overlapping dots of different inks mix (each colour channel keeps the
        darker value)

 */

#include "screen.h"
#include "imagedev/pdfprinter.h"
#include "machine/steppers.h"

#include <cstdlib>
#include <vector>

#ifndef MAME_MACHINE_BITMAP_PRINTER_H
#define MAME_MACHINE_BITMAP_PRINTER_H

#pragma once

class bitmap_printer_device : public device_t
{
public:
	bitmap_printer_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	bitmap_printer_device(const machine_config &mconfig, const char *tag, device_t *owner, int paper_width, int paper_height, int hdpi, int vdpi);

	enum
	{
		LED_ERROR,
		LED_READY,
		LED_ONLINE
	};

	void set_led_state(int led, int value);
	void set_printhead_color(int headcolor, int bordcolor);
	void set_printhead_size(int xsize, int ysize, int bordersize);

	// marks the head in the paper view with what is fitted: one stripe per colour, left
	// to right (a black cartridge or ribbon: one black stripe, a colour one: its inks);
	// empty shows the border only.  May be called at any time
	void set_head_marking(std::vector<u32> colors);
	void setheadpos(int x, int y);

	void write_snapshot_to_file();

	// PDF output: dot appearance of the pages filed to the "printout" image
	void set_dot_style(const printer_dot_style &style) { m_dot_style = style; m_dot_style_set = true; }

	// paper that isn't plain white (coated, tinted), drawn under the dots of the
	// PDF pages; the canvas is greyscale unless the ink is colored (configuration time only)
	void set_paper_texture(std::function<void (printer_page_canvas &)> &&texture) { m_paper_texture = std::move(texture); }

	// height of the paper shown on the paper screen, in inches (configuration time only)
	void set_paper_view(double inches);

	// selectable paper (configuration time only): the bitmap is the printer's
	// mechanism; the selected sheet lies in it and is what is filed as a page
	enum : int
	{
		PAPER_FANFOLD_12 = 0,   // 240 mm x 12" fanfold
		PAPER_FANFOLD_11,       // 9.5" x 11" fanfold
		PAPER_A4,               // A4 single sheet
		PAPER_LETTER,           // US Letter single sheet
		PAPER_FORMATS
	};
	void set_paper_formats(u8 mask, int default_format);

	// the printer has a paper sensor and so a "Paper supply" setting; set by
	// set_paper_formats, printers with fixed paper or without a sensor say so
	// after that (configuration time only)
	void set_paper_sensor(bool sensor) { m_paper_sensor = sensor; }

	// a printer for fanfold paper and sheets that picks the sheets from its own
	// cassette: no sheet feeder to choose (configuration time only)
	void set_sheet_cassette(bool cassette) { m_cassette = cassette; }

	// "Paper supply" changed: 1 = there is paper, 0 = out of paper
	auto paper_callback() { return m_paper_cb.bind(); }

	// there is paper to take: not "out of paper"
	bool paper_supplied() const { return !m_paper_out; }

	// a tray printer can pick a sheet
	bool sheet_ready() const { return !m_paper_out && sheet_in(); }

	// new fanfold paper comes in, its top edge at ypos from the print line (negative:
	// not there yet); the page in the printer is filed
	void load_fanfold(int ypos);

	// a sheet has left the printer without being filed as a page
	void sheet_gone() { if (sheet_handling()) m_sheet_loaded = false; }

	// paper sensor: a single sheet's trailing edge passes it the load offset before
	// the end of the sheet reaches the print line
	bool paper_present() const { return !m_paper_out && sheet_in() && (!sheet_handling() || (m_ypos < m_sheet_height - m_sensor_rows)); }
	bool sheet_in() const { return !m_paper_mask || m_sheet_fanfold || m_sheet_loaded; }

	// the printer handles single sheets (friction feed, paper sensor sees each sheet);
	// false for fanfold paper and for sheets that are always loaded, which the
	// printer takes for endless paper
	bool sheet_handling() const { return single_sheet() && !m_always_loaded; }
	bool single_sheet() const { return m_paper_mask && !m_sheet_fanfold; }
	DECLARE_INPUT_CHANGED_MEMBER(insert_sheet);
	DECLARE_INPUT_CHANGED_MEMBER(paper_changed);

	// single sheets: distance from the paper sensor, where a new sheet's top edge stops,
	// to the print line; the firmware's loading feed moves it up from there
	// (configuration time only)
	void set_sheet_load_offset(double inches) { m_load_offset = inches; }

	// single sheets: a sheet is already in when the printer is switched on, instead of
	// arriving a moment later (configuration time only)
	void set_sheet_in_at_power_on(bool in) { m_sheet_at_power_on = in; }

	// "always loaded" single sheets: first print line of a new sheet, in inches from its
	// top edge, where the printer's own loading puts it (configuration time only)
	void set_sheet_top(double inches) { m_sheet_top = inches; }

	// the print line lies this far inside the printer (inkjets): the layout covers the
	// paper up to there, and the head is drawn just above that edge so it stays visible
	void set_print_depth(double inches) { m_print_depth = inches; m_head_above = true; }

	// show the head marking as ink dots on a light grey head instead of stripes: one dot,
	// three in a triangle, four as a triangle and a dot to its right (two cartridges), else a row;
	// HEAD_BODY_COLOR leaves a place empty
	static constexpr u32 HEAD_BODY_COLOR = 0xc8c8c8;
	void set_head_marking_dots(bool dots) { m_head_dots = dots; }

	// colour of the paper screen beside and behind the sheet (default: dark grey for the
	// mechanism; black leaves only the sheet in front of the layout's background)
	void set_platen_color(u32 color) { m_platen_color = color; }

	// draw the head just above the print line instead of below it (a tall head marking stays in view)
	void set_printhead_above(bool above) { m_head_above = above; }

	// moves the head in the paper view, ignoring steps of up to deadband columns (a
	// servo holding the carriage dithers by a count, which makes the head flicker)
	void follow_head(int x, int deadband) { if (std::abs(x - m_xpos) > deadband) m_xpos = x; }

	// printing on the new page has started: the head is no longer held at the top
	// of the page (printers that don't move it with the carriage stepper)
	void page_started() { m_newpage_flag = 0; }

	// rows of the selected sheet (of the bitmap when no paper is selectable)
	int sheet_rows() const { return page_rows(); }

	// lowest print position: a sheet being loaded is still below the print line
	int min_ypos() const { return m_paper_mask ? -m_paper_height : 0; }
	pdf_printer_device &pdf() { return *m_pdf; }

	void draw_pixel(int x, int y, int pixelval);
	int get_pixel(int x, int y);
	unsigned int &pix(int y, int x);

	void bitmap_clear_band(bitmap_rgb32 &bitmap, int from_line, int to_line, u32 color);
	void bitmap_clear_band(int from_line, int to_line, u32 color);
	void clear_to_pos(int to_line, u32 color = 0xffffff);

	int get_top_margin();
	int get_bottom_margin();
	int sheet_start_row();
	bool check_new_page();

	int update_stepper_delta(stepper_device *stepper, uint8_t pattern);
	void update_cr_stepper(int pattern);
	void update_pf_stepper(int pattern);

	void set_pf_stepper_ratio(int ratio0, int ratio1);
	void set_cr_stepper_ratio(int ratio0, int ratio1);

	void set_continuous_feed(bool continuous) { m_continuous_feed = continuous; }

	int m_cr_direction; // direction of carriage
	int m_xpos;
	int m_ypos;

protected:
	bitmap_printer_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_stop() override;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_reset_after_children() override;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	required_device<screen_device> m_screen;
	required_device<pdf_printer_device> m_pdf;
	required_device<stepper_device> m_pf_stepper;
	required_device<stepper_device> m_cr_stepper;

	required_ioport m_top_margin_ioport;
	required_ioport m_bottom_margin_ioport;
	required_ioport m_draw_marks_ioport;
	optional_ioport m_paper_ioport;
	optional_ioport m_supply_ioport;
	devcb_write_line m_paper_cb;

	bitmap_rgb32 m_page_bitmap; // page bitmap
	bitmap_rgb32 m_roll_bitmap; // continuous feed: rows retired from the page bitmap, held until a lap is ready to write

	static constexpr int DEFAULT_SCREEN_HEIGHT = 384; // match the height of the apple II driver
	static constexpr int m_distfrombottom = 50;  // print position from bottom of screen
	static constexpr int MAX_LEDS = 5;
	static constexpr u32 paper_color = 0xffffff;

	int m_printhead_color;
	std::vector<u32> m_head_marking;
	int m_printhead_bordercolor;
	int m_printhead_bordersize;
	int m_printhead_xsize;
	int m_printhead_ysize;
	int m_page_dirty;
	int m_paper_width;
	int m_paper_height;
	int m_hdpi;
	int m_vdpi;
	int m_clear_pos;
	int m_newpage_flag;  // single sheets: keeps the printhead at the top of the page until actual printing

	// fanfold paper: the paper beyond the perforation and the page before it
	bitmap_rgb32 m_spill;        // ink below the perforation, goes to the top of the next page
	bitmap_rgb32 m_prev_page;    // the page above the perforation, filed once the paper has moved on
	bool m_prev_pending;
	int m_prev_rows;
	int m_pf_row_base;           // rows of the pages fed past, for update_pf_stepper
	bool m_continuous_feed;
	int m_feed_hi;  // continuous feed: roll coordinates of the paper already
	int m_feed_lo;  // visited, never more than a paper length apart
	bool m_roll_dirty;
	bool m_roll_collected;
	int m_roll_first;      // roll coordinates of the collected run: a page starts at
	int m_roll_last;       // its first ink, a discontiguous row closes it out
	bool m_feed_forward;   // which end of the roll last exposed new paper
	int m_led_state[MAX_LEDS];
	int m_num_leds;
	int m_pf_stepper_ratio0;
	int m_pf_stepper_ratio1;
	int m_cr_stepper_ratio0;
	int m_cr_stepper_ratio1;

	printer_dot_style m_dot_style;
	bool m_dot_style_set;
	int m_screen_height;     // paper screen height in pixels
	bitmap_rgb32 m_dot_view; // paper screen: unexpanded view of the page
	bitmap_rgb32 m_view_cache; // paper screen: page with full-size dots
	u32 m_view_serial;       // bumped whenever the page bitmap changes
	u32 m_view_cached_serial;
	int m_view_cached_scroll;

	// paper supply
	enum : u8 { SUPPLY_ENDLESS = 0, SUPPLY_FEEDER, SUPPLY_BY_HAND, SUPPLY_OUT };
	bool m_paper_sensor;     // the printer has a paper sensor: "Paper supply" setting
	bool m_cassette;         // sheets come from the printer's own cassette

	// selectable paper
	u8 m_paper_mask;         // formats the mechanism takes, 0 = fixed paper (old behaviour)
	int m_paper_default;
	int m_sheet_height;      // rows of the selected sheet
	double m_print_depth = 0.0;  // print line inside the printer (inches)
	bool m_head_above = false;   // head drawn above the print line
	u32 m_platen_color = 0x3a3a3c;   // the paper screen beside and behind the sheet
	bool m_head_dots = false;        // head marking as ink dots
	int m_sheet_left;        // columns of the selected sheet in the mechanism
	int m_sheet_right;
	bool m_sheet_fanfold;
	bool m_greenbar;
	std::function<void (printer_page_canvas &)> m_paper_texture;
	bool m_unlimited_sheets;
	bool m_always_loaded;
	bool m_paper_out;
	bool m_sheet_loaded;
	double m_load_offset;
	bool m_sheet_at_power_on;
	double m_sheet_top;
	int m_sensor_rows;
	attotime m_last_feed;        // last paper motor step
	emu_timer *m_feeder_timer;   // single sheets: the next sheet arrives a moment after the last left

	TIMER_CALLBACK_MEMBER(feed_sheet);
	void load_sheet();

	void apply_paper();
	void write_sheet(bitmap_rgb32 &bitmap);
	void file_prev_page();
	bool fanfold_break();
	int page_rows() const { return m_paper_mask ? m_sheet_height : m_page_bitmap.height(); }
	void render_paper(bitmap_rgb32 &dst, int page_row0, int col0, bool screen);
	void paper_canvas(printer_page_canvas &page);

	void configure_screen(screen_device &screen);
	void touch() { m_view_serial++; }

	void flush_to_pdf();
	void expand_dots(const bitmap_rgb32 &src, bitmap_rgb32 &dst);   // stamps the ink of src onto dst
	void draw_printhead(bitmap_rgb32 &bitmap, int x, int y);
	u32 dimcolor(u32 incolor, int factor);

	int wrap_row(int y) const;
	void reset_feed_marks();
	void clear_roll_rows(int from_row, int to_row, u32 color = 0xffffff);
	bool flush_roll();
	bool collect_roll_row(int src);
	bool retire_roll_rows(int from_row, int to_row, bool forward);
	void finish_roll();
	bool row_has_ink(bitmap_rgb32 &bitmap, int row) const;
	void write_roll_page(bitmap_rgb32 &bitmap, int first_row);
	void write_bitmap_to_file(bitmap_rgb32 &bitmap);
	int calc_scroll_y(bitmap_rgb32& bitmap);
	uint32_t screen_update_bitmap(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	void draw7seg(u8 data, bool is_digit, int x0, int y0, int width, int height, int thick, bitmap_rgb32 &bitmap, u32 color, u32 erasecolor);
	void draw_number(int number, int x, int y, bitmap_rgb32& bitmap);
	void draw_inch_marks(bitmap_rgb32& bitmap);
};

DECLARE_DEVICE_TYPE(BITMAP_PRINTER, bitmap_printer_device)

#endif // MAME_MACHINE_BITMAP_PRINTER_H
