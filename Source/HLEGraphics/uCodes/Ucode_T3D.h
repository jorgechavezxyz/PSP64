/*
Copyright (C) 2026 jorgechavezxyz (PSP64)

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/

#ifndef HLEGRAPHICS_UCODES_UCODE_T3D_H_
#define HLEGRAPHICS_UCODES_UCODE_T3D_H_

// Turbo3D (gspTurbo3D), used by Dark Rift. There is no display list of commands: the task's data is an array of
// objects of four pointers { global state, state, vertices, triangles }, and the first one without a state ends it.
//
// Global state: +0x04 flag, +0x08 othermode, +0x10 16 segments, +0x50 viewport, +0x60 RDP commands
// State:        +0x00 render state (geometry mode as in F3D), +0x04 texture state, +0x08 vertex count, +0x09 first
//               vertex, +0x0A triangle count, +0x0B flag, +0x0C RDP commands, +0x10 othermode, +0x18 matrix
// Triangle:     v0, v1, v2, flag
enum
{
	T3D_NO_MATRIX		= 0x01,		// Keep the matrix of the object before
	T3D_NO_TRANSFORM	= 0x02,		// The vertices are in screen coordinates already
	T3D_TRANSFORM_ONLY	= 0x04,		// Write the transformed vertices back, draw nothing
};

static inline u32 T3D_Read( u32 address )	{ return *reinterpret_cast< const u32 * >( g_pu8RamBase + address ); }

static void T3D_SetOtherMode( u32 h, u32 l )
{
	gRDPOtherMode.H = h & 0x00FFFFFF;
	gRDPOtherMode.L = l;
	gRenderer->SetTextureTile( 0 );
}

// RDP commands as the RDP itself takes them: rectangles with a texture are two commands long
static void T3D_RunRDPCommands( u32 list )
{
	if( list == 0 )	return;

	gDlistStackPointer = 0;
	gDlistStack.address[0] = RDPSegAddr( list );

	MicroCodeCommand command;
	for( u32 i = 0; i < 4096 && DLParser_FetchNextCommand( &command ); ++i )
	{
		if( command.inst.cmd0 == 0 )	break;
		if( command.inst.cmd < G_RDP_TEXRECT )	continue;

		if( command.inst.cmd == G_RDP_TEXRECT || command.inst.cmd == G_RDP_TEXRECTFLIP )
		{
			MicroCodeCommand second;
			if( !DLParser_FetchNextCommand( &second ) )	break;

			RDP_TexRect tex_rect;
			tex_rect.cmd0 = command.inst.cmd0;
			tex_rect.cmd1 = command.inst.cmd1;
			tex_rect.cmd2 = second.inst.cmd0;
			tex_rect.cmd3 = second.inst.cmd1;
			RDP_DrawRawTexRect( tex_rect, command.inst.cmd == G_RDP_TEXRECTFLIP );
			continue;
		}
		gUcodeFunc[ command.inst.cmd ]( command );
	}
}

static void T3D_LoadGlobalState( u32 address )
{
	if( !IsAddressValid( address, 0x64, "T3D_LoadGlobalState" ) )	return;

	T3D_SetOtherMode( T3D_Read( address + 0x08 ), T3D_Read( address + 0x0C ) );
	for( u32 i = 0; i < 16; ++i )	gSegments[ i ] = T3D_Read( address + 0x10 + i * 4 ) & 0x00FFFFFF;
	RDP_MoveMemViewport( address + 0x50 );
	T3D_RunRDPCommands( T3D_Read( address + 0x60 ) );
}

static void T3D_DrawObject( u32 state, u32 vertices, u32 triangles )
{
	if( !IsAddressValid( state, 0x58, "T3D_DrawObject" ) )	return;

	const u32 render_state = T3D_Read( state );
	const u32 texture_state = T3D_Read( state + 0x04 );
	const u32 counts = T3D_Read( state + 0x08 );
	const u32 num_vertices = counts >> 24;
	const u32 first_vertex = ( counts >> 16 ) & 0xFF;
	const u32 num_triangles = ( counts >> 8 ) & 0xFF;
	const u32 flag = counts & 0xFF;

	T3D_SetOtherMode( T3D_Read( state + 0x10 ), T3D_Read( state + 0x14 ) );
	T3D_RunRDPCommands( T3D_Read( state + 0x0C ) );

	gGeometryMode._u32 = render_state;
	TnLMode mode;
	mode._u32 = 0;
	mode.Shade = gGeometryMode.GBI1_Shade;
	mode.Zbuffer = gGeometryMode.GBI1_Zbuffer;
	mode.TriCull = gGeometryMode.GBI1_CullFront | gGeometryMode.GBI1_CullBack;
	mode.CullBack = gGeometryMode.GBI1_CullBack;
	gRenderer->SetTnLMode( mode._u32 );
	gRenderer->SetTextureEnable( gGeometryMode.GBI1_Texture );
	gRenderer->SetTextureTile( texture_state & 7 );
	gRenderer->SetTextureScale( 1.0f / 32.0f, 1.0f / 32.0f );

	static glm::mat4 matrix( 1.0f );
	if( !( flag & T3D_NO_MATRIX ) )	MatrixFromN64FixedPoint( matrix, state + 0x18 );
	if( flag & T3D_TRANSFORM_ONLY )	return;		// Not seen in a game yet

	if( flag & T3D_NO_TRANSFORM )	gRenderer->SetScreenProject();
	else							gRenderer->SetF5WorldProject( matrix );

	if( vertices != 0 && num_vertices != 0 )
	{
		const u32 address = RDPSegAddr( vertices );
		if( IsVertexInfoValid( address, 16, first_vertex, num_vertices ) )
			gRenderer->SetNewVertexInfo( address, first_vertex, num_vertices );
	}

	if( triangles == 0 || num_triangles == 0 )	return;
	const u32 address = RDPSegAddr( triangles );
	if( !IsAddressValid( address, num_triangles * 4, "T3D_DrawObject" ) )	return;

	bool added = false;
	for( u32 i = 0; i < num_triangles; ++i )
	{
		const u32 triangle = T3D_Read( address + i * 4 );
		const u32 v0 = triangle >> 24, v1 = ( triangle >> 16 ) & 0xFF, v2 = ( triangle >> 8 ) & 0xFF;
		if( v0 < 64 && v1 < 64 && v2 < 64 )	added |= gRenderer->AddTri( v0, v1, v2 );
	}
	if( added )	gRenderer->FlushTris();
}

static u32 DLParser_Turbo3D_Process( u32 address )
{
	u32 count = 0;
	for( address &= 0x00FFFFFF; count < 4096 && IsAddressValid( address, 16, "Turbo3D" ); address += 16, ++count )
	{
		const u32 global_state = T3D_Read( address );
		const u32 state = T3D_Read( address + 4 );

		if( global_state != 0 )	T3D_LoadGlobalState( RDPSegAddr( global_state ) );
		if( state == 0 )	break;
		T3D_DrawObject( RDPSegAddr( state ), T3D_Read( address + 8 ), T3D_Read( address + 12 ) );
	}
	gDlistStackPointer = -1;
	return count;
}

#endif // HLEGRAPHICS_UCODES_UCODE_T3D_H_
