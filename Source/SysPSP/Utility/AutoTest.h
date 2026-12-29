// Copyright (C) 2026 jorgechavezxyz
#pragma once

// Unattended test runs on a real PSP (builds with -DDAEDALUS_AUTOTEST=ON). If autotest.txt is next
// to the EBOOT, the app plays each game listed there with scripted buttons, measures a fixed stretch
// of emulated time, writes results/test-NNN/ and exits. See Tools/autotest/README.md.

#ifdef DAEDALUS_AUTOTEST

#include "Base/Types.h"

struct SRomPreferences;

struct SBenchResult
{
	u64	Us;			// Real time the measured stretch took
	u32	Vis;		// Emulated vertical interrupts in it
	u32	Flips;
	u32	Rendered;
	f32	Hz;			// Full speed for this game, in VIs per second
};

bool			AutoTest_Run();							// False if there is no autotest.txt: start normally
bool			AutoTest_Active();
void			AutoTest_OnVI( u32 vi );				// Every emulated vertical interrupt
void			AutoTest_OnCrash( const char * what );	// From the exception handler. Does not return
void			AutoTest_OnUserExit();					// HOME button
bool			AutoTest_ScreenshotPath( char * path, u32 size );
void			AutoTest_Preferences( SRomPreferences * preferences );

// Benchmark (GraphicsPluginPSP.cpp)
void			Benchmark_Begin( const char * log_name );
void			Benchmark_End( SBenchResult * result );

// Scripted input (InputManagerPSP.cpp)
void			InputScript_Open( const char * filename );
extern u32		gInputScriptLines;

#endif // DAEDALUS_AUTOTEST
