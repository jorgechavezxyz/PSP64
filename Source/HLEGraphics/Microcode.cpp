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

#include "Base/Types.h"
#include "HLEGraphics/Microcode.h"

#include "Core/ROM.h"
#include "Core/Memory.h"


#include "Debug/DBGConsole.h"
#include "Ultra/ultra_gbi.h"

#include <random>
#include <unordered_map>
#include <cstring> 

// Limit cache ucode entries to 6
// In theory we should never reach this max
#define MAX_UCODE_CACHE_ENTRIES 6

//*****************************************************************************
//
//*****************************************************************************
static void GBIMicrocode_SetCustomArray( u32 ucode_version, u32 ucode_offset );

static MicroCodeInstruction gCustomInstruction[256];
static const char * gCustomInstructionName[256];
#define SetCommand( cmd, func, name )	\
	gCustomInstruction[ cmd ] = func;	\
	gCustomInstructionName[ cmd ] = name;


//////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////
//                    uCode Config                      //
//////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////

// NoN			No Near clipping
// Rej			Reject polys with one or more points outside screenspace

//F3DEX: Extended fast3d. Vertex cache is 32, up to 18 DL links
//F3DLX: Compatible with F3DEX, GBI, but not sub-pixel accurate. Clipping can be explicitly enabled/disabled
//F3DLX.Rej: No clipping, rejection instead. Vertex cache is 64
//F3FLP.Rej: Like F3DLX.Rej. Vertex cache is 80
//L3DEX: Line processing, Vertex cache is 32.

//
// Used to keep track of used ucode entries
//
struct UcodeUsage
{
	bool ucode_set;

	u32 code_base;
	u32 data_base;
	
	UcodeInfo info;
};


static UcodeUsage gUcodeUsage[ MAX_UCODE_CACHE_ENTRIES ];

static bool	GBIMicrocode_DetectVersionString( u32 data_base, u32 data_size, char * str, u32 str_len )
{
	const s8 *ram = g_ps8RamBase;

	for ( u32 i = 0; i+2 < data_size; i++ )
	{
		if ( ram[ (data_base + i+0) ^ U8_TWIDDLE ] == 'R' &&
			 ram[ (data_base + i+1) ^ U8_TWIDDLE ] == 'S' &&
			 ram[ (data_base + i+2) ^ U8_TWIDDLE ] == 'P' )
		{
			char * p = str;
			char * e = str+str_len;

			// Loop while we haven't filled our buffer, and there's space for our terminator
			while (p+1 < e)
			{
				char c( ram[ (data_base + i)  ^ U8_TWIDDLE ] );
				if( c < ' ')
					break;

				*p++ = c;
				++i;
			}
			*p++ = 0;
			return true;
		}
	}
	return false;
}

static u32 GBIMicrocode_MicrocodeHash(u32 code_base, u32 code_size)
{
	const u8 * ram = g_pu8RamBase;
	u32 hash = 0;

	for (u32 i = 0; i < code_size; ++i)
	{
		hash = (hash << 4) + hash + ram[ (code_base+i) ^ U8_TWIDDLE ];   // Best hash ever!
	}
	return hash;
}

void GBIMicrocode_Reset()
{
	// Unset any previously cached ucode
	for (u32 i = 0; i < MAX_UCODE_CACHE_ENTRIES; i++)
 		gUcodeUsage[i].ucode_set = false;
}

//*****************************************************************************
//
//*****************************************************************************
struct MicrocodeData
{
	u32	ucode;
	u32 offset;

	const char *ucode_name;
};

static const std::unordered_map<u32, MicrocodeData> gMicrocodeDataMap = {
    std::make_pair(0x60256efc, MicrocodeData{GBI_CONKER, GBI_2, "RSP Gfx ucode F3DEXBG.NoN fifo 2.08 Yoshitaka Yasumoto 1999 Nintendo."}),
    std::make_pair(0x08c8627f, MicrocodeData{GBI_ZSORTBOSS, GBI_0, "ZSortBOSS"}),
    std::make_pair(0xfb605cf2, MicrocodeData{GBI_ZSORT, GBI_0, "ZSort"}),
    std::make_pair(0x6d8bec3e, MicrocodeData{GBI_T3D, GBI_1, "Turbo3D"}),
    std::make_pair(0x0c10181a, MicrocodeData{GBI_DKR, GBI_0, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0x713311dc, MicrocodeData{GBI_DKR, GBI_0, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0x23f92542, MicrocodeData{GBI_GE, GBI_0, "RSP SW Version: 2.0G, 09-30-96"}),
    std::make_pair(0x169dcc9d, MicrocodeData{GBI_DKR, GBI_0, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0x26da8a4c, MicrocodeData{GBI_LL, GBI_1, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0xcac47dc4, MicrocodeData{GBI_PD, GBI_0, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0xc62a1631, MicrocodeData{GBI_RS, GBI_0, "Factor 5 ucode: Star Wars Rogue Squadron"}),
    std::make_pair(0x6cbb521d, MicrocodeData{GBI_BETA, GBI_0, "RSP SW Version: 2.0D, 04-01-96"}),
    std::make_pair(0xdd560323, MicrocodeData{GBI_LL, GBI_1, "RSP Gfx ucode: Unknown"}),
    std::make_pair(0x64cc729d, MicrocodeData{GBI_BETA, GBI_0, "RSP SW Version: 2.0D, 04-01-96"}),
    std::make_pair(0xdd57a04e, MicrocodeData{GBI_F5INDI, GBI_0, "Factor 5 ucode: Indiana Jones and the Infernal Machine"}),
    std::make_pair(0x1f59be1a, MicrocodeData{GBI_F5INDI, GBI_0, "Factor 5 ucode: Star Wars Episode I - Battle for Naboo"})
};

UcodeInfo GBIMicrocode_SetCache(u32 index, u32 code_base, u32 data_base, 
	const MicroCodeInstruction * ucode_function, const char ** name, u32 ucode_version )
{
		std::default_random_engine FastRand;
	//
	// If the max of ucode entries is reached, spread it randomly
	// Otherwise we'll keep overriding the last entry
	//
	if (index >= MAX_UCODE_CACHE_ENTRIES)
	{
		DBGConsole_Msg(0, "Reached max of ucode entries, spreading entry..");
		index = FastRand() % MAX_UCODE_CACHE_ENTRIES;
	}

	UcodeUsage& used(gUcodeUsage[index]);
	used.ucode_set = true;
	used.code_base = code_base;
	used.data_base = data_base;
	
	used.info.func = ucode_function;
	used.info.name = name;
	used.info.ucode_version = ucode_version;
	return used.info;
}

UcodeInfo GBIMicrocode_DetectVersion( u32 code_base, u32 code_size, u32 data_base, u32 data_size )
{	u32 index;
	// Cheap way to cache ucodes, don't compare strings (too slow!) instead check the last used ucode entries which is alot faster.
	for( index = 0; index < MAX_UCODE_CACHE_ENTRIES; index++ )
	{
		const UcodeUsage &used = gUcodeUsage[ index ];

		// If this returns false, it means this entry its free to use
		if(!used.ucode_set)
			break;

		if( used.data_base == data_base && used.code_base == code_base)
		{
			return used.info; // Found a match!
		}
	}

	// If it wasn't the same ucode as the last time around, we'll hash it to check if is a custom ucode.
	u32 code_hash = GBIMicrocode_MicrocodeHash( code_base, code_size );

	auto it = gMicrocodeDataMap.find(code_hash);
	if (it != gMicrocodeDataMap.end())
	{
		const MicrocodeData& data = it->second;
		u32 ucode_version = data.ucode;
		u32 ucode_offset = data.offset;

        GBIMicrocode_SetCustomArray(ucode_version, ucode_offset);
        DBGConsole_Msg(0, "Detected Custom Ucode is: [M Ucode %d, 0x%08x, \"%s\", \"%s\"]",
                       ucode_version, code_hash, data.ucode_name, g_ROM.settings.GameName.c_str());
        return GBIMicrocode_SetCache(index, code_base, data_base, gCustomInstruction, gCustomInstructionName, ucode_version);
    }
	
	
	// If it wasn't a custom ucode. Try to detect by checking the version string in the microcode data.
	// This is faster than calculating a crc of the code
	// Select Fast3D ucode in case there's no match or if the version string its missing
	u32 ucode_version = GBI_0;

	char str[256] = "";
	if( !GBIMicrocode_DetectVersionString( data_base, data_size, str, 256 ) ) 
	{
		DBGConsole_Msg(0, "Unable to detect Ucode: [Y Version string its missing, defaulting to Fast3D ucode, expect errors]");
	}
	else
	{
		const char  *ucodes[] { "F3", "L3", "S2DEX" };
		char 		*match = nullptr;

		for(u32 j = 0; j < 3; j++)
		{
			if( (match = strstr(str, ucodes[j])) )
				break;
		}

		if( match )
		{
			if( strstr(match, "fifo") || strstr(match, "xbus") )
			{
				if( !strncmp(match, "S2DEX", 5) )
					ucode_version = GBI_2_S2DEX;
				else
					ucode_version = GBI_2;
			}
			else
			{
				if( !strncmp(match, "S2DEX", 5) )
					ucode_version = GBI_1_S2DEX;
				else
					ucode_version = GBI_1;
			}
		}
	}
	DBGConsole_Msg(0, "Detected Ucode is: [M Ucode %d, 0x%08x, \"%s\", \"%s\"]", ucode_version, code_hash, 
		str, g_ROM.settings.GameName.c_str());
	return GBIMicrocode_SetCache(index, code_base, data_base, gNormalInstruction[ ucode_version ], gNormalInstructionName[ ucode_version ], ucode_version);
}

//****************************************************'*********************************
// This is called after a custom ucode has been detected. This function gets cached and its only called once per custom ucode set
// Main resaon for this function is to save memory since custom ucodes share a common table
// USAGE:
//		ucode:			custom ucode: (ucode>= 5), defined in GBIVersion enum
//		offset:			offset to a normal ucode which this custom ucode is based of ex GBI0
//*************************************************************************************
static void GBIMicrocode_SetCustomArray( u32 ucode_version, u32 ucode_offset )
{
	//DBGConsole_Msg(0, "Building a custom array now.. version:%d >>> offset:%d",ucode_version, ucode_offset);
	
	for (u32 i = 0; i < 256; i++)
	{
		gCustomInstruction[i] = gNormalInstruction[ucode_offset][i];
		gCustomInstructionName[i] = gNormalInstructionName[ucode_offset][i];
	}

	// Start patching to create our custom ucode table ;)
	switch( ucode_version )
	{
		case GBI_GE:
			SetCommand( G_GBI1_RDPHALF_1, DLParser_RDPHalf1_GE,			"G_RDPHalf1_GE" );
			SetCommand( G_GE_TriX, DLParser_Trix_GE,					"G_TriX_GE" );
			break;
		case GBI_BETA:
			SetCommand( G_GBI1_VTX,	DLParser_GBI0_Vtx_Beta, 			"G_Vtx_Beta" );
			SetCommand( G_GBI1_TRI1, DLParser_GBI0_Tri1_Beta, 			"G_Tri1_Beta" );
			SetCommand( G_GBI1_TRI2, DLParser_GBI0_Tri2_Beta, 			"G_Tri2_Beta" );
			SetCommand( G_GBI1_LINE3D, DLParser_GBI0_Line3D_Beta,		"G_Line3_Beta" );
			break;
		case GBI_LL:
			SetCommand( 0x80, DLParser_Last_Legion_0x80,				"G_Last_Legion_0x80" );
			SetCommand( 0x00, DLParser_Last_Legion_0x00,				"G_Last_Legion_0x00" );
			SetCommand( G_RDP_TEXRECT, DLParser_TexRect_Last_Legion,	"G_TexRect_Last_Legion" );
			break;
		case GBI_T3D:		// Only its RDP commands go through the table, see Ucode_T3D.h
			break;
		case GBI_PD:
			SetCommand( G_GBI1_VTX, DLParser_Vtx_PD,					"G_Vtx_PD" );
			SetCommand( G_PD_VTXBASE, DLParser_Set_Vtx_CI_PD,			"G_Set_Vtx_CI_PD" );
			SetCommand( G_GBI1_RDPHALF_1, DLParser_RDPHalf1_GE,			"G_RDPHalf1_GE" );
			SetCommand( G_GE_TriX, DLParser_Trix_GE,					"G_TriX_GE" );
			break;
		case GBI_DKR:
			SetCommand( G_GBI1_MTX, DLParser_Mtx_DKR,		 			"G_Mtx_DKR" );
			SetCommand( G_GBI1_VTX, DLParser_GBI0_Vtx_DKR, 				"G_Vtx_DKR" );
			SetCommand( G_DKR_DMATRI, DLParser_DMA_Tri_DKR,  			"G_DMA_Tri_DKR" );
			SetCommand( G_DKR_DLINMEM, DLParser_DLInMem,		 		"G_DLInMem" );
			SetCommand( G_GBI1_MOVEWORD, DLParser_MoveWord_DKR, 		"G_MoveWord_DKR" );
			SetCommand( G_GBI1_TRI1, DLParser_Set_Addr_DKR, 			"G_Set_Addr_DKR" );
			SetCommand( G_GBI1_TEXTURE, DLParser_GBI1_Texture_DKR,		"G_Texture_DKR" );
			break;
		case GBI_CONKER:
			SetCommand( G_GBI2_VTX,	DLParser_Vtx_Conker, 				"G_Vtx_Conker" );
			SetCommand( G_GBI2_TRI1, DLParser_Tri1_Conker, 				"G_Tri1_Conker" );
			SetCommand( G_GBI2_TRI2, DLParser_Tri2_Conker,				"G_Tri2_Conker" );
			SetCommand( G_GBI2_MOVEWORD, DLParser_MoveWord_Conker,		"G_MoveWord_Conker");
			SetCommand( G_GBI2_MOVEMEM, DLParser_MoveMem_Conker,		"G_MoveMem_Conker" );
			for (u32 i = 0; i < 16; i++)
			{
				SetCommand( G_CONKER_QUAD + i, DLParser_Tri4_Conker, "G_Tri4_Conker" );
			}
			break;
		case GBI_ACCLAIM:
			//SetCommand( G_GBI2_MOVEMEM, DLParser_MoveMem_Acclaim, "G_MoveMem_Acclaim" );
			break;
		case GBI_ZSORT:
			SetCommand( 0xFF, DLParser_ZSort_SetCImg, "G_ZSort_SetCImg" );
			SetCommand( 0x80, DLParser_ZSort_Obj, "G_ZSort_Obj" );
			SetCommand( 0x81, DLParser_ZSort_RDPCmd, "G_ZSort_RDPCmd" );
			SetCommand( 0xDC, DLParser_ZSort_MoveMem, "G_ZSort_MoveMem" );
			SetCommand( 0xD6, DLParser_ZSort_MultMPMtx, "G_ZSort_MultMPMtx" );
			SetCommand( 0xD5, DLParser_ZSort_MtxCat, "G_ZSort_MtxCat" );
			SetCommand( 0xD2, DLParser_ZSort_Lighting, "G_ZSort_Lighting" );
			SetCommand( 0xD1, DLParser_ZSort_XfmLight, "G_ZSort_XfmLight" );
			SetCommand( 0xDA, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD9, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD8, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD7, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD4, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD3, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xD0, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xE1, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xF1, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0xDE, DLParser_GBI1_DL, "G_ZSort_DL" );
			SetCommand( 0xDF, DLParser_GBI1_EndDL, "G_ZSort_EndDL" );
			SetCommand( 0xDB, DLParser_GBI1_MoveWord, "G_ZSort_MoveWord" );
			SetCommand( 0xE2, DLParser_GBI1_SetOtherModeL, "G_ZSort_SetOtherModeL" );
			SetCommand( 0xE3, DLParser_GBI1_SetOtherModeH, "G_ZSort_SetOtherModeH" );
			break;
		case GBI_ZSORTBOSS:
			for( u32 i = 0; i < 0xE4; ++i )
			{
				SetCommand( i, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			}
			SetCommand( 0xF1, DLParser_ZSort_Ignored, "G_ZSort_Ignored" );
			SetCommand( 0x0E, DLParser_ZSort_RDPCmd, "G_ZSortBOSS_RDPCmd" );
			SetCommand( 0x02, DLParser_ZSortBOSS_EndMainDL, "G_ZSortBOSS_EndMainDL" );
			SetCommand( 0x04, DLParser_ZSortBOSS_MoveMem, "G_ZSortBOSS_MoveMem" );
			SetCommand( 0x06, DLParser_ZSortBOSS_MoveWord, "G_ZSortBOSS_MoveWord" );
			SetCommand( 0x08, DLParser_ZSortBOSS_TransposeMtx, "G_ZSortBOSS_TransposeMtx" );
			SetCommand( 0x0A, DLParser_ZSortBOSS_MtxCat, "G_ZSortBOSS_MtxCat" );
			SetCommand( 0x0C, DLParser_ZSortBOSS_MultMPMtx, "G_ZSortBOSS_MultMPMtx" );
			SetCommand( 0x10, DLParser_ZSortBOSS_Obj, "G_ZSortBOSS_Obj" );
			SetCommand( 0x12, DLParser_ZSortBOSS_WaitSignal, "G_ZSortBOSS_WaitSignal" );
			SetCommand( 0x14, DLParser_ZSortBOSS_Lighting, "G_ZSortBOSS_Lighting" );
			SetCommand( 0x18, DLParser_ZSortBOSS_TransformLights, "G_ZSortBOSS_TransformLights" );
			SetCommand( 0x1A, DLParser_ZSortBOSS_EndSubDL, "G_ZSortBOSS_EndSubDL" );
			SetCommand( 0x1C, DLParser_ZSortBOSS_Audio2, "G_ZSortBOSS_Audio2" );
			SetCommand( 0x1E, DLParser_ZSortBOSS_ClearBuffer, "G_ZSortBOSS_ClearBuffer" );
			SetCommand( 0x22, DLParser_ZSortBOSS_Audio3, "G_ZSortBOSS_Audio3" );
			SetCommand( 0x24, DLParser_ZSortBOSS_Audio4, "G_ZSortBOSS_Audio4" );
			SetCommand( 0x26, DLParser_ZSortBOSS_Audio1, "G_ZSortBOSS_Audio1" );
			SetCommand( 0xDD, DLParser_ZSortBOSS_UpdateMask, "G_ZSortBOSS_UpdateMask" );
			SetCommand( 0xDE, DLParser_ZSortBOSS_TriangleCommand, "G_ZSortBOSS_TriangleCommand" );
			SetCommand( 0xE2, DLParser_ZSortBOSS_SetOtherModeL, "G_ZSortBOSS_SetOtherModeL" );
			SetCommand( 0xE3, DLParser_ZSortBOSS_SetOtherModeH, "G_ZSortBOSS_SetOtherModeH" );
			SetCommand( 0xEF, DLParser_ZSortBOSS_SetOtherMode, "G_ZSortBOSS_SetOtherMode" );
			break;
		case GBI_RS:
			SetCommand( 0x00, DLParser_GBI1_SpNoop,						"G_SPNOOP" );
			SetCommand( 0x01, DLParser_F5Rogue_Mtx, "G_F5Rogue_Mtx" );
			SetCommand( 0x02, DLParser_F5Rogue_VertexColour, "G_F5Rogue_VertexColour" );
			SetCommand( 0x03, DLParser_F5Rogue_MoveMem, "G_F5Rogue_MoveMem" );
			SetCommand( 0x04, DLParser_F5Rogue_Vtx, "G_F5Rogue_Vtx" );
			SetCommand( 0x05, DLParser_F5Rogue_TriGen, "G_F5Rogue_TriGen" );
			SetCommand( 0x06, DLParser_F5Rogue_DL, "G_F5Rogue_DL" );
			SetCommand( 0x07, DLParser_F5Rogue_BranchDL, "G_F5Rogue_BranchDL" );
			SetCommand( 0xB3, DLParser_F5Rogue_SetOtherModeL, "G_F5Rogue_SetOtherModeL" );
			SetCommand( 0xB4, DLParser_F5Rogue_Tri, "G_F5Rogue_Tri" );
			SetCommand( 0xB6, DLParser_F5Rogue_ClearGeometryMode, "G_F5Rogue_ClearGeometryMode" );
			SetCommand( 0xBB, DLParser_F5Rogue_Texture, "G_F5Rogue_Texture" );
			SetCommand( 0xBC, DLParser_F5Rogue_MoveWord, "G_F5Rogue_MoveWord" );
			SetCommand( 0xBD, DLParser_F5Rogue_TexRectGen, "G_F5Rogue_TexRectGen" );
			SetCommand( 0xBE, DLParser_F5Rogue_SetOtherModeH, "G_F5Rogue_SetOtherModeH" );
			SetCommand( 0xBF, DLParser_F5Rogue_Tri, "G_F5Rogue_Tri" );
			SetCommand( 0xE4, DLParser_F5Rogue_TexRect, "G_F5Rogue_TexRect" );
			SetCommand( 0xE5, DLParser_F5Rogue_TexRect, "G_F5Rogue_TexRect" );
			SetCommand( 0xB5, DLParser_F5Indi_JumpDL, "G_F5Rogue_JumpDL" );
			SetCommand( 0xB7, DLParser_F5Indi_SetGeometryMode, "G_F5Rogue_SetGeometryMode" );
			SetCommand( 0xB8, DLParser_F5Indi_EndDL, "G_F5Rogue_EndDL" );
			break;
		case GBI_F5INDI:
			// Based on F3D (GBI_0) RDP commands 0xC0-0xFF. The geometry command space 0x00-0xBF
			// is entirely Factor 5's own: everything not listed here is a no-op (as in GLideN64).
			for (u32 i = 0; i < 0xC0; i++)
			{
				SetCommand( i, DLParser_F5Indi_Unknown,				"G_F5Indi_Unknown" );
			}
			// Unknown RDP commands must not end the display list (DLParser_Nothing pops it)
			for (u32 i = 0xC0; i < 0x100; i++)
			{
				if (gCustomInstruction[i] == DLParser_Nothing)
				{
					SetCommand( i, DLParser_F5Indi_Unknown,			"G_F5Indi_Unknown" );
				}
			}
			SetCommand( 0x00, DLParser_GBI1_SpNoop,						"G_SPNOOP" );
			SetCommand( 0x01, DLParser_F5Indi_MoveMem,					"G_F5Indi_MoveMem" );
			SetCommand( 0x02, DLParser_F5Indi_SetDListAddr,				"G_F5Indi_SetDListAddr" );
			SetCommand( 0x05, DLParser_F5Indi_GeometryGen,				"G_F5Indi_GeometryGen" );
			SetCommand( 0x06, DLParser_F5Indi_DL,						"G_F5Indi_DL" );
			SetCommand( 0x07, DLParser_F5Indi_BranchDL,					"G_F5Indi_BranchDL" );
			SetCommand( 0xB4, DLParser_F5Indi_Tri,						"G_F5Indi_Tri2" );
			SetCommand( 0xB5, DLParser_F5Indi_JumpDL,					"G_F5Indi_JumpDL" );
			SetCommand( 0xB6, DLParser_F5Indi_ClearGeometryMode,		"G_F5Indi_ClearGeometryMode" );
			SetCommand( 0xB7, DLParser_F5Indi_SetGeometryMode,			"G_F5Indi_SetGeometryMode" );
			SetCommand( 0xB8, DLParser_F5Indi_EndDL,					"G_F5Indi_EndDL" );
			SetCommand( 0xB9, DLParser_F5Indi_SetOtherMode_Cond,		"G_F5Indi_SetOtherMode_C" );
			SetCommand( 0xBA, DLParser_F5Indi_SetOtherMode,				"G_F5Indi_SetOtherMode" );
			SetCommand( 0xBB, DLParser_F5Indi_Texture,					"G_F5Indi_Texture" );
			SetCommand( 0xBC, DLParser_F5Indi_MoveWord,					"G_F5Indi_MoveWord" );
			SetCommand( 0xBE, DLParser_F5Naboo_BE,						"G_F5Naboo_TexturedPolygons" );
			SetCommand( 0xBF, DLParser_F5Indi_Tri,						"G_F5Indi_Tri1" );
			SetCommand( 0xE4, DLParser_F5Indi_TexRect,					"G_F5Indi_TexRect" );
			SetCommand( 0xE5, DLParser_F5Indi_TexRectFlip,				"G_F5Indi_TexRectFlip" );
			break;
		default:
			DAEDALUS_ERROR("Unknown custom ucode set:%d [Y Did you forget to define it?]");
			break;
	}
}
