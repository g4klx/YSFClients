/*
 *   Copyright (C) 2012,2013,2015,2017,2018,2025 by Jonathan Naylor G4KLX
 *   Copyright (C) 2011 by DV Developer Group. DJ0ABR
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include "DTMF.h"

#include "Utils.h"

const unsigned char DTMF_VD2_MASK[] = { 0xCCU, 0xCCU, 0xDDU, 0xDDU, 0xEEU, 0xEEU, 0xFFU, 0xFFU, 0xEEU, 0xEEU, 0xDDU, 0x99U, 0x98U };
const unsigned char DTMF_VD2_SIG[]  = { 0x08U, 0x80U, 0xC9U, 0x10U, 0x26U, 0xA0U, 0xE3U, 0x31U, 0xE2U, 0xE6U, 0xD5U, 0x08U, 0x88U };

const unsigned char DTMF_VD2_SYM_MASK[] = { 0x33U, 0x33U, 0x22U, 0x22U, 0x11U, 0x11U, 0x11U, 0x11U, 0x22U, 0x66U, 0x66U };
const unsigned char DTMF_VD2_SYM0[] = { 0x33U, 0x11U, 0x22U, 0x02U, 0x00U, 0x00U, 0x01U, 0x11U, 0x00U, 0x04U, 0x62U };
const unsigned char DTMF_VD2_SYM1[] = { 0x33U, 0x10U, 0x20U, 0x20U, 0x00U, 0x01U, 0x01U, 0x10U, 0x00U, 0x04U, 0x62U };
const unsigned char DTMF_VD2_SYM2[] = { 0x22U, 0x23U, 0x02U, 0x02U, 0x00U, 0x10U, 0x01U, 0x01U, 0x00U, 0x04U, 0x62U };
const unsigned char DTMF_VD2_SYM3[] = { 0x22U, 0x22U, 0x00U, 0x20U, 0x00U, 0x11U, 0x01U, 0x00U, 0x00U, 0x04U, 0x62U };
const unsigned char DTMF_VD2_SYM4[] = { 0x11U, 0x11U, 0x22U, 0x02U, 0x01U, 0x00U, 0x00U, 0x11U, 0x00U, 0x06U, 0x44U };
const unsigned char DTMF_VD2_SYM5[] = { 0x11U, 0x10U, 0x20U, 0x20U, 0x01U, 0x01U, 0x00U, 0x10U, 0x00U, 0x06U, 0x44U };
const unsigned char DTMF_VD2_SYM6[] = { 0x00U, 0x23U, 0x02U, 0x02U, 0x01U, 0x10U, 0x00U, 0x01U, 0x00U, 0x06U, 0x44U };
const unsigned char DTMF_VD2_SYM7[] = { 0x00U, 0x22U, 0x00U, 0x20U, 0x01U, 0x11U, 0x00U, 0x00U, 0x00U, 0x06U, 0x44U };
const unsigned char DTMF_VD2_SYM8[] = { 0x33U, 0x11U, 0x22U, 0x02U, 0x10U, 0x00U, 0x11U, 0x11U, 0x22U, 0x60U, 0x22U };
const unsigned char DTMF_VD2_SYM9[] = { 0x33U, 0x10U, 0x20U, 0x20U, 0x10U, 0x01U, 0x11U, 0x10U, 0x22U, 0x60U, 0x22U };
const unsigned char DTMF_VD2_SYMA[] = { 0x22U, 0x23U, 0x02U, 0x02U, 0x10U, 0x10U, 0x11U, 0x01U, 0x22U, 0x60U, 0x22U };
const unsigned char DTMF_VD2_SYMB[] = { 0x22U, 0x22U, 0x00U, 0x20U, 0x10U, 0x11U, 0x11U, 0x00U, 0x22U, 0x60U, 0x22U };
const unsigned char DTMF_VD2_SYMC[] = { 0x11U, 0x11U, 0x22U, 0x02U, 0x11U, 0x00U, 0x10U, 0x11U, 0x22U, 0x62U, 0x04U };
const unsigned char DTMF_VD2_SYMD[] = { 0x11U, 0x10U, 0x20U, 0x20U, 0x11U, 0x01U, 0x10U, 0x10U, 0x22U, 0x62U, 0x04U };
const unsigned char DTMF_VD2_SYMS[] = { 0x00U, 0x23U, 0x02U, 0x02U, 0x11U, 0x10U, 0x10U, 0x01U, 0x22U, 0x62U, 0x04U };
const unsigned char DTMF_VD2_SYMH[] = { 0x00U, 0x22U, 0x00U, 0x20U, 0x11U, 0x11U, 0x10U, 0x00U, 0x22U, 0x62U, 0x04U };

const unsigned char VD2_SILENCE[] = { 0x7BU, 0xB2U, 0x8EU, 0x43U, 0x36U, 0xE4U, 0xA2U, 0x39U, 0x78U, 0x49U, 0x33U, 0x68U, 0x33U };

CDTMF::CDTMF() :
m_data(),
m_command(),
m_pressed(false),
m_releaseCount(0U),
m_pressCount(0U),
m_lastChar(' '),
m_missCount(0U)
{
}

CDTMF::~CDTMF()
{
}

WX_STATUS CDTMF::decodeVDMode2(unsigned char* payload, bool end)
{
	assert(payload != nullptr);

	payload += YSF_SYNC_LENGTH_BYTES + YSF_FICH_LENGTH_BYTES;

	for (unsigned int offset = 5U; offset < 90U; offset += 18U) {
		WX_STATUS status = decodeVDMode2Slice(payload + offset, end);
		if (status != WX_STATUS::NONE)
			return status;
	}

	return WX_STATUS::NONE;
}

static const unsigned char* const DTMF_VD2_KEYS[] = { DTMF_VD2_SYM0, DTMF_VD2_SYM1, DTMF_VD2_SYM2, DTMF_VD2_SYM3,
	DTMF_VD2_SYM4, DTMF_VD2_SYM5, DTMF_VD2_SYM6, DTMF_VD2_SYM7, DTMF_VD2_SYM8, DTMF_VD2_SYM9, DTMF_VD2_SYMA,
	DTMF_VD2_SYMB, DTMF_VD2_SYMC, DTMF_VD2_SYMD, DTMF_VD2_SYMS, DTMF_VD2_SYMH };
static const char DTMF_VD2_CHARS[] = "0123456789ABCD*#";

// A slice is taken as a key when its pattern is at most DTMF_VD2_TOLERANCE bits away and the next nearest key at least
// DTMF_VD2_SEPARATION bits further (the closest keys, 0/1, 2/3 ... and */#, differ in 6 of the 103 bits checked;
// VD2_SILENCE is at least 32 bits from any key). A key is released after DTMF_VD2_RELEASE slices in a row that are not
// a key, so one slice with bit errors inside a key neither ends it nor repeats it.
const unsigned int DTMF_VD2_TOLERANCE  = 4U;
const unsigned int DTMF_VD2_SEPARATION = 4U;
const unsigned int DTMF_VD2_RELEASE    = 2U;

static unsigned int countBits(unsigned char b)
{
	unsigned int n = 0U;
	for (; b != 0U; b &= b - 1U)
		n++;

	return n;
}

// The bits of a slice that differ from a key's pattern, of those its signature and symbol cover
static unsigned int keyDistance(const unsigned char* ambe, unsigned int key)
{
	unsigned int n = 0U;
	for (unsigned int i = 0U; i < 13U; i++) {
		unsigned char check = DTMF_VD2_MASK[i];
		unsigned char value = DTMF_VD2_SIG[i] & DTMF_VD2_MASK[i];
		if (i != 6U && i != 7U) {
			unsigned int s = (i < 6U) ? i : i - 2U;
			check |= DTMF_VD2_SYM_MASK[s];
			value  = (value & ~DTMF_VD2_SYM_MASK[s]) | (DTMF_VD2_KEYS[key][s] & DTMF_VD2_SYM_MASK[s]);
		}

		n += countBits((ambe[i] ^ value) & check);
	}

	return n;
}

WX_STATUS CDTMF::decodeVDMode2Slice(unsigned char* ambe, bool end)
{
	// The nearest key and the next nearest one
	unsigned int best = 0U, d1 = 999U, d2 = 999U;
	for (unsigned int key = 0U; key < 16U; key++) {
		unsigned int d = keyDistance(ambe, key);
		if (d < d1) {
			d2   = d1;
			d1   = d;
			best = key;
		} else if (d < d2) {
			d2 = d;
		}
	}

	if (!end && d1 <= DTMF_VD2_TOLERANCE && (d2 - d1) >= DTMF_VD2_SEPARATION) {
		char c = DTMF_VD2_CHARS[best];

		// Blank out the DTMF tones.
		::memcpy(ambe, VD2_SILENCE, 13U);

		m_missCount = 0U;
		if (c == m_lastChar) {
			m_pressCount++;
		} else {
			m_lastChar = c;
			m_pressCount = 0U;
		}

		if (!m_pressed && m_pressCount >= 3U) {
			m_data += c;
			m_releaseCount = 0U;
			m_pressed = true;
		}

		return validate();
	} else {
		// If it is not a DTMF Code
		if (!end && ++m_missCount < DTMF_VD2_RELEASE)
			return WX_STATUS::NONE;

		if ((end || m_releaseCount >= 100U) && m_data.length() > 0U) {
			m_command = m_data;
			m_data.clear();
			m_releaseCount = 0U;
		}

		m_pressed = false;
		m_releaseCount++;
		m_pressCount = 0U;
		m_lastChar = ' ';

		return validate();
	}
}

WX_STATUS CDTMF::validate() const
{
	if (m_command.empty())
		return WX_STATUS::NONE;

	size_t length = m_command.length();
	char first    = m_command.at(0U);

	if (length == 1U && first == '#') {
		return WX_STATUS::DISCONNECT;
	} else if (length == 3U && first == 'A') {
		for (unsigned int i = 1U; i < 3U; i++) {
			char c = m_command.at(i);
			if (c < '0' || c > '9')
				return WX_STATUS::NONE;
		}

		return WX_STATUS::CONNECT_FCS;
	} else if (length == 4U && first == 'A') {
		for (unsigned int i = 1U; i < 4U; i++) {
			char c = m_command.at(i);
			if (c < '0' || c > '9')
				return WX_STATUS::NONE;
		}

		return WX_STATUS::CONNECT_FCS;
	} else if (length == 6U && first == '#') {
		for (unsigned int i = 1U; i < 6U; i++) {
			char c = m_command.at(i);
			if (c < '0' || c > '9')
				return WX_STATUS::NONE;
		}

		if (m_command == "#99999")
			return WX_STATUS::DISCONNECT;

		return WX_STATUS::CONNECT_YSF;
	}

	return WX_STATUS::NONE;
}

std::string CDTMF::getReflector()
{
	std::string command = m_command;
	reset();

	if (command.empty())
		return "";

	return command.substr(1U);
}

void CDTMF::reset()
{
	m_data.clear();
	m_command.clear();
	m_pressed = false;
	m_pressCount = 0U;
	m_releaseCount = 0U;
	m_lastChar = ' ';
	m_missCount = 0U;
}
