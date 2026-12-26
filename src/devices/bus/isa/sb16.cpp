// license:BSD-3-Clause
// copyright-holders:Carl

// Soundblaster 16 - ISA LLE variant
//
/*
 * TODO:
 * - UART is connected to MIDI port, mixer, adc
 * - jagdead: Gus Tarballs utterances randomly drifts (enables both DMA controls)
 * - tentacle: misses voice playback quite often (voice mixing?)
 * - guimo: acts weird with sound detail and frequency (really a PIT bug?)
 * - Check dack DMAs to be against the intended line;
 * - PnP: 16-bit samples through the 8-bit DMA channel (configurations without
 *   a 16-bit channel);
 * - PnP: every card carries the serial number of the dumped one, so two of them
 *   in one system can't be told apart;
 * - PnP: the CT2940 is the same card with an IDE port as logical device 1;
 *
 */

#include "emu.h"
#include "sb16.h"

#include "speaker.h"


DEFINE_DEVICE_TYPE(ISA16_SB16, sb16_lle_device, "sb16", "SoundBlaster 16 Audio Adapter LLE")
DEFINE_DEVICE_TYPE(ISA16_SB16_PNP, sb16_pnp_device, "sb16_pnp", "Creative Labs Sound Blaster 16 PnP (CT2941)")

sb16_lle_device::sb16_lle_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	sb16_lle_device(mconfig, ISA16_SB16, tag, owner, clock)
{
}

sb16_lle_device::sb16_lle_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, type, tag, owner, clock),
	device_isa16_card_interface(mconfig, *this),
	m_opl3(*this, "opl3"),
	m_dsp(*this, "dsp"),
	m_mixer(*this, "mixer"),
	m_ldac(*this, "ldac"),
	m_rdac(*this, "rdac"),
	m_irqs(*this, "irqs"),
	m_joy(*this, "pc_joy"),
	m_mpu_byte(0)
{
}


void sb16_lle_device::host_io(address_map &map)
{
	map(0x00, 0x03).rw(m_opl3, FUNC(ymf262_device::read), FUNC(ymf262_device::write));
	map(0x04, 0x05).rw(m_mixer, FUNC(ct1745_mixer_device::read), FUNC(ct1745_mixer_device::write));
	map(0x06, 0x07).w(m_dsp, FUNC(ct1741_dsp_device::dsp_reset_w));
	map(0x08, 0x09).rw(m_opl3, FUNC(ymf262_device::read), FUNC(ymf262_device::write));
	map(0x0a, 0x0b).r(m_dsp, FUNC(ct1741_dsp_device::host_data_r));
	map(0x0c, 0x0d).rw(m_dsp, FUNC(ct1741_dsp_device::dsp_wbuf_status_r), FUNC(ct1741_dsp_device::host_cmd_w));
	map(0x0e, 0x0f).r(m_dsp, FUNC(ct1741_dsp_device::dsp_rbuf_status_r));
//  map(0x10, 0x13) CD-ROM interface
}

void sb16_lle_device::device_add_mconfig(machine_config &config)
{
	SPEAKER(config, "speaker", 2).front();

	CT1745(config, m_mixer);
	m_mixer->set_fm_tag(m_opl3);
	m_mixer->set_ldac_tag(m_ldac);
	m_mixer->set_rdac_tag(m_rdac);
	m_mixer->add_route(0, "speaker", 1.0, 0);
	m_mixer->add_route(1, "speaker", 1.0, 1);
	m_mixer->irq_select_read_cb().set([this] () {
		return m_irq_sel;
	});
	m_mixer->dma_select_read_cb().set([this] () {
		return m_dma_sel;
	});
	m_mixer->irq_status_cb().set([this] () {
		return (m_irqs->in_r<IRQS_IRQ8>() << 0) |
				(m_irqs->in_r<IRQS_IRQ16>() << 1) |
				(m_irqs->in_r<IRQS_IRQ_MIDI>() << 2) |
				(0x8 << 4);
	});

	CT1741(config, m_dsp, XTAL(24'000'000));
	m_dsp->ldac_write_cb().set(m_ldac, FUNC(dac_16bit_r2r_device::write));
	m_dsp->rdac_write_cb().set(m_rdac, FUNC(dac_16bit_r2r_device::write));
	m_dsp->irq8_cb().set(m_irqs, FUNC(input_merger_device::in_w<IRQS_IRQ8>));
	m_dsp->irq16_cb().set(m_irqs, FUNC(input_merger_device::in_w<IRQS_IRQ16>));
	m_dsp->drq8_cb().set(FUNC(sb16_lle_device::card_drq8_w));
	m_dsp->drq16_cb().set(FUNC(sb16_lle_device::card_drq16_w));
	m_dsp->speaker_off_cb().set(m_mixer, FUNC(ct1745_mixer_device::dac_speaker_off_cb));

	INPUT_MERGER_ANY_HIGH(config, m_irqs).output_handler().set(FUNC(sb16_lle_device::card_irq_w));

	DAC_16BIT_R2R(config, m_ldac, 0).add_route(ALL_OUTPUTS, m_mixer, 0.5, 0); // unknown DAC
	DAC_16BIT_R2R(config, m_rdac, 0).add_route(ALL_OUTPUTS, m_mixer, 0.5, 1); // unknown DAC

	YMF262(config, m_opl3, XTAL(14'318'181));
	m_opl3->add_route(0, m_mixer, 1.00, 0);
	m_opl3->add_route(1, m_mixer, 1.00, 1);
	m_opl3->add_route(2, m_mixer, 1.00, 0);
	m_opl3->add_route(3, m_mixer, 1.00, 1);

	PC_JOY(config, m_joy);
}

void sb16_lle_device::card_irq_w(int state)
{
	m_isa->irq5_w(state ? ASSERT_LINE : CLEAR_LINE);
}

void sb16_lle_device::card_drq8_w(int state)
{
	m_isa->drq1_w(state);
}

void sb16_lle_device::card_drq16_w(int state)
{
	m_isa->drq5_w(state);
}

u8 sb16_lle_device::dack_r(int line)
{
	return m_dsp->dack_r();
}

void sb16_lle_device::dack_w(int line, u8 data)
{
	m_dsp->dack_w(data);
}

uint16_t sb16_lle_device::dack16_r(int line)
{
	return m_dsp->dack16_r();
}

void sb16_lle_device::dack16_w(int line, uint16_t data)
{
	m_dsp->dack16_w(data);
}

// just using the old dummy mpu401 for now
uint8_t sb16_lle_device::mpu401_r(offs_t offset)
{
	uint8_t res;

	if (!machine().side_effects_disabled())
		m_irqs->in_w<IRQS_IRQ_MIDI>(CLEAR_LINE);
	if(offset == 0) // data
	{
		res = m_mpu_byte;
		if (!machine().side_effects_disabled())
			m_mpu_byte = 0xff;
	}
	else // status
	{
		// bit 7 queue empty (DSR), bit 6 DRR (Data Receive Ready?)
		res = ((m_mpu_byte != 0xff) ? 0 : 0x80) | 0x3f;
	}

	return res;
}

void sb16_lle_device::mpu401_w(offs_t offset, uint8_t data)
{
	if(offset == 0) // data
	{
		logerror("SB MPU401:%02x %02x\n",offset,data);
	}
	else // command
	{
		logerror("SB MPU401:%02x %02x\n",offset,data);

		switch(data)
		{
			case 0xff: // reset
				m_irqs->in_w<IRQS_IRQ_MIDI>(ASSERT_LINE);
				m_mpu_byte = 0xfe;
				break;
		}
	}
}

void sb16_lle_device::device_start()
{
	set_isa_device();

	// TODO: hardcoded for now
	// ---x ---- ?
	// ---- 1000 IRQ10
	// ---- 0100 IRQ7
	// ---- 0010 IRQ5
	// ---- 0001 IRQ2
	m_irq_sel = 0x12;
	// 100- ---- High DMA7
	// 010- ---- High DMA6
	// 001- ---- High DMA5
	// ---- 1-00 DMA3
	// ---- 0-10 DMA1
	// ---- 0-01 DMA0
	m_dma_sel = 0x22;

	m_isa->set_dma_channel(1, this, false);
	m_isa->set_dma_channel(5, this, false);

	save_item(NAME(m_mpu_byte));

	save_item(NAME(m_irq_sel));
	save_item(NAME(m_dma_sel));
}


void sb16_lle_device::device_reset()
{
	m_isa->drq1_w(0);
	m_isa->drq5_w(0);
	m_isa->irq5_w(0);

	m_irqs->in_w<IRQS_IRQ8>(0);
	m_irqs->in_w<IRQS_IRQ16>(0);
	m_irqs->in_w<IRQS_IRQ_MIDI>(0);
	remap(AS_IO, 0, 0xffff);
}

void sb16_lle_device::remap(int space_id, offs_t start, offs_t end)
{
	if (space_id == AS_IO)
	{
		m_isa->install_device(0x0200, 0x0207, read8smo_delegate(*subdevice<pc_joy_device>("pc_joy"), FUNC(pc_joy_device::joy_port_r)), write8smo_delegate(*subdevice<pc_joy_device>("pc_joy"), FUNC(pc_joy_device::joy_port_w)));
		m_isa->install_device(0x0220, 0x023f, *this, &sb16_lle_device::host_io);
		m_isa->install_device(0x0330, 0x0331, read8sm_delegate(*this, FUNC(sb16_lle_device::mpu401_r)), write8sm_delegate(*this, FUNC(sb16_lle_device::mpu401_w)));
		m_isa->install_device(0x0388, 0x038b, read8sm_delegate(*m_opl3, FUNC(ymf262_device::read)), write8sm_delegate(*m_opl3, FUNC(ymf262_device::write)));
	}
}


//**************************************************************************
//  SOUND BLASTER 16 PNP
//**************************************************************************

/*
 * CT2941: the same DSP and mixer as on the jumpered cards behind a Plug and Play
 * interface. The serial EEPROM (dumped by DerBaum) identifies the card as CTL0025
 * with four logical devices:
 *
 * 0  CTL0031  Audio     I/O 220-280 (DSP, mixer, OPL3), 300/330 (MPU-401), 388 (OPL3)
 *                       IRQ 5/7/10/11, DMA 0/1/3 (8-bit), 5/6/7 (16-bit)
 * 1  PNPFFFF  Reserved  one I/O port, no function (IDE on the CT2940)
 * 2  PNPFFFF  Reserved  one I/O port, no function
 * 3  CTL7001  Game      I/O 200
 *
 * Nothing is mapped until a PnP BIOS, an operating system or Creative's
 * Configuration Manager (CTCM) has activated the logical devices.
 */

ROM_START( sb16_pnp )
	ROM_REGION( 0x200, "pnp", 0 )
	ROM_LOAD( "ct2941.bin", 0x000, 0x200, CRC(e34d8660) SHA1(67f0597e2a469d5fa0716d5adfcc52cf281c9c52) )
ROM_END

const tiny_rom_entry *sb16_pnp_device::device_rom_region() const
{
	return ROM_NAME( sb16_pnp );
}

sb16_pnp_device::sb16_pnp_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	sb16_lle_device(mconfig, ISA16_SB16_PNP, tag, owner, clock),
	device_isapnp_card_interface(mconfig, *this, LD_COUNT),
	m_pnp_rom(*this, "pnp"),
	m_sb_base(0), m_mpu_base(0), m_opl_base(0), m_game_base(0),
	m_irq(-1), m_dma8(-1), m_dma16(-1),
	m_irq_state(0), m_drq8_state(0), m_drq16_state(0)
{
}

void sb16_pnp_device::device_start()
{
	set_isa_device();
	m_isa->add_pnp_card(*this);

	m_irq_sel = 0x10;
	m_dma_sel = 0x00;

	save_item(NAME(m_mpu_byte));
	save_item(NAME(m_irq_sel));
	save_item(NAME(m_dma_sel));
	save_item(NAME(m_irq_state));
	save_item(NAME(m_drq8_state));
	save_item(NAME(m_drq16_state));
}

void sb16_pnp_device::device_reset()
{
	m_irqs->in_w<IRQS_IRQ8>(0);
	m_irqs->in_w<IRQS_IRQ16>(0);
	m_irqs->in_w<IRQS_IRQ_MIDI>(0);
	card_drq8_w(0);
	card_drq16_w(0);
}

void sb16_pnp_device::device_reset_after_children()
{
	// all logical devices are inactive after power-up
	pnp_load_defaults();
}

void sb16_pnp_device::card_irq_w(int state)
{
	m_irq_state = state ? 1 : 0;
	m_isa->irq_w(m_irq, m_irq_state);
}

void sb16_pnp_device::card_drq8_w(int state)
{
	m_drq8_state = state ? 1 : 0;
	m_isa->drq_w(m_dma8, m_drq8_state);
}

void sb16_pnp_device::card_drq16_w(int state)
{
	m_drq16_state = state ? 1 : 0;
	m_isa->drq_w(m_dma16, m_drq16_state);
}

u8 sb16_pnp_device::pnp_rom_r(offs_t offset)
{
	return (offset < m_pnp_rom.length()) ? m_pnp_rom[offset] : 0xff;
}

u8 sb16_pnp_device::pnp_ld_write(u8 ld, u8 reg, u8 data)
{
	if (reg == PNP_ACTIVATE)
		return data;

	if (ld == LD_AUDIO)
	{
		switch (reg)
		{
		case PNP_IO_BASE + 0: case PNP_IO_BASE + 2: case PNP_IO_BASE + 4: return data & 0x03;
		case PNP_IO_BASE + 1: return data & 0xf0;
		case PNP_IO_BASE + 3: return data & 0xfc;
		case PNP_IO_BASE + 5: return data & 0xfc;
		case PNP_IRQ_SELECT:  return data & 0x0f;
		case PNP_DMA_SELECT + 0:
		case PNP_DMA_SELECT + 1: return data & 0x07;
		}
	}
	else
	{
		// game port and the reserved devices
		switch (reg)
		{
		case PNP_IO_BASE + 0: return data & 0x03;
		case PNP_IO_BASE + 1: return data & 0xf8;
		}
	}

	// everything else is fixed, there is no I/O range check
	return pnp_reg(ld, reg);
}

void sb16_pnp_device::pnp_ld_changed(u8 ld)
{
	const bool active = pnp_active(ld);

	if (ld == LD_GAME)
	{
		if (m_game_base)
			m_isa->unmap_device(m_game_base, m_game_base + 7);
		m_game_base = active ? pnp_io_base(LD_GAME, 0) : 0;
		install_game();
		return;
	}
	else if (ld != LD_AUDIO)
	{
		return;
	}

	// I/O ports
	if (m_sb_base)
		m_isa->unmap_device(m_sb_base, m_sb_base + 0x0f);
	if (m_mpu_base)
		m_isa->unmap_device(m_mpu_base, m_mpu_base + 3);
	if (m_opl_base)
		m_isa->unmap_device(m_opl_base, m_opl_base + 3);
	m_sb_base = active ? pnp_io_base(LD_AUDIO, 0) : 0;
	m_mpu_base = active ? pnp_io_base(LD_AUDIO, 1) : 0;
	m_opl_base = active ? pnp_io_base(LD_AUDIO, 2) : 0;
	install_audio();

	// interrupt
	const int irq = pnp_irq(LD_AUDIO, 0);
	const int new_irq = (active && irq) ? ((irq == 2) ? 9 : irq) : -1;
	if (new_irq != m_irq)
	{
		m_isa->irq_w(m_irq, CLEAR_LINE);
		m_irq = new_irq;
		m_isa->irq_w(m_irq, m_irq_state);
	}

	// DMA channels, 4 = none
	const auto move_dma =
			[this] (s8 &channel, int new_channel, u8 state)
			{
				if (new_channel == channel)
					return;
				if (channel >= 0)
				{
					m_isa->drq_w(channel, CLEAR_LINE);
					m_isa->set_dma_channel(channel, nullptr, false);
				}
				channel = new_channel;
				if (channel >= 0)
				{
					m_isa->set_dma_channel(channel, this, false);
					m_isa->drq_w(channel, state);
				}
			};
	const int dma8 = pnp_dma(LD_AUDIO, 0);
	const int dma16 = pnp_dma(LD_AUDIO, 1);
	move_dma(m_dma8, (active && dma8 < 4) ? dma8 : -1, m_drq8_state);
	move_dma(m_dma16, (active && dma16 > 4) ? dma16 : -1, m_drq16_state);

	// the mixer shows the selection to software that doesn't know PnP
	m_irq_sel = 0x10;
	switch (m_irq)
	{
	case 9:  m_irq_sel |= 0x01; break;
	case 5:  m_irq_sel |= 0x02; break;
	case 7:  m_irq_sel |= 0x04; break;
	case 10: m_irq_sel |= 0x08; break;
	}
	m_dma_sel = ((m_dma8 >= 0) ? (1 << m_dma8) : 0) | ((m_dma16 >= 0) ? (1 << m_dma16) : 0);
}

void sb16_pnp_device::install_audio()
{
	if (m_sb_base)
		m_isa->install_device(m_sb_base, m_sb_base + 0x0f, static_cast<sb16_lle_device &>(*this), &sb16_pnp_device::host_io);
	if (m_mpu_base)
		m_isa->install_device(m_mpu_base, m_mpu_base + 1, read8sm_delegate(*this, FUNC(sb16_pnp_device::mpu401_r)), write8sm_delegate(*this, FUNC(sb16_pnp_device::mpu401_w)));
	if (m_opl_base)
		m_isa->install_device(m_opl_base, m_opl_base + 3, read8sm_delegate(*m_opl3, FUNC(ymf262_device::read)), write8sm_delegate(*m_opl3, FUNC(ymf262_device::write)));
}

void sb16_pnp_device::install_game()
{
	if (m_game_base)
		m_isa->install_device(m_game_base, m_game_base + 7, read8smo_delegate(*m_joy, FUNC(pc_joy_device::joy_port_r)), write8smo_delegate(*m_joy, FUNC(pc_joy_device::joy_port_w)));
}

void sb16_pnp_device::remap(int space_id, offs_t start, offs_t end)
{
	if (space_id == AS_IO)
	{
		install_audio();
		install_game();
	}
}
