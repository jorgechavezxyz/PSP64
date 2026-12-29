// Copyright (C) 2026 jorgechavezxyz
//
// This program is free software; you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version.

#ifdef DAEDALUS_AUTOTEST

#include "SysPSP/Utility/AutoTest.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

#include <kubridge.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <psppower.h>

#include "Core/CPU.h"
#include "Core/Memory.h"
#include "Core/ROM.h"
#include "Interface/ConfigOptions.h"
#include "Interface/Preferences.h"
#include "RomFile/RomFile.h"
#include "System/SystemInit.h"
#include "RomFile/RomFileMemory.h"
#include "Utility/Stream.h"

#ifndef DAEDALUS_AUTOTEST_LABEL
#define DAEDALUS_AUTOTEST_LABEL "unnamed"
#endif

extern bool gTakeScreenshot;

namespace
{
	const char * const kListFile  = "autotest.txt";
	const char * const kStateFile = "autotest.state";	// Exists while a run is going: "<run dir>\n<test index>\n"
	const u32 kStallSeconds = 90;						// No emulated VI for this long: stuck

	struct STest
	{
		std::string	Name;
		std::string	Id;				// Header bytes 0x3B-0x3E, e.g. NZSE
		std::string	Input;			// Script with the buttons
		std::string	Audio = "off";	// off, async, sync
		u32			From = 600;		// Measured stretch, in emulated VIs since power-on
		u32			To = 4200;
		u32			Limit = 1200;	// Real seconds before giving up
		bool		SpeedLimit = false;	// Hold games at 100%? Off shows how much is left
		std::string	Path;			// Found ROM
		std::string	Crc;
	};

	enum EStage { STAGE_IDLE, STAGE_OPENING, STAGE_PLAYING, STAGE_MEASURING, STAGE_MEASURED };

	std::vector<STest>	gTests;
	const STest *		gTest = nullptr;
	bool				gActive = false;
	char				gRunDir[64];
	char				gLogName[96];
	char				gShotName[160];
	volatile EStage		gStage = STAGE_IDLE;
	volatile bool		gAborted = false;
	volatile bool		gTimedOut = false;
	volatile bool		gHung = false;
	volatile u32		gLastVI = 0;
	volatile u32		gGameSeconds = 0;
	SBenchResult		gResult;
	u32					gRamHash = 0;

	void Log( const char * format, ... ) __attribute__((format(printf, 1, 2)));
	void Log( const char * format, ... )
	{
		if( FILE * f = fopen( gLogName, "a" ) )
		{
			va_list args;
			va_start( args, format );
			vfprintf( f, format, args );
			va_end( args );
			fclose( f );
		}
	}

	void SaveState( u32 test )
	{
		if( FILE * f = fopen( kStateFile, "w" ) )
		{
			fprintf( f, "%s\n%u\n", gRunDir, test );
			fclose( f );
		}
	}

	std::string Trim( const std::string & s )
	{
		const size_t a = s.find_first_not_of( " \t\r\n" );
		if( a == std::string::npos ) return "";
		return s.substr( a, s.find_last_not_of( " \t\r\n" ) - a + 1 );
	}

	// "[Name]" starts a game; "key=value" lines after it belong to that game.
	bool LoadList()
	{
		FILE * f = fopen( kListFile, "r" );
		if( !f ) return false;
		char line[256];
		while( fgets( line, sizeof( line ), f ) )
		{
			const std::string s = Trim( line );
			if( s.empty() || s[0] == '#' ) continue;
			if( s[0] == '[' )
			{
				STest t;
				t.Name = s.substr( 1, s.find( ']' ) - 1 );
				gTests.push_back( t );
				continue;
			}
			const size_t eq = s.find( '=' );
			if( eq == std::string::npos || gTests.empty() ) continue;
			STest & t = gTests.back();
			const std::string key = Trim( s.substr( 0, eq ) );
			const std::string value = Trim( s.substr( eq + 1 ) );
			const u32 number = strtoul( value.c_str(), nullptr, 10 );
			if( key == "id" ) t.Id = value;
			else if( key == "input" ) t.Input = value;
			else if( key == "audio" ) t.Audio = value;
			else if( key == "from" ) t.From = number;
			else if( key == "to" ) t.To = number;
			else if( key == "limit" ) t.Limit = number;
			else if( key == "speedlimit" ) t.SpeedLimit = number != 0;
		}
		fclose( f );
		return true;
	}

	bool ReadHeader( const std::filesystem::path & path, u8 * header )
	{
		auto rom = ROMFile::Create( path );
		if( rom == nullptr ) return false;
		CNullOutputStream messages;
		if( !rom->Open( messages ) || !rom->LoadData( 64, header, messages ) ) return false;
		ROMFile::ByteSwap_3210( header, 64 );	// As in ROM_GetRomName: text reads in order after this
		return true;
	}

	bool AllFound()
	{
		return std::all_of( gTests.begin(), gTests.end(), []( const STest & t ) { return !t.Path.empty(); } );
	}

	void ScanRoms( const std::filesystem::path & dir )
	{
		std::error_code ec;
		std::vector<std::filesystem::path> files;
		for( const auto & entry : std::filesystem::directory_iterator( dir, ec ) )
		{
			const std::string name = entry.path().filename().string();
			if( !name.starts_with( "._" ) && ROM_HasValidExtension( entry.path() ) ) files.push_back( entry.path() );
		}
		std::sort( files.begin(), files.end() );	// With two copies of a game, always take the same one

		for( const auto & file : files )
		{
			if( AllFound() ) return;
			alignas( 16 ) u8 header[64];
			if( !ReadHeader( file, header ) ) continue;
			const std::string id( reinterpret_cast<const char *>( header + 0x3B ), 4 );
			for( STest & t : gTests )
			{
				if( !t.Path.empty() || t.Id != id ) continue;
				t.Path = file.string();
				char crc[32];
				snprintf( crc, sizeof( crc ), "%02x%02x%02x%02x%02x%02x%02x%02x-r%u", header[0x10], header[0x11], header[0x12], header[0x13],
					header[0x14], header[0x15], header[0x16], header[0x17], header[0x3F] );
				t.Crc = crc;
			}
		}
	}

	// Own Roms folder first, then the one of every other app on the card (so PSP64's ROMs are used in place)
	void FindRoms()
	{
		ScanRoms( "Roms" );

		std::vector<std::string> roots;
		char cwd[256];
		if( getcwd( cwd, sizeof( cwd ) ) )
		{
			std::string parent = cwd;
			while( !parent.empty() && parent.back() == '/' ) parent.pop_back();
			const size_t slash = parent.find_last_of( '/' );
			if( slash != std::string::npos ) roots.push_back( parent.substr( 0, slash ) );
		}
		for( const char * root : { "ms0:/PSP/GAME", "ef0:/PSP/GAME" } )
			if( std::find( roots.begin(), roots.end(), root ) == roots.end() ) roots.push_back( root );

		for( const std::string & root : roots )
		{
			std::error_code ec;
			std::vector<std::filesystem::path> apps;
			for( const auto & entry : std::filesystem::directory_iterator( root, ec ) )
				if( entry.is_directory( ec ) ) apps.push_back( entry.path() );
			std::sort( apps.begin(), apps.end() );
			for( const auto & app : apps )
			{
				if( AllFound() ) return;
				ScanRoms( app / "Roms" );
			}
		}
	}

	u32 HashRam()
	{
		const u32 * p = reinterpret_cast<const u32 *>( g_pu8RamBase );
		u32 h = 2166136261u;
		for( u32 i = 0; i < gRamSize / 4; ++i ) h = ( h ^ p[i] ) * 16777619u;
		return h;
	}

	void Finish( const char * message )
	{
		remove( kStateFile );
		pspDebugScreenInit();
		pspDebugScreenPrintf( "\n\n  %s\n\n  Results: %s\n", message, gLogName );
		sceKernelDelayThread( 4000000 );
	}

	// Watches from outside the emulator: a stuck game must not end an unattended run.
	int WatchThread( SceSize, void * )
	{
		u32 last_vi = 0, still = 0;
		EStage last_stage = STAGE_IDLE;
		u32 held = 0;
		for(;;)
		{
			sceKernelDelayThread( 1000000 );
			const EStage stage = gStage;
			if( stage == STAGE_IDLE ) { still = 0; held = 0; continue; }

			SceCtrlData pad;
			sceCtrlPeekBufferPositive( &pad, 1 );
			const u32 combo = PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT;
			held = ( pad.Buttons & combo ) == combo ? held + 1 : 0;
			if( held >= 2 ) gAborted = true;	// The next VI stops the game

			gGameSeconds = gGameSeconds + 1;
			if( gTest && gGameSeconds > gTest->Limit ) gTimedOut = true;

			const u32 vi = gLastVI;
			still = ( vi == last_vi && stage == last_stage ) ? still + 1 : 0;
			last_vi = vi;
			last_stage = stage;
			if( still == kStallSeconds )
			{
				gHung = true;
				CPU_Halt( "Test stuck" );		// Enough if the emulated CPU still runs
			}
			else if( still >= kStallSeconds + 10 )
			{
				Log( "RESULT status=hung id=%s build=%s vi=%u pc=%08x\n", gTest ? gTest->Id.c_str() : "?", DAEDALUS_AUTOTEST_LABEL, vi, gCPUState.CurrentPC );
				Log( "# Stuck: start the app again to go on with the next game.\n" );
				sceKernelExitGame();
				sceKernelSleepThread();
			}
		}
		return 0;
	}

	void RunTest( const STest & t )
	{
		Log( "\n=== %s | %s | %s | %s\n", t.Name.c_str(), t.Id.c_str(), t.Crc.c_str(), t.Path.c_str() );
		if( t.Path.empty() )
		{
			Log( "RESULT status=no-rom id=%s build=%s\n", t.Id.c_str(), DAEDALUS_AUTOTEST_LABEL );
			return;
		}

		gTest = &t;
		gTimedOut = false;
		gHung = false;
		gLastVI = 0;
		gGameSeconds = 0;
		gShotName[0] = 0;
		memset( &gResult, 0, sizeof( gResult ) );
		gTakeScreenshot = false;
		InputScript_Open( t.Input.c_str() );
		Log( "# audio=%s speedlimit=%d measured VIs %u to %u, input %s (%u lines), free memory %uKB\n", t.Audio.c_str(), t.SpeedLimit, t.From, t.To,
			t.Input.empty() ? "none" : t.Input.c_str(), gInputScriptLines, PSP_GetLargestFreeBlock() / 1024 );
		if( !t.Input.empty() && gInputScriptLines == 0 )
		{
			Log( "RESULT status=no-input-script id=%s build=%s\n", t.Id.c_str(), DAEDALUS_AUTOTEST_LABEL );
			return;
		}

		gStage = STAGE_OPENING;
		const char * status = "ok";
		if( System_Open( t.Path ) )
		{
			gStage = STAGE_PLAYING;
			CPU_Run();
			// Recompiled code changes FPU registers that a function has to preserve: keep no values in them
			asm volatile( "" ::: "$f20", "$f21", "$f22", "$f23", "$f24", "$f25", "$f26", "$f27", "$f28", "$f29", "$f30", "$f31" );
			const bool measured = gStage == STAGE_MEASURED;
			gStage = STAGE_OPENING;		// Still watched while closing
			System_Close();
			if( !measured ) status = gAborted ? "aborted" : gHung ? "hung" : gTimedOut ? "timeout" : "stopped";
		}
		else
		{
			status = "open-failed";
		}
		gStage = STAGE_IDLE;

		if( strcmp( status, "ok" ) == 0 )
		{
			const f32 secs = f32( gResult.Us ) / 1000000.0f;
			const f32 vps = f32( gResult.Vis ) / secs;
			Log( "RESULT status=ok id=%s build=%s crc=%s audio=%s from=%u to=%u vis=%u us=%llu us_per_vi=%.1f speed=%.2f flips=%u rendered=%u ram=%08x\n",
				t.Id.c_str(), DAEDALUS_AUTOTEST_LABEL, t.Crc.c_str(), t.Audio.c_str(), t.From, t.To, gResult.Vis, (unsigned long long)gResult.Us,
				f32( gResult.Us ) / f32( gResult.Vis ), 100.0f * vps / gResult.Hz, gResult.Flips, gResult.Rendered, gRamHash );
		}
		else
		{
			Log( "RESULT status=%s id=%s build=%s vi=%u\n", status, t.Id.c_str(), DAEDALUS_AUTOTEST_LABEL, gLastVI );
		}
		gTest = nullptr;
	}

	void Shot( const char * suffix )
	{
		snprintf( gShotName, sizeof( gShotName ), "%s/%s-%s.png", gRunDir, gTest->Id.c_str(), suffix );
		gTakeScreenshot = true;
	}
}

bool AutoTest_Active()
{
	return gActive;
}

void AutoTest_OnVI( u32 vi )
{
	if( !gActive || gTest == nullptr ) return;
	gLastVI = vi;
	if( ( vi & 63 ) == 0 ) scePowerTick( 0 );	// Nobody presses buttons: keep the PSP and its screen on

	if( gAborted || gTimedOut )
	{
		if( gStage != STAGE_MEASURED ) CPU_Halt( "Test stopped" );
		return;
	}

	// Pictures only outside the measured stretch: writing one takes a while.
	if( gStage == STAGE_PLAYING )
	{
		if( vi + 120 == gTest->From ) Shot( "start" );
		if( vi >= gTest->From )
		{
			gStage = STAGE_MEASURING;
			Benchmark_Begin( gLogName );
		}
	}
	else if( gStage == STAGE_MEASURING && vi >= gTest->To )
	{
		Benchmark_End( &gResult );
		gRamHash = HashRam();
		gStage = STAGE_MEASURED;
		Shot( "end" );
	}
	else if( gStage == STAGE_MEASURED && vi >= gTest->To + 60 )
	{
		CPU_Halt( "Test done" );
	}
}

bool AutoTest_ScreenshotPath( char * path, u32 size )
{
	if( !gActive || gTest == nullptr ) return false;
	if( gShotName[0] ) snprintf( path, size, "%s", gShotName );
	else snprintf( path, size, "%s/%s-vi%05u.png", gRunDir, gTest->Id.c_str(), u32( gLastVI ) );	// SHOT in a script
	gShotName[0] = 0;
	return true;
}

// Every run uses the defaults, whatever the user chose in the menus.
void AutoTest_Preferences( SRomPreferences * preferences )
{
	if( !gActive || gTest == nullptr ) return;
	preferences->Reset();
	preferences->SpeedSyncEnabled = gTest->SpeedLimit ? 1 : 0;
	preferences->AudioEnabled = gTest->Audio == "async" ? APM_ENABLED_ASYNC : gTest->Audio == "sync" ? APM_ENABLED_SYNC : APM_DISABLED;
}

void AutoTest_OnCrash( const char * what )
{
	char report[96];
	snprintf( report, sizeof( report ), "%s/%s-exception.txt", gRunDir, gTest ? gTest->Id.c_str() : "none" );
	rename( "exception.txt", report );
	Log( "RESULT status=crashed id=%s build=%s vi=%u\n# %s, see %s. Start the app again to go on with the next game.\n",
		gTest ? gTest->Id.c_str() : "?", DAEDALUS_AUTOTEST_LABEL, gLastVI, what, report );
	sceKernelExitGame();
	sceKernelSleepThread();
}

void AutoTest_OnUserExit()
{
	if( gActive ) remove( kStateFile );		// Left on purpose: the next start begins a new run
}

bool AutoTest_Run()
{
	if( !LoadList() ) return false;
	gActive = true;
	gGlobalPreferences = SGlobalPreferences();
	scePowerTick( 0 );

	// Go on after a crash, a hang or a power-off, skipping the game that was running
	u32 first = 0;
	gRunDir[0] = 0;
	if( FILE * f = fopen( kStateFile, "r" ) )
	{
		unsigned index = 0;
		if( fscanf( f, "%63s %u", gRunDir, &index ) == 2 ) first = index + 1;
		else gRunDir[0] = 0;
		fclose( f );
	}
	std::error_code ec;
	const bool resumed = gRunDir[0] != 0 && std::filesystem::exists( gRunDir, ec );
	if( !resumed )
	{
		first = 0;
		std::filesystem::create_directories( "results", ec );
		for( u32 n = 1; ; ++n )
		{
			snprintf( gRunDir, sizeof( gRunDir ), "results/test-%03u", n );
			if( !std::filesystem::exists( gRunDir, ec ) || n == 999 ) break;
		}
		std::filesystem::create_directories( gRunDir, ec );
	}
	snprintf( gLogName, sizeof( gLogName ), "%s/results.txt", gRunDir );

	pspDebugScreenInit();
	pspDebugScreenPrintf( "\n\n  PSP64 automatic test, build %s\n\n  %u games. Looking for their ROMs...\n\n  To stop: hold L + R + SELECT for 3 seconds.\n",
		DAEDALUS_AUTOTEST_LABEL, u32( gTests.size() ) );
	FindRoms();

	if( resumed )
		Log( "\n# resumed: the app ended while playing game %u\n", first );
	else
		Log( "PSP64 test | build %s (%s %s)\n# PSP model %d, CPU %dMHz, bus %dMHz, battery %d%%, plugged in %d\n", DAEDALUS_AUTOTEST_LABEL, __DATE__, __TIME__,
			kuKernelGetModel(), scePowerGetCpuClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetBatteryLifePercent(), scePowerIsPowerOnline() );

	const int watch = sceKernelCreateThread( "autotest_watch", WatchThread, 0x10, 0x4000, PSP_THREAD_ATTR_USER, nullptr );
	if( watch >= 0 ) sceKernelStartThread( watch, 0, nullptr );

	for( u32 i = first; i < gTests.size() && !gAborted; ++i )
	{
		SaveState( i );
		RunTest( gTests[i] );
	}
	Log( gAborted ? "\n# aborted by the user\n" : "\n# all games done\n" );
	Finish( gAborted ? "Test stopped." : "Test finished." );
	return true;
}

#endif // DAEDALUS_AUTOTEST
