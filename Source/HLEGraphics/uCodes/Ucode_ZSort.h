/*
Copyright (C) 2026 jorgechavezxyz (PSP64)

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/

#ifndef HLEGRAPHICS_UCODES_UCODE_ZSORT_H_
#define HLEGRAPHICS_UCODES_UCODE_ZSORT_H_

// ZSort (gspZSort), used by Mia Hamm Soccer 64 and Michael Owen's World League Soccer 2000.
// Follows GLideN64's ZSort.cpp (GPL v2 or later).
//
// The game transforms and lights its points with the RSP, which leaves them in RDRAM, and sorts the polygons itself.
// Then it sends them as linked lists of objects in screen coordinates, each with its own RDP commands.

#include <algorithm>
#include <cmath>

enum { ZH_NULL, ZH_SHTRI, ZH_TXTRI, ZH_SHQUAD, ZH_TXQUAD };
enum { GZM_MMTX = 4, GZM_PMTX = 6, GZM_MPMTX = 8, GZM_VIEWPORT = 12 };

static const u32	kZSortBias = 0x400;			// DMEM addresses in most commands have this added

struct ZSortLight
{
	glm::vec3		Colour;
	glm::vec3		Direction;
};

static u32			gZSortDmem[ 0x1000 / 4 ];	// The microcode's data: only what the game puts there itself
static glm::mat4	gZSortModel( 1.0f ), gZSortProjection( 1.0f ), gZSortCombined( 1.0f );
static glm::vec2	gZSortScale( 640.0f, 480.0f ), gZSortTrans( 640.0f, 480.0f );		// 10.2
static f32			gZSortFogMult = 0.0f, gZSortFogOffs = 0.0f;
static ZSortLight	gZSortLights[ 12 ];
static glm::vec3	gZSortAmbient( 0.0f );
static glm::vec3	gZSortLookAt[ 2 ];
static u32			gZSortNumLights = 0;
static bool			gZSortHasLookAt = false;

static u32			gZSortNumVtx = 0;			// Polygons waiting to be drawn together
static bool			gZSortTextured = false;
static u32			gZSortTile = 0;

static inline bool ZSort_DmemValid( u32 offset, u32 size )	{ return offset < 0x1000 && size <= 0x1000 - offset; }
static inline bool ZSort_RamValid( u32 address, u32 size )	{ return address < gRamSize && size <= gRamSize - address; }
static inline u8 & ZSort_Dmem8( u32 offset )	{ return reinterpret_cast< u8 * >( gZSortDmem )[ offset ^ 3 ]; }
static inline s16 & ZSort_Dmem16( u32 offset )	{ return reinterpret_cast< s16 * >( gZSortDmem )[ ( offset >> 1 ) ^ 1 ]; }
static inline u32 ZSort_Read( u32 address )		{ return *reinterpret_cast< const u32 * >( g_pu8RamBase + address ); }

static inline s32 ZSort_InvW( s32 w )			{ return w == 0 ? 0x7FFFFFFF : 0x7FFFFFFF / w; }
static inline s16 ZSort_S16( f32 v )			{ return s16( s32( std::max( -32768.0f, std::min( 32767.0f, v ) ) ) ); }

static glm::vec3 ZSort_Rotate( const glm::mat4 & mat, const glm::vec3 & v )
{
	const glm::vec3 r = glm::vec3( mat[0] ) * v.x + glm::vec3( mat[1] ) * v.y + glm::vec3( mat[2] ) * v.z;
	const f32 length = sqrtf( r.x * r.x + r.y * r.y + r.z * r.z );
	return length > 0.0f ? r * ( 1.0f / length ) : r;
}

//*****************************************************************************
// Polygons in screen coordinates
//*****************************************************************************
static void ZSort_BeginDrawing()
{
	gZSortNumVtx = 0;

	// The whole screen: X and Y come as w times the position, and Z holds w, for the perspective of the textures
	const glm::vec2 half( uViWidth * 0.5f, uViHeight * 0.5f );
	gRenderer->SetN64Viewport( half, half );
	glm::mat4 mat( 0.0f );
	mat[0][0] = 1.0f;
	mat[1][1] = 1.0f;
	mat[2][3] = 1.0f;
	gRenderer->SetF5WorldProject( mat );
	gRenderer->GetF5WorldProject();		// Sends it to the PSP
	gRenderer->SetTextureTile( gZSortTile );
}

static void ZSort_Flush()
{
	if( gZSortNumVtx == 0 )	return;

	TnLMode mode;
	mode._u32 = 0;
	mode.Shade = 1;
	gRenderer->SetTnLMode( mode._u32 );
	gRenderer->SetTextureEnable( gZSortTextured );
	gRenderer->FlushTris();
	gZSortNumVtx = 0;
}

static void ZSort_DrawPolygon( const u32 * data, u32 num, bool textured )
{
	if( gZSortNumVtx + num > kMaxN64Vertices || gZSortTextured != textured )	ZSort_Flush();
	gZSortTextured = textured;

	const u32 words = textured ? 4 : 2;
	s32 nearest = 0x7FFFFFFF;
	if( textured )
	{
		for( u32 i = 0; i < num; ++i )
		{
			// World Driver Championship repeats the colour there when there is no depth
			const s32 inv_w = s32( data[ i * words + 3 ] );
			nearest = std::min( nearest, data[ i * words + 1 ] == u32( inv_w ) ? 0 : inv_w );
		}
	}
	const bool perspective = textured && nearest > 0 && gRDPOtherMode.text_persp;
	const RDP_Tile & tile = gRDPStateManager.GetTile( gZSortTile );
	const f32 st_scale = gRDPOtherMode.text_persp ? 1.0f / 32.0f : 1.0f / 64.0f;
	const f32 s_scale = st_scale * TileShiftScale( tile.shift_s ), t_scale = st_scale * TileShiftScale( tile.shift_t );

	for( u32 i = 0; i < num; ++i, data += words )
	{
		const f32 w = perspective ? f32( nearest ) / f32( s32( data[3] ) ) : 1.0f;
		const f32 x = ( s16( data[0] >> 16 ) * 0.5f / uViWidth  - 1.0f ) * w;
		const f32 y = ( 1.0f - s16( data[0] ) * 0.5f / uViHeight ) * w;

		DaedalusVtx4 v;
		v.TransformedPos = glm::vec4( x, y, w, 1.0f );
		v.ProjectedPos = glm::vec4( x, y, 0.0f, w );
		v.Colour = glm::vec4( data[1] >> 24, ( data[1] >> 16 ) & 0xFF, ( data[1] >> 8 ) & 0xFF, data[1] & 0xFF ) * ( 1.0f / 255.0f );
		v.Texture = textured ? glm::vec2( s16( data[2] >> 16 ) * s_scale, s16( data[2] ) * t_scale ) : glm::vec2( 0.0f );
		v.ClipFlags = 0;
		gRenderer->SetVtxProjected( gZSortNumVtx + i, v );
	}
	gRenderer->AddTri( gZSortNumVtx, gZSortNumVtx + 1, gZSortNumVtx + 2 );
	if( num == 4 )	gRenderer->AddTri( gZSortNumVtx + 1, gZSortNumVtx + 3, gZSortNumVtx + 2 );
	gZSortNumVtx += num;
}

static void ZSort_RunRDPCommands( u32 list )
{
	const u32 address = RDPSegAddr( list );
	if( address == 0 || gDlistStackPointer + 1 >= s32( MAX_DL_STACK_SIZE ) )	return;

	ZSort_Flush();
	const s32 depth = gDlistStackPointer;
	gDlistStack.address[ ++gDlistStackPointer ] = address;

	MicroCodeCommand command;
	for( u32 i = 0; i < 4096 && gDlistStackPointer > depth && DLParser_FetchNextCommand( &command ); ++i )
	{
		if( command.inst.cmd == 0xDF )	break;
		gUcodeFunc[ command.inst.cmd ]( command );
	}
	gDlistStackPointer = depth;
}

// Returns the address of the next object. rdp_commands: the lists that ran last, which need not run again
static u32 ZSort_DrawObject( u32 header, u32 * rdp_commands )
{
	const u32 type = header & 7;
	const u32 address = header & ~7u;
	if( type > ZH_TXQUAD || !ZSort_RamValid( address, 80 ) )	return 0;

	const u32 * const data = reinterpret_cast< const u32 * >( g_pu8RamBase + address );
	const bool shaded_only = type == ZH_SHTRI || type == ZH_SHQUAD;
	for( u32 i = 0; i < ( shaded_only ? 1u : 3u ); ++i )
	{
		if( data[ i + 1 ] == rdp_commands[ i ] )	continue;
		rdp_commands[ i ] = data[ i + 1 ];
		ZSort_RunRDPCommands( data[ i + 1 ] );
	}
	if( type != ZH_NULL )
		ZSort_DrawPolygon( data + ( shaded_only ? 2 : 4 ), type == ZH_SHQUAD || type == ZH_TXQUAD ? 4 : 3, !shaded_only );
	return RDPSegAddr( data[0] );
}

void DLParser_ZSort_Obj( MicroCodeCommand command )
{
	ZSort_BeginDrawing();
	u32 rdp_commands[3] = {};
	const u32 lists[2] = { command.inst.cmd0, command.inst.cmd1 };
	for( const u32 list : lists )
	{
		u32 count = 0;		// A broken list could go round forever
		for( u32 header = RDPSegAddr( list ); header != 0 && count < 16384; ++count )
			header = ZSort_DrawObject( header, rdp_commands );
	}
	ZSort_Flush();
}

void DLParser_ZSort_RDPCmd( MicroCodeCommand command )
{
	ZSort_RunRDPCommands( command.inst.cmd1 );
}

//*****************************************************************************
// The CPU draws the background of a screen once, then the RSP only draws what moves. RDRAM does not get what we draw,
// so leave marks in the image, as the RDP would: when some are gone, the CPU has drawn there again.
//*****************************************************************************
struct ZSortImage
{
	static const u32	kNumMarks = 64;
	static const u32	kMark = 0x5AC35AC3;

	u32		Address = 0;
	u32		Width = 0;
	u32		ShownLines = 0;
	u32		Under[ kNumMarks ];		// What the marks replaced
};
static ZSortImage	gZSortImages[ 3 ];

void DLParser_ZSort_SetCImg( MicroCodeCommand command )
{
	DLParser_SetCImg( command );
	const u32 lines = g_CI.Width * 3 / 4;		// The height of the screen changes in some transitions
	if( g_CI.Size != G_IM_SIZ_16b || g_CI.Width < 256 || !ZSort_RamValid( g_CI.Address, g_CI.Width * 2 * lines ) )	return;

	ZSortImage * image = nullptr;
	for( ZSortImage & i : gZSortImages )
		if( i.Address == g_CI.Address && i.Width == g_CI.Width )	image = &i;

	const auto mark = [lines]( u32 i ) -> u32 &
	{
		const u32 line = i * lines / ZSortImage::kNumMarks, column = ( i * 37 % ZSortImage::kNumMarks ) * g_CI.Width / ZSortImage::kNumMarks;
		return reinterpret_cast< u32 * >( g_pu8RamBase )[ ( g_CI.Address + ( line * g_CI.Width + column ) * 2 ) >> 2 ];
	};

	if( image != nullptr )
	{
		bool changed = image->ShownLines != uViHeight;		// Our picture has another scale then
		for( u32 i = 0; i < ZSortImage::kNumMarks; ++i )	changed |= mark( i ) != ZSortImage::kMark;
		if( !changed )	return;
		for( u32 i = 0; i < ZSortImage::kNumMarks; ++i )
			if( mark( i ) == ZSortImage::kMark )	mark( i ) = image->Under[ i ];
	}
	else
	{
		static u32 oldest = 0;
		image = &gZSortImages[ oldest++ % 3 ];
		image->Address = g_CI.Address;
		image->Width = g_CI.Width;
	}

	image->ShownLines = uViHeight;
	ZSort_Flush();
	gGraphicsPlugin->DrawCPUBackground( g_CI.Address, g_CI.Width, 2 );
	for( u32 i = 0; i < ZSortImage::kNumMarks; ++i )
	{
		image->Under[ i ] = mark( i );
		mark( i ) = ZSortImage::kMark;
	}
}

//*****************************************************************************
// Points
//*****************************************************************************
static void ZSort_LoadViewport( u32 address )
{
	if( !ZSort_RamValid( address, 16 ) )	return;
	gZSortScale = glm::vec2( s16( ZSort_Read( address ) >> 16 ), s16( ZSort_Read( address ) ) );
	gZSortFogMult = s16( ZSort_Read( address + 4 ) );
	gZSortTrans = glm::vec2( s16( ZSort_Read( address + 8 ) >> 16 ), s16( ZSort_Read( address + 8 ) ) );
	gZSortFogOffs = s16( ZSort_Read( address + 12 ) );
}

void DLParser_ZSort_MoveMem( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 address = RDPSegAddr( command.inst.cmd1 );
	switch( w0 & 0x0E )
	{
	case 0:
		{
			const u32 offset = ( ( w0 >> 6 ) & 0x1FF ) << 3;
			const u32 size = ( ( ( w0 >> 15 ) & 0x1FF ) + 1 ) << 3;
			if( ( address & 3 ) != 0 || !ZSort_DmemValid( offset, size ) || !ZSort_RamValid( address, size ) )	return;
			if( w0 & 1 )	memcpy( g_pu8RamBase + address, gZSortDmem + offset / 4, size );
			else			memcpy( gZSortDmem + offset / 4, g_pu8RamBase + address, size );
		}
		break;
	case GZM_MMTX:		if( ZSort_RamValid( address, 64 ) )	MatrixFromN64FixedPoint( gZSortModel, address );		break;
	case GZM_PMTX:		if( ZSort_RamValid( address, 64 ) )	MatrixFromN64FixedPoint( gZSortProjection, address );	break;
	case GZM_MPMTX:		if( ZSort_RamValid( address, 64 ) )	MatrixFromN64FixedPoint( gZSortCombined, address );	break;
	case GZM_VIEWPORT:	ZSort_LoadViewport( address );	break;
	}
}

static glm::mat4 * ZSort_Matrix( u32 id )
{
	return id == GZM_MMTX ? &gZSortModel : id == GZM_PMTX ? &gZSortProjection : id == GZM_MPMTX ? &gZSortCombined : nullptr;
}

void DLParser_ZSort_MtxCat( MicroCodeCommand command )
{
	const glm::mat4 * s = ZSort_Matrix( command.inst.cmd0 & 0xF );
	const glm::mat4 * t = ZSort_Matrix( ( command.inst.cmd1 >> 16 ) & 0xF );
	glm::mat4 * d = ZSort_Matrix( command.inst.cmd1 & 0xF );
	if( s && t && d )
	{
		const glm::mat4 result = *s * *t;		// t applies first
		*d = result;
	}
}

void DLParser_ZSort_MultMPMtx( MicroCodeCommand command )
{
	const u32 w1 = command.inst.cmd1;
	const u32 num = 1 + ( w1 >> 24 );
	const u32 src = ( ( w1 >> 12 ) & 0xFFF ) - kZSortBias;
	const u32 dst = ( w1 & 0xFFF ) - kZSortBias;
	if( !ZSort_DmemValid( src, num * 6 ) || !ZSort_DmemValid( dst, num * 16 ) || ( ( src & 1 ) | ( dst & 3 ) ) != 0 )	return;

	const glm::mat4 & m = gZSortCombined;
	for( u32 i = 0; i < num; ++i )
	{
		const f32 px = ZSort_Dmem16( src + i * 6 ), py = ZSort_Dmem16( src + i * 6 + 2 ), pz = ZSort_Dmem16( src + i * 6 + 4 );
		const glm::vec4 p = m[0] * px + m[1] * py + m[2] * pz + m[3];
		const f32 inv_w = p.w != 0.0f ? 1.0f / p.w : 0.0f;

		u32 fog = 0;
		if( p.w > 0.0f )
			fog = u32( std::max( 0.0f, std::min( 255.0f, p.z * inv_w * gZSortFogMult + gZSortFogOffs ) ) );

		u32 clip = 0;
		if( p.x < -p.w )	clip |= 0x10;
		if( p.x >  p.w )	clip |= 0x01;
		if( p.y < -p.w )	clip |= 0x20;
		if( p.y >  p.w )	clip |= 0x02;
		if( p.w < 0.1f )	clip |= 0x04;

		u32 * const out = gZSortDmem + ( dst + i * 16 ) / 4;
		out[0] = ( u32( u16( ZSort_S16( gZSortTrans.x + p.x * inv_w * gZSortScale.x ) ) ) << 16 ) | u16( ZSort_S16( gZSortTrans.y + p.y * inv_w * gZSortScale.y ) );
		out[1] = u32( ZSort_InvW( s32( p.w * 31.0f ) ) );
		out[2] = ( u32( u16( ZSort_S16( p.x ) ) ) << 16 ) | u16( ZSort_S16( p.y ) );
		out[3] = ( clip << 24 ) | ( fog << 16 ) | u16( ZSort_S16( p.w ) );
	}
}

//*****************************************************************************
// Light
//*****************************************************************************
static glm::vec3 ZSort_DmemColour( u32 offset )
{
	return glm::vec3( ZSort_Dmem8( offset ), ZSort_Dmem8( offset + 1 ), ZSort_Dmem8( offset + 2 ) ) * ( 1.0f / 255.0f );
}

static glm::vec3 ZSort_DmemDirection( u32 offset )
{
	const glm::vec3 v( s8( ZSort_Dmem8( offset ) ), s8( ZSort_Dmem8( offset + 1 ) ), s8( ZSort_Dmem8( offset + 2 ) ) );
	const f32 length = sqrtf( v.x * v.x + v.y * v.y + v.z * v.z );
	return length > 0.0f ? v * ( 1.0f / length ) : v;
}

void DLParser_ZSort_XfmLight( MicroCodeCommand command )
{
	const u32 num = 1 + ( ( command.inst.cmd1 >> 12 ) & 0xFF );
	u32 offset = ( command.inst.cmd1 & 0xFFF ) - kZSortBias;
	if( num > 12 || !ZSort_DmemValid( offset, 8 + ( num + 2 ) * 24 ) )	return;

	gZSortNumLights = num;
	gZSortAmbient = ZSort_DmemColour( offset );
	offset += 8;
	for( u32 i = 0; i < num; ++i, offset += 24 )
	{
		gZSortLights[i].Colour = ZSort_DmemColour( offset );
		gZSortLights[i].Direction = ZSort_DmemDirection( offset + 8 );
	}
	for( u32 i = 0; i < 2; ++i, offset += 24 )	gZSortLookAt[i] = ZSort_DmemDirection( offset + 8 );
	gZSortHasLookAt = gZSortLookAt[1].x != 0.0f || gZSortLookAt[1].y != 0.0f || gZSortLookAt[1].z != 0.0f;
}

void DLParser_ZSort_Lighting( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0, w1 = command.inst.cmd1;
	const u32 num = 1 + ( w1 >> 24 );
	const bool material = ( ( w0 >> 12 ) & 0xFFF ) != 0xFF0;
	const u32 colours = ( ( w0 >> 12 ) & 0xFFF ) - kZSortBias;
	const u32 normals = ( w0 & 0xFFF ) - kZSortBias;
	const u32 out_colours = ( ( w1 >> 12 ) & 0xFFF ) - kZSortBias;
	const u32 out_st = ( w1 & 0xFFF ) - kZSortBias;
	if( !ZSort_DmemValid( normals, num * 3 ) || ( material && !ZSort_DmemValid( colours, num * 4 ) ) ||
		!ZSort_DmemValid( out_colours, num * 4 ) || !ZSort_DmemValid( out_st, num * 4 ) || ( out_st & 1 ) != 0 )	return;

	for( u32 i = 0; i < num; ++i )
	{
		const glm::vec3 n = ZSort_Rotate( gZSortModel, ZSort_DmemDirection( normals + i * 3 ) );
		glm::vec3 colour = gZSortAmbient;
		for( u32 l = 0; l < gZSortNumLights; ++l )
		{
			const f32 amount = glm::dot( n, gZSortLights[l].Direction );
			if( amount > 0.0f )	colour += gZSortLights[l].Colour * amount;
		}
		u32 alpha = 255;
		glm::vec3 base( 1.0f );
		if( material )
		{
			base = ZSort_DmemColour( colours + i * 4 );
			alpha = ZSort_Dmem8( colours + i * 4 + 3 );
		}
		for( u32 c = 0; c < 3; ++c )
			ZSort_Dmem8( out_colours + i * 4 + c ) = u8( std::min( 1.0f, colour[c] ) * base[c] * 255.0f );
		ZSort_Dmem8( out_colours + i * 4 + 3 ) = u8( alpha );

		// Texture position of a reflection
		const glm::vec3 r = ZSort_Rotate( gZSortProjection, n );
		const f32 s = gZSortHasLookAt ? glm::dot( gZSortLookAt[0], r ) : r.x;
		const f32 t = gZSortHasLookAt ? glm::dot( gZSortLookAt[1], r ) : r.y;
		ZSort_Dmem16( out_st + i * 4 ) = ZSort_S16( ( s + 1.0f ) * 16384.0f );
		ZSort_Dmem16( out_st + i * 4 + 2 ) = ZSort_S16( ( t + 1.0f ) * 16384.0f );
	}
}

void DLParser_ZSort_Ignored( MicroCodeCommand command )
{
}

#endif // HLEGRAPHICS_UCODES_UCODE_ZSORT_H_
