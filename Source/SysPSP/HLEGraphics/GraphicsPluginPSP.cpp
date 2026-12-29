/*
Copyright (C) 2007 StrmnNrmn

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

#include "Debug/DBGConsole.h"

#include "HLEGraphics/BaseRenderer.h"
#include "SysPSP/HLEGraphics/RendererPSP.h"
#include "HLEGraphics/TextureCache.h"
#include "HLEGraphics/DLParser.h"
#include "HLEGraphics/DLDebug.h"
#include "HLEGraphics/DisplayListDebugger.h"

#include "Graphics/GraphicsContext.h"
#include "HLEGraphics/GraphicsPlugin.h"

#include "Utility/Profiler.h"
#include "Utility/FramerateLimiter.h"
#include "Interface/Preferences.h"
#include "System/Timing/Timing.h"

#include <malloc.h>
#include <pspdebug.h>

#include "Core/Memory.h"
#include "Core/CPU.h"
#include "Utility/BenchTimers.h"
#include "Utility/GfxProfile.h"
#ifdef DAEDALUS_AUTOTEST
#include "SysPSP/Utility/AutoTest.h"
#endif
#include "Core/ROM.h"
#include "RomFile/RomFileMemory.h"
#include "RomFile/ROMBuffer.h"
#include "Interface/ConfigOptions.h"
#include <cstdio>
#include <cstring>


extern void battery_warning();
extern void HandleEndOfFrame();

extern bool gFrameskipActive;

u32		gSoundSync =  44100;
u32		gVISyncRate = 1500;
bool	gTakeScreenshot = false;
bool	gTakeScreenshotSS = false;

EFrameskipValue		gFrameskipValue = FV_DISABLED;

namespace
{
	//u32					gVblCount = 0;
	u32					gFlipCount = 0;
	//float				gCurrentVblrate = 0.0f;
	float				gCurrentFramerate = 0.0f;
	u64					gLastFramerateCalcTime = 0;
	u64					gTicksPerSecond = 0;

#ifdef DAEDALUS_FRAMERATE_ANALYSIS
	u32					gTotalFrames = 0;
	u64					gFirstFrameTime = 0;
	FILE *				gFramerateFile = nullptr;
#endif

static void	UpdateFramerate()
{
#ifdef DAEDALUS_FRAMERATE_ANALYSIS
	gTotalFrames++;
#endif
	gFlipCount++;

	u64			now = 0;
	NTiming::GetPreciseTime( &now );

	if(gLastFramerateCalcTime == 0)
	{
		u64		freq = 0;
		gLastFramerateCalcTime = now;

		NTiming::GetPreciseFrequency( &freq );
		gTicksPerSecond = freq;
	}

#ifdef DAEDALUS_FRAMERATE_ANALYSIS
	if( gFramerateFile == nullptr )
	{
		gFirstFrameTime = now;
		gFramerateFile = fopen( "framerate.csv", "w" );
	}
	fprintf( gFramerateFile, "%d,%f\n", gTotalFrames, f32(now - gFirstFrameTime) / f32(gTicksPerSecond) );
#endif

	// If 1 second has elapsed since last recalculation, do it now
	u64		ticks_since_recalc( now - gLastFramerateCalcTime );
	if(ticks_since_recalc > gTicksPerSecond)
	{
		//gCurrentVblrate = float( gVblCount * gTicksPerSecond ) / float( ticks_since_recalc );
		gCurrentFramerate = float( gFlipCount * gTicksPerSecond ) / float( ticks_since_recalc );

		//gVblCount = 0;
		gFlipCount = 0;
		gLastFramerateCalcTime = now;

#ifdef DAEDALUS_FRAMERATE_ANALYSIS
		if( gFramerateFile != nullptr )
		{
			fflush( gFramerateFile );
		}
#endif
	}

}
}

// Benchmark logging for real hardware: if benchmark.txt exists next to the EBOOT when a ROM
// starts, append one line per real-time second to bench.log with emulated VI/s, emulation
// speed and frames presented/rendered. Cheap when disabled (one flag test per flip).
extern bool gSelectiveInvalidation;
u64 gBenchPhaseUs[NUM_BENCH_PHASES] = {};
u32 gBenchRomCacheMisses = 0;
u32 gBenchFragmentFlushes = 0;
u32 gBenchPartialInvalidations = 0;
u32 gBenchParks = 0, gBenchParkedReused = 0, gBenchParkedStale = 0;
u32 gBenchFlushReasons[4] = {};

#ifdef DAEDALUS_GFX_PROFILE
bool gGfxProfileOn = false;
bool gGfxTiming = false;
u32 gGfxPhase = GFX_PARSE;
u32 gGfxCounts[NUM_GFX_COUNTS] = {};
#endif

namespace
{
	bool	gBenchChecked = false;
	bool	gBenchEnabled = false;
	u64		gBenchFreq = 0;
	u64		gBenchStart = 0;
	u64		gBenchLast = 0;
	u32		gBenchLastVI = 0;
	u32		gBenchFlips = 0;
	u32		gBenchRendered = 0;
	u32		gBenchSeconds = 0;
	u32		gBenchTotalFlips = 0;
	u32		gBenchTotalRendered = 0;
	u32		gBenchStartVI = 0;
	u64		gBenchTotalPhaseUs[NUM_BENCH_PHASES] = {};
	u32		gBenchTotalRomMisses = 0;
	u32		gBenchTotalFlushes = 0;
	u32		gBenchDuration = 120;	// seconds; "seconds=N" in benchmark.txt
	const char * gBenchLogName = "bench.log";
	bool	gBenchByVI = false;		// Automatic tests: a line per 60 VIs, so versions line up
#if defined(DAEDALUS_AUTOTEST)
	char	gBenchBuffer[49152];	// A whole test without touching the Memory Stick
#elif defined(DAEDALUS_GFX_PROFILE)
	char	gBenchBuffer[8192];
#else
	char	gBenchBuffer[1024];		// Lines are batched so Memory Stick writes don't skew results
#endif
	u32		gBenchBufferLen = 0;

	void BenchmarkFlushBuffer()
	{
		if( gBenchBufferLen == 0 ) return;
		if( FILE * log = fopen( gBenchLogName, "a" ) )
		{
			fwrite( gBenchBuffer, 1, gBenchBufferLen, log );
			fclose( log );
		}
		gBenchBufferLen = 0;
	}

#ifdef DAEDALUS_GFX_PROFILE
	struct GfxTotals
	{
		u32 PhaseUs[NUM_GFX_PHASES];	// Timed lists only
		u32 Touches[NUM_GFX_PHASES];	// Times a phase was entered or left; two of these per timer read
		u32 TimedLists, TimedUs;		// Lists with phase timers
		u32 PlainLists, PlainUs;		// Lists measured only as a whole
	};
	GfxTotals	gGfxNow = {};			// Since the last line
	GfxTotals	gGfxTotal = {};			// Whole run
	u32			gGfxTotalCounts[NUM_GFX_COUNTS] = {};
	u32			gGfxLastUs = 0;
	u32			gGfxListStartUs = 0;
	bool		gGfxListActive = false;
	bool		gGfxSecondOfPair = false;
	u32			gGfxRandom = 0x2545F491;
	f32			gGfxTimerCostUs = 0.0f;	// One GfxProfile_Switch

	const char * const kGfxPhaseNames[NUM_GFX_PHASES] =
		{ "parse", "matrix", "vertex", "tri", "clip", "convert", "texlookup", "texhash", "texconvert", "state", "recolour" };
	const char * const kGfxCountNames[NUM_GFX_COUNTS] =
		{ "commands", "tri_runs", "tris_in", "tris_kept", "clip_batches", "tris_clipped", "matrices", "vtx_loads", "vertices",
		  "draws", "fog_draws", "tex_lookups", "tex_hashes", "tex_converts" };

	// The time a phase took, without the timers' own cost: half of each timer read falls in the phase
	// being left and half in the one being entered.
	f32 GfxCorrectedUs( const GfxTotals & t, u32 phase )
	{
		const f32 us = f32( t.PhaseUs[phase] ) - 0.5f * gGfxTimerCostUs * f32( t.Touches[phase] );
		return us > 0.0f ? us : 0.0f;
	}

	void GfxProfileStart()
	{
		// What one timer costs, measured in place. The real cost is a little higher (cold cache);
		// comparing timed and plain lists shows it.
		const u32 kReads = 4000;
		gGfxPhase = GFX_PARSE;
		const u32 start = gGfxLastUs = sceKernelGetSystemTimeLow();
		for( u32 i = 0; i < kReads; ++i ) GfxProfile_Switch( i & 1 ? GFX_PARSE : GFX_MATRIX );
		gGfxTimerCostUs = f32( sceKernelGetSystemTimeLow() - start ) / f32( kReads );

		memset( &gGfxNow, 0, sizeof( gGfxNow ) );
		memset( &gGfxTotal, 0, sizeof( gGfxTotal ) );
		memset( gGfxCounts, 0, sizeof( gGfxCounts ) );
		memset( gGfxTotalCounts, 0, sizeof( gGfxTotalCounts ) );
		gGfxSecondOfPair = false;
		gGfxRandom = 0x2545F491;
		gGfxProfileOn = true;

		if( FILE * log = fopen( gBenchLogName, "a" ) )
		{
			fprintf( log, "# graphics split: %.3fus per timer read. Lines starting with G give one second each:\n", gGfxTimerCostUs );
			fprintf( log, "# G, sec, plain_lists, plain_us, timed_lists, timed_us" );
			for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) fprintf( log, ", %s_us", kGfxPhaseNames[i] );
			for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) fprintf( log, ", %s_touches", kGfxPhaseNames[i] );
			for( u32 i = 0; i < NUM_GFX_COUNTS; ++i ) fprintf( log, ", %s", kGfxCountNames[i] );
			fprintf( log, "\n# (us and touches: timed lists only, not corrected for the timers; counts: all lists)\n" );
			fclose( log );
		}
	}

	void GfxProfileAppend( const char * format, u32 value )
	{
		const u32 space = sizeof( gBenchBuffer ) - gBenchBufferLen;
		const int n = snprintf( gBenchBuffer + gBenchBufferLen, space, format, value );
		if( n > 0 && u32( n ) < space ) gBenchBufferLen += n;
	}

	void GfxProfileSecond()
	{
		if( gBenchBufferLen + 600 > sizeof( gBenchBuffer ) ) BenchmarkFlushBuffer();
		GfxProfileAppend( "G, %u", gBenchSeconds );
		GfxProfileAppend( ", %u", gGfxNow.PlainLists );
		GfxProfileAppend( ", %u", gGfxNow.PlainUs );
		GfxProfileAppend( ", %u", gGfxNow.TimedLists );
		GfxProfileAppend( ", %u", gGfxNow.TimedUs );
		for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) GfxProfileAppend( ", %u", gGfxNow.PhaseUs[i] );
		for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) GfxProfileAppend( ", %u", gGfxNow.Touches[i] );
		for( u32 i = 0; i < NUM_GFX_COUNTS; ++i ) GfxProfileAppend( ", %u", gGfxCounts[i] );
		GfxProfileAppend( "\n", 0 );

		for( u32 i = 0; i < NUM_GFX_PHASES; ++i )
		{
			gGfxTotal.PhaseUs[i] += gGfxNow.PhaseUs[i];
			gGfxTotal.Touches[i] += gGfxNow.Touches[i];
		}
		gGfxTotal.TimedLists += gGfxNow.TimedLists; gGfxTotal.TimedUs += gGfxNow.TimedUs;
		gGfxTotal.PlainLists += gGfxNow.PlainLists; gGfxTotal.PlainUs += gGfxNow.PlainUs;
		for( u32 i = 0; i < NUM_GFX_COUNTS; ++i ) { gGfxTotalCounts[i] += gGfxCounts[i]; gGfxCounts[i] = 0; }
		memset( &gGfxNow, 0, sizeof( gGfxNow ) );
	}

	void GfxProfileSummary( FILE * log, f32 secs )
	{
		const GfxTotals & t = gGfxTotal;
		if( t.TimedLists == 0 || t.PlainLists == 0 ) { fprintf( log, "# graphics split: not enough display lists\n" ); return; }

		f32 sum = 0.0f;
		for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) sum += GfxCorrectedUs( t, i );
		if( sum <= 0.0f ) return;
		const f32 timed = f32( t.TimedLists );
		const f32 plain_us = f32( t.PlainUs ) / f32( t.PlainLists );
		// Share of real time spent on display lists, from the lists that carried no timers
		const f32 lists_pct = plain_us * f32( t.PlainLists + t.TimedLists ) / ( secs * 10000.0f );

		fprintf( log, "# graphics split, average per display list (%u timed, %u plain):\n", t.TimedLists, t.PlainLists );
		fprintf( log, "#   without timers %.0fus, with timers %.0fus, sum of phases after correction %.0fus\n",
			plain_us, f32( t.TimedUs ) / timed, sum / timed );
		u32 reads = 0;
		for( u32 i = 0; i < NUM_GFX_PHASES; ++i ) reads += t.Touches[i];
		reads /= 2;
		if( reads > 0 )
			fprintf( log, "#   timer reads per timed list %.0f; cost of one: %.3fus measured at the start, %.3fus from timed minus plain lists\n",
				f32( reads ) / timed, gGfxTimerCostUs, ( f32( t.TimedUs ) / timed - plain_us ) * timed / f32( reads ) );
		fprintf( log, "#   display lists took %.1f%% of all time\n", lists_pct );

		struct Group { const char * Name; u32 First, Last; };
		static const Group kGroups[] =
		{
			{ "display list parsing",		GFX_PARSE,		GFX_PARSE },
			{ "vertices",					GFX_MATRIX,		GFX_VERTEX },
			{ "triangles and clipping",		GFX_TRI,		GFX_CONVERT },
			{ "textures",					GFX_TEXLOOKUP,	GFX_TEXCONVERT },
			{ "render state and drawing",	GFX_STATE,		GFX_RECOLOUR },
		};
		for( const Group & g : kGroups )
		{
			f32 us = 0.0f;
			for( u32 i = g.First; i <= g.Last; ++i ) us += GfxCorrectedUs( t, i );
			fprintf( log, "# %-26s %5.1f%% of graphics, %4.1f%% of all time, %6.0fus\n", g.Name, 100.0f * us / sum, lists_pct * us / sum, us / timed );
			if( g.First == g.Last ) continue;
			for( u32 i = g.First; i <= g.Last; ++i )
			{
				const f32 part = GfxCorrectedUs( t, i );
				fprintf( log, "#     %-22s %5.1f%%               %4.1f%%              %6.0fus\n", kGfxPhaseNames[i], 100.0f * part / sum, lists_pct * part / sum, part / timed );
			}
		}
		fprintf( log, "# counts per display list:" );
		for( u32 i = 0; i < NUM_GFX_COUNTS; ++i )
			fprintf( log, "%s %s %.1f", i ? "," : "", kGfxCountNames[i], f32( gGfxTotalCounts[i] ) / f32( t.TimedLists + t.PlainLists ) );
		fprintf( log, "\n" );
	}
#endif

	void BenchmarkWriteAverage();

	void BenchmarkStart()
	{
		gBenchEnabled = true;
		NTiming::GetPreciseFrequency( &gBenchFreq );
		for( u32 i = 0; i < NUM_BENCH_PHASES; ++i ) { gBenchPhaseUs[i] = 0; gBenchTotalPhaseUs[i] = 0; }
		gBenchRomCacheMisses = gBenchFragmentFlushes = gBenchTotalRomMisses = gBenchTotalFlushes = gBenchPartialInvalidations = 0;
		gBenchParks = gBenchParkedReused = gBenchParkedStale = 0;
		gBenchFlushReasons[0] = gBenchFlushReasons[1] = gBenchFlushReasons[2] = gBenchFlushReasons[3] = 0;
		if( FILE * log = fopen( gBenchLogName, "a" ) )
		{
			fprintf( log, "\n# %s | build %s %s | dynarec=%d frameskip=%d countperop=%u selective=%d\n",
				g_ROM.settings.GameName.c_str(), __DATE__, __TIME__, gDynarecEnabled, (int)gFrameskipValue, gCountPerOp, gSelectiveInvalidation );
			fprintf( log, "# memory: free at startup %uKB, free with ROM loaded %uKB, ROM %uKB %s\n",
				gRomHeapLargestFreeAtInit / 1024, PSP_GetLargestFreeBlock() / 1024, RomBuffer::GetRomSize() / 1024,
				RomBuffer::IsRomAddressFixed() ? "fully in RAM" : "streamed from storage" );
			fprintf( log, "# sec, vi_per_sec, speed_pct, flips_per_sec, rendered_per_sec, free_kb, gfx_pct, audio_pct, present_pct, limit_pct, cpu_other_pct, romread_pct, compile_pct, dma_pct, rom_misses, dynarec_flushes\n" );
			fclose( log );
		}
#ifdef DAEDALUS_GFX_PROFILE
		GfxProfileStart();
#endif
		NTiming::GetPreciseTime( &gBenchStart );
		gBenchLast = gBenchStart;
		gBenchStartVI = gBenchLastVI = CPU_GetVerticalInterruptCount();
	}

	void BenchmarkLine( u64 now );

	void BenchmarkFlip( bool rendered )
	{
		if( !gBenchChecked )
		{
			gBenchChecked = true;
			if( FILE * f = fopen( "benchmark.txt", "r" ) )
			{
				char line[64];
				while( fgets( line, sizeof( line ), f ) )
				{
					unsigned v;
					if( sscanf( line, "seconds=%u", &v ) == 1 && v >= 10 ) gBenchDuration = v;
				}
				fclose( f );
				BenchmarkStart();
			}
		}
		if( !gBenchEnabled ) return;

		gBenchFlips++;
		if( rendered ) gBenchRendered++;

		u64 now; NTiming::GetPreciseTime( &now );
		if( gBenchByVI ? CPU_GetVerticalInterruptCount() - gBenchLastVI < 60 : now - gBenchLast < gBenchFreq ) return;
		BenchmarkLine( now );
	}

	void BenchmarkLine( u64 now )
	{
		const f32 secs = f32( now - gBenchLast ) / f32( gBenchFreq );
		const u32 vi = CPU_GetVerticalInterruptCount();
		const f32 vi_per_sec = f32( vi - gBenchLastVI ) / secs;
		const f32 hz = f32( FramerateLimiter_GetTvFrequencyHz() );
		gBenchSeconds++;
		gBenchTotalFlips += gBenchFlips;
		gBenchTotalRendered += gBenchRendered;
		f32 phase_pct[NUM_BENCH_PHASES]; f32 other_pct = 100.0f;
		// UpdateScreen (present) runs inside the graphics task, so report gfx without it.
		// ROM reads mostly happen inside PI DMA: report DMA without them.
		gBenchPhaseUs[BENCH_DMA] = gBenchPhaseUs[BENCH_DMA] > gBenchPhaseUs[BENCH_ROMREAD] ? gBenchPhaseUs[BENCH_DMA] - gBenchPhaseUs[BENCH_ROMREAD] : 0;
		gBenchPhaseUs[BENCH_GFX] = gBenchPhaseUs[BENCH_GFX] > gBenchPhaseUs[BENCH_PRESENT] ? gBenchPhaseUs[BENCH_GFX] - gBenchPhaseUs[BENCH_PRESENT] : 0;
		for( u32 i = 0; i < NUM_BENCH_PHASES; ++i ) { phase_pct[i] = f32( gBenchPhaseUs[i] ) / ( secs * 10000.0f ); if( i <= BENCH_LIMIT ) other_pct -= phase_pct[i]; }
		if( gBenchBufferLen + 96 > sizeof( gBenchBuffer ) ) BenchmarkFlushBuffer();
		gBenchBufferLen += snprintf( gBenchBuffer + gBenchBufferLen, sizeof( gBenchBuffer ) - gBenchBufferLen,
			"%u, %.1f, %.1f, %.1f, %.1f, %u, %.0f, %.0f, %.0f, %.0f, %.0f, %.1f, %.1f, %.1f, %u, %u\n", gBenchSeconds, vi_per_sec, 100.0f * vi_per_sec / hz,
			f32( gBenchFlips ) / secs, f32( gBenchRendered ) / secs, PSP_GetLargestFreeBlock() / 1024,
			phase_pct[BENCH_GFX], phase_pct[BENCH_AUDIO], phase_pct[BENCH_PRESENT], phase_pct[BENCH_LIMIT], other_pct,
			phase_pct[BENCH_ROMREAD], phase_pct[BENCH_COMPILE], phase_pct[BENCH_DMA], gBenchRomCacheMisses, gBenchFragmentFlushes );
		gBenchTotalRomMisses += gBenchRomCacheMisses; gBenchTotalFlushes += gBenchFragmentFlushes;
		gBenchRomCacheMisses = 0; gBenchFragmentFlushes = 0;
		for( u32 i = 0; i < NUM_BENCH_PHASES; ++i ) { gBenchTotalPhaseUs[i] += gBenchPhaseUs[i]; gBenchPhaseUs[i] = 0; }
#ifdef DAEDALUS_GFX_PROFILE
		GfxProfileSecond();
#endif
		// Write every line early on (so a crash still leaves data), then batch to avoid stalls
		if( !gBenchByVI && ( gBenchSeconds <= 20 || gBenchSeconds % 10 == 0 ) ) BenchmarkFlushBuffer();
		if( !gBenchByVI && gBenchSeconds >= gBenchDuration )
		{
			// Done: write the average and stop (gBenchChecked stays set until the ROM closes)
			BenchmarkWriteAverage();
			if( FILE * log = fopen( gBenchLogName, "a" ) ) { fprintf( log, "# finished\n" ); fclose( log ); }
			gBenchEnabled = false;
#ifdef DAEDALUS_GFX_PROFILE
			gGfxProfileOn = false;
#endif
		}
		gBenchLast = now;
		gBenchLastVI = vi;
		gBenchFlips = 0;
		gBenchRendered = 0;
	}

	void BenchmarkWriteAverage()
	{
		if( gBenchEnabled ) BenchmarkFlushBuffer();
		if( gBenchEnabled && gBenchSeconds > 0 )
		{
			u64 now; NTiming::GetPreciseTime( &now );
			const f32 secs = f32( now - gBenchStart ) / f32( gBenchFreq );
			const f32 hz = f32( FramerateLimiter_GetTvFrequencyHz() );
			const f32 vi_per_sec = f32( CPU_GetVerticalInterruptCount() - gBenchStartVI ) / secs;
			if( FILE * log = fopen( gBenchLogName, "a" ) )
			{
				fprintf( log, "# average over %.0fs: vi/s %.1f, speed %.1f%%, flips/s %.1f, rendered/s %.1f\n",
					secs, vi_per_sec, 100.0f * vi_per_sec / hz, f32( gBenchTotalFlips ) / secs, f32( gBenchTotalRendered ) / secs );
				f32 tot[NUM_BENCH_PHASES]; f32 other = 100.0f;
				for( u32 i = 0; i < NUM_BENCH_PHASES; ++i ) { tot[i] = f32( gBenchTotalPhaseUs[i] ) / ( secs * 10000.0f ); if( i <= BENCH_LIMIT ) other -= tot[i]; }
				fprintf( log, "# time split: gfx %.1f%%, audio %.1f%%, present %.1f%%, limiter %.1f%%, cpu+other %.1f%%\n",
					tot[BENCH_GFX], tot[BENCH_AUDIO], tot[BENCH_PRESENT], tot[BENCH_LIMIT], other );
				fprintf( log, "# within cpu+other: rom reads %.1f%%, dynarec compile %.1f%%, PI DMA %.1f%% | rom chunk misses %u, dynarec cache flushes %u, partial invalidations %u\n",
					tot[BENCH_ROMREAD], tot[BENCH_COMPILE], tot[BENCH_DMA], gBenchTotalRomMisses, gBenchTotalFlushes, gBenchPartialInvalidations );
				fprintf( log, "# flush reasons: requested %u, fragment count %u, code buffer full %u, hot-trace map %u\n",
					gBenchFlushReasons[0], gBenchFlushReasons[1], gBenchFlushReasons[2], gBenchFlushReasons[3] );
				fprintf( log, "# compiled code: set aside %u times, blocks put back %u, changed and dropped %u\n", gBenchParks, gBenchParkedReused, gBenchParkedStale );
#ifdef DAEDALUS_GFX_PROFILE
				GfxProfileSummary( log, secs );
#endif
				fclose( log );
			}
		}
	}

	void BenchmarkRomClosed()
	{
		BenchmarkWriteAverage();
		gBenchChecked = gBenchEnabled = false;
#ifdef DAEDALUS_GFX_PROFILE
		gGfxProfileOn = false;
#endif
		gBenchSeconds = gBenchTotalFlips = gBenchTotalRendered = 0;
		gBenchFlips = gBenchRendered = 0;
	}
}

#ifdef DAEDALUS_AUTOTEST
void Benchmark_Begin( const char * log_name )
{
	gBenchChecked = true;		// Not from benchmark.txt
	gBenchByVI = true;
	gBenchLogName = log_name;
	gBenchBufferLen = 0;
	gBenchSeconds = gBenchTotalFlips = gBenchTotalRendered = gBenchFlips = gBenchRendered = 0;
	BenchmarkStart();
}

void Benchmark_End( SBenchResult * result )
{
	u64 now; NTiming::GetPreciseTime( &now );
	const u32 vi = CPU_GetVerticalInterruptCount();
	result->Us = ( now - gBenchStart ) * 1000000 / gBenchFreq;
	result->Vis = vi - gBenchStartVI;
	result->Hz = f32( FramerateLimiter_GetTvFrequencyHz() );
	if( vi != gBenchLastVI ) BenchmarkLine( now );		// The rest since the last whole line
	result->Flips = gBenchTotalFlips;
	result->Rendered = gBenchTotalRendered;
	BenchmarkWriteAverage();
	gBenchEnabled = false;
#ifdef DAEDALUS_GFX_PROFILE
	gGfxProfileOn = false;
#endif
}
#endif

#ifdef DAEDALUS_GFX_PROFILE
void __attribute__((noinline)) GfxProfile_Switch( u32 phase )
{
	const u32 now = sceKernelGetSystemTimeLow();
	gGfxNow.PhaseUs[gGfxPhase] += now - gGfxLastUs;
	gGfxNow.Touches[gGfxPhase]++;
	gGfxNow.Touches[phase]++;
	gGfxPhase = phase;
	gGfxLastUs = now;
}

void GfxProfile_BeginList()
{
	gGfxListActive = gGfxProfileOn && !gFrameskipActive;
	if( !gGfxListActive ) return;

	// Of each two display lists in a row, time one, in random order: both halves then see the same
	// scenes, also in games that send more than one list per frame.
	static bool timed = false;
	if( gGfxSecondOfPair )
	{
		timed = !timed;
	}
	else
	{
		gGfxRandom ^= gGfxRandom << 13; gGfxRandom ^= gGfxRandom >> 17; gGfxRandom ^= gGfxRandom << 5;
		timed = ( gGfxRandom >> 16 ) & 1;
	}
	gGfxSecondOfPair = !gGfxSecondOfPair;

	gGfxPhase = GFX_PARSE;
	gGfxListStartUs = gGfxLastUs = sceKernelGetSystemTimeLow();
	gGfxTiming = timed;
}

void GfxProfile_EndList()
{
	if( !gGfxListActive ) return;
	const u32 now = sceKernelGetSystemTimeLow();
	if( gGfxTiming )
	{
		gGfxNow.PhaseUs[gGfxPhase] += now - gGfxLastUs;
		gGfxNow.TimedLists++;
		gGfxNow.TimedUs += now - gGfxListStartUs;
	}
	else
	{
		gGfxNow.PlainLists++;
		gGfxNow.PlainUs += now - gGfxListStartUs;
	}
	gGfxTiming = gGfxListActive = false;
}
#endif

class CGraphicsPluginImpl : public CGraphicsPlugin
{
	public:
	virtual	~CGraphicsPluginImpl();

		virtual 	bool		Initialise();
		virtual bool		StartEmulation()		{ return true; }
		virtual void		ViStatusChanged()		{}
		virtual void		ViWidthChanged()		{}
		virtual void		ProcessDList();

		virtual void		UpdateScreen();
		virtual void		DrawImageChanged( u32 finished, u32 next, u32 size );
		virtual void		ShowCPUPicture( u32 origin );
		virtual void		DrawCPUBackground( u32 address, u32 width, u32 size );

		virtual void		RomClosed();
};

CGraphicsPluginImpl::~CGraphicsPluginImpl()
{
}


CGraphicsPlugin::~CGraphicsPlugin()
{
}


bool CGraphicsPluginImpl::Initialise()
{
	if(!CreateRenderer())
	{
		return false;
	}

	if(!CTextureCache::Create())
	{
		return false;
	}

	if (!DLParser_Initialise())
	{
		return false;
	}

	return true;
}

#if defined(DAEDALUS_AUTOLOAD) && defined(DAEDALUS_DEBUG_DISPLAYLIST)
bool gAutoloadDumpDisplayList = false;	// set by the DLDUMP command in autoload_input.txt
#endif

void CGraphicsPluginImpl::ProcessDList()
{
#ifdef DAEDALUS_DEBUG_DISPLAYLIST
#ifdef DAEDALUS_AUTOLOAD
	if (gAutoloadDumpDisplayList)
	{
		gAutoloadDumpDisplayList = false;
		DLDebugOutput * output = DLDebug_CreateFileOutput();
		DLParser_Process(kUnlimitedInstructionCount, output);
		delete output;
		return;
	}
#endif
	if (!DLDebugger_Process())
	{
		DLParser_Process();
	}
#else
	DLParser_Process();
#endif
}

#ifdef DAEDALUS_DEBUG_DISPLAYLIST
extern u32 gNumInstructionsExecuted;
extern u32 gNumDListsCulled;
extern u32 gNumRectsClipped;
#endif

// Some games clear their next screen buffer at the end of a frame, before the finished one is on display (WCW/nWo
// Revenge, Chameleon Twist 2). They have two or three of them, we have one: show the picture before it is cleared.
static const u32	kNoShownImage = 0xFFFFFFFF;
static u32			gRecentOrigins[ 4 ];					// Addresses the VI showed lately: tells screen buffers from other images
static u32			gShownEarly = kNoShownImage;			// The screen buffer that was shown before the VI switched to it
static u32			gShownEarlySize = 0;

static bool IsScreenBuffer( u32 address, u32 size )
{
	for( u32 origin : gRecentOrigins )
	{
		if( origin != 0 && origin - address < size )	return true;
	}
	return false;
}

static void ShowPicture();
static void FreeCPUPicture();

void CGraphicsPluginImpl::DrawImageChanged( u32 finished, u32 next, u32 size )
{
	if( next == gShownEarly )	gShownEarly = kNoShownImage;		// It gets a new picture

	if( finished == BaseRenderer::kNoImage || finished == next )	return;
	if( !IsScreenBuffer( next, size ) || !IsScreenBuffer( finished, size ) )	return;

	// In the middle of a display list: the render states stay as they are
	CGraphicsContext::Get()->EndFrame();
	ShowPicture();
	CGraphicsContext::Get()->BeginFrame();
	gRenderer->UpdateScreenImages();

	gShownEarly = finished;
	gShownEarlySize = size;
}

void CGraphicsPluginImpl::UpdateScreen()
{
	//gVblCount++;

	FreeCPUPicture();		// There are graphics tasks now

	static u32		last_origin = 0;
	const u32		current_origin = Memory_VI_GetRegister(VI_ORIGIN_REG) & 0x00FFFFFF;
	if( current_origin == last_origin )	return;
	last_origin = current_origin;

	bool known = false;
	for( u32 origin : gRecentOrigins )	known |= origin == current_origin;
	if( !known )
	{
		static u32 oldest = 0;
		gRecentOrigins[ oldest++ & 3 ] = current_origin;
	}

	if( gShownEarly != kNoShownImage && current_origin - gShownEarly < gShownEarlySize )	return;
	ShowPicture();
}

extern u32 uViWidth, uViHeight;

// Pictures the CPU draws: all of them until a game runs a graphics task, or the background of some
static const u32	kCPUPictureWidth = 512, kCPUPictureHeight = 256;
static u16 *		gCPUPicture = nullptr;

static void FreeCPUPicture()
{
	if( gCPUPicture == nullptr )	return;
	sceGuSync( 0, 0 );
	free( gCPUPicture );
	gCPUPicture = nullptr;
}

// Copy the N64's screen buffer as a PSP texture (red in the low bits). Returns false when there is nothing to show.
static bool CopyCPUPicture( u32 origin, u32 pitch, u32 pixel_size, u32 & width, u32 & height )
{
	const u32 step_x = width > kCPUPictureWidth ? 2 : 1;		// High resolution: every second pixel or line
	const u32 step_y = height > kCPUPictureHeight ? 2 : 1;
	width = std::min( width / step_x, kCPUPictureWidth );
	height = std::min( height / step_y, kCPUPictureHeight );

	if( origin + pitch * pixel_size * height * step_y > gRamSize )	return false;

	if( gCPUPicture == nullptr )
	{
		gCPUPicture = static_cast< u16 * >( memalign( 64, kCPUPictureWidth * kCPUPictureHeight * sizeof( u16 ) ) );
		if( gCPUPicture == nullptr )	return false;
	}

	for( u32 y = 0; y < height; ++y )
	{
		const u32 line = origin + y * step_y * pitch * pixel_size;
		u16 * dst = gCPUPicture + y * kCPUPictureWidth;
		if( pixel_size == 2 )
		{
			const u16 * src = reinterpret_cast< const u16 * >( g_pu8RamBase );
			for( u32 x = 0, at = line / 2; x < width; ++x, at += step_x )
			{
				const u32 c = src[ at ^ 1 ];
				dst[ x ] = 0x8000 | ( c >> 11 ) | ( ( c >> 1 ) & 0x3E0 ) | ( ( c << 9 ) & 0x7C00 );
			}
		}
		else
		{
			const u32 * src = reinterpret_cast< const u32 * >( g_pu8RamBase );
			for( u32 x = 0, at = line / 4; x < width; ++x, at += step_x )
			{
				const u32 c = src[ at ];
				dst[ x ] = 0x8000 | ( c >> 27 ) | ( ( c >> 14 ) & 0x3E0 ) | ( ( c >> 1 ) & 0x7C00 );
			}
		}
	}
	sceKernelDcacheWritebackRange( gCPUPicture, kCPUPictureWidth * height * sizeof( u16 ) );
	return true;
}

void CGraphicsPluginImpl::ShowCPUPicture( u32 origin )
{
	const u32 type = Memory_VI_GetRegister( VI_CONTROL_REG ) & 3;
	const u32 pitch = Memory_VI_GetRegister( VI_WIDTH_REG ) & 0xFFF;
	if( type < 2 || pitch == 0 || Memory_VI_GetRegister( VI_H_START_REG ) == 0 )	return;

	// Called once per VI. A game with one buffer never changes the address.
	static u32 last_origin = 0, last_vi = 0;
	const u32 vis = CPU_GetVerticalInterruptCount() - last_vi;
	if( vis < 2 || ( origin == last_origin && vis < 10 ) )	return;
	last_origin = origin;
	last_vi += vis;

	sceGuSync( 0, 0 );
	gRenderer->SetVIScales();
	u32 width = uViWidth, height = uViHeight;
	if( !CopyCPUPicture( origin, pitch, type == 2 ? 2 : 4, width, height ) )	return;

	gRenderer->BeginScene();
	gRendererPSP->DrawWholeScreen( gCPUPicture, kCPUPictureWidth, kCPUPictureHeight, width, height );
	gRenderer->EndScene();
	ShowPicture();
}

void CGraphicsPluginImpl::DrawCPUBackground( u32 address, u32 width, u32 size )
{
	sceGuSync( 0, 0 );		// The PSP may still be reading the picture before
	u32 w = std::min( uViWidth, width ), h = uViHeight;
	if( CopyCPUPicture( address, width, size, w, h ) )
		gRendererPSP->DrawWholeScreen( gCPUPicture, kCPUPictureWidth, kCPUPictureHeight, w, h );
}

static void ShowPicture()
{
	static bool Old_FrameskipActive = false;
	static bool Older_FrameskipActive =false;

	{
#ifdef DAEDALUS_AUTOLOAD
		extern u32 gAutoloadFlips; gAutoloadFlips++;
#endif
		//printf( "Flip (%08x, %08x)\n", current_origin, last_origin );
		if( gGlobalPreferences.DisplayFramerate )
			UpdateFramerate();

		BenchmarkFlip( !gFrameskipActive );

		const f32 Fsync = FramerateLimiter_GetSync();

		//Calc sync rates for audio and game speed //Corn
		const f32 inv_Fsync = 1.0f / Fsync;
		gSoundSync = (u32)(44100.0f * inv_Fsync);
		gVISyncRate = (u32)(1500.0f * inv_Fsync);
		if( gVISyncRate > 4000 ) gVISyncRate = 4000;
		else if ( gVISyncRate < 1500 ) gVISyncRate = 1500;

		if(!gFrameskipActive)
		{
			if( gGlobalPreferences.DisplayFramerate )
			{
				pspDebugScreenSetTextColor( 0xffffffff );
				pspDebugScreenSetBackColor(0);
				pspDebugScreenSetXY(0, 0);

#ifdef DAEDALUS_DEBUG_DISPLAYLIST
				pspDebugScreenPrintf( "Dlist[%d] Cull[%d] | Tris[%d] Cull[%d] | Rect[%d] Clip[%d] ", gNumInstructionsExecuted, gNumDListsCulled, gRenderer->GetNumTrisRendered(), gRenderer->GetNumTrisClipped(), gRenderer->GetNumRect(), gNumRectsClipped);
#else
				pspDebugScreenPrintf( "FPS[%#.1f] VB[%d/%d] Sync[%#.1f%%]   ", gCurrentFramerate, u32( Fsync * f32( FramerateLimiter_GetTvFrequencyHz() ) ), FramerateLimiter_GetTvFrequencyHz(), Fsync * 100.0f );
#endif
			}
			if( gGlobalPreferences.BatteryWarning )
			{
				battery_warning();
			}
			if(gTakeScreenshot)
			{
				CGraphicsContext::Get()->DumpNextScreen();
				gTakeScreenshot = false;
			}

			{ BENCH_SCOPE( BENCH_PRESENT ); CGraphicsContext::Get()->UpdateFrame( false ); }
			HandleEndOfFrame();
		}

		static u32 current_frame = 0;
		current_frame++;


		Older_FrameskipActive = Old_FrameskipActive;
		Old_FrameskipActive = gFrameskipActive;

		switch(gFrameskipValue)
		{
		case FV_DISABLED:
			gFrameskipActive = false;
			break;
		case FV_AUTO1:
			if(!Old_FrameskipActive && (Fsync < 0.965f)) gFrameskipActive = true;
			else gFrameskipActive = false;
			break;
		case FV_AUTO2:
			if((!Old_FrameskipActive | !Older_FrameskipActive) && (Fsync < 0.965f)) gFrameskipActive = true;
			else gFrameskipActive = false;
			break;
		default:
			gFrameskipActive = (current_frame % (gFrameskipValue - 1)) != 0;
			break;
		}
	}
}

void CGraphicsPluginImpl::RomClosed()
{
	#ifdef DAEDALUS_DEBUG_CONSOLE
	DBGConsole_Msg(0, "Finalising PSPGraphics");
	#endif
	BenchmarkRomClosed();
	FreeCPUPicture();
	DLParser_Finalise();
	CTextureCache::Destroy();
	DestroyRenderer();
}

class std::unique_ptr<CGraphicsPlugin>	CreateGraphicsPlugin()
{
	DBGConsole_Msg( 0, "Initialising PSP Graphics Plugin" );
	auto plugin = std::make_unique<CGraphicsPluginImpl>();
	if (!plugin->Initialise())
	{
		plugin = nullptr;
	}

	return plugin;
}