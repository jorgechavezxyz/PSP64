/*
Copyright (C) 2005 StrmnNrmn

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
#include "DynaRec/CodeBufferManager.h"
#include "Utility/MathUtil.h"
#include "CodeGeneratorPSP.h"

#include <malloc.h>
#include <psputils.h>
#include <psputilsforkernel.h>

extern u32 PSP_GetLargestFreeBlock();
extern "C" { void _DaedalusICacheInvalidate( const void * address, u32 length ); }

struct SCodeBuffer
{
	u8	*						mpBuffer;
	u32							mBufferPtr;
	u32							mBufferSize;
	u32							mRingStart;		// The code below stays until Reset()
	u32							mBlockStart;
	bool						mWrapped;		// The oldest block is ahead of the write position

	SCodeBuffer()
		:	mpBuffer( nullptr )
		,	mBufferPtr( 0 )
		,	mBufferSize( 0 )
		,	mRingStart( 0 )
		,	mBlockStart( 0 )
		,	mWrapped( false )
	{
	}

	bool	Initialise( u32 size)
	{
		mBufferPtr = 0;
		mBufferSize = size;
		mpBuffer = static_cast< u8 * >( memalign( 64, size ) );
		if( mpBuffer == nullptr )
		{
			mBufferSize = 0;
			return false;
		}

		// Code is written through the uncached mirror. Drop any dirty data cache lines left from
		// this memory's previous use, or they are written back over the generated code later.
		sceKernelDcacheWritebackInvalidateRange( mpBuffer, size );
		return true;
	}

	void	Finalise()
	{
		if (mpBuffer != nullptr)
		{
			sceKernelIcacheInvalidateRange( mpBuffer, mBufferSize );
			free( mpBuffer );
			mpBuffer = nullptr;
		}
		mBufferPtr = 0;
		mBufferSize = 0;
	}

	void	Reset()
	{
		mBufferPtr = 0;
		mRingStart = 0;
		mBlockStart = 0;
		mWrapped = false;
	}

	// The buffer is used as a ring. Blocks are written in the same order in which they are thrown away, so if the
	// oldest one is ahead of the write position everything up to it is free, and otherwise the end and the start are.
	bool	MakeRoom( bool any_block, u32 oldest, u32 room )
	{
		const u32	next( AlignPow2( mBufferPtr, 64 ) );
		if( !any_block || oldest < next )	mWrapped = false;
		if( mWrapped )	return oldest - next >= room;
		// The start has to be free before the end is reached, or a lot goes at once
		const u32	at_end( mBufferSize - next );
		const u32	at_start( any_block ? oldest - mRingStart : mBufferSize - mRingStart );
		if( at_end >= room )	return at_end + at_start >= 2 * room;
		if( at_start < room )	return false;
		mBufferPtr = mRingStart;
		mWrapped = any_block;
		return true;
	}

	u8 *	StartNewBlock()
	{
		// Round up to 64 byte boundary - i.e. one cache line
		u8 *	p_rounded( (u8*)AlignPow2( (u32)(mpBuffer + mBufferPtr), 64 ) );
		mBufferPtr = p_rounded - mpBuffer;
		mBlockStart = mBufferPtr;

		// This is a bit of a hack. We assume that no single entry will generate more than
		// 32k of storage. If there appear to be problems with this assumption, this
		// value can be enlarged
		#ifdef DAEDALUS_ENABLE_ASSERTS
		DAEDALUS_ASSERT( mBufferPtr + 32768 <= mBufferSize, "Out of memory for dynamic recompiler" );
		#endif
		return mpBuffer + mBufferPtr;
	}

	void	Consume( const u8 * p_base, u32 used_size )
	{
		//	DAEDALUS_ASSERT( AlignPow2( (u32)p_base, 64 ) == (u32)p_base, "Base ptr is not aligned" );
		const u8 * p_lower( RoundPointerDown( p_base, 64 ) );
		const u8 * p_upper( RoundPointerUp( p_base + used_size, 64 ) );
		const u32  size( p_upper - p_lower);

		//sceKernelIcacheInvalidateRange( p_lower, size );
		//sceKernelIcacheClearAll();

		if( size > 0 )
		{
			_DaedalusICacheInvalidate( p_lower, size );
		}

		mBufferPtr += used_size;
	}

};



class CCodeBufferManagerPSP : public CCodeBufferManager
{
public:
	CCodeBufferManagerPSP()
	{
	}

	virtual bool				Initialise();
	virtual void				Reset();
	virtual void				Finalise();

	virtual std::shared_ptr<CCodeGenerator>	StartNewBlock();
	virtual u32					FinaliseCurrentBlock();
	virtual bool				IsNearlyFull() const
	{
		return mPrimaryBuffer.mBufferPtr + kRoom > mPrimaryBuffer.mBufferSize ||
			   mSecondaryBuffer.mBufferPtr + kRoom > mSecondaryBuffer.mBufferSize;
	}

	virtual bool				CanReuse() const						{ return true; }
	virtual void				GetLastBlock( u32 start[2] ) const
	{
		start[0] = mPrimaryBuffer.mBlockStart;
		start[1] = mSecondaryBuffer.mBlockStart;
	}
	virtual void				GetEnd( u32 end[2] ) const
	{
		end[0] = mPrimaryBuffer.mBufferPtr;
		end[1] = mSecondaryBuffer.mBufferPtr;
	}
	virtual void				KeepUpTo( const u32 end[2] )
	{
		mPrimaryBuffer.mRingStart = AlignPow2( end[0], 64 );
		mSecondaryBuffer.mRingStart = AlignPow2( end[1], 64 );
	}
	virtual bool				MakeRoom( const u32 * p_oldest, u32 extra )
	{
		// Both, not only until the first one that has none
		const bool	primary( mPrimaryBuffer.MakeRoom( p_oldest != nullptr, p_oldest != nullptr ? p_oldest[0] : 0, kRoom + extra ) );
		const bool	secondary( mSecondaryBuffer.MakeRoom( p_oldest != nullptr, p_oldest != nullptr ? p_oldest[1] : 0, kRoom + extra ) );
		return primary && secondary;
	}

private:
	static const u32			kRoom = 256 * 1024;		// For the largest fragment (1500 instructions), with a margin

	SCodeBuffer					mPrimaryBuffer;
	SCodeBuffer					mSecondaryBuffer;

private:
	CAssemblyBuffer				mAssemblyBufferA;
	CAssemblyBuffer				mAssemblyBufferB;
};


//

std::shared_ptr<CCodeBufferManager> CCodeBufferManager::Create()
{
	return std::make_shared<CCodeBufferManagerPSP>();
}


//

bool	CCodeBufferManagerPSP::Initialise()
{
#ifdef DAEDALUS_DEBUG_DYNAREC
	//Use 2MB for each code buffer. When debugging dynarec, additional spare memory is needed for storing info from dynarec.
	return mPrimaryBuffer.Initialise( 2 * 1024 * 1024 ) &&
		   mSecondaryBuffer.Initialise( 2 * 1024 * 1024 );
#else
	// PSP-1000, or no high memory: 6MB would leave too little for the game, and long sessions would run out.
	// When it is full only the oldest code goes.
	if( PSP_GetLargestFreeBlock() < 32 * 1024 * 1024 )
	{
		return mPrimaryBuffer.Initialise( 1536 * 1024 ) &&
			   mSecondaryBuffer.Initialise( 2560 * 1024 );
	}
	// 6MB. The second one, for the slow paths and the branch handlers, fills 1.6 times as fast
	return mPrimaryBuffer.Initialise( 2304 * 1024 ) &&
		   mSecondaryBuffer.Initialise( 3840 * 1024 );
#endif
}


//

void	CCodeBufferManagerPSP::Reset()
{
	mPrimaryBuffer.Reset();
	mSecondaryBuffer.Reset();
}


//

void	CCodeBufferManagerPSP::Finalise()
{
	mPrimaryBuffer.Finalise();
	mSecondaryBuffer.Finalise();
}


//

std::shared_ptr<CCodeGenerator>  CCodeBufferManagerPSP::StartNewBlock()
{
	u8 * primary( mPrimaryBuffer.StartNewBlock() );
	u8 * secondary( mSecondaryBuffer.StartNewBlock() );

	mAssemblyBufferA.SetBuffer( primary );
	mAssemblyBufferB.SetBuffer( secondary );
	return std::make_shared<CCodeGeneratorPSP>( &mAssemblyBufferA, &mAssemblyBufferB );
}


//

u32 CCodeBufferManagerPSP::FinaliseCurrentBlock()
{
	const u8 *		p_base_a( mAssemblyBufferA.GetStartAddress().GetTargetU8P() );
	u32				main_block_size_a( mAssemblyBufferA.GetSize() );

	mPrimaryBuffer.Consume( p_base_a, main_block_size_a );

	const u8 *		p_base_b( mAssemblyBufferB.GetStartAddress().GetTargetU8P() );
	u32				main_block_size_b( mAssemblyBufferB.GetSize() );

	mSecondaryBuffer.Consume( p_base_b, main_block_size_b );

	return main_block_size_a;
}
