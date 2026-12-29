/*
Copyright (C) 2009 StrmnNrmn

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#pragma once

#include "Base/Types.h"

#include <array>
#include <cstdint>

struct TLBEntry
{
public:
	u32 pagemask, hi, pfne, pfno;
	u32 mask, g;

private:
	// For speed/convenience
	u32		mask2;			// Mask, Mask/2
	u32		vpnmask, vpn2mask;	// Vpn Mask, VPN/2 Mask
	u32		pfnohi, pfnehi;		// Even/Odd highbits
	u32		checkbit;

	u32		addrcheck;			// vpn2 & vpnmask

	static bool FindTLBEntry( u32 address, u32 * p_idx );
	void ForgetTranslations() const;

public:
	u32 GetStart() const	{ return addrcheck; }
	u32 GetEnd() const		{ return addrcheck + mask + 1; }
	void UpdateValue(u32 _pagemask, u32 _hi, u32 _pfne, u32 _pfno);
	void Reset();
	static u32 Translate(u32 address, bool& missing);
	static u32 TranslateWrite(u32 address, bool& missing, bool& not_dirty);
};

// ALIGNED_EXTERN(TLBEntry, g_TLBs[32], CACHE_ALIGN);
extern std::array<TLBEntry, 32> g_TLBs;

// Recent translations of mapped addresses, by 4KB page: DynaRecStubs.S looks here first. Battle for Naboo and
// Gauntlet Legends keep most of their data in mapped memory, more than 100,000 accesses per VI. The second table
// holds only pages that may be written to. Entries that depend on the ASID are left out.
static const u32 NUM_TLB_RECENT = 128;
struct STLBRecent
{
	u32			Page;		// The first address of the page. In an empty entry, a page that belongs elsewhere
	uintptr_t	Offset;		// Add the address to get the host's
};
extern STLBRecent gTLBRecentRead[ NUM_TLB_RECENT ];
extern STLBRecent gTLBRecentWrite[ NUM_TLB_RECENT ];
