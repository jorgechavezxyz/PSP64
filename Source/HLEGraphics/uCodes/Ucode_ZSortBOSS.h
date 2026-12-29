/*
Copyright (C) 2026 jorgechavezxyz (PSP64)

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/

#ifndef HLEGRAPHICS_UCODES_UCODE_ZSORTBOSS_H_
#define HLEGRAPHICS_UCODES_UCODE_ZSORTBOSS_H_

// Boss Game Studios' variant of ZSort, used by World Driver Championship.
// Follows GLideN64's ZSortBOSS.cpp (GPL v2 or later). It shares the drawing with Ucode_ZSort.h.
//
// One task has two lists. The main one transforms points and mixes the game's sound, and stops now and then until the CPU
// has used the results (signal 3). Then the second one, with the polygons, waits until the CPU has sorted them (signal 0).

static u32	gBossSubList = 0;			// 0 once it runs
static u32	gBossRDPLists[3];
static u32	gBossModeMask[2] = { 0xFFFFFFFF, 0xFFFFFFFF };
static f32	gBossInvWFactor = 10.0f;
static s16	gBossCodebook[8][8];

static void DLParser_ZSortBOSS_BeginTask( u32 sub_list )
{
	gBossSubList = RDPSegAddr( sub_list );
	gZSortTile = 0;
	memset( gBossRDPLists, 0, sizeof( gBossRDPLists ) );
	Memory_SP_SetRegisterBits( SP_STATUS_REG, ~u32( SP_STATUS_SIG1 | SP_STATUS_SIG2 ), SP_STATUS_SIG4 );
}

//*****************************************************************************
// Lists and signals
//*****************************************************************************
void DLParser_ZSortBOSS_EndMainDL( MicroCodeCommand command )
{
	if( ( Memory_SP_GetRegister( SP_STATUS_REG ) & SP_STATUS_SIG0 ) == 0 )
	{
		DLParser_SuspendForSignal( SP_STATUS_SIG0, SP_STATUS_SIG0 );
		RSP_HLE_InterruptSoon();
		return;
	}
	Memory_SP_ClrRegisterBits( SP_STATUS_REG, SP_STATUS_SIG0 );
	gDlistStack.address[ gDlistStackPointer ] = gBossSubList;
	if( gBossSubList == 0 )	DLParser_PopDL();
}

void DLParser_ZSortBOSS_EndSubDL( MicroCodeCommand command )
{
	DLParser_PopDL();
}

void DLParser_ZSortBOSS_WaitSignal( MicroCodeCommand command )
{
	static bool waiting = false;
	if( !gDLSignalResumed )	waiting = false;
	gDLSignalResumed = false;
	if( !waiting )
	{
		Memory_SP_SetRegisterBits( SP_STATUS_REG, ~u32( SP_STATUS_SIG1 | SP_STATUS_SIG2 ), SP_STATUS_SIG3 );
		waiting = true;
		DLParser_SuspendForSignal( SP_STATUS_SIG3, 0 );
		RSP_HLE_InterruptSoon();
		return;
	}
	waiting = false;
}

//*****************************************************************************
// Memory and matrices
//*****************************************************************************
static glm::mat4 * ZSortBOSS_Matrix( u32 offset )
{
	return offset == 0x830 ? &gZSortModel : offset == 0x870 ? &gZSortProjection : offset == 0x8B0 ? &gZSortCombined : nullptr;
}

static void ZSortBOSS_StoreMatrix( const glm::mat4 & mat, u32 address )
{
	for( u32 i = 0; i < 16; ++i )
	{
		const s32 value = s32( mat[ i / 4 ][ i % 4 ] * 65536.0f );
		*reinterpret_cast< s16 * >( g_pu8RamBase + ( ( address + i * 2 ) ^ 2 ) ) = s16( value >> 16 );
		*reinterpret_cast< u16 * >( g_pu8RamBase + ( ( address + 32 + i * 2 ) ^ 2 ) ) = u16( value );
	}
}

void DLParser_ZSortBOSS_MoveWord( MicroCodeCommand command )
{
	const u32 offset = command.inst.cmd0 & 0xFFC;
	const u32 next = gDlistStack.address[ gDlistStackPointer ];
	if( offset == 0x10 && ZSort_RamValid( next, 8 ) && ( ZSort_Read( next ) >> 24 ) == 0x04 )
		gBossInvWFactor = std::max( 1.0f, f32( command.inst.cmd1 ) );
	gZSortDmem[ offset / 4 ] = command.inst.cmd1;
}

void DLParser_ZSortBOSS_MoveMem( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const bool store = ( w0 & 0x00800000 ) != 0;
	const u32 offset = w0 & 0xFFC;
	const u32 address = RDPSegAddr( command.inst.cmd1 ) & ~3u;

	if( glm::mat4 * mat = ZSortBOSS_Matrix( offset ) )
	{
		if( !ZSort_RamValid( address, 64 ) )	return;
		if( store )	ZSortBOSS_StoreMatrix( *mat, address );
		else		MatrixFromN64FixedPoint( *mat, address );
		return;
	}
	if( offset == 0 )
	{
		ZSort_LoadViewport( address );
		return;
	}
	const u32 size = ( 1 + ( ( w0 >> 12 ) & 0x7FF ) + 3 ) & ~3u;
	if( !ZSort_DmemValid( offset, size ) || !ZSort_RamValid( address, size ) )	return;
	if( store )	memcpy( g_pu8RamBase + address, gZSortDmem + offset / 4, size );
	else		memcpy( gZSortDmem + offset / 4, g_pu8RamBase + address, size );
}

void DLParser_ZSortBOSS_ClearBuffer( MicroCodeCommand command )
{
	memset( gZSortDmem + 0xC20 / 4, 0, 512 );
}

void DLParser_ZSortBOSS_MtxCat( MicroCodeCommand command )
{
	const glm::mat4 * s = ZSortBOSS_Matrix( ( command.inst.cmd1 >> 16 ) & 0xFFF );
	const glm::mat4 * t = ZSortBOSS_Matrix( command.inst.cmd0 & 0xFFF );
	glm::mat4 * d = ZSortBOSS_Matrix( command.inst.cmd1 & 0xFFF );
	if( s && t && d )
	{
		const glm::mat4 result = *s * *t;		// t applies first
		*d = result;
	}
}

void DLParser_ZSortBOSS_TransposeMtx( MicroCodeCommand command )
{
	glm::mat4 * mat = ZSortBOSS_Matrix( command.inst.cmd1 & 0xFFF );
	if( mat == nullptr )	return;
	for( u32 i = 0; i < 3; ++i )
		for( u32 j = i + 1; j < 3; ++j )
			std::swap( ( *mat )[i][j], ( *mat )[j][i] );
}

//*****************************************************************************
// Points
//*****************************************************************************
void DLParser_ZSortBOSS_MultMPMtx( MicroCodeCommand command )
{
	const u32 w1 = command.inst.cmd1;
	const u32 num = 1 + ( w1 >> 24 );
	const u32 src = ( w1 >> 12 ) & 0xFFF, dst = w1 & 0xFFF;
	if( !ZSort_DmemValid( src, num * 6 ) || !ZSort_DmemValid( dst, num * 16 ) || ( ( src & 1 ) | ( dst & 3 ) ) != 0 )	return;

	const glm::mat4 & m = gZSortCombined;
	const f32 limit = gBossInvWFactor;
	for( u32 i = 0; i < num; ++i )
	{
		const f32 px = ZSort_Dmem16( src + i * 6 ), py = ZSort_Dmem16( src + i * 6 + 2 ), pz = ZSort_Dmem16( src + i * 6 + 4 );
		const glm::vec4 p = m[0] * px + m[1] * py + m[2] * pz + m[3];
		const f32 inv_w = p.w > 0.0f ? 1.0f / p.w : limit;
		const f32 x = std::max( -limit, std::min( limit, p.x * inv_w ) );
		const f32 y = std::max( -limit, std::min( limit, p.y * inv_w ) );

		const s32 fog = std::max< s32 >( -128, std::min< s32 >( 127, s32( p.w * gZSortFogMult * ( 1.0f / 65536.0f ) + gZSortFogOffs ) ) );

		u32 clip = 0;
		if( p.x >=  p.w )	clip |= 0x10;
		if( p.y >=  p.w )	clip |= 0x20;
		if( p.z >=  p.w )	clip |= 0x40;
		if( p.x <= -p.w )	clip |= 0x01;
		if( p.y <= -p.w )	clip |= 0x02;
		if( p.z <= -p.w )	clip |= 0x04;

		u32 * const out = gZSortDmem + ( dst + i * 16 ) / 4;
		out[0] = ( u32( u16( ZSort_S16( gZSortTrans.x + x * gZSortScale.x ) ) ) << 16 ) | u16( ZSort_S16( gZSortTrans.y + y * gZSortScale.y ) );
		out[1] = u32( ZSort_InvW( s32( p.w * limit ) ) );
		out[2] = ( u32( u16( ZSort_S16( p.x ) ) ) << 16 ) | u16( ZSort_S16( p.y ) );
		out[3] = ( clip << 24 ) | ( u32( ZSort_Dmem8( 0x730 + fog + 128 ) ) << 16 ) | u16( ZSort_S16( p.w ) );
	}
}

void DLParser_ZSortBOSS_TransformLights( MicroCodeCommand command )
{
	const u32 offset = command.inst.cmd1 & 0xFFF;
	if( !ZSort_DmemValid( offset, 48 ) )	return;
	for( u32 i = 0; i < 2; ++i )
		gZSortLookAt[i] = ZSort_Rotate( gZSortModel, ZSort_DmemDirection( offset + 16 + i * 24 ) );
}

// Only the texture position of reflections
void DLParser_ZSortBOSS_Lighting( MicroCodeCommand command )
{
	const u32 num = 1 + ( command.inst.cmd1 >> 24 );
	const u32 normals = command.inst.cmd0 & 0xFFF;
	const u32 out_st = command.inst.cmd1 & 0xFFE;
	if( !ZSort_DmemValid( normals, num * 3 ) || !ZSort_DmemValid( out_st, num * 4 ) )	return;
	for( u32 i = 0; i < num; ++i )
	{
		const u32 n = normals + i * 3;
		const glm::vec3 normal = glm::vec3( s8( ZSort_Dmem8( n ) ), s8( ZSort_Dmem8( n + 1 ) ), s8( ZSort_Dmem8( n + 2 ) ) ) * ( 1.0f / 256.0f );
		ZSort_Dmem16( out_st + i * 4 ) = ZSort_S16( ( glm::dot( gZSortLookAt[0], normal ) + 0.5f ) * 1024.0f );
		ZSort_Dmem16( out_st + i * 4 + 2 ) = ZSort_S16( ( glm::dot( gZSortLookAt[1], normal ) + 0.5f ) * 1024.0f );
	}
}

//*****************************************************************************
// Polygons
//*****************************************************************************
void DLParser_ZSortBOSS_Obj( MicroCodeCommand command )
{
	ZSort_BeginDrawing();
	const u32 lists[2] = { command.inst.cmd0 & 0x00FFFFFF, command.inst.cmd1 };
	for( const u32 list : lists )
	{
		u32 count = 0;
		for( u32 header = RDPSegAddr( list ); header != 0 && count < 16384; ++count )
			header = ZSort_DrawObject( header, gBossRDPLists );
	}
	ZSort_Flush();
}

void DLParser_ZSortBOSS_TriangleCommand( MicroCodeCommand command )
{
	gZSortTile = command.inst.cmd1 & 7;
	gRenderer->SetTextureTile( gZSortTile );
}

void DLParser_ZSortBOSS_UpdateMask( MicroCodeCommand command )
{
	gBossModeMask[0] = command.inst.cmd0 | 0xFF000000;
	gBossModeMask[1] = command.inst.cmd1;
}

void DLParser_ZSortBOSS_SetOtherMode( MicroCodeCommand command )
{
	gRDPOtherMode.H = ( command.inst.cmd0 & gBossModeMask[0] ) | ( gRDPOtherMode.H & ~gBossModeMask[0] );
	gRDPOtherMode.L = ( command.inst.cmd1 & gBossModeMask[1] ) | ( gRDPOtherMode.L & ~gBossModeMask[1] );
}

static u32 ZSortBOSS_ModeBits( u32 w0 )
{
	return u32( s32( 0x80000000 ) >> ( w0 & 0x1F ) ) >> ( ( w0 >> 8 ) & 0x1F );
}

void DLParser_ZSortBOSS_SetOtherModeL( MicroCodeCommand command )
{
	gRDPOtherMode.L = ( gRDPOtherMode.L & ~ZSortBOSS_ModeBits( command.inst.cmd0 ) ) | command.inst.cmd1;
}

void DLParser_ZSortBOSS_SetOtherModeH( MicroCodeCommand command )
{
	gRDPOtherMode.H = ( gRDPOtherMode.H & ~ZSortBOSS_ModeBits( command.inst.cmd0 ) ) | command.inst.cmd1;
}

//*****************************************************************************
// Sound: ADPCM samples, resampled and mixed
//*****************************************************************************
static inline s16 ZSortBOSS_Clamp( s32 v )	{ return s16( std::max< s32 >( -32768, std::min< s32 >( 32767, v ) ) ); }

void DLParser_ZSortBOSS_Audio1( MicroCodeCommand command )
{
	const u32 address = RDPSegAddr( command.inst.cmd1 ) & ~3u;
	gZSortDmem[0] = gZSortDmem[ ( command.inst.cmd0 & 0xFFF ) >> 2 ];
	if( ZSort_RamValid( address, 8 ) )	memcpy( g_pu8RamBase + address, gZSortDmem, 8 );
}

void DLParser_ZSortBOSS_Audio2( MicroCodeCommand command )
{
	const u32 num = ( ( command.inst.cmd1 >> 24 ) + 3 ) & ~3u;
	const u32 step = command.inst.cmd0 & 0x00FFFFFF;			// 8.16
	u32 position = command.inst.cmd1 & 0x00FFFFFF;
	const u32 dst = gZSortDmem[ 0x10 / 4 ] & ~1u;
	if( !ZSort_DmemValid( dst, num * 4 ) )	return;
	const s32 volume[2] = { ZSort_Dmem16( 0x904 ), ZSort_Dmem16( 0x906 ) };

	for( u32 i = 0; i < num; ++i, position += step )
	{
		const u32 src = 0x30 + ( position >> 16 ) * 2;
		if( src > 0xFFC )	return;
		const s32 a = ZSort_Dmem16( src ), b = ZSort_Dmem16( src + 2 );
		const s32 sample = a + ( ( ( b - a ) * s32( ( position & 0xFFFF ) >> 1 ) ) >> 15 );
		for( u32 c = 0; c < 2; ++c )
		{
			s16 & out = ZSort_Dmem16( dst + i * 4 + c * 2 );
			out = ZSortBOSS_Clamp( out + ( ( volume[c] * sample ) >> 16 ) );
		}
	}
}

void DLParser_ZSortBOSS_Audio3( MicroCodeCommand command )
{
	const u32 book = RDPSegAddr( command.inst.cmd0 & 0x00FFFFFF ) & ~3u;
	const u32 state = RDPSegAddr( command.inst.cmd1 ) & ~3u;
	if( !ZSort_RamValid( book, 128 ) || !ZSort_RamValid( state, 8 ) )	return;
	for( u32 i = 0; i < 64; ++i )
		gBossCodebook[ i / 8 ][ i % 8 ] = *reinterpret_cast< const s16 * >( g_pu8RamBase + ( ( book + i * 2 ) ^ 2 ) );
	memcpy( gZSortDmem, g_pu8RamBase + state, 8 );
	gZSortDmem[2] = state;
}

void DLParser_ZSortBOSS_Audio4( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	u32 src = RDPSegAddr( command.inst.cmd1 ) + ( ( w0 >> 12 ) & 0xF );
	s32 v1 = ZSort_Dmem16( 0 ), v2 = ZSort_Dmem16( 2 );
	u32 dst = 0x30;
	for( s32 left = w0 & 0xFFF; left > 0; left -= 9 )
	{
		if( !ZSort_RamValid( src, 9 ) || !ZSort_DmemValid( dst, 32 ) )	return;
		const u32 header = g_pu8RamBase[ src++ ^ 3 ];
		const u32 index = ( header & 0xF ) * 2;
		if( index > 6 )	return;
		const s16 * const book1 = gBossCodebook[ index ];
		const s16 * const book2 = gBossCodebook[ index + 1 ];
		const s32 scale = 1 << ( header >> 4 );

		for( u32 half = 0; half < 2; ++half, dst += 16 )
		{
			s32 residue[8];
			for( u32 i = 0; i < 8; i += 2 )
			{
				const s32 pair = s8( g_pu8RamBase[ src++ ^ 3 ] );
				residue[i] = ( pair >> 4 ) * scale;
				residue[i + 1] = ( ( pair & 0xF ) - ( ( pair & 8 ) << 1 ) ) * scale;
			}
			s32 out[8];
			for( u32 i = 0; i < 8; ++i )
			{
				s64 sum = s64( v1 ) * book1[i] + s64( v2 ) * book2[i] + s64( residue[i] ) * 2048;
				for( u32 j = 0; j < i; ++j )	sum += s64( residue[j] ) * book2[ i - 1 - j ];
				out[i] = ZSortBOSS_Clamp( s32( std::max< s64 >( -32768, std::min< s64 >( 32767, sum >> 11 ) ) ) );
				ZSort_Dmem16( dst + i * 2 ) = s16( out[i] );
			}
			v1 = out[6];
			v2 = out[7];
		}
	}
}

#endif // HLEGRAPHICS_UCODES_UCODE_ZSORTBOSS_H_
