// Copyright (C) 2026 jorgechavezxyz
//
// This program is free software; you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version.
//
// Compares two N64 emulators for the PSP, with sound, without changing them: it starts the program of
// each one as it was released, answers its button reads from a script, and watches it from outside:
// - the emulator's own count of N64 video frames (VIs), read from its memory, against the PSP's clock
// - the pictures it shows (sceDisplaySetFrameBuf) and the sound it sends to the speaker
// Each game starts in a fresh PSP: afterwards this program leaves to the XMB, and the next start plays the next one.

#include <math.h>
#include <pspaudio.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <psploadexec_kernel.h>
#include <pspmodulemgr.h>
#include <psppower.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PSP_MODULE_INFO( "PSP64 Compare", 0, 1, 0 );
PSP_MAIN_THREAD_ATTR( PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU );
PSP_HEAP_SIZE_KB( 96 );			// Everything else belongs to the emulator
PSP_MAIN_THREAD_STACK_SIZE_KB( 32 );

#define MAX_TESTS	24
#define MAX_LINES	400
#define MAX_SECONDS	900
#define STALL_SECONDS 60

typedef struct
{
	char	name[48], app[32], id[8], input[48], audio[8], prefs[24];
	u32		vi_offset;			// The VI counter in the emulator's program (package.sh finds it)
	u32		from, to, limit;	// Measured stretch in VIs, and real seconds before giving up
	int		speedlimit;
} STest;

typedef struct { u32 from, to, buttons; signed char x, y; char has_stick, shot, shot_done; } SLine;

static STest	gTests[MAX_TESTS];
static int		gNumTests;
static SLine	gLines[MAX_LINES];
static int		gNumLines;
static char		gRoot[128], gRunDir[160], gLog[192];
static STest *	gTest;

static volatile u32 *	gVI;						// In the emulator's memory
static volatile u32		gReads, gFlips, gBlocks, gSilent, gGaps;
static void * volatile	gFrame;
static volatile int		gFrameWidth, gFrameFormat;
static volatile int		gExited, gStop;
static short			gSeries[MAX_SECONDS];		// VIs in each measured second
static u8				gRow[ 480 * 3 ];

static void Log( const char * format, ... )
{
	char text[512];
	va_list args;
	va_start( args, format );
	int len = vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	if( len > (int)sizeof( text ) - 1 ) len = sizeof( text ) - 1;
	SceUID f = sceIoOpen( gLog, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777 );
	if( f >= 0 ) { sceIoWrite( f, text, len ); sceIoClose( f ); }
}

static int ReadAll( const char * path, char * buffer, int size )
{
	SceUID f = sceIoOpen( path, PSP_O_RDONLY, 0 );
	if( f < 0 ) return -1;
	int len = sceIoRead( f, buffer, size - 1 );
	sceIoClose( f );
	buffer[ len > 0 ? len : 0 ] = 0;
	return len;
}

static void WriteAll( const char * path, const char * text )
{
	SceUID f = sceIoOpen( path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777 );
	if( f >= 0 ) { sceIoWrite( f, text, strlen( text ) ); sceIoClose( f ); }
}

// ---------------------------------------------------------------------------------------- lists

static char gText[ 24 * 1024 ];

static void LoadList( void )
{
	char path[192];
	snprintf( path, sizeof( path ), "%s/compare.txt", gRoot );
	if( ReadAll( path, gText, sizeof( gText ) ) <= 0 ) return;
	for( char * line = strtok( gText, "\r\n" ); line; line = strtok( NULL, "\r\n" ) )
	{
		if( line[0] == '#' ) continue;
		if( line[0] == '[' )
		{
			if( gNumTests == MAX_TESTS ) return;
			STest * t = &gTests[ gNumTests++ ];
			line[ strcspn( line, "]" ) ] = 0;
			snprintf( t->name, sizeof( t->name ), "%s", line + 1 );
			strcpy( t->audio, "async" );
			t->speedlimit = 1;
			continue;
		}
		char * value = strchr( line, '=' );
		if( !value || !gNumTests ) continue;
		*value++ = 0;
		STest * t = &gTests[ gNumTests - 1 ];
		if( !strcmp( line, "app" ) )			snprintf( t->app, sizeof( t->app ), "%s", value );
		else if( !strcmp( line, "prefs" ) )		snprintf( t->prefs, sizeof( t->prefs ), "%s", value );
		else if( !strcmp( line, "id" ) )		snprintf( t->id, sizeof( t->id ), "%s", value );
		else if( !strcmp( line, "input" ) )		snprintf( t->input, sizeof( t->input ), "%s", value );
		else if( !strcmp( line, "audio" ) )		snprintf( t->audio, sizeof( t->audio ), "%s", value );
		else if( !strcmp( line, "vicounter" ) )	t->vi_offset = strtoul( value, NULL, 16 );
		else if( !strcmp( line, "from" ) )		t->from = strtoul( value, NULL, 10 );
		else if( !strcmp( line, "to" ) )		t->to = strtoul( value, NULL, 10 );
		else if( !strcmp( line, "limit" ) )		t->limit = strtoul( value, NULL, 10 );
		else if( !strcmp( line, "speedlimit" ) ) t->speedlimit = atoi( value );
	}
}

// The scripts of Tools/autotest, turned into the PSP buttons of the default controls (the same in both emulators)
static void LoadScript( const char * name )
{
	static const struct { const char * name; u32 mask; } names[] = {
		{ "A", PSP_CTRL_CROSS }, { "B", PSP_CTRL_SQUARE }, { "Z", PSP_CTRL_TRIANGLE }, { "START", PSP_CTRL_START },
		{ "L", PSP_CTRL_LTRIGGER }, { "R", PSP_CTRL_RTRIGGER },
		{ "UP", PSP_CTRL_CIRCLE | PSP_CTRL_UP }, { "DOWN", PSP_CTRL_CIRCLE | PSP_CTRL_DOWN },
		{ "LEFT", PSP_CTRL_CIRCLE | PSP_CTRL_LEFT }, { "RIGHT", PSP_CTRL_CIRCLE | PSP_CTRL_RIGHT },
		{ "CU", PSP_CTRL_UP }, { "CD", PSP_CTRL_DOWN }, { "CL", PSP_CTRL_LEFT }, { "CR", PSP_CTRL_RIGHT } };
	char path[192];
	snprintf( path, sizeof( path ), "%s/%s", gRoot, name );
	if( ReadAll( path, gText, sizeof( gText ) ) <= 0 ) return;
	char * next = gText;
	while( next && *next && gNumLines < MAX_LINES )
	{
		char * line = next;
		next = strchr( line, '\n' );
		if( next ) *next++ = 0;
		char * tok = strtok( line, " \t\r" );
		if( !tok || tok[0] == '#' ) continue;
		SLine * l = &gLines[ gNumLines ];
		l->from = l->to = strtoul( tok, NULL, 10 );
		tok = strtok( NULL, " \t\r" );
		if( !tok ) continue;
		l->to = strtoul( tok, NULL, 10 );
		while( ( tok = strtok( NULL, " \t\r" ) ) )
		{
			for( unsigned i = 0; i < sizeof( names ) / sizeof( names[0] ); ++i ) if( !strcmp( tok, names[i].name ) ) l->buttons |= names[i].mask;
			if( !strncmp( tok, "X=", 2 ) )		{ l->x = atoi( tok + 2 ); l->has_stick = 1; }
			else if( !strncmp( tok, "Y=", 2 ) )	{ l->y = atoi( tok + 2 ); l->has_stick = 1; }
			else if( !strcmp( tok, "SHOT" ) )	l->shot = 1;
		}
		++gNumLines;
	}
}

// ------------------------------------------------------------------------------------------ ROM

static char gRomPath[256];
static char gRomSection[32];

// The first 64 bytes in the N64's own order, whatever the file's order is
static int ReadHeader( const char * path, u8 * header )
{
	SceUID f = sceIoOpen( path, PSP_O_RDONLY, 0 );
	if( f < 0 ) return 0;
	const int len = sceIoRead( f, header, 64 );
	sceIoClose( f );
	if( len != 64 ) return 0;
	const int swap = header[0] == 0x80 ? 0 : header[1] == 0x80 ? 1 : header[3] == 0x80 ? 3 : -1;
	if( swap < 0 ) return 0;
	u8 fixed[64];
	for( int i = 0; i < 64; ++i ) fixed[i] = header[ i ^ swap ];
	memcpy( header, fixed, 64 );
	return 1;
}

static int ScanRoms( const char * dir )
{
	static SceIoDirent entry;
	SceUID d = sceIoDopen( dir );
	if( d < 0 ) return 0;
	int found = 0;
	memset( &entry, 0, sizeof( entry ) );
	while( sceIoDread( d, &entry ) > 0 )
	{
		char path[256];
		u8 h[64];
		// The first name in the alphabet, as in the automatic test: always the same copy
		if( entry.d_name[0] != '.' && snprintf( path, sizeof( path ), "%s/%s", dir, entry.d_name ) < (int)sizeof( path )
			&& ( !found || strcmp( path, gRomPath ) < 0 ) && ReadHeader( path, h ) && !memcmp( h + 0x3B, gTest->id, 4 ) )
		{
			strcpy( gRomPath, path );
			snprintf( gRomSection, sizeof( gRomSection ), "%02x%02x%02x%02x%02x%02x%02x%02x-%02x", h[0x13], h[0x12], h[0x11], h[0x10],
				h[0x17], h[0x16], h[0x15], h[0x14], h[0x3E] );		// As in roms.ini: each checksum word backwards
			found = 1;
		}
		memset( &entry, 0, sizeof( entry ) );
	}
	sceIoDclose( d );
	return found;
}

static int FindRom( void )
{
	static SceIoDirent entry;
	char games[128], dir[256];
	snprintf( games, sizeof( games ), "%s", gRoot );
	char * slash = strrchr( games, '/' );
	if( slash ) *slash = 0;
	snprintf( dir, sizeof( dir ), "%s/PSP64/Roms", games );
	if( ScanRoms( dir ) ) return 1;
	SceUID d = sceIoDopen( games );
	if( d < 0 ) return 0;
	int found = 0;
	memset( &entry, 0, sizeof( entry ) );
	while( !found && sceIoDread( d, &entry ) > 0 )
	{
		if( entry.d_name[0] != '.' && snprintf( dir, sizeof( dir ), "%s/%s/Roms", games, entry.d_name ) < (int)sizeof( dir ) ) found = ScanRoms( dir );
		memset( &entry, 0, sizeof( entry ) );
	}
	sceIoDclose( d );
	return found;
}

static void EmptyFolder( const char * dir )		// Only used for SaveGames in this program's own folder
{
	static SceIoDirent entry;
	SceUID d = sceIoDopen( dir );
	if( d < 0 ) return;
	memset( &entry, 0, sizeof( entry ) );
	while( sceIoDread( d, &entry ) > 0 )
	{
		char path[256];
		if( entry.d_name[0] != '.' && snprintf( path, sizeof( path ), "%s/%s", dir, entry.d_name ) < (int)sizeof( path ) ) sceIoRemove( path );
		memset( &entry, 0, sizeof( entry ) );
	}
	sceIoDclose( d );
}

// ---------------------------------------------------------------------------------------- hooks

static void ApplyScript( SceCtrlData * pad )
{
	pad->Buttons = 0;
	pad->Lx = pad->Ly = 128;
	if( !gVI ) return;
	const u32 vi = *gVI;
	int x = 0, y = 0, stick = 0;
	for( int i = 0; i < gNumLines; ++i )
	{
		const SLine * l = &gLines[i];
		if( vi < l->from || vi > l->to ) continue;
		pad->Buttons |= l->buttons;
		if( l->has_stick ) { x = l->x; y = l->y; stick = 1; }
	}
	if( !stick || ( !x && !y ) ) return;
	// Undo what both emulators do with the stick: a curve per axis, and a dead zone of 0.28
	float v[2] = { x / 80.0f, -y / 80.0f };
	for( int i = 0; i < 2; ++i )
	{
		const float want = fabsf( v[i] );
		float lo = 0, hi = 1;
		for( int n = 0; n < 12; ++n ) { const float m = ( lo + hi ) / 2; if( 0.5f * m + 0.5f * m * m * m < want ) lo = m; else hi = m; }
		v[i] = v[i] < 0 ? -hi : hi;
	}
	float len = sqrtf( v[0] * v[0] + v[1] * v[1] );
	const float scale = ( 0.28f + 0.72f * ( len > 1 ? 1 : len ) ) / len;
	const int px = 128 + (int)( v[0] * scale * 128 ), py = 128 + (int)( v[1] * scale * 128 );
	pad->Lx = px < 0 ? 0 : px > 255 ? 255 : px;
	pad->Ly = py < 0 ? 0 : py > 255 ? 255 : py;
}

static void StopHere( void ) { while( gStop ) sceKernelSleepThread(); }		// The run is over: hold the emulator's threads

static int HookCtrl( SceCtrlData * pad, int count )
{
	StopHere();
	++gReads;
	const int result = sceCtrlPeekBufferPositive( pad, count );
	ApplyScript( pad );
	return result;
}

static int HookSetFrameBuf( void * frame, int width, int format, int sync )
{
	StopHere();
	if( frame && frame != gFrame )
	{
		gFrame = frame;
		gFrameWidth = width;
		gFrameFormat = format;
		++gFlips;
	}
	return sceDisplaySetFrameBuf( frame, width, format, sync );
}

static unsigned gBlockSamples = 1024;
static int gChannel = -1;		// The PSP's sound library opens four channels: the emulators only play on the first

static int HookReserve( int channel, int samples, int format )
{
	gBlockSamples = samples;
	const int result = sceAudioChReserve( channel, samples, format );
	if( gChannel < 0 ) gChannel = result;
	return result;
}

// Every block of sound is looked at (1 in 16 samples, the same for both emulators): is it silent, or does it end in a gap?
static int HookAudio( int channel, int left, int right, void * buffer )
{
	StopHere();
	if( channel != gChannel ) return sceAudioOutputPannedBlocking( channel, left, right, buffer );
	const u32 * s = (const u32 *)buffer;
	const unsigned n = gBlockSamples;
	u32 any = 0, last = 0;
	if( s )
	{
		for( unsigned i = 0; i < n; i += 16 ) any |= s[i];
		last = s[n - 1] | s[n - 2] | s[n - 3] | s[n - 4] | s[n - 5] | s[n - 6] | s[n - 7] | s[n - 8];
	}
	++gBlocks;
	if( !any ) ++gSilent;
	else if( !last ) ++gGaps;
	return sceAudioOutputPannedBlocking( channel, left, right, buffer );
}

static void HookExit( void )
{
	gExited = 1;
	for(;;) sceKernelSleepThread();
}

static u32 gStub[2];		// What was there before, for the log

static int Hook( u32 text, u32 info_offset, int patch )
{
	static const struct { const char * lib; u32 nid; void * to; } hooks[] = {
		{ "sceCtrl", 0x3a622550, HookCtrl }, { "sceCtrl", 0x1f803938, HookCtrl }, { "sceDisplay", 0x289d82fe, HookSetFrameBuf },
		{ "sceAudio", 0x13f592bc, HookAudio }, { "sceAudio", 0x5ec81c55, HookReserve },
		{ "LoadExecForUser", 0x05572a5f, HookExit } };
	const u32 * info = (const u32 *)( text + info_offset );
	u32 a = info[11];
	const u32 end = info[12];
	int done = 0;
	while( a < end )
	{
		const u32 * stub = (const u32 *)a;
		const char * lib = (const char *)stub[0];
		const u32 functions = stub[2] >> 16, words = stub[2] & 0xff;
		const u32 * nids = (const u32 *)stub[3];
		if( !words ) break;
		for( u32 i = 0; lib && i < functions; ++i )
			for( unsigned h = 0; h < sizeof( hooks ) / sizeof( hooks[0] ); ++h )
				if( nids[i] == hooks[h].nid && !strcmp( lib, hooks[h].lib ) )
				{
					u32 * code = (u32 *)( stub[4] + i * 8 );
					if( h == 0 ) { gStub[0] = code[0]; gStub[1] = code[1]; }
					++done;
					if( !patch ) continue;
					code[0] = 0x08000000 | ( ( (u32)hooks[h].to >> 2 ) & 0x03ffffff );	// j hook
					code[1] = 0;
				}
		a += words * 4;
	}
	sceKernelDcacheWritebackAll();
	sceKernelIcacheInvalidateAll();
	return done;
}

// ------------------------------------------------------------------------------------- measuring

static void Shot( const char * suffix )
{
	const u8 * frame = (const u8 *)gFrame;
	if( !frame ) return;
	frame = (const u8 *)( (u32)frame | 0x40000000 );
	if( ( (u32)frame & 0x0fffffff ) < 0x04000000 ) frame += 0x04000000;		// Offset in video memory
	char path[256];
	snprintf( path, sizeof( path ), "%s/%s-%s-%s.bmp", gRunDir, gTest->id, gTest->app, suffix );
	SceUID f = sceIoOpen( path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777 );
	if( f < 0 ) return;
	static const u8 header[54] = { 'B','M', 0x36,0xfa,5,0, 0,0,0,0, 54,0,0,0, 40,0,0,0, 0xe0,1,0,0, 0x10,1,0,0, 1,0, 24,0 };
	sceIoWrite( f, header, sizeof( header ) );
	for( int y = 271; y >= 0; --y )
	{
		for( int x = 0; x < 480; ++x )
		{
			u32 r, g, b;
			if( gFrameFormat == PSP_DISPLAY_PIXEL_FORMAT_8888 )
			{
				const u32 c = ( (const u32 *)frame )[ y * gFrameWidth + x ];
				r = c & 255; g = c >> 8 & 255; b = c >> 16 & 255;
			}
			else
			{
				const u32 c = ( (const unsigned short *)frame )[ y * gFrameWidth + x ];
				if( gFrameFormat == PSP_DISPLAY_PIXEL_FORMAT_565 )	{ r = ( c & 31 ) << 3; g = ( c >> 5 & 63 ) << 2; b = ( c >> 11 & 31 ) << 3; }
				else												{ r = ( c & 31 ) << 3; g = ( c >> 5 & 31 ) << 3; b = ( c >> 10 & 31 ) << 3; }
			}
			gRow[ x * 3 ] = b; gRow[ x * 3 + 1 ] = g; gRow[ x * 3 + 2 ] = r;
		}
		sceIoWrite( f, gRow, sizeof( gRow ) );
	}
	sceIoClose( f );
}

static u32 Now( void ) { return sceKernelGetSystemTimeLow(); }

static const char * Watch( void )
{
	const STest * t = gTest;
	const u32 start = Now();
	u32 last_vi = 0, last_change = start, t0 = 0, vi0 = 0, second = 0, second_vi = 0, flips = 0, blocks = 0, silent = 0, gaps = 0;
	int seconds = 0, state = 0;
	for(;;)
	{
		sceDisplayWaitVblankStart();
		const u32 now = Now(), vi = *gVI;
		if( vi != last_vi ) { last_vi = vi; last_change = now; }
		if( gExited ) return "exited";
		if( now - last_change > STALL_SECONDS * 1000000u ) return "hung";
		if( now - start > t->limit * 1000000u ) return "timeout";
		if( ( vi & 63 ) == 0 ) scePowerTick( 0 );
		if( vi > 300 && ( !gFlips || !gReads ) ) return "not-connected";		// The script can't press buttons

		if( state < 2 ) for( int i = 0; i < gNumLines; ++i ) if( gLines[i].shot && !gLines[i].shot_done && vi >= gLines[i].from )
		{
			char suffix[16];
			snprintf( suffix, sizeof( suffix ), "vi%05u", vi );
			gLines[i].shot_done = 1;
			Shot( suffix );
		}
		if( state == 0 && vi + 120 >= t->from ) { state = 1; Shot( "start" ); }
		else if( state == 1 && vi >= t->from )
		{
			state = 2;
			t0 = second = now; vi0 = second_vi = vi;
			flips = gFlips; blocks = gBlocks; silent = gSilent; gaps = gGaps;
		}
		else if( state == 2 )
		{
			if( now - second >= 1000000 )
			{
				if( seconds < MAX_SECONDS ) gSeries[ seconds++ ] = (short)( ( vi - second_vi ) * 1000000ull / ( ( now - second ) / 100 ) );	// 1/100 VI per second
				second = now;
				second_vi = vi;
			}
			if( vi >= t->to )
			{
				const u32 us = now - t0, vis = vi - vi0;
				flips = gFlips - flips; blocks = gBlocks - blocks; silent = gSilent - silent; gaps = gGaps - gaps;
				Shot( "end" );
				int worst = 1000000, full = 0;
				for( int i = 0; i < seconds; ++i ) { if( gSeries[i] < worst ) worst = gSeries[i]; if( gSeries[i] >= 5820 ) ++full; }
				const int no_sound = strcmp( t->audio, "off" ) && blocks == 0;		// Then the numbers are not worth comparing
				Log( "RESULT status=%s id=%s app=%s audio=%s vis=%u us=%u speed=%.1f fps=%.1f slowest_second=%.1f full_speed_seconds=%d seconds=%d "
					"sound_blocks=%u silent=%u gaps=%u cpu_mhz=%d\n", no_sound ? "no-sound" : "ok", t->id, t->app, t->audio, vis, us, vis * 1000000.0f / us / 0.6f, flips * 1000000.0f / us,
					worst / 60.0f, full, seconds, blocks, silent, gaps, scePowerGetCpuClockFrequency() );
				Log( "SERIES id=%s app=%s speed", t->id, t->app );
				for( int i = 0; i < seconds; ++i ) Log( " %d", ( gSeries[i] + 30 ) / 60 );
				Log( "\n" );
				return "ok";
			}
		}
	}
}

// -------------------------------------------------------------------------------------- starting

static int StartEmulator( void )
{
	char path[256], text[256];
	snprintf( path, sizeof( path ), "%s/%s/SaveGames", gRoot, gTest->app );
	EmptyFolder( path );

	// The emulator's own defaults, except for sound and the speed limit
	snprintf( path, sizeof( path ), "%s/%s/%s", gRoot, gTest->app, gTest->prefs );
	snprintf( text, sizeof( text ), "{%s}\nSpeedSyncEnabled=%d\nAudioEnabled=%d\n\n", gRomSection, gTest->speedlimit,
		!strcmp( gTest->audio, "async" ) ? 1 : !strcmp( gTest->audio, "sync" ) ? 2 : 0 );
	WriteAll( path, text );

	snprintf( path, sizeof( path ), "%s/%s", gRoot, gTest->app );
	sceIoChdir( path );
	snprintf( path, sizeof( path ), "%s/%s/program.prx", gRoot, gTest->app );
	static u8 header[ 0x60 ] __attribute__((aligned(16)));
	if( ReadAll( path, (char *)header, sizeof( header ) ) < 0x54 ) { Log( "# %s is missing\n", path ); return 0; }
	const u32 info_offset = ( *(u32 *)( header + 0x34 + 12 ) & 0x7fffffff ) - *(u32 *)( header + 0x34 + 4 );
	SceUID module = sceKernelLoadModule( path, 0, NULL );
	if( module < 0 ) { Log( "# loading failed: %08x\n", module ); return 0; }
	SceKernelModuleInfo info;
	memset( &info, 0, sizeof( info ) );
	info.size = sizeof( info );
	const int queried = sceKernelQueryModuleInfo( module, &info );
	if( queried < 0 ) { Log( "# module info failed: %08x\n", queried ); return 0; }
	const u32 base = info.segmentaddr[0] ? (u32)info.segmentaddr[0] : info.text_addr;
	Hook( base, info_offset, 0 );
	const u32 loaded = gStub[0], loaded2 = gStub[1];
	gVI = (volatile u32 *)( base + gTest->vi_offset );
	Log( "# program at %08x, free memory %u KB\n", base, sceKernelTotalFreeMemSize() / 1024 );

	// Started with a game, both emulators skip their menus
	const int len = snprintf( text, sizeof( text ), "%s/%s/EBOOT.PBP", gRoot, gTest->app ) + 1;
	strcpy( text + len, gRomPath );
	int status = 0;
	const int started = sceKernelStartModule( module, len + strlen( gRomPath ) + 1, text, &status, NULL );
	if( started < 0 ) { Log( "# starting failed: %08x\n", started ); return 0; }
	// Only now: a PSP connects a program to the system when it starts, which would undo this. PPSSPP does it when loading.
	// This thread goes before the emulator's, so it has hardly begun.
	const int hooks = Hook( base, info_offset, 1 );
	Log( "# started, %d calls watched (%08x %08x loaded, %08x %08x started)\n", hooks, loaded, loaded2, gStub[0], gStub[1] );
	if( hooks < 5 ) return 0;
	return 1;
}

static void Message( const char * text )
{
	pspDebugScreenInit();
	pspDebugScreenPrintf( "\n\n  PSP64 comparison\n\n  %s\n", text );
}

int main( int argc, char * argv[] )
{
	snprintf( gRoot, sizeof( gRoot ), "%s", argc > 0 ? argv[0] : "ms0:/PSP/GAME/PSP64-Compare/EBOOT.PBP" );
	char * slash = strrchr( gRoot, '/' );
	if( slash ) *slash = 0;
	LoadList();

	// "<run> <test> <free KB at the first start> <tries>": there while a run is going
	char state[192], text[256];
	snprintf( state, sizeof( state ), "%s/compare.state", gRoot );
	int run = 0, index = 0, begun = 0;
	const u32 free_kb = sceKernelTotalFreeMemSize() / 1024;
	u32 first_kb = free_kb;
	const int resumed = ReadAll( state, text, sizeof( text ) ) > 0 && sscanf( text, "%d %d %u %d", &run, &index, &first_kb, &begun ) == 4;
	snprintf( text, sizeof( text ), "%s/results", gRoot );
	sceIoMkdir( text, 0777 );
	if( !resumed )
	{
		index = begun = 0;
		first_kb = free_kb;
		for( run = 1; run < 999; ++run )
		{
			SceIoStat stat;
			snprintf( gRunDir, sizeof( gRunDir ), "%s/results/compare-%03d", gRoot, run );
			if( sceIoGetstat( gRunDir, &stat ) < 0 ) break;
		}
	}
	snprintf( gRunDir, sizeof( gRunDir ), "%s/results/compare-%03d", gRoot, run );
	sceIoMkdir( gRunDir, 0777 );
	snprintf( gLog, sizeof( gLog ), "%s/results.txt", gRunDir );
	if( !resumed ) Log( "PSP64 comparison | CPU %d MHz, bus %d MHz, battery %d%%, plugged in %d\n", scePowerGetCpuClockFrequency(), scePowerGetBusClockFrequency(),
		scePowerGetBatteryLifePercent(), scePowerIsPowerOnline() );
	else if( begun && index < gNumTests )
	{
		Log( "RESULT status=crashed id=%s app=%s\n", gTests[index].id, gTests[index].app );
		++index;
	}

	if( index >= gNumTests )
	{
		sceIoRemove( state );
		Log( "# all games done\n" );
		snprintf( text, sizeof( text ), "Finished. Results: %s", gLog );
		Message( gNumTests ? text : "compare.txt is missing or empty." );
		sceKernelDelayThread( 6000000 );
		sceKernelExitGame();
		return 0;
	}

	gTest = &gTests[ index ];
	if( free_kb + 4096 < first_kb )		// This firmware restarts programs with less memory: that would not be a fair test
	{
		snprintf( text, sizeof( text ), "%d %d %u 0\n", run, index, first_kb );
		WriteAll( state, text );
		snprintf( text, sizeof( text ), "Game %d of %d is next.\n\n  Please start PSP64 Compare again from the menu.", index + 1, gNumTests );
		Message( text );
		sceKernelDelayThread( 8000000 );
		sceKernelExitGame();
		return 0;
	}
	snprintf( text, sizeof( text ), "Run %d of %d: %s\n\n  It plays by itself. Press HOME to leave.", index + 1, gNumTests, gTest->name );
	Message( text );
	snprintf( text, sizeof( text ), "%d %d %u 1\n", run, index, first_kb );
	WriteAll( state, text );
	Log( "\n=== %s | %s\n# free memory %u KB\n", gTest->name, gTest->id, free_kb );

	const char * status = "no-rom";
	if( FindRom() )
	{
		LoadScript( gTest->input );
		Log( "# %s, %d input lines\n", gRomPath, gNumLines );
		sceKernelDelayThread( 1500000 );
		sceKernelChangeThreadPriority( sceKernelGetThreadId(), 0x11 );		// Before the emulator's threads
		status = StartEmulator() ? Watch() : "start-failed";
	}
	if( strcmp( status, "ok" ) ) Log( "RESULT status=%s id=%s app=%s vi=%u\n", status, gTest->id, gTest->app, gVI ? *gVI : 0 );

	snprintf( text, sizeof( text ), "%d %d %u 0\n", run, index + 1, first_kb );
	WriteAll( state, text );
	Log( "# leaving\n" );
	gStop = 1;
	sceKernelDelayThread( 500000 );
#ifdef COMPARE_AUTO_RESTART
	char self[192];
	snprintf( self, sizeof( self ), "%s/EBOOT.PBP", gRoot );
	struct SceKernelLoadExecParam param = { sizeof( param ), strlen( self ) + 1, self, NULL };
	sceKernelLoadExec( self, &param );
#endif
	if( !gExited )
	{
		if( index + 1 < gNumTests ) snprintf( text, sizeof( text ), "Run %d of %d is done (%s).\n\n  Now start PSP64 Compare again from the menu.", index + 1, gNumTests, status );
		else snprintf( text, sizeof( text ), "Finished, all %d runs are done (%s).", gNumTests, status );
		Message( text );
		sceKernelDelayThread( 6000000 );
	}
	sceKernelExitGame();
	return 0;
}
