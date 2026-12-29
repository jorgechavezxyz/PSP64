// Copyright (C) 2026 jorgechavezxyz (PSP64)
// Splits the time spent on display lists into phases, for bench.log (see GraphicsPluginPSP.cpp).
// Only compiled in with -DDAEDALUS_GFX_PROFILE=ON, and only active while a benchmark runs.
//
// Each microsecond belongs to exactly one phase: entering a scope stops the clock of the phase
// around it. Scopes go around batches (a run of triangle commands, a draw), never around single
// triangles. Only half of the display lists are timed, picked at random; the others are measured
// as a whole, which shows what the timers themselves cost.
#pragma once

#include "Base/Types.h"

enum EGfxPhase
{
	GFX_PARSE = 0,		// Reading commands and every handler without a phase of its own
	GFX_MATRIX,			// Matrix loads and multiplies
	GFX_VERTEX,			// Transform and lighting
	GFX_TRI,			// Runs of triangle commands: decoding, culling, collecting indices
	GFX_CLIP,			// Batches with a triangle that crosses the screen edge: clipping + conversion
	GFX_CONVERT,		// Other batches: conversion to PSP vertices
	GFX_TEXLOOKUP,		// Tile state, texture cache lookup, purging old textures
	GFX_TEXHASH,		// Hashing texture contents to see if they changed
	GFX_TEXCONVERT,		// Converting N64 textures
	GFX_STATE,			// Render state, blend mode lookup, draw calls, scene begin/end
	GFX_RECOLOUR,		// Per-vertex colour changes and copies made for blending and fog
	NUM_GFX_PHASES
};

enum EGfxCount
{
	GFXN_COMMANDS = 0,	// Commands read by the main loop (runs of triangle commands count as one)
	GFXN_TRI_RUNS,		// Runs of triangle commands
	GFXN_TRIS_IN,		// Triangles in those runs
	GFXN_TRIS_KEPT,		// Triangles left after culling
	GFXN_CLIP_BATCHES,
	GFXN_TRIS_CLIPPED,	// Triangles that went through the clipper
	GFXN_MATRICES,		// Matrix commands
	GFXN_VTX_LOADS,
	GFXN_VERTICES,
	GFXN_DRAWS,			// Batches drawn (3D, rectangles and 2D textures)
	GFXN_FOG_DRAWS,
	GFXN_TEX_LOOKUPS,	// Texture cache lookups (tile changed since the last draw)
	GFXN_TEX_HASHES,
	GFXN_TEX_CONVERTS,
	NUM_GFX_COUNTS
};

#ifdef DAEDALUS_GFX_PROFILE

#include <pspkernel.h>

extern bool gGfxProfileOn;		// A benchmark is running
extern bool gGfxTiming;			// The current display list is being timed
extern u32 gGfxPhase;
extern u32 gGfxCounts[NUM_GFX_COUNTS];

void GfxProfile_Switch( u32 phase );
void GfxProfile_BeginList();
void GfxProfile_EndList();

struct CGfxScope
{
	u32 mPrevious;
	explicit CGfxScope( u32 phase )
	{
		if( !gGfxTiming ) return;
		mPrevious = gGfxPhase;
		if( phase != mPrevious ) GfxProfile_Switch( phase );
	}
	~CGfxScope()
	{
		if( gGfxTiming && gGfxPhase != mPrevious ) GfxProfile_Switch( mPrevious );
	}
	CGfxScope( const CGfxScope & ) = delete;
	CGfxScope & operator=( const CGfxScope & ) = delete;
};

struct CGfxListScope
{
	CGfxListScope()		{ GfxProfile_BeginList(); }
	~CGfxListScope()	{ GfxProfile_EndList(); }
};

#define GFX_SCOPE( phase )		CGfxScope _gfx_scope( phase )
#define GFX_COUNT( what, n )	( gGfxCounts[ what ] += ( n ) )
#define GFX_LIST_SCOPE()		CGfxListScope _gfx_list_scope

#else

#define GFX_SCOPE( phase )		do {} while(0)
#define GFX_COUNT( what, n )	do {} while(0)
#define GFX_LIST_SCOPE()		do {} while(0)

#endif
