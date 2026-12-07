// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Layout of a printer with a view of the computer's screen

***************************************************************************/

#include "emu.h"
#include "printer_host_layout.h"

#include <zlib.h>

#include <cstring>
#include <string>


void printer_host_layout::complete(device_t &printer)
{
	if (!m_layout.data || (m_layout.compression_type != internal_layout::compression::ZLIB))
		return;

	// the first screen that does not belong to the printer
	int host = -1, i = 0;
	std::string const own = std::string(printer.tag()) + ":";
	for (device_video_output_interface &screen : video_output_interface_enumerator(printer.mconfig().root_device()))
	{
		if (std::strncmp(screen.device().tag(), own.c_str(), own.size()))
		{
			host = i;
			break;
		}
		i++;
	}
	if (host == 0)
		return;     // the layout as built names screen 0

	std::string xml(m_layout.decompressed_size, '\0');
	uLongf xmllen = uLongf(xml.size());
	if (uncompress(reinterpret_cast<Bytef *>(xml.data()), &xmllen, m_layout.data, uLong(m_layout.compressed_size)) != Z_OK)
		return;
	xml.resize(xmllen);

	static char const marker[] = "<screen index=\"0\">";
	std::string::size_type pos = xml.find(marker);
	if (pos == std::string::npos)
		return;
	if (host < 0)
	{
		// no computer: leave out the views with its screen
		for ( ; pos != std::string::npos; pos = xml.find(marker))
		{
			std::string::size_type const start = xml.rfind("<view", pos);
			std::string::size_type const end = xml.find("</view>", pos);
			if ((start == std::string::npos) || (end == std::string::npos))
				return;
			xml.erase(start, end + std::strlen("</view>") - start);
		}
	}
	else
	{
		// every view with the computer's screen
		std::string const screen = util::string_format("<screen index=\"%d\">", host);
		for ( ; pos != std::string::npos; pos = xml.find(marker, pos + screen.size()))
			xml.replace(pos, std::strlen(marker), screen);
	}

	uLongf len = compressBound(uLong(xml.size()));
	m_data.resize(len);
	if (compress2(m_data.data(), &len, reinterpret_cast<Bytef const *>(xml.data()), uLong(xml.size()), 6) != Z_OK)
		return;
	m_data.resize(len);
	m_layout.decompressed_size = xml.size();
	m_layout.compressed_size = len;
	m_layout.compression_type = internal_layout::compression::ZLIB;
	m_layout.data = m_data.data();
}
