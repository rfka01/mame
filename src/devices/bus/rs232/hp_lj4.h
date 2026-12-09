// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

    HP LaserJet 4, 4 Plus and 4M Plus on an RS-232 port, LaserJet 4ML
    on LocalTalk

**********************************************************************/

#ifndef MAME_BUS_RS232_HP_LJ4_H
#define MAME_BUS_RS232_HP_LJ4_H

#pragma once

#include "rs232.h"

DECLARE_DEVICE_TYPE(RS232_HP_LJ4, device_rs232_port_interface)
DECLARE_DEVICE_TYPE(RS232_HP_LJ4PLUS, device_rs232_port_interface)
DECLARE_DEVICE_TYPE(RS232_HP_LJ4MPLUS, device_rs232_port_interface)
DECLARE_DEVICE_TYPE(RS232_HP_LJ4ML, device_rs232_port_interface)

#endif // MAME_BUS_RS232_HP_LJ4_H
