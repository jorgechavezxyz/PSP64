/*
Copyright (C) 2026 DaedalusX64 Team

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

//*****************************************************************************
// Factor 5 ucode used by
//   "Indiana Jones and the Infernal Machine"            (code hash 0xdd57a04e)
//   "Star Wars Episode I - Battle for Naboo"            (code hash 0x1f59be1a)
//
// Ported from GLideN64 src/uCodes/F5Indi_Naboo.cpp (microcode decoding by
// olivieryuyu, GLideN64 implementation by Gonetz and contributors, GPLv2+).
//
// The original RSP program keeps most of its state in DMEM, and the HLE
// emulates parts of it on a DMEM image. Daedalus has no DMEM image for gfx
// tasks, so this file keeps its own 4 KB image (gF5Dmem). On every task it is
// re-initialised from the task's ucode_data (what rspboot does on hardware),
// then the same handful of words GLideN64 clears are cleared.
//
// Conventions:
//  * DMEM/RDRAM are both stored as host-endian 32 bit words (byte address ^ 3,
//    half-word address ^ 1), exactly like GLideN64, so the decoding maths is
//    carried over as-is.
//  * Every DMEM access is masked to 12 bits (the image has 4 KB of slack after
//    it for small overruns), every RDRAM access is bounds-checked. Bad data
//    from the game must never crash the emulator.
//  * Unlike the GLideN64 main loop, Daedalus advances the PC *before* calling a
//    handler, so the current command lives at PC - 8.
//  * Factor 5's clip space has Y pointing down (GLideN64 negates Y after the
//    software transform). We keep the N64 clip-space position (N) for the
//    screen-space maths (particles), hand the renderer F * Combined (F = flip
//    Y) as the projection, and give it pre-projection positions (T) such that
//    projection * T == F * N.
//*****************************************************************************

#ifndef HLEGRAPHICS_UCODES_UCODE_F5INDI_H_
#define HLEGRAPHICS_UCODES_UCODE_F5INDI_H_

#include <algorithm>
#include <cmath>
#include <utility>

#define F5INDI_MOVEMEM			0x01
#define F5INDI_SET_DLIST_ADDR	0x02
#define F5INDI_GEOMETRY_GEN		0x05
#define F5INDI_DL				0x06
#define F5INDI_BRANCHDL			0x07
#define F5INDI_TRI2				0xB4
#define F5INDI_JUMPDL			0xB5
#define F5INDI_ENDDL			0xB8
#define F5INDI_MOVEWORD			0xBC
#define F5INDI_TRI1				0xBF
#define F5INDI_TEXRECT			0xE4
#define F5INDI_SETOTHERMODE		0xBA
#define F5INDI_SETOTHERMODE_C	0xB9
#define F5NABOO_BE				0xBE

#define F5_SHIFTR(v, s, w)	((u32)(((u32)(v) >> (s)) & ((0x01u << (w)) - 1)))
#define F5_SHIFTL(v, s, w)	((u32)(((u32)(v) & ((0x01u << (w)) - 1)) << (s)))

//*****************************************************************************
// State
//*****************************************************************************
static const u32 kF5DmemSize = 0x1000;
static const u32 kF5MaxVtx = 64;			// Vertex addresses are (0x600 + 40*i) in DMEM, 12 bit -> i < 64
static const u32 kF5MaxSubDLDepth = 4;
static const u32 kF5MaxFlowOps = 0x40000;	// Safety net against display lists looping forever

alignas(16) static u8	gF5Dmem[kF5DmemSize * 2];	// Second half is slack for overruns, never read back as DMEM
alignas(16) static u8	gF5Zero[0x400];				// Returned for out of range RDRAM reads
static u32				gF5DL[MAX_DL_STACK_SIZE];	// Per DL level "next chunk" address (first word of each DL)
static u32				gF5FlowOps = 0;
static u32				gF5SubDLDepth = 0;

struct F5Vertex
{
	DaedalusVtx4	v;			// What the renderer gets (TransformedPos/ProjectedPos/Colour/Texture/ClipFlags)
	glm::vec4		n;			// N64 clip-space position, Factor 5 convention (Y down)
	u32				nclip;		// GLideN64 style clip flags (x/y outside or w < 0.01)
	f32				fog;		// Fog factor (shade alpha) when G_FOG is on
};
static F5Vertex			gF5Vtx[kF5MaxVtx];

alignas(DATA_ALIGN) static glm::mat4 gF5Combined(1.0f);		// Forced combined matrix (MOVEMEM 0x0105C03F)
alignas(DATA_ALIGN) static glm::mat4 gF5CombinedInv(1.0f);
alignas(DATA_ALIGN) static glm::mat4 gF5VtxGenMtx(1.0f);		// Vertex generation matrix (MOVEMEM 0x010E403F)
static bool				gF5CombinedInvValid = true;
static s32				gF5StAdjust[16];

static f32				gF5VpScale[3] = { 160.0f, 120.0f, 0.5f };
static f32				gF5VpTrans[3] = { 160.0f, 120.0f, 0.5f };
static f32				gF5FogMult = 0.0f;			// Daedalus units (N64 multiplier / 255)
static f32				gF5FogOffs = 0.0f;
static f32				gF5FogMultRaw = 0.0f;
static f32				gF5FogOffsRaw = 0.0f;

static u32				gF5NextSlot = 0;			// Next free renderer vertex slot for the triangle batch
static u32				gF5NumTris = 0;				// Triangles accepted by AddTri in the current batch
static u32				gF5Rand = 0x12345678;

struct F5NabooData
{
	u16 AA;
	s16 BB;
	s16 EE;
	s16 HH;
	u8 DD;
	u8 CC;
	u8 TT;
	u8 pad;
};
static F5NabooData		gF5Naboo;

struct F5SWVertex
{
	s16 y, x;
	u16 flag;
	s16 z;
};
DAEDALUS_STATIC_ASSERT( sizeof(F5SWVertex) == 8 );

//*****************************************************************************
// Memory helpers
//*****************************************************************************
template <typename T>
static inline T * F5_Dmem(u32 addr)
{
	return reinterpret_cast<T*>(gF5Dmem + ((addr & (kF5DmemSize - 1)) & ~(u32)(alignof(T) - 1)));
}
static inline u8 &	F5_Dmem8(u32 addr)				{ return gF5Dmem[addr & (kF5DmemSize - 1)]; }
static inline u32	F5_DmemR32(u32 addr)			{ return *F5_Dmem<u32>(addr); }
static inline void	F5_DmemW32(u32 addr, u32 v)		{ *F5_Dmem<u32>(addr) = v; }
static inline u64	F5_DmemR64(u32 addr)			{ return ((u64)F5_DmemR32(addr + 4) << 32) | F5_DmemR32(addr); }	// host layout, as GLideN64's *(u64*)
static inline void	F5_DmemW64(u32 addr, u64 v)		{ F5_DmemW32(addr, (u32)v); F5_DmemW32(addr + 4, (u32)(v >> 32)); }

static inline bool F5_RdramValid(u32 addr, u32 size)
{
	return addr < MAX_RAM_ADDRESS && size <= MAX_RAM_ADDRESS && addr + size <= MAX_RAM_ADDRESS;
}

// Read-only pointer into RDRAM; returns zeros if [addr, addr+size) is out of range.
template <typename T>
static inline const T * F5_Rdram(u32 addr, u32 size = sizeof(T))
{
	addr &= 0x00FFFFFF;
	addr &= ~(u32)(alignof(T) - 1);
	if (!F5_RdramValid(addr, size) || size > sizeof(gF5Zero))
		return reinterpret_cast<const T*>(gF5Zero);
	return reinterpret_cast<const T*>(g_pu8RamBase + addr);
}
static inline u32 F5_RdramR32(u32 addr) { return *F5_Rdram<u32>(addr); }

static inline void F5_RdramToDmem(u32 dmem, u32 rdram, u32 len)
{
	dmem &= (kF5DmemSize - 1);
	rdram &= 0x00FFFFFF;
	if (len > kF5DmemSize) len = kF5DmemSize;		// dmem + len stays inside the slack
	if (!F5_RdramValid(rdram, len))
	{
		memset(gF5Dmem + dmem, 0, len);
		return;
	}
	memcpy(gF5Dmem + dmem, g_pu8RamBase + rdram, len);
}

static inline void F5_DmemToRdram(u32 rdram, u32 dmem, u32 len)
{
	dmem &= (kF5DmemSize - 1);
	rdram &= 0x00FFFFFF;
	if (len > kF5DmemSize) len = kF5DmemSize;
	if (!F5_RdramValid(rdram, len))
		return;
	memcpy(g_pu8RamBase + rdram, gF5Dmem + dmem, len);
}

// Address of the command currently being executed
static inline u32 F5_CurrentPC()
{
	if (gDlistStackPointer < 0)
		return 0;
	return gDlistStack.address[gDlistStackPointer] - 8;
}

// The current command and the words following it (multi word commands).
static inline const u32 * F5_Params(u32 size = 64)
{
	return F5_Rdram<u32>(F5_CurrentPC(), size);
}

static inline void F5_SkipBytes(u32 bytes)
{
	if (gDlistStackPointer >= 0)
		gDlistStack.address[gDlistStackPointer] += bytes;
}

static inline bool F5_CountFlowOp()
{
	if (++gF5FlowOps > kF5MaxFlowOps)
	{
		DBGConsole_Msg(0, "F5Indi: too many display list jumps, aborting task");
		gDlistStackPointer = -1;
		return false;
	}
	return true;
}

//*****************************************************************************
// Renderer glue
//*****************************************************************************
static void F5_ApplyGeometryMode()
{
	// Lighting and texgen are done by the ucode itself (DMEM colours / ST calc), never by Daedalus
	TnLMode TnL;
	TnL._u32 = 0;
	TnL.Fog			= gGeometryMode.GBI1_Fog;
	TnL.Shade		= gGeometryMode.GBI1_Shade;
	TnL.Zbuffer		= gGeometryMode.GBI1_Zbuffer;
	TnL.TriCull		= gGeometryMode.GBI1_CullFront | gGeometryMode.GBI1_CullBack;
	TnL.CullBack	= gGeometryMode.GBI1_CullBack;
	gRenderer->SetTnLMode( TnL._u32 );
}

static void F5_FlushTris()
{
	if (gF5NumTris > 0)
		gRenderer->FlushTris();
	gF5NumTris = 0;
	gF5NextSlot = 0;
}

static void F5_UpdateWorldProject()
{
	glm::mat4 flip(1.0f);
	flip[1][1] = -1.0f;
	gRenderer->SetF5WorldProject( flip * gF5Combined );
}

// GLideN64 gSPSWVertex: transform positions only, colours/ST are left untouched.
// gen == true uses the vertex generation matrix instead of the combined one.
static void F5_ProcessVertices(const F5SWVertex * src, u32 v0, u32 n, const bool * mask, bool gen)
{
	if (v0 >= kF5MaxVtx)
		return;
	if (n > kF5MaxVtx - v0)
		n = kF5MaxVtx - v0;

	if (gen && !gF5CombinedInvValid)
	{
		gF5CombinedInv = glm::inverse(gF5Combined);
		gF5CombinedInvValid = true;
	}

	const glm::mat4 & wp = gRenderer->GetF5WorldProject();
	const glm::mat4 & m = gen ? gF5VtxGenMtx : gF5Combined;
	const bool fog = gGeometryMode.GBI1_Fog;

	for (u32 i = 0; i < n; ++i)
	{
		if (mask != nullptr && !mask[i])
			continue;

		F5Vertex & vtx = gF5Vtx[v0 + i];
		const glm::vec4 w( f32(src[i].x), f32(src[i].y), f32(src[i].z), 1.0f );

		vtx.n = m * w;
		vtx.v.TransformedPos = gen ? (gF5CombinedInv * vtx.n) : w;
		glm::vec4 & p = vtx.v.ProjectedPos;
		p = wp * vtx.v.TransformedPos;

		u32 clip = 0;
		if		(p.x < -p.w)	clip |= X_POS;
		else if (p.x > p.w)		clip |= X_NEG;
		if		(p.y < -p.w)	clip |= Y_POS;
		else if (p.y > p.w)		clip |= Y_NEG;
		if		(p.z < -p.w)	clip |= Z_POS;
		else if (p.z > p.w)		clip |= Z_NEG;
		vtx.v.ClipFlags = clip;

		u32 nclip = 0;
		if (vtx.n.x > vtx.n.w)	nclip |= 1;
		if (vtx.n.x < -vtx.n.w)	nclip |= 2;
		if (vtx.n.y > vtx.n.w)	nclip |= 4;
		if (vtx.n.y < -vtx.n.w)	nclip |= 8;
		if (vtx.n.w < 0.01f)	nclip |= 16;
		vtx.nclip = nclip;

		if (fog)
		{
			if (p.w > 0.0f)
			{
				f32 f = (p.z / p.w) * gF5FogMult + gF5FogOffs;
				vtx.fog = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
			}
			else
			{
				vtx.fog = 0.0f;
			}
		}
	}
}

static inline void F5_SetVtxColour(u32 idx, u8 r, u8 g, u8 b, u8 a)
{
	glm::vec4 & c = gF5Vtx[idx & (kF5MaxVtx - 1)].v.Colour;
	c.x = r * (1.0f / 255.0f);
	c.y = g * (1.0f / 255.0f);
	c.z = b * (1.0f / 255.0f);
	c.w = a * (1.0f / 255.0f);
}

// GLideN64 F5INDI_AddVertices + DMA triangle: copies the three vertices (they are
// modified per triangle) into free renderer slots. Returns false if rejected.
static bool F5_AddTriangle(u32 v0, u32 v1, u32 v2, bool cull)
{
	if (v0 >= kF5MaxVtx || v1 >= kF5MaxVtx || v2 >= kF5MaxVtx)
		return false;

	if ((gF5Vtx[v0].nclip & gF5Vtx[v1].nclip & gF5Vtx[v2].nclip) != 0)
		return false;

	if (gF5NextSlot + 3 > kMaxN64Vertices)
		F5_FlushTris();

	const u32 idx[3] = { v0, v1, v2 };
	const bool prim_shade = !gGeometryMode.GBI1_Shade;
	const bool fog = gGeometryMode.GBI1_Fog;
	const glm::vec4 prim = prim_shade ? gRenderer->GetPrimitiveColour().GetColourV4() : glm::vec4(0.0f);
	for (u32 i = 0; i < 3; ++i)
	{
		DaedalusVtx4 v = gF5Vtx[idx[i]].v;
		if (prim_shade)
			v.Colour = prim;
		if (fog)
			v.Colour.w = gF5Vtx[idx[i]].fog;
		gRenderer->SetVtxProjected(gF5NextSlot + i, v);
	}

	if (!cull)
		gRenderer->SetCullMode(false, false);

	if (gRenderer->AddTri(gF5NextSlot, gF5NextSlot + 1, gF5NextSlot + 2))
	{
		gF5NextSlot += 3;
		gF5NumTris++;
	}

	if (!cull)
		gRenderer->SetCullMode(gGeometryMode.GBI1_CullFront | gGeometryMode.GBI1_CullBack, gGeometryMode.GBI1_CullBack);

	return true;
}

// Texture rectangle from float screen coordinates (GLideN64 gDPTextureRectangle)
static void F5_DrawTexRect(u32 tile, f32 ulx, f32 uly, f32 lrx, f32 lry, s16 s, s16 t, f32 dsdx, f32 dtdy, bool flip)
{
	if (lrx <= ulx || lry <= uly)
		return;

	const f32 w = lrx - ulx;
	const f32 h = lry - uly;
	s32 s1 = s + s32((flip ? h : w) * dsdx * 32.0f);
	s32 t1 = t + s32((flip ? w : h) * dtdy * 32.0f);
	if (s1 > 32767) s1 = 32767; else if (s1 < -32768) s1 = -32768;
	if (t1 > 32767) t1 = 32767; else if (t1 < -32768) t1 = -32768;

	TexCoord st0( s, t );
	TexCoord st1( (s16)s1, (s16)t1 );
	glm::vec2 xy0( ulx, uly );
	glm::vec2 xy1( lrx, lry );

	if (flip)
		gRenderer->TexRectFlip( tile, xy0, xy1, st0, st1 );
	else
		gRenderer->TexRect( tile, xy0, xy1, st0, st1 );
}

static inline f32 F5_ScreenX(const glm::vec4 & n)	{ return n.x / n.w * gF5VpScale[0] + gF5VpTrans[0]; }
static inline f32 F5_ScreenY(const glm::vec4 & n)	{ return n.y / n.w * gF5VpScale[1] + gF5VpTrans[1]; }
static inline f32 F5_ScreenZ(const glm::vec4 & n)	{ return n.z / n.w * gF5VpScale[2] + gF5VpTrans[2]; }

static void F5_SetPrimDepth(f32 z)
{
	// z is the viewport-mapped depth (0..1 for the usual viewport). Daedalus wants the 0..0x7FFF N64 value.
	s32 zi = s32(z * 32767.0f);
	if (zi < 0) zi = 0; else if (zi > 0x7FFF) zi = 0x7FFF;
	gRenderer->SetPrimitiveDepth( (u32)zi );
}

//*****************************************************************************
// Task start/end (called from DLParser_Process)
//*****************************************************************************
static void DLParser_F5Indi_BeginTask(u32 data_base, u32 data_size)
{
	// rspboot loads the ucode data segment into DMEM at the start of every task
	memset(gF5Dmem, 0, sizeof(gF5Dmem));
	if (data_size == 0 || data_size > 0xFC0)
		data_size = 0xFC0;
	F5_RdramToDmem(0, data_base, data_size & ~3u);

	// Same as GLideN64 _ProcessDListFactor5()
	static const u32 kClear[7] = { 0x11C, 0x120, 0x124, 0x37C, 0x58C, 0x5B0, 0x5B4 };
	for (u32 i = 0; i < 7; ++i)
		F5_DmemW32(kClear[i], 0);

	gF5FlowOps = 0;
	gF5SubDLDepth = 0;
	gF5NextSlot = 0;
	gF5NumTris = 0;

	// Every Factor 5 display list starts with an 8 byte header: the first word is the "next chunk" address used by JUMPDL
	u32 & pc = gDlistStack.address[0];
	pc &= 0x00FFFFFF;
	gF5DL[0] = F5_RdramR32(pc) & 0x00FFFFFF;
	pc += 8;

	F5_UpdateWorldProject();
	F5_ApplyGeometryMode();
	gRenderer->SetFogMultOffs(gF5FogMultRaw, gF5FogOffsRaw);
}

static void DLParser_F5Indi_EndTask()
{
	F5_FlushTris();
}

//*****************************************************************************
// Display list control
//*****************************************************************************
static void F5_UpdateF5DL()
{
	gF5DL[gDlistStackPointer] = F5_RdramR32(gDlistStack.address[gDlistStackPointer]) & 0x00FFFFFF;
}

// Point the current level at a new F5 display list (skips its 8 byte header)
static bool F5_SetDL(u32 address)
{
	address &= 0x00FFFFFF;
	if (!F5_RdramValid(address, 16))
	{
		DBGConsole_Msg(0, "F5Indi: invalid display list address 0x%08x", address);
		gDlistStackPointer--;
		return false;
	}
	gDlistStack.address[gDlistStackPointer] = address;
	F5_UpdateF5DL();
	gDlistStack.address[gDlistStackPointer] += 8;
	return true;
}

void DLParser_F5Indi_Unknown( MicroCodeCommand command [[maybe_unused]] )
{
	DL_PF("    F5Indi: unknown command %08x %08x (ignored)", command.inst.cmd0, command.inst.cmd1);
}

void DLParser_F5Indi_DL( MicroCodeCommand command )
{
	if (!F5_CountFlowOp())
		return;
	const u32 address = command.inst.cmd1 & 0x00FFFFFF;
	if (!F5_RdramValid(address, 16))
		return;
	if (gDlistStackPointer >= MAX_DL_STACK_SIZE - 1)
	{
		DBGConsole_Msg(0, "F5Indi: DL stack overflow");
		return;
	}
	DL_PF("    F5Indi DL: 0x%08x", address);
	gDlistStackPointer++;
	F5_SetDL(address);
}

void DLParser_F5Indi_BranchDL( MicroCodeCommand command )
{
	if (!F5_CountFlowOp())
		return;
	const u32 address = command.inst.cmd1 & 0x00FFFFFF;
	if (!F5_RdramValid(address, 16))
		return;
	if (address == F5_CurrentPC() - 8)
	{
		// Execution would resume at address + 8 (header skip), i.e. at this very
		// branch again: GLideN64 halts the RSP here
		gDlistStackPointer = -1;
		return;
	}
	DL_PF("    F5Indi BranchDL: 0x%08x", address);
	F5_SetDL(address);
}

void DLParser_F5Indi_JumpDL( MicroCodeCommand command [[maybe_unused]] )
{
	if (!F5_CountFlowOp())
		return;
	DL_PF("    F5Indi JumpDL: 0x%08x", gF5DL[gDlistStackPointer]);
	F5_SetDL(gF5DL[gDlistStackPointer]);
}

void DLParser_F5Indi_EndDL( MicroCodeCommand command [[maybe_unused]] )
{
	F5_FlushTris();
	DLParser_PopDL();
}

void DLParser_F5Indi_SetDListAddr( MicroCodeCommand command )
{
	const u32 count = command.inst.cmd0 & 0x1FF;
	F5_DmemW32(0xFD4, command.inst.cmd1 + 8);
	F5_DmemW32(0xFD8, F5_RdramR32(command.inst.cmd1));
	F5_DmemW32(0xFDC, count);
}

// Runs the sub display list whose address the game stored at DMEM 0x58C
static void F5_DoSubDList()
{
	const u32 dlistAddr = F5_DmemR32(0x58C) & 0x00FFFFFF;
	if (dlistAddr == 0)
		return;

	if (!F5_RdramValid(dlistAddr, 16) || gDlistStackPointer >= MAX_DL_STACK_SIZE - 1 || gF5SubDLDepth >= kF5MaxSubDLDepth)
	{
		F5_DmemW32(0x58C, 0);
		return;
	}

	DL_PF("    F5Indi: Start Sub DList 0x%08x", dlistAddr);
	gF5SubDLDepth++;

	const s32 base = ++gDlistStackPointer;
	gF5DL[base] = F5_RdramR32(dlistAddr) & 0x00FFFFFF;
	gDlistStack.address[base] = dlistAddr + 8;

	for (u32 guard = 0; guard < 0x10000 && gDlistStackPointer >= base; ++guard)
	{
		u32 & pc = gDlistStack.address[gDlistStackPointer];
		if (!F5_RdramValid(pc, 16))
			break;

		MicroCodeCommand command = *(const MicroCodeCommand*)(g_pu8RamBase + pc);
		if (command.inst.cmd0 == 0xB8000000 && command.inst.cmd1 == 0xFFFFFFFF)
			break;

		const u32 next = F5_RdramR32(pc + 8) >> 24;
		pc += 8;
		gUcodeFunc[ command.inst.cmd ]( command );

		if (next == 0xBD)
		{
			// Naboo
			F5_DmemW32(0xE58, command.inst.cmd0);
			F5_DmemW32(0xE5C, command.inst.cmd1);
			break;
		}
	}

	gDlistStackPointer = base - 1;
	gF5SubDLDepth--;
	F5_DmemW32(0x58C, 0);
	DL_PF("    F5Indi: End Sub DList");
}

//*****************************************************************************
// Simple state commands
//*****************************************************************************
void DLParser_F5Indi_SetGeometryMode( MicroCodeCommand command )
{
	gGeometryMode._u32 |= command.inst.cmd1;
	F5_ApplyGeometryMode();
}

void DLParser_F5Indi_ClearGeometryMode( MicroCodeCommand command )
{
	// GLideN64: gSPClearGeometryMode(~w1), i.e. the word is an AND mask
	gGeometryMode._u32 &= command.inst.cmd1;
	F5_ApplyGeometryMode();
}

void DLParser_F5Indi_Texture( MicroCodeCommand command )
{
	// These games switch textures on with a 2, not with a 1 (GLideN64: the whole byte)
	MicroCodeCommand texture = command;
	texture.texture.enable_gbi0 = ( command.inst.cmd0 & 0xFF ) != 0;
	DLParser_GBI1_Texture( texture );
	F5_DmemW32(0x148, command.inst.cmd0);
	const u32 V0 = (gGeometryMode._u32 ^ command.inst.cmd0) & 2;
	gGeometryMode._u32 ^= V0;
}

void DLParser_F5Indi_SetOtherMode( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 w1 = command.inst.cmd1;
	u32 mask = static_cast<u32>(s32(0x80000000) / (1 << F5_SHIFTR(w0, 0, 5)));
	mask >>= F5_SHIFTR(w0, 8, 5);

	const u32 A0 = F5_SHIFTR(w0, 16, 3);
	if (A0 == 0)
		gRDPOtherMode.H = (gRDPOtherMode.H & ~mask) | w1;
	else if (A0 == 4)
		gRDPOtherMode.L = (gRDPOtherMode.L & ~mask) | w1;
}

void DLParser_F5Indi_SetOtherMode_Cond( MicroCodeCommand command )
{
	if (F5_SHIFTR(command.inst.cmd0, 23, 1) != F5_DmemR32(0x11C))
		return;
	DLParser_F5Indi_SetOtherMode( command );
}

void DLParser_F5Indi_MoveWord( MicroCodeCommand command )
{
	const u32 w1 = command.inst.cmd1;
	const u32 destAddr = F5_SHIFTR(command.inst.cmd0, 0, 12);
	F5_DmemW32(destAddr, w1);

	switch (destAddr)
	{
	case 0x160:
	case 0x164:
		// Fog multiplier / offset, s15.16: they give 0 to 1, ours (as in the other ucodes) 0 to 255
		if (destAddr == 0x160)
			gF5FogMultRaw = f32(s32(w1)) * (255.0f / 65536.0f);
		else
			gF5FogOffsRaw = f32(s32(w1)) * (255.0f / 65536.0f);
		gF5FogMult = gF5FogMultRaw / 255.0f;
		gF5FogOffs = gF5FogOffsRaw / 255.0f;
		gRenderer->SetFogMultOffs(gF5FogMultRaw, gF5FogOffsRaw);
		break;
	default:
		// 0x158/0x15C colour factors, 0x58C sub dlist, 0x5B0/0x5B4 lighting: only read from DMEM.
		// Clip ratio and persp normalize are not needed by Daedalus.
		break;
	}
}

//*****************************************************************************
// MOVEMEM and its helpers
//*****************************************************************************
static void F5_LoadSTMatrix()
{
	const u16 * mtx_i = F5_Dmem<const u16>(0xE40);
	const u16 * mtx_f = F5_Dmem<const u16>(0xE60);
	for (u32 i = 0; i < 16; ++i)
		gF5StAdjust[i] = (s32)(((u32)mtx_i[i ^ 1] << 16) | mtx_f[i ^ 1]);
}

static void F5_DMA_Direct(u32 w0, u32 w1)
{
	const u32 count = (F5_SHIFTR(w0, 0, 8) + 1) >> 2;
	F5_RdramToDmem(F5_SHIFTR(w0, 8, 12), F5_SHIFTR(w1, 0, 24) & ~3u, count << 2);
}

static void F5_DMA_Segmented(u32 w0, u32 w1)
{
	if (F5_SHIFTR(w0, 0, 8) == 0)
		return;
	s32 A0 = F5_SHIFTR(w0, 0, 8);
	u32 A2 = F5_DmemR32(0xFDC);
	s32 A3 = A0 + 1;
	s32 A1 = s32(A2) - A3;
	u32 V1 = F5_SHIFTR(w0, 8, 12);
	u32 guard = 0;
	while (A1 < 0)
	{
		if (++guard > 64 || A2 > kF5DmemSize)
			return;		// Corrupt stream state
		const u32 V0 = F5_DmemR32(0xFD4);
		A3 = A0 - s32(A2);
		F5_RdramToDmem(V1, F5_SHIFTR(V0, 0, 24), A2);

		V1 += A2;
		A0 = A3;
		w1 = F5_DmemR32(0xFD8);

		F5_DmemW32(0xFD8, F5_RdramR32(F5_SHIFTR(w1, 0, 24)));
		F5_DmemW32(0xFDC, 0x100);
		F5_DmemW32(0xFD4, w1 + 0x08);

		A2 = F5_DmemR32(0xFDC);
		A3 = A0 + 1;
		A1 = s32(A2) - A3;
	}

	const u32 V0 = F5_DmemR32(0xFD4);
	const u32 T0 = V0 + A3;
	if (A0 >= 0)
		F5_RdramToDmem(V1, F5_SHIFTR(V0, 0, 24), u32(A0 + 1));
	F5_DmemW32(0xFDC, u32(A1));
	F5_DmemW32(0xFD4, T0);
}

static inline u8 F5_Min255(u32 v) { return v > 0xFF ? 0xFF : (u8)v; }

static void F5_Lighting_Overlay1(u32 w0, u32 w1)
{
	const u32 S = ((F5_SHIFTR(w1, 24, 7) << 2) + 4) & 0xFFF8;
	memset(F5_Dmem<u8>(0xD40), 0, S);

	u8 L = F5_Dmem8(0x58B ^ 3);
	if (L == 0)
	{
		F5_DmemW64(0x5B0, 0);
		return;
	}

	u32 lightAddr = 0xB10;
	const u32 dataAddr = F5_SHIFTR(w0, 8, 12);

	while (true)
	{
		u8 * dst = F5_Dmem<u8>(0xD40);
		const u8 * data = F5_Dmem<const u8>(dataAddr);
		const u8 * light = F5_Dmem<const u8>(lightAddr);
		if (*light == 0)
		{
			const u32 count = S >> 3;
			for (u32 i = 0; i < count; ++i)
			{
				const u8 * factor = F5_Dmem<const u8>(0x158);
				dst[0] = (data[0] * factor[0]) >> 8;
				for (u32 j = 1; j < 4; ++j)
					dst[j] = F5_Min255(((data[j] * factor[j] * light[j]) >> 16) + dst[j]);
				factor += 4;
				dst += 4;
				data += 4;
				dst[0] = (data[0] * factor[0]) >> 8;
				for (u32 j = 1; j < 4; ++j)
					dst[j] = F5_Min255(((data[j] * factor[j] * light[j]) >> 16) + dst[j]);
				dst += 4;
				data += 4;
			}
		}
		else
		{
			const u8 * offsetAddr = F5_Dmem<const u8>(0x380);
			u32 offsetAddrIdx = 0;
			u64 vtxAddrPos = F5_DmemR64(0x5B0);
			const u32 factors[2] = { F5_DmemR32(0x158), F5_DmemR32(0x15C) };
			const u32 count = S >> 3;
			for (u32 i = 0; i < count; ++i)
			{
				u32 vtxAddr[2];
				switch (vtxAddrPos & 3)
				{
				case 0:		vtxAddr[0] = vtxAddr[1] = lightAddr - 0x10;					break;
				case 1:		vtxAddr[0] = lightAddr - 0x08; vtxAddr[1] = lightAddr - 0x10;	break;
				case 2:		vtxAddr[0] = lightAddr - 0x10; vtxAddr[1] = lightAddr - 0x08;	break;
				default:	vtxAddr[0] = vtxAddr[1] = lightAddr - 0x08;					break;
				}
				vtxAddrPos >>= 2;
				for (u32 j = 0; j < 2; ++j)
				{
					u32 V = F5_DmemR32(vtxAddr[j]);
					const s16 X1 = (s16)F5_SHIFTR(V, 16, 16);
					const s16 Y1 = (s16)F5_SHIFTR(V, 0, 16);
					const s16 Z1 = (s16)F5_SHIFTR(F5_DmemR32(vtxAddr[j] + 4), 16, 16);

					const u32 addr = (0x170 + offsetAddr[(offsetAddrIdx ^ 3) & 0xFFF]) & 0x0FFC;
					offsetAddrIdx++;
					V = F5_DmemR32(addr);
					s16 X = (s16)F5_SHIFTR(V, 16, 16);
					s16 Y = (s16)F5_SHIFTR(V, 0, 16);
					s16 Z = (s16)F5_SHIFTR(F5_DmemR32(addr + 4), 16, 16);
					X -= X1;
					Y -= Y1;
					Z -= Z1;

					u64 T = F5_DmemR32(lightAddr + 4);
					T = 0xFFFF000000000000ULL | (T << 16);
					const u64 K = (u64)(s64)(X * X + Y * Y + Z * Z) * T;
					const u32 P = (u32)(K >> 32);
					u32 P1 = 0;
					if ((P & 0xFFFF0000) == 0xFFFF0000)
						P1 = P & 0xFFFF;

					V = F5_DmemR32(lightAddr);
					u32 D = (F5_SHIFTR(V, 24, 8) * P1) >> 16;
					u32 E = (F5_SHIFTR(V, 16, 8) * P1) >> 16;
					u32 F = (F5_SHIFTR(V, 8, 8) * P1) >> 16;
					const u32 J = (F5_SHIFTR(factors[j], 0, 8) * data[0x3 ^ 3]) >> 8;

					if (*light == 4)
					{
						dst[0] = (u8)J;
						dst[1] = F5_Min255(dst[1] + F);
						dst[2] = F5_Min255(dst[2] + E);
						dst[3] = F5_Min255(dst[3] + D);
					}
					else
					{
						D += (F5_SHIFTR(factors[j], 24, 8) * data[0x0 ^ 3]) >> 8;
						E += (F5_SHIFTR(factors[j], 16, 8) * data[0x1 ^ 3]) >> 8;
						F += (F5_SHIFTR(factors[j], 8, 8) * data[0x2 ^ 3]) >> 8;
						dst[0] = (u8)J;
						dst[1] = F5_Min255(F >> 1);
						dst[2] = F5_Min255(E >> 1);
						dst[3] = F5_Min255(D >> 1);
					}
					dst += 4;
					data += 4;
				}
			}
		}

		--L;
		if (L == 0)
		{
			F5_DmemW64(0x5B0, 0);
			const u32 A = F5_DmemR32(0x5A8);
			if (A == 0xFFFFFFFF)
				return;
			u8 * d = F5_Dmem<u8>(0xD40);
			const u8 * factor = F5_Dmem<const u8>(0x5A8);
			const u32 count = S >> 2;
			for (u32 i = 0; i < count; ++i)
			{
				for (u32 j = 0; j < 4; ++j)
					d[j] = (d[j] * factor[j]) >> 8;
				d += 4;
			}
			return;
		}

		lightAddr += 0x18;
	}
}

static void F5_Lighting_Overlay2(u32 w0, u32 w1)
{
	const u32 S = ((F5_SHIFTR(w1, 24, 7) << 2) + 4) & 0xFFF8;
	memset(F5_Dmem<u8>(0xD40), 0, S + 8);

	u8 L = F5_Dmem8(0x58B ^ 3);
	if (L == 0)
	{
		F5_DmemW64(0x5B0, 0);
		return;
	}

	u32 lightAddr = 0xB10;
	const u32 dataAddr = F5_SHIFTR(w0, 8, 12);

	while (true)
	{
		u8 * dst = F5_Dmem<u8>(0xD40);
		const u8 * data = F5_Dmem<const u8>(dataAddr);
		const u8 * light = F5_Dmem<const u8>(lightAddr);
		if (*light == 0)
		{
			const u32 count = S >> 3;
			for (u32 i = 0; i < count; ++i)
			{
				const u8 * factor = F5_Dmem<const u8>(0x158);
				dst[0] = (data[0] * factor[0]) >> 8;
				for (u32 j = 1; j < 4; ++j)
					dst[j] = F5_Min255(((data[j] * factor[j] * light[j]) >> 16) + dst[j]);
				factor += 4;
				dst += 4;
				data += 4;
				dst[0] = (data[0] * factor[0]) >> 8;
				for (u32 j = 1; j < 4; ++j)
					dst[j] = F5_Min255(((data[j] * factor[j] * light[j]) >> 16) + dst[j]);
				dst += 4;
				data += 4;
			}
		}
		else if (*light == 1)
		{
			u32 factor2Addr = 0x380;
			u64 vtxAddrPos = F5_DmemR64(0x5B0);
			const u32 factors[2] = { F5_DmemR32(0x158), F5_DmemR32(0x15C) };
			const u32 count = S >> 3;
			for (u32 i = 0; i < count; ++i)
			{
				u32 vtxAddr[2];
				switch (vtxAddrPos & 3)
				{
				case 0:		vtxAddr[0] = vtxAddr[1] = lightAddr - 0x10;					break;
				case 1:		vtxAddr[0] = lightAddr - 0x08; vtxAddr[1] = lightAddr - 0x10;	break;
				case 2:		vtxAddr[0] = lightAddr - 0x10; vtxAddr[1] = lightAddr - 0x08;	break;
				default:	vtxAddr[0] = vtxAddr[1] = lightAddr - 0x08;					break;
				}
				vtxAddrPos >>= 2;
				for (u32 j = 0; j < 2; ++j)
				{
					u32 V = F5_DmemR32(vtxAddr[j]);
					const s16 X = (s16)F5_SHIFTR(V, 16, 16);
					const s16 Y = (s16)F5_SHIFTR(V, 0, 16);
					V = F5_DmemR32(vtxAddr[j] + 0x04);
					const s16 Z = (s16)F5_SHIFTR(V, 16, 16);

					V = F5_DmemR32(factor2Addr);
					u32 I = (u32)(((X * (s8)F5_SHIFTR(V, 24, 8) + Y * (s8)F5_SHIFTR(V, 16, 8) + Z * (s8)F5_SHIFTR(V, 8, 8)) >> 8) & 0xFFFF);
					if ((I & 0x8000) != 0)
						I = 0;
					V = F5_DmemR32(lightAddr);
					const u32 D = (F5_SHIFTR(V, 24, 8) * I) >> 8;
					const u32 E = (F5_SHIFTR(V, 16, 8) * I) >> 8;
					const u32 F = (F5_SHIFTR(V, 8, 8) * I) >> 8;
					V = factors[j];
					const u32 K = F5_SHIFTR(V, 0, 8) * (*data++);
					const u32 J = F5_SHIFTR(V, 8, 8) * (*data++);
					const u32 H = F5_SHIFTR(V, 16, 8) * (*data++);
					const u32 G = F5_SHIFTR(V, 24, 8) * (*data++);
					dst[0] = (u8)(K >> 8);
					dst[1] = F5_Min255(dst[1] + ((F * J) >> 22));
					dst[2] = F5_Min255(dst[2] + ((E * H) >> 22));
					dst[3] = F5_Min255(dst[3] + ((D * G) >> 22));
					dst += 4;
					factor2Addr += 4;
				}
			}
		}
		else
		{
			u32 offsetAddr = 0x380;
			const u32 count = S >> 3;
			const u32 vtxAddr[2] = { lightAddr - 0x10, lightAddr - 0x10 };
			for (u32 i = 0; i < count; ++i)
			{
				for (u32 j = 0; j < 2; ++j)
				{
					u32 V = F5_DmemR32(vtxAddr[j]);
					const s16 X1 = (s16)F5_SHIFTR(V, 16, 16);
					const s16 Y1 = (s16)F5_SHIFTR(V, 0, 16);
					const s16 Z1 = (s16)F5_SHIFTR(F5_DmemR32(vtxAddr[j] + 4), 16, 16);

					const u32 offset = F5_DmemR32(offsetAddr + j * 4);
					const u32 a = 0x170 + F5_SHIFTR(offset, 0, 8);
					V = F5_DmemR32(a);
					s16 X = (s16)F5_SHIFTR(V, 16, 16);
					s16 Y = (s16)F5_SHIFTR(V, 0, 16);
					s16 Z = (s16)F5_SHIFTR(F5_DmemR32(a + 4), 16, 16);
					X -= X1;
					Y -= Y1;
					Z -= Z1;

					u64 T = F5_DmemR32(lightAddr + 4);
					T = 0xFFFF000000000000ULL | (T << 16);
					const u64 K = (u64)(s64)(X * X + Y * Y + Z * Z) * T;
					const u32 P = static_cast<u32>(K >> 32);
					u32 P1 = 0;
					if ((P & 0xFFFF0000) == 0xFFFF0000)
						P1 = P & 0xFFFF;

					const u8 * factor = F5_Dmem<const u8>(0x158 + j * 4);
					dst[0] = (data[0] * factor[0]) >> 8;
					const u8 * lt = F5_Dmem<const u8>(lightAddr);
					for (u32 k = 1; k < 4; ++k)
						dst[k] = F5_Min255(((((lt[k] * P1) >> 16) * data[k] * factor[k] + 0x8000) >> 16) + dst[k]);
					dst += 4;
					data += 4;
				}
				offsetAddr += 8;
			}
		}

		--L;
		if (L == 0)
		{
			F5_DmemW64(0x5B0, 0);
			return;
		}

		lightAddr += 0x18;
	}
}

static void F5_Lighting_Basic(u32 w0, u32 w1)
{
	s32 count = F5_SHIFTR(w1, 24, 7);
	const u8 * factor = F5_Dmem<const u8>(0x158);
	const u8 * data = F5_Dmem<const u8>(F5_SHIFTR(w0, 8, 12));
	u8 * dst = F5_Dmem<u8>(0xD40);
	while (count > 0)
	{
		for (u32 j = 0; j < 8; ++j)
			dst[j] = (data[j] * factor[j]) >> 8;
		dst += 8;
		data += 8;
		for (u32 j = 0; j < 8; ++j)
			dst[j] = (data[j] * factor[j]) >> 8;
		dst += 8;
		data += 8;
		count -= 4;
	}
}

static void F5_RebuildAndAdjustColors(u32 w0, u32 w1)
{
	const u32 addr = F5_SHIFTR(w0, 8, 12);
	if (addr >= 0x588)
		return;
	u32 count = F5_SHIFTR(w1, 24, 8);
	const u32 maxCount = (0x588 - addr) >> 2;
	if (count > maxCount)
		count = maxCount;
	u32 vres[256];
	const u16 * data = F5_Dmem<const u16>(addr);
	for (u32 i = 0; i < count; ++i)
	{
		const u16 V = data[i ^ 1];
		const u32 R = (V >> 8) & 0xF8;
		const u32 G = (V & 0x7E0) >> 3;
		const u32 B = (V & 0x1F) << 3;
		vres[i] = (R << 24) | (G << 16) | (B << 8) | 0xFF;
	}
	memcpy(F5_Dmem<u8>(addr), vres, count << 2);
}

// Applies the per-ucode vertex offset at DMEM 0x128
static void F5_AdjustVtx(u32 w0, u32 w1)
{
	const u32 dmem_addr = F5_SHIFTR(w0, 8, 12);
	const u32 n = F5_SHIFTR(w1, 24, 7);
	if (F5_DmemR64(0x128) == 0)
	{
		F5SWVertex vtx[kF5MaxVtx];
		const u32 cnt = n < kF5MaxVtx ? n : kF5MaxVtx;
		memcpy(vtx, F5_Dmem<u8>(dmem_addr), cnt * sizeof(F5SWVertex));
		F5_ProcessVertices(vtx, 0, cnt, nullptr, false);
		return;
	}
	const u16 * v0_data = F5_Dmem<const u16>(0x128);
	const u16 X0 = v0_data[0x0 ^ 1];
	const u16 Y0 = v0_data[0x1 ^ 1];
	const u16 Z0 = v0_data[0x2 ^ 1];
	const u32 count = n < kF5MaxVtx ? n : kF5MaxVtx;
	u32 res[kF5MaxVtx * 2];
	const u16 * dmem_data = F5_Dmem<const u16>(dmem_addr);
	for (u32 i = 0; i < count; ++i)
	{
		const u16 X = dmem_data[0x0 ^ 1] + X0;
		const u16 Y = dmem_data[0x1 ^ 1] + Y0;
		const u16 Z = dmem_data[0x2 ^ 1] + Z0;
		res[i * 2 + 0] = ((u32)X << 16) | Y;
		res[i * 2 + 1] = (u32)Z << 16;
		dmem_data += 4;
	}
	F5_ProcessVertices(reinterpret_cast<const F5SWVertex*>(res), 0, count, nullptr, false);
}

// Vertices referenced by 16 bit indices into an RDRAM table (6 bytes per vertex)
static void F5_LoadVtx(u32 w0, u32 w1)
{
	u32 count = F5_SHIFTR(w1, 24, 7);	// GLideN64 loops over 8 bits but only allocates 7; use 7
	if (count > kF5MaxVtx)
		count = kF5MaxVtx;
	const u16 * dmem_data = F5_Dmem<const u16>(F5_SHIFTR(w0, 8, 12));
	const u32 base_addr = F5_DmemR32(0x154);
	const u16 * v0_data = F5_Dmem<const u16>(0x128);
	const u16 X0 = v0_data[0x0 ^ 1];
	const u16 Y0 = v0_data[0x1 ^ 1];
	const u16 Z0 = v0_data[0x2 ^ 1];
	u32 res[kF5MaxVtx * 2];
	for (u32 i = 0; i < count; ++i)
	{
		const u32 rdram_addr = dmem_data[i ^ 1] * 6 + base_addr;
		const u16 * rdram_data = F5_Rdram<u16>(rdram_addr & 0x00FFFFF8, 16);
		const u32 shift = (rdram_addr & 7) >> 1;
		const u16 X = rdram_data[(shift + 0) ^ 1] + X0;
		const u16 Y = rdram_data[(shift + 1) ^ 1] + Y0;
		const u16 Z = rdram_data[(shift + 2) ^ 1] + Z0;
		res[i * 2 + 0] = ((u32)X << 16) | Y;
		res[i * 2 + 1] = (u32)Z << 16;
	}
	F5_ProcessVertices(reinterpret_cast<const F5SWVertex*>(res), 0, count, nullptr, false);
}

static void F5_Viewport(u32 address)
{
	address &= 0x00FFFFFF;
	if (!F5_RdramValid(address, 16))
		return;
	const N64Viewport * vp = (const N64Viewport*)(g_pu8RamBase + address);

	gF5VpScale[0] = vp->scale_x * 0.25f;
	gF5VpScale[1] = fabsf(vp->scale_y * 0.25f);		// GLideN64: this ucode is not "negative Y"
	gF5VpScale[2] = vp->scale_z * (1.0f / 1024.0f);
	gF5VpTrans[0] = vp->trans_x * 0.25f;
	gF5VpTrans[1] = vp->trans_y * 0.25f;
	gF5VpTrans[2] = vp->trans_z * (1.0f / 1024.0f);

	glm::vec2 vec_scale( gF5VpScale[0], gF5VpScale[1] );
	glm::vec2 vec_trans( gF5VpTrans[0], gF5VpTrans[1] );
	gRenderer->SetN64Viewport( vec_scale, vec_trans );
}

static bool F5_LoadMatrix(glm::mat4 & mat, u32 address)
{
	address &= 0x00FFFFFF;
	if (!F5_RdramValid(address, 64) || (address & 3) != 0)
		return false;
	MatrixFromN64FixedPoint( mat, address );
	return true;
}

void DLParser_F5Indi_MoveMem( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 w1 = command.inst.cmd1;

	if (F5_SHIFTR(w1, 0, 24) != 0)
		F5_DMA_Direct(w0, w1);
	else
		F5_DMA_Segmented(w0, w1);

	switch (w0 & 0x00f00000)
	{
	case 0x00000000:
		switch (w0)
		{
		case 0x0101300F:
			F5_Viewport(w1);
			break;
		case 0x0105C03F:
			F5_FlushTris();		// Pending triangles were transformed for the old projection
			if (F5_LoadMatrix(gF5Combined, w1))
			{
				gF5CombinedInvValid = false;
				F5_UpdateWorldProject();
			}
			break;
		case 0x010E403F:
			// The ST matrix is read from DMEM and does not depend on the vertex gen matrix
			F5_LoadMatrix(gF5VtxGenMtx, w1);
			F5_LoadSTMatrix();
			break;
		}
		break;

	case 0x00100000:
		F5_AdjustVtx(w0, w1);
		break;

	case 0x00300000:
		// Set num of lights
		F5_Dmem8(0x058B ^ 3) = static_cast<u8>(w1 >> 24);
		break;

	case 0x00500000:
		F5_LoadVtx(w0, w1);
		break;

	default:
		if (F5_SHIFTR(w0, 8, 12) == 0x480)
		{
			// Lighting
			const u32 F = (w0 >> 22);
			if ((F & 2) != 0)
				F5_RebuildAndAdjustColors(w0, w1);
			const u8 L = F5_Dmem8(0x58B ^ 3);
			const u32 C = F5_SHIFTR(w1, 24, 8) | L;
			if ((C & 0x80) == 0)
			{
				if ((F & 1) != 0)
					F5_Lighting_Overlay1(w0, w1);
				else
					F5_Lighting_Overlay2(w0, w1);
			}
			else
			{
				F5_Lighting_Basic(w0, w1);
			}
		}
		break;
	}
}

//*****************************************************************************
// Triangles
//*****************************************************************************
static void F5_CalcST(const u32 * params, u32 * st, u32 num)
{
	const s16 * subs = F5_Dmem<const s16>(0x0F0);
	const u16 * muls = F5_Dmem<const u16>(0x0EC);
	const s32 * mtx = gF5StAdjust;

	for (u32 i = 0; i < num; ++i)
	{
		const u32 idx = F5_SHIFTR(params[i + 4], 0, 8);
		const s16 * coords = F5_Dmem<const s16>(0x170 + idx);
		const s16 X = coords[0x0 ^ 1];
		const s16 Y = coords[0x1 ^ 1];
		const s16 Z = coords[0x2 ^ 1];
		s32 X1 = X * mtx[0 + 4 * 0] + Y * mtx[0 + 4 * 1] + Z * mtx[0 + 4 * 2] + mtx[0 + 4 * 3];
		s32 Y1 = X * mtx[1 + 4 * 0] + Y * mtx[1 + 4 * 1] + Z * mtx[1 + 4 * 2] + mtx[1 + 4 * 3];
		s32 Z1 = X * mtx[2 + 4 * 0] + Y * mtx[2 + 4 * 1] + Z * mtx[2 + 4 * 2] + mtx[2 + 4 * 3];
		X1 -= static_cast<s32>(static_cast<u32>(subs[0x0 ^ 1]) << 16);
		Y1 -= static_cast<s32>(static_cast<u32>(subs[0x1 ^ 1]) << 16);
		Z1 -= static_cast<s32>(static_cast<u32>(subs[0x2 ^ 1]) << 16);
		const u64 X2 = static_cast<u64>(static_cast<s64>(X1));
		const u64 X2_2 = (X2 * X2) >> 16;
		const u64 Y2 = static_cast<u64>(static_cast<s64>(Y1));
		const u64 Y2_2 = (Y2 * Y2) >> 16;
		const u64 Z2 = static_cast<u64>(static_cast<s64>(Z1));
		const u64 Z2_2 = (Z2 * Z2) >> 16;
		const u64 R = X2_2 + Y2_2 + Z2_2;
		u32 R1 = static_cast<u32>(R);
		if (R > 0x0000FFFFFFFFULL)
			R1 = 0x7FFF0000 | (R & 0xFFFF);
		u32 D = static_cast<u32>(sqrtf(static_cast<f32>(R1)));
		const u32 div = D * 0x300;
		D = div != 0 ? 0xFFFFFFFF / div : 0xFFFFFFFF;
		const u32 V = static_cast<u32>((D * X2) >> 16);
		const u32 W = static_cast<u32>((D * Y2) >> 16);
		const u32 S = (V * muls[0x0 ^ 1]) >> 16;
		const u32 T = (W * muls[0x1 ^ 1]) >> 16;
		st[i] = (S << 16) | (T & 0xFFFF);
	}
}

static inline u32 F5_VtxIndex(u32 dmem_addr)
{
	dmem_addr &= 0xFFF;
	if (dmem_addr < 0x600)
		return kF5MaxVtx;	// invalid
	return (dmem_addr - 0x600) / 40;
}

void DLParser_F5Indi_Tri( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 w1 = command.inst.cmd1;
	const bool bTri2 = command.inst.cmd == F5INDI_TRI2;
	const u32 * params = F5_Params(40);

	const u32 w3 = params[3];
	const u32 v1 = F5_VtxIndex(F5_SHIFTR(w1, 16, 12));
	const u32 v2 = F5_VtxIndex(F5_SHIFTR(w1,  0, 12));
	const u32 v3 = F5_VtxIndex(F5_SHIFTR(w3, 16, 12));
	const u32 v4 = F5_VtxIndex(F5_SHIFTR(w3,  0, 12));
	const u32 vert[4] = { v1, v2, v3, v4 };

	const u32 w2 = params[2];
	const u32 S1 = F5_SHIFTR(w2, 16, 8);
	const u32 S2 = F5_SHIFTR(w2,  8, 8);
	const u32 S3 = F5_SHIFTR(w2,  0, 8);
	const u32 S4 = F5_SHIFTR(w2, 24, 8);
	const u32 colors[4] = { F5_DmemR32(0xD40 + S1), F5_DmemR32(0xD40 + S2), F5_DmemR32(0xD40 + S3), F5_DmemR32(0xD40 + S4) };

	const bool useTex = (w0 & 0x0200) != 0;
	const u32 count = bTri2 ? 4 : 3;

	u32 ST[4];
	const u32 * texbase;
	if ((w0 & 0x0800) != 0)
	{
		F5_CalcST(params, ST, count);
		texbase = ST;
	}
	else
	{
		texbase = params + 4;
	}

	// PrepareVertices. ST are s10.5 (s10.4 without perspective correction); GLideN64 applies the
	// G_TEXTURE scale in its shader, Daedalus bakes it into the vertex (TextureScale = scale / 32).
	const f32 persp_mul = gRDPOtherMode.text_persp ? 1.0f : 2.0f;
	const f32 st_scale_x = gRenderer->GetTextureScaleX() * persp_mul;
	const f32 st_scale_y = gRenderer->GetTextureScaleY() * persp_mul;
	for (u32 i = 0; i < count; ++i)
	{
		if (vert[i] >= kF5MaxVtx)
			continue;
		const u32 c = colors[i];
		F5_SetVtxColour(vert[i], u8(c >> 24), u8(c >> 16), u8(c >> 8), u8(c));

		if (useTex)
		{
			const u32 st = texbase[i];
			glm::vec2 & tex = gF5Vtx[vert[i]].v.Texture;
			tex.x = f32((s16)F5_SHIFTR(st, 16, 16)) * st_scale_x;
			tex.y = f32((s16)F5_SHIFTR(st, 0, 16)) * st_scale_y;
		}
	}

	// Culling is not used for polygons without textures (GLideN64). With textures and
	// CULL_BOTH GLideN64 keeps back face culling only, which is what Daedalus does anyway.
	bool triAdded = F5_AddTriangle(v1, v2, v3, useTex);
	if (bTri2)
		triAdded |= F5_AddTriangle(v1, v3, v4, useTex);

	if (triAdded)
		F5_DoSubDList();

	// Flush when the next command is not another triangle
	const u32 nextCmd = F5_SHIFTR(useTex ? params[8] : params[4], 24, 8);
	if (nextCmd != F5INDI_TRI1 && nextCmd != F5INDI_TRI2)
		F5_FlushTris();

	F5_SkipBytes(useTex ? 24 : 8);
}

//*****************************************************************************
// GEOMETRY_GEN (0x05) helpers - Indiana Jones
//*****************************************************************************
static void F5_GenVertices(u32 w0, u32 w1)
{
	bool verticesToProcess[32];

	u32 A = (w0 & 0x0000FFFF) | (w1 & 0xFFFF0000);
	u32 B = 1;
	u32 count = 0;

	while (A != 0 && count < 32)
	{
		const u32 C = A & B;
		verticesToProcess[count++] = C != 0;
		if (C != 0)
			A ^= C;
		B <<= 1;
	}

	F5SWVertex vtx[32];
	memcpy(vtx, F5_Dmem<u8>(0x170), sizeof(vtx));
	F5_ProcessVertices(vtx, 0, count, verticesToProcess, true);
}

static void F5_GenParticlesVertices()
{
	const u32 * params = F5_Params(32);
	const u32 * src = F5_Rdram<u32>(F5_SHIFTR(params[3], 0, 24), 8);
	F5_DmemW32(0xC10, src[0]);
	F5_DmemW32(0xC14, src[1]);
	const u32 L = F5_DmemR32(0xC10);
	if (L == 0)
		return;
	u32 U = L;
	F5_RdramToDmem(0x170, F5_SHIFTR(params[2], 0, 24), 256);
	const u32 corrector = F5_SHIFTR(params[0], 0, 16);
	const u32 M = F5_SHIFTR(params[5], 0, 16);
	u32 vtxAddr = 0x170;
	u32 lightAddr = 0xB00;
	u32 factorAddr = 0x380;
	u32 colorAddr = 0x480;
	u32 count = 0;
	u32 Q = 0;
	while (U != 0)
	{
		F5SWVertex * vertex = F5_Dmem<F5SWVertex>(vtxAddr);
		u16 * light = F5_Dmem<u16>(lightAddr);
		u16 F = (u16)((((light[0x0 ^ 1] << 12) + light[0x1 ^ 1] * corrector) << 4) >> 16);
		bool endCycle = false;
		if ((M & 0x2000) == 0)
		{
			// Step 2
			s16 F1;
			u32 guard = 0;
			do
			{
				F = (u16)((((light[0x0 ^ 1] << 12) + light[0x1 ^ 1] * corrector) << 4) >> 16);
				F1 = (s16)(F + 0xF000);
				if (F1 < 0)
				{
					light[0x0 ^ 1] = F;
					if ((M & 0x40) != 0)
						vertex->flag = (u16)((((F >> 4) & 0xFC) << 8) | (vertex->flag & 0xFF));
					if ((M & 0x20) != 0)
						vertex->flag = (u16)(((F >> 4) & 0xFC) | (vertex->flag & 0xFF00));
				}
				else
				{
					light[0x0 ^ 1] = 0U;
					if ((M & 0x4000) != 0)
					{
						// GLideN64 uses wall clock time as a stand in for DPC_CLOCK: any pseudo random value works
						gF5Rand ^= gF5Rand << 13; gF5Rand ^= gF5Rand >> 17; gF5Rand ^= gF5Rand << 5;
						const u32 dpc_clock = gF5Rand;
						const u32 V0 = F5_DmemR32(0xC18), V1 = F5_DmemR32(0xC1C), V2 = F5_DmemR32(0xC20), V3 = F5_DmemR32(0xC24);
						vertex->x = (s16)((dpc_clock        & F5_SHIFTR(V0, 16, 16)) + F5_SHIFTR(V2, 16, 16));
						vertex->y = (s16)(((dpc_clock >> 3) & F5_SHIFTR(V0,  0, 16)) + F5_SHIFTR(V2,  0, 16));
						vertex->z = (s16)(((dpc_clock >> 6) & F5_SHIFTR(V1, 16, 16)) + F5_SHIFTR(V3, 16, 16));
						vertex->flag &= F5_SHIFTR(V1, 0, 16);
					}
					else
					{
						Q |= 1 << count;
						endCycle = true;
						break;
					}
				}
			} while (F1 >= 0 && ++guard < 16);
		}
		if (!endCycle)
		{
			// Step 3
			u32 X = (u32)F5_SHIFTL(vertex->x, 12, 16) + (u32)(static_cast<s16>(F5_SHIFTR(params[4], 16, 16)) * (s32)corrector);
			u32 Y = (u32)F5_SHIFTL(vertex->y, 12, 16) + (u32)(static_cast<s16>(F5_SHIFTR(params[4], 0, 16)) * (s32)corrector);
			u32 Z = (u32)F5_SHIFTL(vertex->z, 12, 16) + (u32)(static_cast<s16>(F5_SHIFTR(params[5], 16, 16)) * (s32)corrector);
			if ((M & 0x0380) != 0)
			{
				u32 offset = factorAddr - 0x380;
				if ((M & 0x0200) == 0)
				{
					if ((M & 0x080) != 0)
						offset = F5_SHIFTR(F, 4, 8) & 0xF8;
					else
						offset = F5_SHIFTR(F5_DmemR32(lightAddr + 4), 24, 8) << 3;
				}
				const u32 f0 = F5_DmemR32(0x380 + offset), f1 = F5_DmemR32(0x380 + offset + 4);
				X += static_cast<s16>(F5_SHIFTR(f0, 16, 16)) * (s32)corrector;
				Y += static_cast<s16>(F5_SHIFTR(f0, 0, 16)) * (s32)corrector;
				Z += static_cast<s16>(F5_SHIFTR(f1, 16, 16)) * (s32)corrector;
			}
			// Step 4
			if ((M & 0x1C00) != 0)
			{
				u32 offset = colorAddr - 0x480;
				if ((M & 0x1000) == 0)
				{
					if ((M & 0x0400) != 0)
						offset = F5_SHIFTR(F, 4, 8) & 0xF8;
					else
						offset = F5_SHIFTR(F5_DmemR32(lightAddr + 4), 16, 8) << 3;
				}
				const u32 f0 = F5_DmemR32(0x480 + offset), f1 = F5_DmemR32(0x480 + offset + 4);
				X += static_cast<s16>(F5_SHIFTR(f0, 16, 16)) * (s32)corrector;
				Y += static_cast<s16>(F5_SHIFTR(f0, 0, 16)) * (s32)corrector;
				Z += static_cast<s16>(F5_SHIFTR(f1, 16, 16)) * (s32)corrector;
			}
			// Step 5
			X = (X << 4) >> 16;
			Y = (Y << 4) >> 16;
			Z = (Z << 4) >> 16;
			vertex->x = (s16)X;
			vertex->y = (s16)Y;
			vertex->z = (s16)Z;
			if ((M & 0x0008) != 0)
			{
				const u32 V0 = F5_DmemR32(0xC00), V1 = F5_DmemR32(0xC04), V2 = F5_DmemR32(0xC08), V3 = F5_DmemR32(0xC0C);
				const s16 minX = (s16)F5_SHIFTR(V0, 16, 16), dX = (s16)F5_SHIFTR(V2, 16, 16);
				const s16 minY = (s16)F5_SHIFTR(V0,  0, 16), dY = (s16)F5_SHIFTR(V2,  0, 16);
				const s16 minZ = (s16)F5_SHIFTR(V1, 16, 16), dZ = (s16)F5_SHIFTR(V3, 16, 16);
				if (vertex->x < minX)		vertex->x += dX;
				if (vertex->x > minX + dX)	vertex->x -= dX;
				if (vertex->y < minY)		vertex->y += dY;
				if (vertex->y > minY + dY)	vertex->y -= dY;
				if (vertex->z < minZ)		vertex->z += dZ;
				if (vertex->z > minZ + dZ)	vertex->z -= dZ;
			}
		}
		vtxAddr += 8;
		lightAddr += 8;
		factorAddr += 8;
		colorAddr += 8;
		U >>= 1;
		count++;
	}

	F5_DmemToRdram(F5_SHIFTR(params[2], 0, 24), 0x170, 256);

	if ((M & 0x04) == 0)
	{
		const u32 addr = F5_SHIFTR(params[3], 0, 24) & ~3u;
		if (F5_RdramValid(addr, 4))
			*(u32*)(g_pu8RamBase + addr) = L & (~Q);
		F5_DmemToRdram(F5_SHIFTR(params[1], 8, 24), 0xB00, count * 8);
	}
}

static u32 F5_TexrectGenVertexMask(u32 mask, u32 limAddr, const F5SWVertex * vertex)
{
	const u32 V0 = F5_DmemR32(limAddr), V1 = F5_DmemR32(limAddr + 4), V2 = F5_DmemR32(limAddr + 8), V3 = F5_DmemR32(limAddr + 12);
	const s16 XL = (s16)F5_SHIFTR(V0, 16, 16);
	const s16 YL = (s16)F5_SHIFTR(V0, 0, 16);
	const s16 ZL = (s16)F5_SHIFTR(V1, 16, 16);
	const s16 XR = (s16)F5_SHIFTR(V2, 16, 16);
	const s16 YR = (s16)F5_SHIFTR(V2, 0, 16);
	const s16 ZR = (s16)F5_SHIFTR(V3, 16, 16);

	u32 S = 0xFFFFFFFE;
	for (u32 i = 0; i < 0x20; ++i)
	{
		if (vertex[i].x > XL && vertex[i].x < XR &&
			vertex[i].y > YL && vertex[i].y < YR &&
			vertex[i].z > ZL && vertex[i].z < ZR)
		{
			mask &= S;
		}
		S = (S << 1) | 1;
	}
	return mask;
}

// Particles drawn as texture rectangles
static void F5_TexrectGen()
{
	const u32 * params = F5_Params(40);
	const u32 vp = F5_DmemR32(0x130);
	const u32 vpx = F5_SHIFTR(vp, 17, 15);
	const u32 vpy = F5_SHIFTR(vp,  1, 15);
	const u32 maxX = (F5_SHIFTR(params[0],  0, 16) * vpx) >> 16;
	const u32 maxY = (F5_SHIFTR(params[1], 16, 16) * vpy) >> 16;
	const u64 MX = (params[4] & 0xFFFF0000) | F5_SHIFTR(params[5], 16, 16);
	const u64 xScale = MX * F5_SHIFTR(params[7], 16, 16) * 1 * vpx;
	const u64 MY = (F5_SHIFTL(params[4], 16, 16)) | F5_SHIFTR(params[5], 0, 16);
	const u64 yScale = MY * F5_SHIFTR(params[7], 0, 16) * vpy;
	const u32 mp = F5_DmemR32(0x5C8);
	const u64 Q = (params[6] & 0xFFFF0000) | F5_SHIFTR(mp, 16, 16);
	const u64 R = (F5_SHIFTL(params[6], 16, 16)) | F5_SHIFTR(mp, 0, 16);
	const u32 colorScale = params[3];

	s32 count = F5_SHIFTR(params[0], 16, 8);
	u32 vtxAddr = F5_SHIFTR(params[2], 0, 24);
	for (; count > 0; --count)
	{
		const F5SWVertex * vertex = F5_Rdram<F5SWVertex>(vtxAddr, 0x100);
		F5_ProcessVertices(vertex, 0, 0x20, nullptr, false);
		u32 K = params[8];
		u32 B = params[9] & 0xFF;
		u32 limAddr = 0xC28;
		while (B != 0)
		{
			K = F5_TexrectGenVertexMask(K, limAddr, vertex);
			B--;
			limAddr += 0x10;
		}
		for (u32 i = 0; i < 0x20; ++i)
		{
			const u32 D = K & 1;
			K >>= 1;
			if (D == 0)
				continue;

			const F5Vertex & v = gF5Vtx[i];
			if (v.nclip != 0)
				continue;
			const f32 screenX = F5_ScreenX(v.n);
			const f32 screenY = F5_ScreenY(v.n);
			const u32 w_i = v.n.w > 1.0f ? u32(v.n.w) : 1U;
			const u32 inv_w = 0xFFFFFFFF / w_i;

			const u32 val = F5_DmemR32(0x480 + F5_SHIFTR(vertex[i].flag, 8, 8));
			const u32 A = F5_SHIFTR(val, 16, 16);
			const u32 C = F5_SHIFTR(val, 0, 16);

			u64 offset_x_i = (xScale * inv_w) >> 32;
			offset_x_i = (offset_x_i * A) >> 32;
			if (offset_x_i > maxX)
				offset_x_i = maxX;
			if (offset_x_i < 4)
				offset_x_i = 4;
			const f32 offset_x_f = f32(static_cast<u32>(offset_x_i)) * 0.25f;
			const f32 ulx = screenX - offset_x_f;
			const s32 G = screenX - offset_x_f > 0.0f ? 0 : static_cast<s32>(screenX - offset_x_f);
			const f32 lrx = std::max(0.0f, screenX + offset_x_f);
			if (lrx - ulx <= 0.0f)
				continue;

			u64 offset_y_i = (yScale * inv_w) >> 32;
			offset_y_i = (offset_y_i * C) >> 32;
			if (offset_y_i > maxY)
				offset_y_i = maxY;
			if (offset_y_i < 4)
				offset_y_i = 4;
			const f32 offset_y_f = f32(static_cast<u32>(offset_y_i)) * 0.25f;
			const f32 uly = screenY - offset_y_f;
			const s32 H = screenY - offset_y_f > 0.0f ? 0 : static_cast<s32>(screenY - offset_y_f);
			const f32 lry = std::max(0.0f, screenY + offset_y_f);
			if (lry - uly <= 0.0f)
				continue;

			const u64 Q1 = Q * 0x40 / offset_x_i;
			const u16 dsdx_i = static_cast<u16>(Q1 >> 16);
			const u64 R1 = R * 0x40 / offset_y_i;
			const u16 dtdy_i = static_cast<u16>(R1 >> 16);

			const u64 U = std::min(Q1 * 0x40U, static_cast<u64>(0x7FFFFFFFU));
			const u16 U1 = static_cast<u16>(((0 - U) * (u64)(s64)G) >> 16);
			const s16 S = (s16)((U1 - 2) * 8);

			const u64 V = std::min(R1 * 0x40U, static_cast<u64>(0x7FFFFFFFU));
			const u16 V1 = static_cast<u16>(((0 - V) * (u64)(s64)H) >> 16);
			const s16 T = (s16)((V1 - 2) * 8);

			const f32 dsdx = f32((s16)dsdx_i) * (1.0f / 1024.0f);
			const f32 dtdy = f32((s16)dtdy_i) * (1.0f / 1024.0f);

			F5_SetPrimDepth(F5_ScreenZ(v.n));

			const u32 primColor = F5_DmemR32(0x380 + F5_SHIFTR(vertex[i].flag, 0, 8));
			gRenderer->SetPrimitiveColour( c32(
				u8((F5_SHIFTR(primColor, 24, 8) * F5_SHIFTR(colorScale, 24, 8)) >> 8),
				u8((F5_SHIFTR(primColor, 16, 8) * F5_SHIFTR(colorScale, 16, 8)) >> 8),
				u8((F5_SHIFTR(primColor,  8, 8) * F5_SHIFTR(colorScale,  8, 8)) >> 8),
				u8((F5_SHIFTR(primColor,  0, 8) * F5_SHIFTR(colorScale,  0, 8)) >> 8) ) );

			F5_DrawTexRect(0, ulx, uly, lrx, lry, S, T, dsdx, dtdy, false);
		}
		vtxAddr += 0x100;
	}
}

//*****************************************************************************
// GEOMETRY_GEN (0x05) helpers - Battle for Naboo
//*****************************************************************************
static void F5Naboo_TexrectGen()
{
	const u32 * params = F5_Params(32);

	const u32 vtxIdx = ((params[0] >> 5) & 0x07F8) / 40;
	if (vtxIdx >= kF5MaxVtx)
		return;
	const F5Vertex & v = gF5Vtx[vtxIdx];
	if (v.nclip != 0)
		return;

	const f32 screenX = F5_ScreenX(v.n);
	const f32 screenY = F5_ScreenY(v.n);

	const bool flip = (params[0] & 1) != 0;

	const u32 w_i = v.n.w > 1.0f ? u32(v.n.w) : 1U;
	const u32 viewport = F5_DmemR32(0x130);
	const u32 viewportX = F5_SHIFTR(viewport, 17, 15);
	const u32 viewportY = F5_SHIFTR(viewport, 1, 15);

	const u32 perspMatrixX = (params[5] & 0xFFFF0000) | F5_SHIFTR(params[6], 16, 16);
	const u32 perspMatrixY = F5_SHIFTL(params[5], 16, 16) | F5_SHIFTR(params[6], 0, 16);
	u64 param3X = F5_SHIFTR(params[3], 16, 16);
	u64 param3Y = F5_SHIFTR(params[3], 0, 16);
	if (flip)
		std::swap(param3X, param3Y);

	u32 offset_x_i = static_cast<u32>(((param3X * viewportX * perspMatrixX) / w_i) >> 16);
	u32 offset_y_i = static_cast<u32>(((param3Y * viewportY * perspMatrixY) / w_i) >> 16);
	const f32 offset_x_f = f32(offset_x_i) * 0.25f;
	const f32 offset_y_f = f32(offset_y_i) * 0.25f;

	const f32 ulx = screenX - offset_x_f;
	const f32 lrx = screenX + offset_x_f;
	if (lrx - ulx <= 0.0f)
		return;
	const f32 uly = screenY - offset_y_f;
	const f32 lry = screenY + offset_y_f;
	if (lry - uly <= 0.0f)
		return;

	u32 param4X = params[4] & 0xFFFF0000;
	u32 param4Y = F5_SHIFTL(params[4], 16, 16);
	f32 intpart;
	const f32 frac_x_f = fabsf(modff(gF5Combined[0][0], &intpart));
	const u32 combMatrixFracX = u32(frac_x_f * 65536.0f);
	const f32 frac_y_f = fabsf(modff(gF5Combined[0][1], &intpart));
	const u32 combMatrixFracY = u32(frac_y_f * 65536.0f);
	param4X |= combMatrixFracX;
	param4Y |= combMatrixFracY;

	if (flip)
		std::swap(offset_x_i, offset_y_i);

	u16 dsdx_i = offset_x_i != 0 ? (u16)((param4X / offset_x_i) >> 10) : 0;
	u16 dtdy_i = offset_y_i != 0 ? (u16)((param4Y / offset_y_i) >> 10) : 0;
	u16 E = 0, F = 0;

	if ((params[0] & 2) != 0)
	{
		dsdx_i = (u16)(0 - dsdx_i);
		E = (u16)F5_SHIFTR(params[4], 16, 16);
	}

	if ((params[0] & 4) != 0)
	{
		dtdy_i = (u16)(0 - dtdy_i);
		F = (u16)F5_SHIFTR(params[4], 0, 16);
	}

	const f32 dsdx = f32((s16)dsdx_i) * (1.0f / 1024.0f);
	const f32 dtdy = f32((s16)dtdy_i) * (1.0f / 1024.0f);

	if (flip)
		std::swap(dsdx_i, dtdy_i);

	u16 S, T;
	if (ulx > 0)
	{
		S = (u16)(E + 0xFFF0);
	}
	else
	{
		const s32 ulx_i = s32(ulx * 4.0f);
		S = (u16)(((0 - (s32(dsdx_i) << 6) * ulx_i) << 3) + E + 0xFFF0);
	}

	if (uly > 0)
	{
		T = (u16)(F + 0xFFF0);
	}
	else
	{
		const s32 uly_i = s32(uly * 4.0f);
		T = (u16)(((0 - (s32(dtdy_i) << 6) * uly_i) << 3) + F + 0xFFF0);
	}

	F5_DoSubDList();

	F5_SetPrimDepth(F5_ScreenZ(v.n));

	const u32 primColor = params[7];
	gRenderer->SetPrimitiveColour( c32( u8(primColor >> 24), u8(primColor >> 16), u8(primColor >> 8), u8(primColor) ) );

	if (gGeometryMode.GBI1_Fog)
	{
		const u8 fogA = u8(v.v.Colour.w * 255.0f);
		gRenderer->SetFogColour( c32( u8(primColor >> 24), u8(primColor >> 16), u8(primColor >> 8), fogA ) );
	}

	F5_DrawTexRect(gRenderer->GetTextureTile(), ulx, uly, lrx, lry, (s16)S, (s16)T, dsdx, dtdy, flip);
}

static void F5Naboo_CopyDataFF()
{
	const u32 * params = F5_Params(16);
	F5_DmemW32(0x100, 0);
	u32 * data = F5_Dmem<u32>(0xDB8);
	data[0] = F5_SHIFTR(data[0], 0, 16);
	data[1] = F5_SHIFTL(params[0], 16, 16) | F5_SHIFTR(data[1], 0, 16);
	u32 V = F5_SHIFTR(params[0], 16, 8);
	data[2] = F5_SHIFTL(V, 24, 8) | 0x00FFFF;
	data[3] = V * 2;
	data[4] = F5_SHIFTL(V, 24, 8);
	V = F5_SHIFTR(params[1], 24, 8);
	data[5] = V;
	data[7] = (data[7] & 0xFFFF0000) | V * 2;
	V = F5_SHIFTR(params[2], 16, 16);
	data[10] = (data[10] & 0xFFFF0000) | V;
	data[12] = (data[12] & 0xFFFF0000) | V;
	V = F5_SHIFTR(params[2], 0, 16);
	data[14] = (data[14] & 0xFFFF0000) | V;
	data[16] = (data[16] & 0xFFFF0000) | V;
	V = F5_SHIFTR(params[3], 16, 16);
	data[18] = (data[18] & 0xFFFF0000) | V;
	data[20] = (data[20] & 0xFFFF0000) | V;
	V = F5_SHIFTR(params[3], 0, 16);
	data[22] = (data[22] & 0xFFFF0000) | V;
	data[24] = (data[24] & 0xFFFF0000) | V;
	V = F5_SHIFTR(params[1], 8, 16);
	data[27] = (data[27] & 0xFFFF0000) | V;
	data[29] = (data[29] & 0xFFFF0000) | V;
}

static void F5Naboo_CopyData00()
{
	const u32 * params = F5_Params(64);

	// Step 1
	F5_DmemW32(0x0F8, params[3]);
	u32 V = F5_SHIFTR(params[0], 16, 8);
	F5_DmemW32(0x0FC, (V << 24) | F5_SHIFTL(params[10], 16, 8));

	// Step 2
	u32 * data = F5_Dmem<u32>(0xDD0);
	data[0] = (params[2] & 0xFFFF0000) | F5_SHIFTR(params[14], 16, 16);
	data[1] = F5_SHIFTL(params[2], 16, 16) | F5_SHIFTR(data[1], 0, 16);
	data[2] = (params[2] & 0xFFFF0000) | F5_SHIFTR(params[14], 0, 16);
	data[3] = F5_SHIFTL(params[2], 16, 16) | 0x0100;
	V = (params[4] & 0xFFFF0000);
	data[4] = V | F5_SHIFTR(data[4], 0, 16);
	data[6] = V | F5_SHIFTR(data[6], 0, 16);
	V = F5_SHIFTL(params[4], 16, 16);
	data[8] = V | F5_SHIFTR(data[8], 0, 16);
	data[10] = V | F5_SHIFTR(data[10], 0, 16);
	V = (params[5] & 0xFFFF0000);
	data[12] = V | F5_SHIFTR(data[12], 0, 16);
	data[14] = V | F5_SHIFTR(data[14], 0, 16);
	V = F5_SHIFTL(params[5], 16, 16);
	data[16] = V | F5_SHIFTR(data[16], 0, 16);
	data[18] = V | F5_SHIFTR(data[18], 0, 16);

	// Step 3
	V = (params[6] & 0xFFFF0000) | F5_SHIFTR(params[8], 16, 16);
	data[5] = V;
	data[7] = V;
	V = F5_SHIFTL(params[6], 16, 16) | F5_SHIFTR(params[8], 0, 16);
	data[9] = V;
	data[11] = V;
	V = (params[7] & 0xFFFF0000) | F5_SHIFTR(params[9], 16, 16);
	data[13] = V;
	data[15] = V;
	V = F5_SHIFTL(params[7], 16, 16) | F5_SHIFTR(params[9], 0, 16);
	data[17] = V;
	data[19] = V;

	// Step 4
	V = F5_SHIFTL(params[0], 16, 16) | F5_SHIFTR(params[13], 16, 16);
	data[20] = V;
	data[21] = (params[15] & 0xFFFF0000) | F5_SHIFTR(data[21], 0, 16);
	data[22] = F5_SHIFTR(params[11], 0, 8);
	if (data[22] > 127)
		data[22] |= 0xFF00;
	V = (F5_SHIFTR(params[0], 0, 16) + 0x00FF) & 0xFF00;
	data[22] |= V << 16;
	data[23] = F5_SHIFTL(params[15], 16, 16) | F5_SHIFTR(data[23], 0, 16);
	data[24] = 0x7FFF7FFF;
	data[25] = params[12];
	data[26] = 0x7FFF7FFF;
	data[27] = params[12];
	data[28] = params[10];
	data[29] = params[10];
	data[30] = params[11];
	data[31] = params[11];

	// Step 5
	F5_RdramToDmem(0xC68, F5_SHIFTR(params[1], 8, 24), 0xF0);

	// Step 6
	F5_Dmem8(0x37E ^ 3) = 0xFF;

	static const u32 data_D58[] = {
		0x06000628, 0x06500678, 0x06A006C8, 0x06F00718, 0x07400768, 0x079007B8, 0x07E00808,
		0x08300858, 0x088008A8, 0x08D008F8, 0x09200948, 0x09700998, 0x09C009E8, 0x0A100A38
	};
	memcpy(F5_Dmem<u8>(0xD58), data_D58, sizeof(data_D58));
	F5_DmemW32(0xD90, 0x0A600000 | F5_SHIFTR(F5_DmemR32(0xD90), 0, 16));
}

// Executes the two commands stored in DMEM at addr (Naboo other mode switching)
static void F5Naboo_DoCommands(u32 addr)
{
	for (u32 i = 0; i < 2; ++i)
	{
		MicroCodeCommand command;
		command.inst.cmd0 = F5_DmemR32(addr + i * 8);
		command.inst.cmd1 = F5_DmemR32(addr + i * 8 + 4);
		// Only state commands are expected here; never let them touch the display list flow
		const u32 cmd = command.inst.cmd;
		if (cmd == F5INDI_TRI1 || cmd == F5INDI_TRI2 || cmd == F5INDI_DL || cmd == F5INDI_BRANCHDL ||
			cmd == F5INDI_JUMPDL || cmd == F5INDI_ENDDL || cmd == F5NABOO_BE || cmd == F5INDI_GEOMETRY_GEN ||
			cmd == F5INDI_TEXRECT || cmd == 0xE5)
			continue;
		gUcodeFunc[ cmd ]( command );
	}
}

static void F5Naboo_PrepareAndDrawTriangle(const u32 vert[3])
{
	// Flush anything pending so this triangle is drawn with its own state
	F5_FlushTris();

	if (!F5_AddTriangle(vert[0], vert[1], vert[2], true))
		return;

	const u16 A = (u16)F5_SHIFTR(F5_DmemR32(0x100), 8, 16);
	const u8 B = F5_Dmem8(0x103 ^ 3);
	const u32 C = A | B;
	F5_Dmem<u16>(0x100)[0x0 ^ 1] = (u16)C;

	const u32 dlistAddr = F5_DmemR32(0x58C) & 0x00FFFFFF;
	if (dlistAddr == 0)
	{
		if ((C << 8) != B)
			F5Naboo_DoCommands(0xE50 + B);
		F5_FlushTris();
		return;
	}

	F5_DoSubDList();

	u32 curH = gRDPOtherMode.H;
	const u32 curL = gRDPOtherMode.L;
	curH = 0xEF000000 | (curH & 0x00FFFFFF);
	F5_DmemW32(0xE50, curH);
	F5_DmemW32(0xE54, curL);
	const u32 E = curH & 0xFFCFFFFF;

	F5_DmemW32(0xE70, E);
	const u32 F = E | 0x00100000;
	F5_DmemW32(0xE60, F);
	const u8 G = F5_Dmem8(0x101 ^ 3);
	if (G != 0)
		F5Naboo_DoCommands(0xE50 + G);
	F5_FlushTris();
}

static void F5Naboo_DrawPolygons()
{
	const u32 * params = F5_Params(16);
	F5NabooData & data = gF5Naboo;
	const u32 cmd = F5_SHIFTR(params[0], 24, 8);
	u32 step = 5;

	if (cmd == 0xBE)
	{
		// Step 1
		data.HH = (s16)F5_SHIFTR(params[0], 0, 16);

		// Step 2
		const u32 GG = (u32)(data.EE - data.DD);
		const u16 * idx16 = F5_Dmem<const u16>(GG);
		const u32 Idx1 = (idx16[0x09 ^ 1] + data.CC) >> 1;
		const u32 Idx2 = (idx16[0x0A ^ 1] + data.CC) >> 1;
		const u32 Idx3 = (idx16[0x0B ^ 1] + data.CC) >> 1;
		const u32 Idx4 = (idx16[0x0E ^ 1] + data.CC) >> 1;

		const u16 * tbl = F5_Dmem<const u16>(0xD58);
		const u32 v1 = F5_VtxIndex(tbl[(Idx1 ^ 1) & 0x7FF]);
		const u32 v2 = F5_VtxIndex(tbl[(Idx2 ^ 1) & 0x7FF]);
		const u32 v3 = F5_VtxIndex(tbl[(Idx3 ^ 1) & 0x7FF]);
		const u32 v4 = F5_VtxIndex(tbl[(Idx4 ^ 1) & 0x7FF]);

		const f32 s2 = f32((s16)F5_SHIFTR(params[1], 16, 16)) * gRenderer->GetTextureScaleX();
		const f32 t1 = f32((s16)F5_SHIFTR(params[1], 0, 16)) * gRenderer->GetTextureScaleY();
		if (v1 < kF5MaxVtx) gF5Vtx[v1].v.Texture = glm::vec2(0.0f, t1);
		if (v2 < kF5MaxVtx) gF5Vtx[v2].v.Texture = glm::vec2(s2, 0.0f);
		if (v3 < kF5MaxVtx) gF5Vtx[v3].v.Texture = glm::vec2(0.0f, 0.0f);
		if (v4 < kF5MaxVtx) gF5Vtx[v4].v.Texture = glm::vec2(s2, t1);

		step = 3;
	}

	auto Step3 = [&](u32 GG)
	{
		const u16 * idx16 = F5_Dmem<const u16>(GG);
		const u32 Idx1 = idx16[0x09 ^ 1] + data.CC;
		const u32 Idx2 = idx16[0x0A ^ 1] + data.CC;
		const u32 Idx3 = idx16[0x0B ^ 1] + data.CC;
		const u32 idxs[3] = { Idx1, Idx2, Idx3 };
		const u16 * tbl = F5_Dmem<const u16>(0xD58);
		u32 vtxIdx[3];
		u32 alphaSum = 0;
		for (u32 i = 0; i < 3; ++i)
		{
			vtxIdx[i] = F5_VtxIndex(tbl[((idxs[i] / 2) ^ 1) & 0x7FF]);
			const u32 caddr = 0x0B78 + idxs[i] * 2 + (data.HH & 0xFFF);
			const u8 r = F5_Dmem8(caddr + (0x0 ^ 3));
			const u8 g = F5_Dmem8(caddr + (0x1 ^ 3));
			const u8 b = F5_Dmem8(caddr + (0x2 ^ 3));
			const u8 a = F5_Dmem8(caddr + (0x3 ^ 3));
			if (vtxIdx[i] < kF5MaxVtx)
				F5_SetVtxColour(vtxIdx[i], r, g, b, a);
			alphaSum += a;
		}
		if (data.HH == 0)
		{
			F5_DmemW32(0x100, 0);
			F5Naboo_PrepareAndDrawTriangle(vtxIdx);
		}
		else if (alphaSum == 0)
		{
			F5_Dmem8(0x103 ^ 3) = 0x00;
			F5Naboo_PrepareAndDrawTriangle(vtxIdx);
		}
		else if (data.HH > 0)
		{
			F5_Dmem8(0x103 ^ 3) = 0x10;
			F5Naboo_PrepareAndDrawTriangle(vtxIdx);
		}
		else if (alphaSum != 0x02FD)	// 0xFF * 3
		{
			F5_Dmem8(0x103 ^ 3) = 0x00;
			F5Naboo_PrepareAndDrawTriangle(vtxIdx);
		}
		else
		{
			u32 alphaSum2 = 0;
			u8 alphas[3];
			for (u32 i = 0; i < 3; ++i)
			{
				const u32 offset = 0xB00 + idxs[i] * 2 + (data.HH & 0xFFF);
				alphas[i] = F5_Dmem8(offset + (0x3 ^ 3));
				alphaSum2 += alphas[i];
			}
			if (alphaSum2 == 0)
			{
				if (vtxIdx[0] < kF5MaxVtx)
					gF5Vtx[vtxIdx[0]].v.Colour.w = alphas[0] * (1.0f / 255.0f);
				F5_Dmem8(0x103 ^ 3) = 0x20;
				F5Naboo_PrepareAndDrawTriangle(vtxIdx);
			}
			else
			{
				F5_Dmem8(0x103 ^ 3) = 0x10;
				for (u32 i = 0; i < 3; ++i)
				{
					if (vtxIdx[i] < kF5MaxVtx)
						gF5Vtx[vtxIdx[i]].v.Colour.w = alphas[i] * (1.0f / 255.0f);
				}
				F5Naboo_PrepareAndDrawTriangle(vtxIdx);
			}
		}
	};

	for (u32 guard = 0; guard < 256; ++guard)
	{
		switch (step)
		{
		case 3:
			Step3((u32)(data.EE - data.DD));
			Step3((u32)(data.EE - data.DD + 0x08));
			step = 4;
			break;
		case 4:
			if (data.DD == 0x10)
			{
				step = 6;
			}
			else
			{
				data.CC += data.TT;
				if (((data.AA & 0xFF) | (data.BB & 0xFF)) == 0)
					return;
				step = 5;
			}
			break;
		case 5:
			data.DD = 0x10;
			if ((data.AA & 0x80) == 0)
			{
				data.AA <<= 1;
				step = 6;
			}
			else if ((data.AA & 0x8000) == 0)
			{
				data.AA <<= 1;
				step = 3;
			}
			else
			{
				data.AA <<= 1;
				return;
			}
			break;
		case 6:
			data.DD = 0;
			if ((data.BB & 0x80) == 0)
			{
				data.BB = (s16)(data.BB << 1);
				step = 4;
			}
			else if ((data.BB & 0x8000) == 0)
			{
				data.BB = (s16)(data.BB << 1);
				step = 3;
			}
			else
			{
				data.BB = (s16)(data.BB << 1);
				return;
			}
			break;
		default:
			return;
		}
	}
}

struct F5NabooVertexData
{
	F5SWVertex vtx;
	u32 E;
	u16 K, L, M, N, I, J;
	union
	{
		struct
		{
			u8 a, b, g, r;
		};
		u32 color;
	} color1, color2;
};
static F5NabooVertexData gF5Vd1, gF5Vd2;

static s32 F5Naboo_MultAndClip(s32 s, s32 t, s32 max)
{
	const u32 sign1 = s & 0x80000000;
	const u32 sign2 = t & 0x80000000;
	s32 res = 0;
	if ((sign1 ^ sign2) == 0)
	{
		// both positive or both negative
		const s64 m = (s64(s) * s64(t)) >> 32;
		res = static_cast<s32>(m < s64(max) ? m : s64(max));
	}
	return res;
}

// Shared by GenVertices09/0C: steps 1-3 of both generators
struct F5NabooGenCommon
{
	u32 dmemSrcAddr;
	u32 G;
	u32 I;
	s32 K, L, M, N, O, P, Q, R;
	u32 E24, E34;
	u32 startAddr, endAddr;
};

static void F5Naboo_GenCommonSetup(const u32 * params, F5NabooGenCommon & c)
{
	// Step 1
	c.dmemSrcAddr = (params[0] & 0xFFF);
	const u32 dmemDstAddr = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr), 16, 16);
	const u32 rdramAddr = F5_SHIFTR(params[4], 0, 24);
	F5_RdramToDmem(dmemDstAddr, rdramAddr, 40);

	const u32 dmemDstAddr2 = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr + 8), 16, 16);
	const u32 rdramAddrShift = F5_SHIFTR(F5_DmemR32(0xDBC), 16, 16);
	F5_RdramToDmem(dmemDstAddr2, rdramAddr + rdramAddrShift, 40);

	const u32 flag = F5_SHIFTR(params[0], 12, 4);
	if (flag > 7)
	{
		const u32 rdramAddr2 = F5_SHIFTR(params[5], 0, 24);
		F5_RdramToDmem(dmemDstAddr + 0x78, rdramAddr2, 40);
		F5_RdramToDmem(dmemDstAddr2 + 0x78, rdramAddr2 + rdramAddrShift, 40);
	}

	// Step 2
	const u32 A = (u32)(s32(s8(F5_SHIFTR(params[1], 24, 8))) * 0x10000);
	const u32 C32 = A - F5_SHIFTR(F5_DmemR32(0xDD0), 16, 16);
	const s64 C64 = s64(s32(C32));
	const u32 C2 = static_cast<u32>((C64 * C64) >> 16);
	const u32 F = F5_SHIFTL(F5_DmemR32(0xDCC), 16, 16);
	c.G = C32 * F5_SHIFTR(F5_DmemR32(0xDC4), 0, 16) + F;

	auto PrepareVertexDataStep2 = [&](u32 V, u32 p1, F5NabooVertexData & vd)
	{
		vd.vtx.x = (s16)F5_SHIFTL(F5_SHIFTR(V, 24, 8), 8, 8);
		vd.vtx.z = (s16)F5_SHIFTL(F5_SHIFTR(V, 8, 8), 8, 8);
		vd.vtx.flag = (u16)F5_SHIFTL(F5_SHIFTR(V, 0, 8), 8, 8);
		const u32 B = (u32)(s32(s8(F5_SHIFTR(V, 8, 8))) * 0x10000);
		const u32 D = B - F5_SHIFTR(p1, 16, 16);
		const s64 D64 = s64(s32(D));
		vd.E = C2 + static_cast<u32>((D64 * D64) >> 16);
	};

	PrepareVertexDataStep2(params[1] + F5_SHIFTR(F5_DmemR32(0xDC0), 16, 16), F5_DmemR32(0xDD0 + 4), gF5Vd1);
	PrepareVertexDataStep2(params[1], F5_DmemR32(0xDD8 + 4), gF5Vd2);

	c.E24 = F5_DmemR32(0xE24);
	const u32 _E2C = F5_DmemR32(0xE2C);
	c.I = (_E2C & 0xFFFF0000) | F5_SHIFTR(c.E24, 16, 16);

	const u32 _DE0 = F5_DmemR32(0xDE0);
	const u32 _DE4 = F5_DmemR32(0xDE4);
	const u32 _DF0 = F5_DmemR32(0xDF0);
	const u32 _DF4 = F5_DmemR32(0xDF4);
	c.K = s32((_DF0 & 0xFFFF0000) | F5_SHIFTR(_DE0, 16, 16));
	c.L = s32(F5_SHIFTL(F5_SHIFTR(_DF0, 0, 16), 16, 16) | F5_SHIFTR(_DE0, 0, 16));
	c.M = s32((_DF4 & 0xFFFF0000) | F5_SHIFTR(_DE4, 16, 16));
	c.N = s32(F5_SHIFTL(F5_SHIFTR(_DF4, 0, 16), 16, 16) | F5_SHIFTR(_DE4, 0, 16));

	const u32 _E00 = F5_DmemR32(0xE00);
	const u32 _E04 = F5_DmemR32(0xE04);
	const u32 _E10 = F5_DmemR32(0xE10);
	const u32 _E14 = F5_DmemR32(0xE14);
	c.O = s32((_E10 & 0xFFFF0000) | F5_SHIFTR(_E00, 16, 16));
	c.P = s32(F5_SHIFTL(F5_SHIFTR(_E10, 0, 16), 16, 16) | F5_SHIFTR(_E00, 0, 16));
	c.Q = s32((_E14 & 0xFFFF0000) | F5_SHIFTR(_E04, 16, 16));
	c.R = s32(F5_SHIFTL(F5_SHIFTR(_E14, 0, 16), 16, 16) | F5_SHIFTR(_E04, 0, 16));

	c.E34 = F5_DmemR32(0xE34);
	c.startAddr = F5_SHIFTR(params[4], 24, 8);
	c.endAddr = F5_SHIFTR(params[5], 24, 8);
}

static void F5Naboo_GenStep3(const F5NabooGenCommon & c, F5NabooVertexData & vd)
{
	const s32 K2 = F5Naboo_MultAndClip(c.K - (s32)vd.E, c.O, 0x7FFF);
	const s32 L2 = F5Naboo_MultAndClip(c.L - (s32)vd.E, c.P, 0x7FFF);
	const s32 M2 = F5Naboo_MultAndClip(c.M - (s32)vd.E, c.Q, (s32)F5_SHIFTR(c.E34, 16, 16));
	const s32 N2 = F5Naboo_MultAndClip(c.N - (s32)vd.E, c.R, (s32)F5_SHIFTR(c.E34, 0, 16));
	u64 J = (u64(vd.E) * u64(c.I)) >> 16;
	J *= J;
	vd.K = static_cast<u16>(K2);
	vd.L = static_cast<u16>(L2);
	vd.M = static_cast<u16>(M2);
	vd.N = static_cast<u16>(N2);
	const u16 J16 = static_cast<u16>(J >> 47);
	vd.J = J16 < 0x7FFF ? J16 : 0x7FFF;
}

// Step 9/10 of the generators: transform the generated vertices, then draw
static void F5Naboo_GenFinish(const u32 * params, const F5NabooGenCommon & c)
{
	const u16 * v0_data = F5_Dmem<const u16>(0x128);
	const u16 X0 = v0_data[0x0 ^ 1];
	const u16 Y0 = v0_data[0x1 ^ 1];
	const u16 Z0 = v0_data[0x2 ^ 1];

	auto processVertices = [&](u32 param, u32 dmemSrcAddr, u32 dstOffset)
	{
		const u32 numVtx = param & 0x1F;
		if (numVtx == 0)
			return;
		const u32 offset = param >> 5;
		const u32 vtxSrcAddr = dmemSrcAddr + offset;
		const u32 vtxDstAddr = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr + dstOffset), 16, 16) + offset * 5;
		const u32 v0 = F5_VtxIndex(vtxDstAddr);
		if (v0 >= kF5MaxVtx)
			return;
		F5SWVertex vtx[32];
		const F5SWVertex * pVtxSrc = F5_Dmem<const F5SWVertex>(vtxSrcAddr);
		for (u32 i = 0; i < numVtx; ++i)
		{
			vtx[i] = pVtxSrc[i];
			vtx[i].x += X0;
			vtx[i].y += Y0;
			vtx[i].z += Z0;		// GLideN64 adds Z0 to x here, which looks like a typo
		}
		F5_ProcessVertices(vtx, v0, numVtx, nullptr, false);
	};
	processVertices(F5_SHIFTR(params[2], 16, 16), 0x170, 0x10);
	processVertices(F5_SHIFTR(params[2], 0, 16), 0x1C0, 0x18);

	F5NabooData & data = gF5Naboo;
	const u32 p0 = params[0];
	const u32 p1 = params[1];
	const u32 p3 = params[3];
	// params16[6/7] (^1) are the two half words of params[3]; params8[1/5] (^3) are bits 16..23 of params[0]/params[1]
	data.AA = (u16)F5_SHIFTR(p3, 16, 16);
	data.BB = (s16)F5_SHIFTR(p3, 0, 16);
	data.CC = (u8)F5_SHIFTR(p0, 16, 8);
	data.TT = (u8)F5_SHIFTR(p1, 16, 8);
	data.EE = (s16)c.dmemSrcAddr;
	data.HH = (s16)F5_SHIFTR(F5_DmemR32(0xDB8), 16, 16);
	data.DD = 0;
	F5Naboo_DrawPolygons();
}

static void F5Naboo_GenVertices0C()
{
	const u32 rdramAddr0 = F5_SHIFTR(F5_DmemR32(0x0F8), 0, 24);
	F5_RdramToDmem(0x380, rdramAddr0, 512);

	const u32 * params = F5_Params(32);
	F5NabooGenCommon c;
	F5Naboo_GenCommonSetup(params, c);

	const u32 _E20 = F5_DmemR32(0xE20);
	const u32 _E28 = F5_DmemR32(0xE28);
	const u32 _E40 = F5_DmemR32(0xE40);
	const u32 _E48 = F5_DmemR32(0xE48);
	const u32 _DD0 = F5_DmemR32(0xDD0);
	const u32 _DD4 = F5_DmemR32(0xDD4);
	const u32 _DD6 = F5_SHIFTL(F5_SHIFTR(_DD4, 0, 16), 16, 16);
	const u32 _DD8 = F5_DmemR32(0xDD8);
	const u8 RR = F5_Dmem8(0x0FC ^ 3);
	const u8 HH = F5_Dmem8(0x0FD ^ 3);

	auto Step4_7 = [&](u32 addr, F5NabooVertexData & vd)
	{
		const u32 factor = 0xFFFE - vd.M - vd.N;
		const u32 U1 = F5_DmemR32(addr);
		vd.color1.r = static_cast<u8>((factor * F5_SHIFTR(U1, 24, 8) + vd.M * F5_SHIFTR(_E40, 24, 8) + vd.N * F5_SHIFTR(_E48, 24, 8)) >> 16);
		vd.color1.g = static_cast<u8>((factor * F5_SHIFTR(U1, 16, 8) + vd.M * F5_SHIFTR(_E40, 16, 8) + vd.N * F5_SHIFTR(_E48, 16, 8)) >> 16);
		vd.color1.b = static_cast<u8>((factor * F5_SHIFTR(U1,  8, 8) + vd.M * F5_SHIFTR(_E40,  8, 8) + vd.N * F5_SHIFTR(_E48,  8, 8)) >> 16);

		// Step 5
		const u32 U2 = F5_DmemR32(addr + 0x78);
		const u8 u1 = ((U1 & 0xFF) + RR) & 0xFF;
		const u8 u2 = ((U2 & 0xFF) + HH) & 0xFF;
		const u32 u3 = u32(s32(static_cast<s8>(F5_Dmem8((0x380 + u1) ^ 3))));
		const u32 u4 = u32(s32(static_cast<s8>(F5_Dmem8((0x380 + u2) ^ 3))));
		const u32 L1 = F5_SHIFTL(F5_SHIFTR(_E28, 0, 16), 16, 16) | F5_SHIFTR(_E20, 0, 16);
		const u32 L2 = F5_SHIFTL(F5_SHIFTR(_DD8, 0, 16), 16, 16) | F5_SHIFTR(_DD0, 0, 16);
		const u16 u5 = (u16)((u3 * L1 + u4 * L2) >> 16);
		const u16 u6 = (u16)((u5 + F5_SHIFTR(_E20, 16, 16)) & 0xFFFF);
		const u16 u7 = (u16)(((0x7FFF - vd.K) * u6 + vd.K * F5_SHIFTR(_E28, 16, 16)) >> 16);
		vd.vtx.y = (s16)(((0x7FFF - vd.J) * u7 + vd.J * F5_SHIFTR(c.E24, 0, 16)) >> 16);

		// Step 6
		const u8 A1 = F5_Dmem8((0x4FF + u4) ^ 3);
		const u16 factor1 = 0xFF - A1;
		const u16 factor2 = 0xFF * A1;
		const u8 Va = (u8)((factor1 * F5_SHIFTR(U2, 24, 8) + factor2) >> 8);
		const u8 Vb = (u8)((factor1 * F5_SHIFTR(U2, 16, 8) + factor2) >> 8);
		const u8 Vc = (u8)((factor1 * F5_SHIFTR(U2,  8, 8) + factor2) >> 8);

		vd.color2.r = static_cast<u8>((factor * Va + vd.M * F5_SHIFTR(_E40, 24, 8) + vd.N * F5_SHIFTR(_E48, 24, 8)) >> 16);
		vd.color2.g = static_cast<u8>((factor * Vb + vd.M * F5_SHIFTR(_E40, 16, 8) + vd.N * F5_SHIFTR(_E48, 16, 8)) >> 16);
		vd.color2.b = static_cast<u8>((factor * Vc + vd.M * F5_SHIFTR(_E40,  8, 8) + vd.N * F5_SHIFTR(_E48,  8, 8)) >> 16);

		// Step 7
		const u32 factor3 = 0x7FFF - vd.K;
		vd.color2.r = (u8)((((factor3 * vd.color2.r + vd.K * vd.color1.r) << 1) >> 16) + 1);
		vd.color2.g = (u8)((((factor3 * vd.color2.g + vd.K * vd.color1.g) << 1) >> 16) + 1);
		vd.color2.b = (u8)((((factor3 * vd.color2.b + vd.K * vd.color1.b) << 1) >> 16) + 1);

		vd.color1.a = static_cast<u8>((vd.K * vd.K) >> 22);
		vd.color2.a = static_cast<u8>(((((0x7FFF - vd.L) * A1 + vd.L * 0xFF) << 1) >> 16) + 1);

		F5_DmemW32(addr + 0x0F0, vd.color1.color);
		F5_DmemW32(addr + 0x168, vd.color2.color);
	};

	u32 G = c.G;
	for (u32 addrShift = c.startAddr; addrShift <= c.endAddr; addrShift += 4)
	{
		F5Naboo_GenStep3(c, gF5Vd1);
		F5Naboo_GenStep3(c, gF5Vd2);

		// Step 4
		const u32 addr1 = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr), 16, 16) + addrShift;
		const u32 addr2 = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr + 8), 16, 16) + addrShift;
		Step4_7(addr1, gF5Vd1);
		Step4_7(addr2, gF5Vd2);

		// Step 8
		*F5_Dmem<F5SWVertex>(0x170 + addrShift * 2) = gF5Vd1.vtx;
		*F5_Dmem<F5SWVertex>(0x1C0 + addrShift * 2) = gF5Vd2.vtx;

		// Step 9
		const u32 V0 = F5_DmemR32(0xDC0), V1 = F5_DmemR32(0xDC4), V3 = F5_DmemR32(0xDCC);
		gF5Vd1.vtx.x += (s16)F5_SHIFTR(V0, 16, 16);
		gF5Vd1.vtx.flag += (u16)F5_SHIFTR(V1, 0, 16);
		gF5Vd2.vtx.x += (s16)F5_SHIFTR(V0, 16, 16);
		gF5Vd2.vtx.flag += (u16)F5_SHIFTR(V3, 0, 16);

		gF5Vd1.E += G;
		gF5Vd2.E += G;

		G += _DD6;
	}

	F5Naboo_GenFinish(params, c);
}

static void F5Naboo_GenVertices09()
{
	const u32 * params = F5_Params(32);
	F5NabooGenCommon c;
	F5Naboo_GenCommonSetup(params, c);

	const u32 _E40 = F5_DmemR32(0xE40);
	const u32 _E48 = F5_DmemR32(0xE48);

	auto sumBytes = [](u32 src1, u32 src2) -> u32
	{
		u32 T = 0;
		u8 * pDst = reinterpret_cast<u8*>(&T);
		for (u32 i = 0; i < 4; ++i)
			pDst[i] = (F5_Dmem8(src1 + i) + F5_Dmem8(src2 + i)) >> 1;
		return T;
	};

	auto Step4 = [&](u32 addr, u32 V, u32 addrShift, F5NabooVertexData & vd)
	{
		const u32 addr3 = F5_SHIFTR(V, 16, 16) + addrShift + (addrShift & 4);
		const u32 addr4 = F5_SHIFTR(V, 0, 16) + addrShift - (addrShift & 4);
		const u32 factor1 = 0x7FFF - vd.L;
		const u32 factor2 = 0xFFFE - vd.M - vd.N;
		u32 U = F5_DmemR32(addr);
		u32 T = sumBytes(addr3, addr4);
		u64 Va = factor1 * F5_SHIFTR(U, 24, 8) + vd.L * F5_SHIFTR(T, 24, 8);
		Va *= factor2;
		Va >>= 16;
		u64 Vb = factor1 * F5_SHIFTR(U, 16, 8) + vd.L * F5_SHIFTR(T, 16, 8);
		Vb *= factor2;
		Vb >>= 16;
		u64 Vc = factor1 * F5_SHIFTR(U, 8, 8) + vd.L * F5_SHIFTR(T, 8, 8);
		Vc *= factor2;
		Vc >>= 16;
		u32 TA = ((F5_DmemR32(addr3) & 0xFF) << 7) + ((F5_DmemR32(addr4) & 0xFF) << 7);
		u32 Vy1 = (factor1 * (F5_SHIFTR(U, 0, 8) << 8)) >> 16;
		u32 Vy2 = (vd.L * TA) >> 16;
		u32 Vy = Vy1 + Vy2;
		vd.color1.r = static_cast<u8>(((Va << 1) + vd.M * F5_SHIFTR(_E40, 24, 8) + vd.N * F5_SHIFTR(_E48, 24, 8)) >> 16);
		vd.color1.g = static_cast<u8>(((Vb << 1) + vd.M * F5_SHIFTR(_E40, 16, 8) + vd.N * F5_SHIFTR(_E48, 16, 8)) >> 16);
		vd.color1.b = static_cast<u8>(((Vc << 1) + vd.M * F5_SHIFTR(_E40, 8, 8) + vd.N * F5_SHIFTR(_E48, 8, 8)) >> 16);
		const u16 Y1 = static_cast<u16>((Vy * (0x7FFF - vd.J) + vd.J * F5_SHIFTR(c.E24, 0, 16)) >> 16);

		U = F5_DmemR32(addr + 0x78);
		T = sumBytes(addr3 + 0x78, addr4 + 0x78);
		Va = factor1 * F5_SHIFTR(U, 24, 8) + vd.L * F5_SHIFTR(T, 24, 8);
		Va *= factor2;
		Va >>= 16;
		Vb = factor1 * F5_SHIFTR(U, 16, 8) + vd.L * F5_SHIFTR(T, 16, 8);
		Vb *= factor2;
		Vb >>= 16;
		Vc = factor1 * F5_SHIFTR(U, 8, 8) + vd.L * F5_SHIFTR(T, 8, 8);
		Vc *= factor2;
		Vc >>= 16;
		TA = ((F5_DmemR32(addr3 + 0x78) & 0xFF) << 7) + ((F5_DmemR32(addr4 + 0x78) & 0xFF) << 7);
		Vy1 = (factor1 * (F5_SHIFTR(U, 0, 8) << 8)) >> 16;
		Vy2 = (vd.L * TA) >> 16;
		Vy = Vy1 + Vy2;
		vd.color2.r = static_cast<u8>(((Va << 1) + vd.M * F5_SHIFTR(_E40, 24, 8) + vd.N * F5_SHIFTR(_E48, 24, 8)) >> 16);
		vd.color2.g = static_cast<u8>(((Vb << 1) + vd.M * F5_SHIFTR(_E40, 16, 8) + vd.N * F5_SHIFTR(_E48, 16, 8)) >> 16);
		vd.color2.b = static_cast<u8>(((Vc << 1) + vd.M * F5_SHIFTR(_E40, 8, 8) + vd.N * F5_SHIFTR(_E48, 8, 8)) >> 16);
		const u16 Y2 = static_cast<u16>((Vy * (0x7FFF - vd.J) + vd.J * F5_SHIFTR(c.E24, 0, 16)) >> 16);

		// Step 5
		const u32 factor3 = 0x7FFF - vd.K;
		vd.color2.r = (u8)((((factor3 * vd.color2.r + vd.K * vd.color1.r) << 1) >> 16) + 1);
		vd.color2.g = (u8)((((factor3 * vd.color2.g + vd.K * vd.color1.g) << 1) >> 16) + 1);
		vd.color2.b = (u8)((((factor3 * vd.color2.b + vd.K * vd.color1.b) << 1) >> 16) + 1);
		vd.vtx.y = (s16)(((factor3 * Y2 + vd.K * Y1) << 1) >> 16);

		// Step 7
		vd.color1.a = vd.color2.a = static_cast<u8>((vd.K * vd.K) >> 22);
		F5_DmemW32(addr + 0x0F0, vd.color1.color);
		F5_DmemW32(addr + 0x168, vd.color2.color);
	};

	u32 G = c.G;
	for (u32 addrShift = c.startAddr; addrShift <= c.endAddr; addrShift += 4)
	{
		F5Naboo_GenStep3(c, gF5Vd1);
		F5Naboo_GenStep3(c, gF5Vd2);

		// Step 4
		const u32 addr1 = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr), 16, 16) + addrShift;
		const u32 addr2 = F5_SHIFTR(F5_DmemR32(c.dmemSrcAddr + 8), 16, 16) + addrShift;
		Step4(addr1, F5_DmemR32(c.dmemSrcAddr + 0x20), addrShift, gF5Vd1);
		Step4(addr2, F5_DmemR32(c.dmemSrcAddr + 0x24), addrShift, gF5Vd2);

		// Step 6
		*F5_Dmem<F5SWVertex>(0x170 + addrShift * 2) = gF5Vd1.vtx;
		*F5_Dmem<F5SWVertex>(0x1C0 + addrShift * 2) = gF5Vd2.vtx;

		// Step 8
		const u32 V0 = F5_DmemR32(0xDC0), V1 = F5_DmemR32(0xDC4), V3 = F5_DmemR32(0xDCC);
		gF5Vd1.vtx.x += (s16)F5_SHIFTR(V0, 16, 16);
		gF5Vd1.vtx.flag += (u16)F5_SHIFTR(V1, 0, 16);
		gF5Vd2.vtx.x += (s16)F5_SHIFTR(V0, 16, 16);
		gF5Vd2.vtx.flag += (u16)F5_SHIFTR(V3, 0, 16);

		gF5Vd1.E += G;
		gF5Vd2.E += G;

		const u32 _DD4 = F5_DmemR32(0xDD4);
		G += F5_SHIFTL(F5_SHIFTR(_DD4, 0, 16), 16, 16);
	}

	F5Naboo_GenFinish(params, c);
}

//*****************************************************************************
// Command handlers
//*****************************************************************************
void DLParser_F5Indi_GeometryGen( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 w1 = command.inst.cmd1;
	const u32 mode = F5_SHIFTR(w1, 0, 8);
	DL_PF("    F5Indi GeometryGen mode 0x%02x", mode);

	switch (mode)
	{
	case 0x09: // Naboo
		F5Naboo_GenVertices09();
		F5_SkipBytes(16);
		break;
	case 0x0C: // Naboo
		F5Naboo_GenVertices0C();
		F5_SkipBytes(16);
		break;
	case 0x0F: // Naboo
		if (F5_Dmem8(0x37E ^ 3) == 0)
		{
			F5Naboo_CopyData00();
			F5_SkipBytes(56);
		}
		else
		{
			F5Naboo_CopyDataFF();
			F5_SkipBytes(8);
		}
		break;
	case 0x15: // Naboo
		F5Naboo_TexrectGen();
		F5_SkipBytes(24);
		break;
	case 0x18:
		F5_GenVertices(w0, w1);
		break;
	case 0x24:
		F5_DoSubDList();
		F5_TexrectGen();
		F5_SkipBytes(32);
		break;
	case 0x27:
		F5_GenParticlesVertices();
		F5_SkipBytes(16);
		break;
	case 0x4F: // Naboo
		F5_Dmem8(0x37E ^ 3) = 0;
		break;
	default:
		DL_PF("    F5Indi GeometryGen: unknown mode 0x%02x", mode);
		break;
	}
}

void DLParser_F5Naboo_BE( MicroCodeCommand command [[maybe_unused]] )
{
	F5Naboo_DrawPolygons();
}

static void RDP_DrawRawTexRect( const RDP_TexRect & tex_rect, bool flip );

static void F5_TexRect(MicroCodeCommand command, bool flip)
{
	F5_DoSubDList();

	// Factor 5 texrects carry their 2nd half directly in the next 8 bytes (no RDPHALF commands)
	const u32 * params = F5_Params(16);
	RDP_TexRect tex_rect;
	tex_rect.cmd0 = command.inst.cmd0;
	tex_rect.cmd1 = command.inst.cmd1;
	tex_rect.cmd2 = params[2];
	tex_rect.cmd3 = params[3];
	F5_SkipBytes(8);
	RDP_DrawRawTexRect( tex_rect, flip );
}

// A textured rectangle in the RDP's own format
static void RDP_DrawRawTexRect( const RDP_TexRect & tex_rect, bool flip )
{
	if (g_DI.Address == g_CI.Address || g_CI.Format != G_IM_FMT_RGBA)
		return;

	if( tex_rect.x0 >= (scissors.right<<2) ||
		tex_rect.y0 >= (scissors.bottom<<2) ||
		tex_rect.x1 <  (scissors.left<<2) ||
		tex_rect.y1 <  (scissors.top<<2) )
	{
		return;
	}

	s16 rect_s0 = tex_rect.s;
	s16 rect_t0 = tex_rect.t;
	s32 rect_dsdx = tex_rect.dsdx;
	s32 rect_dtdy = tex_rect.dtdy;
	rect_s0 += (((u32)rect_dsdx >> 31) << 5);
	rect_t0 += (((u32)rect_dtdy >> 31) << 5);

	const u32 cycle_mode = gRDPOtherMode.cycle_type;
	u32 x1 = tex_rect.x1;
	u32 y1 = tex_rect.y1;
	if ( cycle_mode >= CYCLE_COPY )
	{
		if ( cycle_mode == CYCLE_COPY )
			rect_dsdx = rect_dsdx >> 2;
		x1 += 4;
		y1 += 4;
	}

	const s32 w = s32(x1) - s32(tex_rect.x0);
	const s32 h = s32(y1) - s32(tex_rect.y0);
	s16 rect_s1 = rect_s0 + (rect_dsdx * ( flip ? h : w ) >> 7);
	s16 rect_t1 = rect_t0 + (rect_dtdy * ( flip ? w : h ) >> 7);

	TexCoord st0( rect_s0, rect_t0 );
	TexCoord st1( rect_s1, rect_t1 );
	glm::vec2 xy0( tex_rect.x0 / 4.0f, tex_rect.y0 / 4.0f );
	glm::vec2 xy1( x1 / 4.0f, y1 / 4.0f );

	if (flip)
		gRenderer->TexRectFlip( tex_rect.tile_idx, xy0, xy1, st0, st1 );
	else
		gRenderer->TexRect( tex_rect.tile_idx, xy0, xy1, st0, st1 );
}

void DLParser_F5Indi_TexRect( MicroCodeCommand command )
{
	F5_TexRect(command, false);
}

void DLParser_F5Indi_TexRectFlip( MicroCodeCommand command )
{
	F5_TexRect(command, true);
}

#endif // HLEGRAPHICS_UCODES_UCODE_F5INDI_H_
