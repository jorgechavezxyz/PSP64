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

#ifndef HLEGRAPHICS_MICROCODE_H_
#define HLEGRAPHICS_MICROCODE_H_

#include "HLEGraphics/uCodes/Ucode.h"
#include "Base/Types.h"

//*****************************************************************************
// Enum
//*****************************************************************************
enum GBIVersion
{
	GBI_0 = 0,
	GBI_1,
	GBI_2,
	GBI_1_S2DEX,
	GBI_2_S2DEX,
	GBI_BETA,
	GBI_DKR,
	GBI_LL,
	GBI_GE,
	GBI_CONKER,
	GBI_PD,
	GBI_RS,
	GBI_ACCLAIM,
	GBI_T3D,		// Turbo3D: Dark Rift
	GBI_ZSORT,		// Mia Hamm Soccer 64, Michael Owen's World League Soccer 2000
	GBI_ZSORTBOSS,	// World Driver Championship
	GBI_F5INDI		// Factor 5: Indiana Jones and the Infernal Machine / Star Wars Ep.1 Battle for Naboo
};

extern u32 gUcodeVersion;		// GBIVersion of the running task

struct UcodeInfo
{
	const MicroCodeInstruction * func;
	const char ** name;
	u32 ucode_version;		// GBIVersion of the detected ucode (custom version for custom ucodes)
};

//*****************************************************************************
// Function
//*****************************************************************************

UcodeInfo GBIMicrocode_DetectVersion( u32 code_base, u32 code_size, u32 data_base, u32 data_size );
void GBIMicrocode_Reset();

#endif // HLEGRAPHICS_MICROCODE_H_
