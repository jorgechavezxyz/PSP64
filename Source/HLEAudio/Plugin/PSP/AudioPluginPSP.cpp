/*
Copyright (C) 2003 Azimer
Copyright (C) 2001,2006 StrmnNrmn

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

//
//	N.B. This source code is derived from Azimer's Audio plugin (v0.55?)
//	and modified by StrmnNrmn to work with Daedalus PSP. Thanks Azimer!
//	Drop me a line if you get chance :)
//


#include "Base/Types.h"
#include <stdio.h>
#include <new>

#include <pspkernel.h>
#include <pspaudiolib.h>
#include <pspaudio.h>

#include "Interface/ConfigOptions.h"
#include "Core/CPU.h"
#include "Core/Interrupt.h"
#include "Core/Memory.h"
#include "Core/ROM.h"
#include "Core/RSP_HLE.h"
#include "Debug/DBGConsole.h"
#include "HLEAudio/HLEAudioInternal.h"
#include "HLEAudio/AudioBuffer.h"
#include "HLEAudio/AudioPlugin.h"
// #include "SysPSP/Utility/JobManager.h"
#include "SysPSP/Utility/CacheUtil.h"
// #include "SysPSP/Utility/JobManager.h"
#include "Utility/FramerateLimiter.h"
#include "System/Thread/Thread.h"

#ifdef DAEDALUS_PSP_USE_ME

#include "SysPSP/PRX/MediaEngine/me.h"
#include <pspiofilemgr.h>
#include "SysPSP/Utility/ModulePSP.h"

EMediaEngineState gMediaEngineState {MES_NOT_STARTED};
const char * gMediaEngineError {""};

static bool MediaEngineFailed( const char * reason )
{
	gMediaEngineState = MES_FAILED;
	gMediaEngineError = reason;
	return false;
}

volatile me_struct *mei;

// Runs on the Media Engine: the probe task and the audio task.
static int MEProbeTask(int param) { return param + 1; }
static int MEAudioTask(int) { Audio_Ucode(); return 0; }

// The ME may not run at all (PPSSPP does not emulate it; a failed reset). Give it 100ms to
// run a trivial task, otherwise audio stays on the main CPU.
static bool ProbeMediaEngine()
{
	sceKernelDcacheWritebackInvalidateAll();
	if (BeginME(mei, (int)&MEProbeTask, 41, -1, NULL, -1, NULL) < 0)
		return false;
	for (int i = 0; i < 100 && !CheckME(mei); ++i)
		sceKernelDelayThread(1000);
	return CheckME(mei) && mei->result == 42;
}

#ifdef DAEDALUS_AUTOLOAD
// Test harness: number of audio tasks the Media Engine ran (logged by main.cpp)
u32 gAutoloadMETasks = 0;
#endif

// PPSSPP has no Media Engine: starting it there is an invalid memory access. A real PSP has no such device.
static bool RunsInPPSSPP()
{
	u32 answer = 0;
	return sceIoDevctl( "kemulator:", 3, nullptr, 0, &answer, sizeof( answer ) ) >= 0 && answer == 1;
}

// Returns true if the Media Engine is running. A failed start is not retried.
bool InitialiseMediaEngine()
{
	if ( gMediaEngineState == MES_NOT_STARTED )
	{
		if( RunsInPPSSPP() )
			return MediaEngineFailed( "PPSSPP has none" );

		if( CModule::Load("Plugins/mediaengine.prx") < 0 )
			return MediaEngineFailed( "mediaengine.prx not loaded" );

		mei = (volatile struct me_struct *)malloc_64(sizeof(struct me_struct));
		if( mei == nullptr )
			return MediaEngineFailed( "out of memory" );
		mei = (volatile struct me_struct *)(make_uncached_ptr(mei));
		sceKernelDcacheWritebackInvalidateAll();

		if (!AudioME_SectionIsolated())
		{
			printf("Audio state not cache-line isolated: Media Engine not used\n");
			return MediaEngineFailed( "bad build" );
		}
		if (InitME(mei) == 0 && ProbeMediaEngine())
		{
			gMediaEngineState = MES_RUNNING;
			return true;
		}
		// The ME did not run the probe task: leave it in reset, audio stays on the main CPU.
		KillME(mei);
		#ifdef DAEDALUS_DEBUG_CONSOLE
		printf(" Couldn't initialize MediaEngine Instance\n");
		#endif
		return MediaEngineFailed( "no answer" );
	}
	return gMediaEngineState == MES_RUNNING;
}

#endif

static const u32	kOutputFrequency = 44100;


static bool audio_open = false;


// Room for whole blocks from the game (32KB of memory)
static const u32	kAudioBufferSize = 1024 * 8;
// Most samples waiting to be played, 70ms. It is the sound delay, and the longest frame that
// leaves no gap: pspaudiolib takes 1024 at a time, so 2048 was too few.
static const u32	kAudioQueueLimit = 1024 * 3;


class AudioPluginPSP : public CAudioPlugin
{
public:

 AudioPluginPSP();
	virtual ~AudioPluginPSP();
	virtual bool			StartEmulation();
	virtual void			StopEmulation();

	virtual void			DacrateChanged( int system_type );
	virtual void			LenChanged();
	virtual u32				ReadLength() {return 0;}
	virtual EProcessResult	ProcessAList();
	virtual bool			IsTaskRunning();
	virtual void			FinishTask();

	//virtual void SetFrequency(u32 frequency);
	virtual void AddBuffer( u8 * start, u32 length);
	virtual void FillBuffer( Sample * buffer, u32 num_samples);

	virtual void StopAudio();
	virtual void StartAudio();

public:
  CAudioBuffer *		mAudioBufferUncached;

private:
	CAudioBuffer * mAudioBuffer;
	bool mTaskOnME = false;
	bool mAudioInitialised = false;
	u32 mTaskStartUs = 0;
	bool mKeepRunning;
	bool mExitAudioThread;
	u32 mFrequency;
	s32 mAudioThread;
	s32 mSemaphore;
//	u32 mBufferLenMs;
};

static AudioPluginPSP * ac;

void AudioPluginPSP::FillBuffer(Sample * buffer, u32 num_samples)
{
	sceKernelWaitSema( mSemaphore, 1, nullptr );

	mAudioBufferUncached->Drain( buffer, num_samples );

	sceKernelSignalSema( mSemaphore, 1 );
}


EAudioPluginMode gAudioPluginEnabled( APM_DISABLED );


AudioPluginPSP::AudioPluginPSP()
:mKeepRunning (false)
//: mAudioBuffer( kAudioBufferSize )
, mFrequency( 44100 )
,	mSemaphore( sceKernelCreateSema( "AudioPluginPSP", 0, 1, 1, nullptr ) )
//, mAudioThread ( kInvalidThreadHandle )
//, mKeepRunning( false )
//, mBufferLenMs ( 0 )
{
	// Allocate audio buffer with malloc_64 to avoid cached/uncached aliasing
	void * mem = malloc_64( sizeof( CAudioBuffer ) );
	mAudioBuffer = new( mem ) CAudioBuffer( kAudioBufferSize );
	mAudioBuffer->SetQueueLimit( kAudioQueueLimit );
  mAudioBufferUncached = (CAudioBuffer*)make_uncached_ptr(mem);
	// Ideally we could just invalidate this range?
	dcache_wbinv_range_unaligned( mAudioBuffer, mAudioBuffer + 1 );

	// The Media Engine is started by the first asynchronous audio task (ProcessAList), so
	// starting a game with audio off or synchronous never touches it.
}

AudioPluginPSP::~AudioPluginPSP( )
{
	mAudioBuffer->~CAudioBuffer();
  free(mAudioBuffer);
	// The semaphore and pspaudiolib were already released by StopEmulation
}

bool		AudioPluginPSP::StartEmulation()
{
	return true;
}


void	AudioPluginPSP::StopEmulation()
{
    FinishTask();
    Audio_Reset();
  	StopAudio();
	// End the audio threads first: they use the buffer and the semaphore. pspaudiolib is only
	// running if the game played sound (ending it otherwise acts on threads that don't exist).
	if( mAudioInitialised )
	{
		pspAudioEndPre();
		sceKernelDelayThread(100000);
		pspAudioEnd();
		mAudioInitialised = false;
	}
	if( mSemaphore >= 0 )
	{
		sceKernelDeleteSema(mSemaphore);
		mSemaphore = -1;
	}


}

void	AudioPluginPSP::DacrateChanged( int system_type )
{
u32 clock = (system_type == ST_NTSC) ? VI_NTSC_CLOCK : VI_PAL_CLOCK;
u32 dacrate = Memory_AI_GetRegister(AI_DACRATE_REG);
// 14-bit register; the mask also keeps a garbage value from dividing by zero (a trap on the PSP)
u32 frequency = clock / ((dacrate & 0x3FFF) + 1);

#ifdef DAEDALUS_DEBUG_CONSOLE
DBGConsole_Msg(0, "Audio frequency: %d", frequency);
#endif
mFrequency = frequency;
}


void	AudioPluginPSP::LenChanged()
{
	if( gAudioPluginEnabled > APM_DISABLED )
	{
		u32 address = Memory_AI_GetRegister(AI_DRAM_ADDR_REG) & 0xFFFFF8;
		u32	length = Memory_AI_GetRegister(AI_LEN_REG) & 0x3FFF8;	// 18 bits, whole doublewords

		if( address < gRamSize && length <= gRamSize - address )
			AddBuffer( g_pu8RamBase + address, length );
	}
	else
	{
		StopAudio();
	}
}


#ifdef DAEDALUS_PSP_USE_ME
// An audio task normally takes a few ms. If the ME has not finished after this long it has
// hung (it has no exception handler): stop using it, audio carries on on the main CPU.
static const u32 kMETaskTimeoutUs = 500 * 1000;
#endif

bool AudioPluginPSP::IsTaskRunning()
{
#ifdef DAEDALUS_PSP_USE_ME
	if (!mTaskOnME || CheckME(mei))
		return false;
	if (sceKernelGetSystemTimeLow() - mTaskStartUs < kMETaskTimeoutUs)
		return true;
	KillME(mei);
	return MediaEngineFailed( "stopped responding" );
#else
	return false;
#endif
}

void AudioPluginPSP::FinishTask()
{
#ifdef DAEDALUS_PSP_USE_ME
	if (!mTaskOnME)
		return;
	while (IsTaskRunning())
		;
	mTaskOnME = false;
	// The ME wrote RDRAM uncached and wrote its cache back: drop stale lines here.
	sceKernelDcacheWritebackInvalidateAll();
#endif
}

EProcessResult	AudioPluginPSP::ProcessAList()
{
	Memory_SP_SetRegisterBits(SP_STATUS_REG, SP_STATUS_HALT);

	EProcessResult	result = PR_NOT_STARTED;

	switch( gAudioPluginEnabled )
	{
		case APM_DISABLED:
			result = PR_COMPLETED;
			break;
		case APM_ENABLED_ASYNC:
#ifdef DAEDALUS_PSP_USE_ME
			if (InitialiseMediaEngine())
			{
				// Run the task on the Media Engine; the RSP reports it done once the ME has
				// finished (RSP_HLE_SPEvent -> IsTaskRunning/FinishTask), like the real RSP
				// running alongside the CPU. The ME reads and writes RDRAM uncached, its own
				// state lives in the audiome section (HLEAudio/AudioMEShared.h).
				if (mTaskOnME)
					FinishTask();		// shouldn't happen: the RSP was restarted while busy
				gAudioRdram = (u8 *)make_uncached_ptr(g_pu8RamBase);
				sceKernelDcacheWritebackAll();	// alist, samples and audio state for the ME
				if (BeginME(mei, (int)&MEAudioTask, 0, -1, NULL, -1, NULL) == 0)
				{
#ifdef DAEDALUS_AUTOLOAD
					++gAutoloadMETasks;
#endif
					mTaskOnME = true;
					mTaskStartUs = sceKernelGetSystemTimeLow();
					result = PR_STARTED;
					break;
				}
			}
#endif
			gAudioRdram = g_pu8RamBase;
			Audio_Ucode();
			result = PR_COMPLETED;
			break;
		case APM_ENABLED_SYNC:
			gAudioRdram = g_pu8RamBase;
			Audio_Ucode();
			result = PR_COMPLETED;
			break;
	}

	return result;
}


void audioCallback( void * buf, unsigned int length, void * userdata )
{
	AudioPluginPSP * ac( reinterpret_cast< AudioPluginPSP * >( userdata ) );

	ac->FillBuffer( reinterpret_cast< Sample * >( buf ), length );
}


void AudioPluginPSP::StartAudio()
{
	if (mKeepRunning)
		return;

	mKeepRunning = true;

	ac = this;


	if( !mAudioInitialised )
	{
		if( pspAudioInit() < 0 )
		{
			// No free audio channel or thread: carry on without sound
			mKeepRunning = false;
			return;
		}
		mAudioInitialised = true;
	}
	pspAudioSetChannelCallback( 0, audioCallback, this );

	// Everything OK
	audio_open = true;
}

#ifdef DAEDALUS_AUTOLOAD
// Test harness: hash of every AI buffer the game plays (logged by main.cpp)
u32 gAutoloadAIHash = 2166136261u;
u32 gAutoloadAIBytes = 0;
u32 gAutoloadAudioGaps[3] = {};	// gaps, samples of silence in them, ms slept on a full queue
#endif

void AudioPluginPSP::AddBuffer( u8 *start, u32 length )
{
	if (length == 0)
		return;
#ifdef DAEDALUS_AUTOLOAD
	for (u32 i = 0; i < length; ++i)
		gAutoloadAIHash = (gAutoloadAIHash ^ start[i]) * 16777619u;
	gAutoloadAIBytes += length;
#endif

	if (!mKeepRunning)
		StartAudio();
	// Nothing drains the buffer if pspaudiolib could not start: filling it would spin forever
	if (!mKeepRunning)
		return;

	u32 num_samples = length / sizeof( Sample );

	mAudioBufferUncached->SetRateMatch( gAudioRateMatch );
	mAudioBufferUncached->AddSamples( reinterpret_cast< const Sample * >( start ), num_samples, mFrequency, kOutputFrequency );
#ifdef DAEDALUS_AUTOLOAD
	gAutoloadAudioGaps[0] = mAudioBufferUncached->mGaps;
	gAutoloadAudioGaps[1] = mAudioBufferUncached->mGapSamples;
	gAutoloadAudioGaps[2] = mAudioBufferUncached->mSleptMs;
#endif
}

void AudioPluginPSP::StopAudio()
{
	if (!mKeepRunning)
		return;

	mKeepRunning = false;

	audio_open = false;
}

std::unique_ptr<CAudioPlugin> CreateAudioPlugin()
{
	return std::make_unique<AudioPluginPSP>();
}