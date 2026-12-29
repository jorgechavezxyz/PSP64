/*
Copyright (C) 2026 jorgechavezxyz (PSP64)

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/

#ifndef HLEGRAPHICS_UCODES_UCODE_F5ROGUE_H_
#define HLEGRAPHICS_UCODES_UCODE_F5ROGUE_H_

//*****************************************************************************
// Factor 5 ucode of "Star Wars - Rogue Squadron" (code hash 0xc62a1631), the predecessor of the one in
// Ucode_F5Indi.h, whose vertices, triangles and display list control it shares (same clip space: Y points down).
//
// Ported from GLideN64 src/uCodes/F5Rogue.cpp (microcode decoding by olivieryuyu, first implementation by Lemmy,
// GLideN64 implementation by Gonetz and contributors, GPLv2+).
//*****************************************************************************
static const u32 kF5RMaxModelView = 10;

static glm::mat4	gF5RProjection( 1.0f );
static glm::mat4	gF5RModelView[ kF5RMaxModelView ];
static u32			gF5RModelViewTop = 0;
static u32			gF5RColourBase = 0;
static u32			gF5RViewport = 0;			// Address: TexRectGen wants the raw numbers
static u32			gF5RPerspMatrix = 0;		// Likewise
static u32			gF5RTexScale[2] = { 0, 0x00010001 };	// Fraction and integer part, S in the high half
static u32			gF5RTile = 0;

static void F5R_BeginTask()
{
	gF5FlowOps = 0;
	gF5NextSlot = 0;
	gF5NumTris = 0;
	gF5RModelViewTop = 0;

	u32 & pc = gDlistStack.address[0];
	pc &= 0x00FFFFFF;
	gF5DL[0] = F5_RdramR32( pc ) & 0x00FFFFFF;
	pc += 8;

	F5_UpdateWorldProject();
	F5_ApplyGeometryMode();
	gRenderer->SetFogMultOffs( gF5FogMultRaw, gF5FogOffsRaw );
}

void DLParser_F5Rogue_Mtx( MicroCodeCommand command )
{
	const u32 address = RDPSegAddr( command.mtx1.addr );
	glm::mat4 mat;
	if( !F5_LoadMatrix( mat, address ) )	return;

	if( command.mtx1.projection )
	{
		gF5RPerspMatrix = address & 0x00FFFFFF;
		gF5RProjection = command.mtx1.load ? mat : gF5RProjection * mat;
	}
	else
	{
		const glm::mat4 current = gF5RModelView[ gF5RModelViewTop ];
		if( command.mtx1.push && gF5RModelViewTop + 1 < kF5RMaxModelView )	++gF5RModelViewTop;
		gF5RModelView[ gF5RModelViewTop ] = command.mtx1.load ? mat : current * mat;
	}
	gF5Combined = gF5RProjection * gF5RModelView[ gF5RModelViewTop ];
	F5_UpdateWorldProject();
}

void DLParser_F5Rogue_VertexColour( MicroCodeCommand command )
{
	gF5RColourBase = RDPSegAddr( command.inst.cmd1 );
}

void DLParser_F5Rogue_MoveMem( MicroCodeCommand command )
{
	const u32 * params = F5_Params( 24 );
	switch( ( command.inst.cmd0 >> 16 ) & 0xFF )
	{
	case 0x80:
		gF5RViewport = F5_CurrentPC() + 8;
		F5_Viewport( gF5RViewport );
		break;
	case 0x82:
		gF5RTexScale[0] = params[4];
		gF5RTexScale[1] = params[3];
		break;
	}
	F5_SkipBytes( 16 );
}

void DLParser_F5Rogue_Vtx( MicroCodeCommand command )
{
	const u32 address = RDPSegAddr( command.inst.cmd1 );
	const u32 n = F5_SHIFTR( command.inst.cmd0, 10, 6 );
	if( n == 0 || !F5_RdramValid( address, n * sizeof( F5SWVertex ) ) )	return;
	F5_ProcessVertices( reinterpret_cast< const F5SWVertex * >( g_pu8RamBase + address ), 0, n, nullptr, false );
}

static inline s16 F5R_ScaleST( s16 v, u32 shift )
{
	const u32 low = u32( s32( v ) ) * F5_SHIFTR( gF5RTexScale[0], shift, 16 );
	const u32 high = u32( s32( v ) ) * F5_SHIFTR( gF5RTexScale[1], shift, 16 );
	return s16( ( low >> 16 ) + high );
}

static void F5R_SetVtx( u32 idx, u32 colour, bool use_tex, s16 s, s16 t, f32 st_mul )
{
	if( idx >= kF5MaxVtx )	return;
	F5_SetVtxColour( idx, u8( colour >> 24 ), u8( colour >> 16 ), u8( colour >> 8 ), u8( colour ) );
	if( use_tex )
	{
		glm::vec2 & tex = gF5Vtx[ idx ].v.Texture;
		tex.x = f32( F5R_ScaleST( s, 16 ) ) * gRenderer->GetTextureScaleX() * st_mul;
		tex.y = f32( F5R_ScaleST( t, 0 ) ) * gRenderer->GetTextureScaleY() * st_mul;
	}
}

static void F5R_AddTriangle( u32 v0, u32 v1, u32 v2, u32 flat )
{
	const u32 v[3] = { v0, v1, v2 };
	if( v0 >= kF5MaxVtx || v1 >= kF5MaxVtx || v2 >= kF5MaxVtx )	return;
	if( gGeometryMode.GBI1_Shade && !gGeometryMode.GBI1_ShadingSmooth )
	{
		const glm::vec4 colour = gF5Vtx[ v[ flat ] ].v.Colour;
		for( u32 i : v )	gF5Vtx[ i ].v.Colour = colour;
	}
	F5_AddTriangle( v0, v1, v2, true );
}

void DLParser_F5Rogue_Tri( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 w1 = command.inst.cmd1;
	const bool two = command.inst.cmd == F5INDI_TRI2;
	const u32 * params = F5_Params( 40 );

	const u32 v[4] = { ( ( w1 >> 13 ) & 0x7F8 ) / 40, ( ( w1 >> 5 ) & 0x7F8 ) / 40, ( ( w1 << 3 ) & 0x7F8 ) / 40, ( ( w1 >> 21 ) & 0x7F8 ) / 40 };
	const u32 c = params[2];
	const u32 colours[4] = { F5_SHIFTR( c, 16, 8 ), F5_SHIFTR( c, 8, 8 ), F5_SHIFTR( c, 0, 8 ), F5_SHIFTR( c, 24, 8 ) };

	const bool use_tex = ( w0 & 2 ) != 0;
	const f32 st_mul = gRDPOtherMode.text_persp ? 1.0f : 2.0f;
	for( u32 i = 0; i < ( two ? 4 : 3 ); ++i )
	{
		const u32 st = use_tex ? params[ 4 + i ] : 0;
		F5R_SetVtx( v[i], F5_RdramR32( gF5RColourBase + colours[i] ), use_tex, s16( st >> 16 ), s16( st ), st_mul );
	}

	const u32 flat = ( ( w1 >> 24 ) & 3 ) % 3;
	F5R_AddTriangle( v[0], v[1], v[2], flat );
	if( two )	F5R_AddTriangle( v[0], v[2], v[3], flat );

	// Flush when the next command is not another triangle
	const u32 next = ( use_tex ? params[8] : params[4] ) >> 24;
	if( next != F5INDI_TRI1 && next != F5INDI_TRI2 )	F5_FlushTris();
	F5_SkipBytes( use_tex ? 24 : 8 );
}

//*****************************************************************************
// Landscape: a square of n x n heights and colours. Its edges can be joined to squares with half the detail:
// every second point goes (partly) to the middle of its neighbours.
//*****************************************************************************
struct F5RHeights
{
	s16		Height[25];
	u32		Colour[25];

	void Blend( u32 a, u32 b, u32 dst, u32 weight )		// weight: 0 to 0x10000
	{
		if( weight == 0 )	return;
		Height[ dst ] = s16( ( Height[ dst ] * s32( 0x10000 - weight ) + ( ( ( Height[a] + Height[b] ) * s32( weight >> 1 ) ) ) ) >> 16 );
		const u8 * ca = reinterpret_cast< const u8 * >( &Colour[a] );
		const u8 * cb = reinterpret_cast< const u8 * >( &Colour[b] );
		u8 * cd = reinterpret_cast< u8 * >( &Colour[ dst ] );
		for( u32 i = 0; i < 4; ++i )
			cd[i] = u8( ( cd[i] * ( 0x10000 - weight ) + ( ( ca[i] + cb[i] ) * ( weight >> 1 ) ) ) >> 16 );
	}
};

struct F5RTriangle
{
	u8		V0, V1, V2;
	f32		Depth;
};

static f32 F5R_Depth( u32 v )
{
	const glm::vec4 & n = gF5Vtx[ v ].n;
	return n.w != 0.0f ? n.z / n.w : 0.0f;
}

static void F5R_Landscape( const u32 * params, u32 n )
{
	const u32 step = n == 5 ? 1 : 2;		// 3 x 3 takes every second point of the same data
	const u32 last = n - 1;
	const u32 heights = params[2] & 0x00FFFFFF;
	const u32 colours = params[3] & 0x00FFFFFC;
	if( !F5_RdramValid( heights & ~3u, 32 ) || !F5_RdramValid( colours, 100 ) )	return;

	F5RHeights data;
	for( u32 row = 0; row < n; ++row )
	{
		for( u32 col = 0; col < n; ++col )
		{
			const u32 at = ( row * 5 + col ) * step;
			data.Height[ row * n + col ] = s16( s8( g_pu8RamBase[ ( heights + at ) ^ 3 ] ) * 16 );
			data.Colour[ row * n + col ] = F5_RdramR32( colours + at * 4 );
		}
	}

	F5RTriangle tris[ 40 ];
	u32 num_tris = 0;
	const auto add = [&]( u32 a, u32 b, u32 c )	{ tris[ num_tris++ ] = { u8( a ), u8( b ), u8( c ), 0.0f }; };

	// Edges: first point, distance between points, flag, weight. The triangles close the gap to the coarser square.
	const u32 joined = step;
	const struct { u32 First, Next, Joined, Weight; } edges[4] =
	{
		{ 0,		1,	( params[1] >> 8 ) & 0xFF,	params[6] & 0xFFFF },
		{ n * last,	1,	params[1] & 0xFF,			params[7] >> 16 },
		{ 0,		n,	params[1] >> 24,			params[5] & 0xFFFF },
		{ last,		n,	( params[1] >> 16 ) & 0xFF,	params[6] >> 16 },
	};
	for( u32 e = 0; e < 4; ++e )
	{
		const auto & edge = edges[e];
		for( u32 i = 0; i < last; i += 2 )
		{
			const u32 a = edge.First + i * edge.Next, m = a + edge.Next, b = m + edge.Next;
			if( edge.Joined == joined )
			{
				data.Blend( a, b, m, 0x10000 );
				// The vertices are stored by column
				const auto v = [n]( u32 p )	{ return ( p % n ) * n + p / n; };
				if( e == 0 || e == 3 )	add( v( a ), v( b ), v( m ) );
				else					add( v( a ), v( m ), v( b ) );
			}
			data.Blend( a, b, m, edge.Weight );
		}
	}
	const u32 inner = params[5] >> 16;
	if( n == 5 )
	{
		static const u8 kInner[8][3] = { { 0, 12, 6 }, { 2, 12, 7 }, { 2, 14, 8 }, { 10, 12, 11 }, { 12, 14, 13 }, { 10, 22, 16 }, { 12, 22, 17 }, { 12, 24, 18 } };
		for( const auto & i : kInner )	data.Blend( i[0], i[1], i[2], inner );
	}
	else
	{
		data.Blend( 0, 8, 4, inner );
	}

	F5SWVertex vertices[25];
	const s16 x = s16( params[8] >> 16 ), y = s16( params[8] << 4 ), z = s16( params[9] >> 16 );
	const u16 size = u16( params[9] );
	for( u32 col = 0; col < n; ++col )
	{
		for( u32 row = 0; row < n; ++row )
		{
			F5SWVertex & v = vertices[ col * n + row ];
			v.x = s16( x + col * size );
			v.y = s16( y + data.Height[ row * n + col ] );
			v.z = s16( z + row * size );
			v.flag = 0;
		}
	}
	F5_ProcessVertices( vertices, 0, n * n, nullptr, false );

	const u16 tex = u16( params[7] );
	for( u32 col = 0; col < n; ++col )
		for( u32 row = 0; row < n; ++row )
			F5R_SetVtx( col * n + row, data.Colour[ row * n + col ], true, s16( tex * col ), s16( tex * ( last - row ) ), 2.0f );

	for( u32 col = 0; col < last; ++col )
	{
		for( u32 row = 0; row < last; ++row )
		{
			const u32 v = col * n + row;
			add( v, v + n, v + n + 1 );
			add( v, v + n + 1, v + 1 );
		}
	}

	// From far to near
	for( u32 i = 0; i < num_tris; ++i )
		tris[i].Depth = F5R_Depth( tris[i].V0 ) + F5R_Depth( tris[i].V1 ) + F5R_Depth( tris[i].V2 );
	std::stable_sort( tris, tris + num_tris, []( const F5RTriangle & a, const F5RTriangle & b ) { return a.Depth > b.Depth; } );
	for( u32 i = 0; i < num_tris; ++i )	F5R_AddTriangle( tris[i].V0, tris[i].V1, tris[i].V2, 0 );
	F5_FlushTris();
}

static void F5R_Square( const u32 * params )
{
	const u16 size = u16( params[9] ), tex = u16( params[7] );
	const u16 heights[4] = { u16( params[1] >> 16 ), u16( params[1] ), u16( params[2] >> 16 ), u16( params[2] ) };
	F5SWVertex vertices[4];
	for( u32 i = 0; i < 4; ++i )
	{
		vertices[i].x = s16( ( params[8] >> 16 ) + ( ( i & 1 ) ? size : 0 ) );
		vertices[i].y = s16( ( params[8] << 4 ) + heights[i] );
		vertices[i].z = s16( ( params[9] >> 16 ) + ( ( i & 2 ) ? size : 0 ) );
		vertices[i].flag = 0;
	}
	F5_ProcessVertices( vertices, 0, 4, nullptr, false );
	for( u32 i = 0; i < 4; ++i )
		F5R_SetVtx( i, params[ 3 + i ], true, ( i & 1 ) ? s16( tex ) : 0, ( i & 2 ) ? 0 : s16( tex ), 2.0f );

	const bool first = F5R_Depth( 2 ) > F5R_Depth( 1 );
	if( first )		F5R_AddTriangle( 0, 1, 3, 0 );
	F5R_AddTriangle( 0, 3, 2, 0 );
	if( !first )	F5R_AddTriangle( 0, 1, 3, 0 );
	F5_FlushTris();
}

void DLParser_F5Rogue_TriGen( MicroCodeCommand command )
{
	const u32 * params = F5_Params( 40 );
	const u32 mode = command.inst.cmd0 & 0xFFFF;
	if( mode == 0x0000 )				F5R_Landscape( params, 5 );
	else if( mode == 0x0001 )			F5R_Landscape( params, 3 );
	else if( ( mode >> 8 ) == 0x02 )	F5R_Square( params );
	F5_SkipBytes( 32 );
}

//*****************************************************************************
//
//*****************************************************************************
void DLParser_F5Rogue_DL( MicroCodeCommand command )
{
	command.inst.cmd1 = RDPSegAddr( command.inst.cmd1 );
	DLParser_F5Indi_DL( command );
}

void DLParser_F5Rogue_BranchDL( MicroCodeCommand command )
{
	command.inst.cmd1 = RDPSegAddr( command.inst.cmd1 );
	DLParser_F5Indi_BranchDL( command );
}

void DLParser_F5Rogue_ClearGeometryMode( MicroCodeCommand command )
{
	gGeometryMode._u32 &= ~command.inst.cmd1;
	F5_ApplyGeometryMode();
}

void DLParser_F5Rogue_Texture( MicroCodeCommand command )
{
	gF5RTile = command.texture.tile;
	DLParser_GBI1_Texture( command );
}

void DLParser_F5Rogue_SetOtherModeH( MicroCodeCommand command )
{
	gRDPOtherMode.H = ( gRDPOtherMode.H & F5_Params( 16 )[2] ) | command.inst.cmd1;
	F5_SkipBytes( 8 );
}

void DLParser_F5Rogue_SetOtherModeL( MicroCodeCommand command )
{
	gRDPOtherMode.L = ( gRDPOtherMode.L & F5_Params( 16 )[2] ) | command.inst.cmd1;
	F5_SkipBytes( 8 );
}

void DLParser_F5Rogue_MoveWord( MicroCodeCommand command )
{
	const u32 value = command.inst.cmd1;
	switch( command.inst.cmd0 & 0xFF )
	{
	case 0x06:
		gSegments[ ( command.inst.cmd0 >> 10 ) & 0xF ] = value & 0x00FFFFFF;
		break;
	case 0x08:
	case 0x0A:
		if( ( command.inst.cmd0 & 0xFF ) == 0x08 )	gF5FogMultRaw = f32( s32( value ) ) * ( 255.0f / 65536.0f );
		else										gF5FogOffsRaw = f32( s32( value ) ) * ( 255.0f / 65536.0f );
		gF5FogMult = gF5FogMultRaw / 255.0f;
		gF5FogOffs = gF5FogOffsRaw / 255.0f;
		gRenderer->SetFogMultOffs( gF5FogMultRaw, gF5FogOffsRaw );
		break;
	}
}

void DLParser_F5Rogue_TexRect( MicroCodeCommand command )
{
	// The second half comes either as two commands or as it is
	const u32 * params = F5_Params( 24 );
	const u32 next = params[2] >> 24;
	const bool commands = ( next == 0xB4 || next == 0xB3 || next == 0xB2 ) && ( params[4] >> 24 ) >= 0xB2 && ( params[4] >> 24 ) <= 0xB4;

	RDP_TexRect tex_rect;
	tex_rect.cmd0 = command.inst.cmd0;
	tex_rect.cmd1 = command.inst.cmd1;
	tex_rect.cmd2 = commands ? params[3] : params[2];
	tex_rect.cmd3 = commands ? params[5] : params[3];
	F5_SkipBytes( commands ? 16 : 8 );
	RDP_DrawRawTexRect( tex_rect, command.inst.cmd == G_RDP_TEXRECTFLIP );
}

// A rectangle around a vertex, smaller with the distance: explosions, lights
void DLParser_F5Rogue_TexRectGen( MicroCodeCommand command )
{
	const u32 w0 = command.inst.cmd0;
	const u32 * params = F5_Params( 24 );
	F5_SkipBytes( 16 );

	const u32 idx = ( ( w0 >> 5 ) & 0x7F8 ) / 40;
	if( idx >= kF5MaxVtx )	return;
	const F5Vertex & v = gF5Vtx[ idx ];
	if( v.nclip != 0 )	return;

	const bool flip = ( w0 & 1 ) != 0;
	const u32 w = std::max< u32 >( 1, u32( v.n.w ) );
	const u32 viewport = F5_RdramR32( gF5RViewport );
	const u32 * persp = F5_Rdram< u32 >( gF5RPerspMatrix, 64 );
	const u32 persp_x = ( persp[0] & 0xFFFF0000 ) | ( persp[8] >> 16 );
	const u32 persp_y = ( persp[2] << 16 ) | ( persp[10] & 0xFFFF );
	u32 size_x = params[3] >> 16, size_y = params[3] & 0xFFFF;
	if( flip )	std::swap( size_x, size_y );

	u32 half_x = u32( ( u64( size_x * ( viewport >> 17 ) ) * persp_x / w ) >> 16 );				// 10.2
	u32 half_y = u32( ( u64( size_y * ( ( viewport & 0xFFFF ) >> 1 ) ) * persp_y / w ) >> 16 );
	if( half_x == 0 || half_y == 0 )	return;

	const f32 x = F5_ScreenX( v.n ), y = F5_ScreenY( v.n );
	const f32 ulx = x - half_x * 0.25f, lrx = x + half_x * 0.25f;
	const f32 uly = y - half_y * 0.25f, lry = y + half_y * 0.25f;

	f32 whole;
	const u32 tex_x = ( params[4] & 0xFFFF0000 ) | u32( fabsf( modff( gF5Combined[0][0], &whole ) ) * 65536.0f );
	const u32 tex_y = ( params[4] << 16 ) | u32( fabsf( modff( gF5Combined[0][1], &whole ) ) * 65536.0f );
	if( flip )	std::swap( half_x, half_y );

	u16 dsdx = u16( ( tex_x / half_x ) >> 10 ), dtdy = u16( ( tex_y / half_y ) >> 10 );
	u16 s = 0xFFF0, t = 0xFFF0;
	if( w0 & 2 )	{ dsdx = -dsdx; s += u16( params[4] >> 16 ); }
	if( w0 & 4 )	{ dtdy = -dtdy; t += u16( params[4] ); }
	const f32 step_s = f32( s16( dsdx ) ) / 1024.0f, step_t = f32( s16( dtdy ) ) / 1024.0f;
	if( flip )	std::swap( dsdx, dtdy );
	if( ulx <= 0.0f )	s += u16( ( 0 - ( dsdx << 6 ) * s32( ulx * 4.0f ) ) << 3 );
	if( uly <= 0.0f )	t += u16( ( 0 - ( dtdy << 6 ) * s32( uly * 4.0f ) ) << 3 );

	F5_SetPrimDepth( F5_ScreenZ( v.n ) );
	const u32 colour = params[1];
	gRenderer->SetPrimitiveColour( c32( u8( colour >> 24 ), u8( colour >> 16 ), u8( colour >> 8 ), u8( colour ) ) );
	if( gGeometryMode.GBI1_Fog )
		gRenderer->SetFogColour( c32( u8( colour >> 24 ), u8( colour >> 16 ), u8( colour >> 8 ), u8( v.fog * 255.0f ) ) );
	F5_DrawTexRect( gF5RTile, ulx, uly, lrx, lry, s16( s ), s16( t ), step_s, step_t, flip );
}

#endif // HLEGRAPHICS_UCODES_UCODE_F5ROGUE_H_
