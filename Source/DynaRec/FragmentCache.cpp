/*
Copyright (C) 2006 StrmnNrmn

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


#include <stdio.h>
#include <algorithm>
#include <cstring>
#include <fstream>

#include "DynaRec/AssemblyUtils.h"
#include "DynaRec/CodeBufferManager.h"
#include "DynaRec/DynaRecProfile.h"
#include "DynaRec/Fragment.h"
#include "DynaRec/FragmentCache.h"
#include "DynaRec/IndirectExitMap.h"
#include "Debug/DBGConsole.h"
#include "Utility/BenchTimers.h"
#include "Utility/Profiler.h"


//Define to show hash table statistics cache hit/miss
//#define HASH_TABLE_STATS

using namespace AssemblyUtils;

//*************************************************************************************
//
//*************************************************************************************
CFragmentCache::CFragmentCache()
:	mMemoryUsage( 0 )
,	mInputLength( 0 )
,	mOutputLength( 0 )
,	mCachedFragmentAddress( 0 )
,	mpCachedFragment( nullptr )
{
	std::memset( mpCacheHashTable.data(), 0, mpCacheHashTable.size() * sizeof(mpCacheHashTable[0]));
	IndirectExitMap_ForgetTargets();

	mFragments.reserve( 2000 );

	mpCodeBufferManager = CCodeBufferManager::Create();
	if(mpCodeBufferManager != nullptr)
	{
		mpCodeBufferManager->Initialise();
	}
}

//*************************************************************************************
//
//*************************************************************************************
CFragmentCache::~CFragmentCache()
{
	Clear();

	mpCodeBufferManager->Finalise();
}

//*************************************************************************************
//
//*************************************************************************************
#ifdef DAEDALUS_DEBUG_DYNAREC
CFragment * CFragmentCache::LookupFragment( u32 address ) const
{
	DAEDALUS_PROFILE( "CFragmentCache::LookupFragment" );

	if( address != mCachedFragmentAddress )
	{
		mCachedFragmentAddress = address;

		// check if in hash table
		u32 ix = MakeHashIdx( address );

		if ( address != mpCacheHashTable[ix].addr )
		{
			mpCachedFragment = FindFragment( address );

			// put in hash table
			mpCacheHashTable[ix].addr = address;
			mpCacheHashTable[ix].ptr = (uintptr_t)mpCachedFragment;
		}
		else
		{
			mpCachedFragment = (CFragment *)mpCacheHashTable[ix].ptr;
		}
	}

	CFragment * p = mpCachedFragment;

	DYNAREC_PROFILE_LOGLOOKUP( address, p );

	return p;
}
#endif
//*************************************************************************************
//
//*************************************************************************************
CFragment * CFragmentCache::LookupFragmentQ( u32 address ) const
{
	#ifdef DAEDALUS_DEBUG_DYNAREC
	DAEDALUS_PROFILE( "CFragmentCache::LookupFragmentQ" );
	#endif
#ifdef HASH_TABLE_STATS
	static u32 hit=0, miss=0;
#endif
	if( address != mCachedFragmentAddress )
	{
		mCachedFragmentAddress = address;

		// check if in hash table
		u32 ix = MakeHashIdx( address );

		if ( address != mpCacheHashTable[ix].addr )
		{
#ifdef HASH_TABLE_STATS
			miss++;
#endif
			mpCachedFragment = FindFragment( address );

			// put in hash table
			mpCacheHashTable[ix].addr = address;
			mpCacheHashTable[ix].ptr = reinterpret_cast< uintptr_t >( mpCachedFragment );
		}
		else
		{
#ifdef HASH_TABLE_STATS
			hit++;
#endif
			mpCachedFragment = reinterpret_cast< CFragment * >( mpCacheHashTable[ix].ptr );
		}

#ifdef HASH_TABLE_STATS
		if(miss+hit==10000)
		{
			printf("Hit[%d]  Miss[%d]\n", hit, miss);
			miss=hit=0;
		}
#endif
	}

	return mpCachedFragment;
}

CFragment * CFragmentCache::FindFragment( u32 address ) const
{
	const FragmentVec::const_iterator	sorted_end( mFragments.begin() + mSortedCount );
	const FragmentVec::const_iterator	it( std::lower_bound( mFragments.begin(), sorted_end, SFragmentEntry( address, nullptr ) ) );
	if( it != sorted_end && it->Address == address )	return it->Fragment;
	for( FragmentVec::const_iterator n = sorted_end; n != mFragments.end(); ++n )
	{
		if( n->Address == address )	return n->Fragment;
	}
	return nullptr;
}

void CFragmentCache::SortFragments()
{
	if( mSortedCount == mFragments.size() )	return;
	FragmentVec	sorted( mFragments.begin() + mSortedCount, mFragments.end() );
	std::sort( sorted.begin(), sorted.end() );

	// Merge from the back, so that it needs no second list
	u32	out( mFragments.size() ), old( mSortedCount ), next( sorted.size() );
	while( next > 0 )
	{
		if( old > 0 && sorted[ next - 1 ] < mFragments[ old - 1 ] )	mFragments[ --out ] = mFragments[ --old ];
		else														mFragments[ --out ] = sorted[ --next ];
	}
	mSortedCount = mFragments.size();
}

//*************************************************************************************
//
//*************************************************************************************
void CFragmentCache::InsertFragment( CFragment * p_fragment )
{
	u32		fragment_address( p_fragment->GetEntryAddress() );

	mCacheCoverage.ExtendCoverage( fragment_address, p_fragment->GetInputLength() );

	#ifdef DAEDALUS_ENABLE_ASSERTS
	DAEDALUS_ASSERT( FindFragment( fragment_address ) == nullptr, "A fragment with this address already exists" );
	#endif
	mFragments.push_back( SFragmentEntry( fragment_address, p_fragment ) );
	if( mFragments.size() - mSortedCount > kMaxUnsorted )	SortFragments();

	// Update the hash table (it stores failed lookups now, so we need to be sure to purge any stale entries in there
	u32 ix {MakeHashIdx( fragment_address )};
	mpCacheHashTable[ix].addr = fragment_address;
	mpCacheHashTable[ix].ptr = reinterpret_cast< uintptr_t >( p_fragment );
	if( mCachedFragmentAddress == fragment_address )
	{
		mpCachedFragment = p_fragment;
	}

	// Process any jumps for this before inserting new ones
	JumpMap::iterator	jump_it( mJumpMap.find( fragment_address ) );
	if( jump_it != mJumpMap.end() )
	{
		const JumpList &		jumps( jump_it->second );
		for( JumpList::const_iterator it = jumps.begin(); it != jumps.end(); ++it )
		{
			//DBGConsole_Msg( 0, "Inserting [R%08x], patching jump at %08x ", address, (*it) );
			LinkJump( fragment_address, (*it), p_fragment->GetEntryTarget() );
		}

		// All patched - clear
		mJumpMap.erase( jump_it );
	}

	// Finally register any links that this fragment may have
	const FragmentPatchList &	patch_list( p_fragment->GetPatchList() );
	for( FragmentPatchList::const_iterator it = patch_list.begin(); it != patch_list.end(); ++it )
	{
		u32				target_address( it->Address );
		CJumpLocation	jump( it->Jump );

	#ifdef DAEDALUS_ENABLE_ASSERTS
		DAEDALUS_ASSERT( jump.IsSet(), "No exit jump?" );
		#endif

#ifdef DAEDALUS_DEBUG_DYNAREC
		CFragment * p_fragment( LookupFragment( target_address ) );
#else
		CFragment * p_fragment( LookupFragmentQ( target_address ) );
#endif
		if( p_fragment != nullptr )
		{
			LinkJump( target_address, jump, p_fragment->GetEntryTarget() );

	#ifdef DAEDALUS_ENABLE_ASSERTS
			DAEDALUS_ASSERT( mJumpMap.find( target_address ) == mJumpMap.end(), "Jump map still contains an entry for this" );
			#endif
		}
		else if( target_address != u32(~0) )
		{
			// Store the address for later processing
			mJumpMap[ target_address ].push_back( jump );
		}
	}

	// The patch list is kept: ParkAll() and Unpark() need it to link the fragment again

	if( p_fragment->GetBlockNumber() == 0 )		// New: its block is the last one written
	{
		SCodeBlock	block { p_fragment, {} };
		mpCodeBufferManager->GetLastBlock( block.Start );
		mBlocks.push_back( block );
		p_fragment->SetBlockNumber( mFirstBlockNumber + mBlocks.size() - 1 );
	}

	// For simulation only
	p_fragment->SetCache( this );

	AddMapped( p_fragment );
	mMemoryUsage += p_fragment->GetMemoryUsage();
	mInputLength += p_fragment->GetInputLength();
	mOutputLength += p_fragment->GetOutputLength();

#ifdef DAEDALUS_DEBUG_CONSOLE
	if((mFragments.size() % 100) == 0)
	{
		u32		expansion = 1;
		if(mInputLength > 0)
		{
			expansion = (100 * mOutputLength) / mInputLength;
		}
		DBGConsole_Msg( 0, "Dynarec: %d fragments, %dKB (i:o %d:%d = %d%%)",
			mFragments.size(), mMemoryUsage / 1024, mInputLength / 1024, mOutputLength / 1024, expansion );
	}
#endif
}

//*************************************************************************************
//
//*************************************************************************************
void CFragmentCache::Clear()
{
#ifdef DAEDALUS_DEBUG_CONSOLE
	if(CDebugConsole::IsAvailable())
	{
		DBGConsole_Msg( 0, "Clearing fragment cache of %d fragments", mFragments.size() );
	}
#endif
	// Clear out all the framents
	for(FragmentVec::iterator it = mFragments.begin(); it != mFragments.end(); ++it)
	{
		delete it->Fragment;
	}

	for( const SFragmentEntry & entry : mParked )
	{
		delete entry.Fragment;
	}
	mParked.clear();
	mParkedCount = 0;
	mMappedPages.clear();

	mFragments.erase( mFragments.begin(), mFragments.end() );
	mSortedCount = 0;
	mMemoryUsage = 0;
	mInputLength = 0;
	mOutputLength = 0;
	mCachedFragmentAddress = 0;
	mpCachedFragment = nullptr;
	std::memset( mpCacheHashTable.data(), 0, mpCacheHashTable.size() * sizeof(mpCacheHashTable[0]));
	IndirectExitMap_ForgetTargets();
	mJumpMap.clear();
	mLinkedJumps.clear();

	mCacheCoverage.Reset();

	mBlocks.clear();
	mFirstBlockNumber = 1;
	mBlocksReused = false;
	mpCodeBufferManager->Reset();
}

//*************************************************************************************
//
//*************************************************************************************
bool CFragmentCache::ShouldInvalidateOnWrite( u32 address, u32 length ) const
{
	return mCacheCoverage.IsCovered( address, length );
}

//*************************************************************************************
//	Patch a fragment exit to jump straight to another fragment, remembering the original
//	instruction so the link can be undone if the target is invalidated.
//*************************************************************************************
void CFragmentCache::LinkJump( u32 target_address, CJumpLocation jump, CCodeLabel target )
{
	SLinkedJump linked { jump, ReadJumpOp( jump ) };
	if( PatchJumpLongAndFlush( jump, target ) )
	{
		mLinkedJumps[ target_address ].push_back( linked );
	}
}

//*************************************************************************************
//	Only reads, so it can be called while a fragment is running
//*************************************************************************************
bool CFragmentCache::SampleIsStale() const
{
	// The fragments are sorted by address, so an overwritten block of code with 64 or more of them is found at once,
	// a smaller one after a few calls. Some games call this many times per frame (War Gods), so it has to be cheap.
	static const u32	kStep = 64;
	static u32			offset = 0;

	offset = ( offset + 27 ) % kStep;
	for( u32 i = offset; i < mFragments.size(); i += kStep )
	{
		const CFragment *	p_fragment( mFragments[i].Fragment );
		if( p_fragment->CanCheckSource() && !p_fragment->StartUnchanged() )	return true;
	}
	return false;
}

//*************************************************************************************
//	Called at a safe point (no fragment executing, no trace being recorded)
//*************************************************************************************
bool CFragmentCache::ParkAll()
{
	SortFragments();
	u32	checkable = 0;
	u32	patches = 0;
	for( const SFragmentEntry & entry : mFragments )
	{
		if( entry.Fragment->IsPatch() )				++patches;
		else if( entry.Fragment->CanCheckSource() )	++checkable;
	}
	// Mostly code that can't be compared: a full flush also frees its memory
	if( ( checkable + mParkedCount ) * 2 < GetTotalSize() - patches )
	{
		return false;
	}

	// Undo every jump from one fragment straight into another
	for( const auto & target : mLinkedJumps )
	{
		for( const SLinkedJump & linked : target.second )
		{
			RestoreJumpOpAndFlush( linked.Jump, linked.OriginalOp );
		}
	}
	mLinkedJumps.clear();
	mJumpMap.clear();

	// Merge with what is still parked from last time. Both lists are sorted.
	FragmentVec	active;
	active.swap( mFragments );
	mSortedCount = 0;
	mFragments.reserve( active.capacity() );
	FragmentVec	parked;
	parked.reserve( checkable + mParkedCount );
	std::vector< CFragment * >	os_patches;
	os_patches.reserve( patches );

	FragmentVec::const_iterator	old_it( mParked.begin() );
	for( const SFragmentEntry & entry : active )
	{
		if( entry.Fragment->IsPatch() )
		{
			os_patches.push_back( entry.Fragment );
			continue;
		}
		if( !entry.Fragment->CanCheckSource() )
		{
			DeleteFragment( entry.Fragment );
			continue;
		}
		for( ; old_it != mParked.end() && old_it->Address <= entry.Address; ++old_it )
		{
			if( old_it->Fragment == nullptr )				continue;
			if( old_it->Address == entry.Address && !entry.Fragment->IsMapped() )
				DeleteFragment( old_it->Fragment );		// Replaced by a newer one. Of mapped code keep all: overlays take turns
			else											parked.push_back( *old_it );
		}
		parked.push_back( entry );
	}
	for( ; old_it != mParked.end(); ++old_it )
	{
		if( old_it->Fragment != nullptr )	parked.push_back( *old_it );
	}
	mParked.swap( parked );
	mParkedCount = mParked.size();
	mMappedPages.clear();

	mMemoryUsage = 0;
	mInputLength = 0;
	mOutputLength = 0;
	mCachedFragmentAddress = 0;
	mpCachedFragment = nullptr;
	std::memset( mpCacheHashTable.data(), 0, mpCacheHashTable.size() * sizeof(mpCacheHashTable[0]));
	IndirectExitMap_ForgetTargets();
	mCacheCoverage.Reset();

	// These don't depend on the N64 code: a full flush puts them back unconditionally as well
	for( CFragment * p_patch : os_patches )
	{
		InsertFragment( p_patch );
	}
	return true;
}

//*************************************************************************************
//	Called at a safe point, when there is no active fragment for this address
//*************************************************************************************
CFragment * CFragmentCache::Unpark( u32 address )
{
	FragmentVec::iterator	it( std::lower_bound( mParked.begin(), mParked.end(), SFragmentEntry( address, nullptr ) ) );
	if( it == mParked.end() || it->Address != address )
	{
		return nullptr;
	}

	BENCH_SCOPE( BENCH_COMPILE );
	CFragment *	p_found( nullptr );
	for( ; it != mParked.end() && it->Address == address && p_found == nullptr; ++it )
	{
		CFragment *	p_fragment( it->Fragment );
		if( p_fragment == nullptr )	continue;
		if( p_fragment->SourceUnchanged() )
		{
			p_found = p_fragment;
		}
		else
		{
			gBenchParkedStale++;
			if( p_fragment->IsMapped() )	continue;		// Its overlay may come back
			DeleteFragment( p_fragment );		// Its code stays in the code buffer (dead) until its turn comes in EvictOldest()
		}
		it->Fragment = nullptr;
		--mParkedCount;
	}
	if( mParkedCount == 0 )
	{
		mParked.clear();
	}
	if( p_found != nullptr )
	{
		gBenchParkedReused++;
		InsertFragment( p_found );
	}
	return p_found;
}

//	The jumps into this fragment go back to the exit stubs, and are linked again when there is code for its address
void CFragmentCache::UnlinkJumpsTo( u32 address )
{
	LinkedJumpMap::iterator	it( mLinkedJumps.find( address ) );
	if( it == mLinkedJumps.end() )	return;

	JumpList &	pending( mJumpMap[ address ] );
	for( const SLinkedJump & linked : it->second )
	{
		RestoreJumpOpAndFlush( linked.Jump, linked.OriginalOp );
		pending.push_back( linked.Jump );
	}
	mLinkedJumps.erase( it );
}

//	InsertFragment() links or registers all of them again
void CFragmentCache::UnlinkJumpsFrom( const CFragment * p_fragment )
{
	for( const SFragmentPatchDetails & patch : p_fragment->GetPatchList() )
	{
		LinkedJumpMap::iterator	linked_it( mLinkedJumps.find( patch.Address ) );
		if( linked_it != mLinkedJumps.end() )
		{
			auto &	jumps( linked_it->second );
			for( auto it = jumps.begin(); it != jumps.end(); )
			{
				if( it->Jump.GetTargetU8P() == patch.Jump.GetTargetU8P() )
				{
					RestoreJumpOpAndFlush( it->Jump, it->OriginalOp );
					it = jumps.erase( it );
				}
				else ++it;
			}
			if( jumps.empty() )	mLinkedJumps.erase( linked_it );
		}
		JumpMap::iterator	pending_it( mJumpMap.find( patch.Address ) );
		if( pending_it != mJumpMap.end() )
		{
			JumpList &	jumps( pending_it->second );
			for( JumpList::iterator it = jumps.begin(); it != jumps.end(); )
			{
				if( it->GetTargetU8P() == patch.Jump.GetTargetU8P() )	it = jumps.erase( it );
				else													++it;
			}
			if( jumps.empty() )	mJumpMap.erase( pending_it );
		}
	}
}

//*************************************************************************************
//	Called at a safe point. Goemon's Great Adventure changes its overlay several times per frame: everything
//	that didn't change stays linked.
//*************************************************************************************
std::vector< u32 > CFragmentCache::ParkStaleMappedCode( u32 start, u32 end )
{
	std::vector< u32 >	addresses;
	VisitMapped( start, end, [&]( const CFragment * p_fragment )
	{
		if( p_fragment->HasMappedCode( start, end, true ) )	addresses.push_back( p_fragment->GetEntryAddress() );
		return false;
	} );
	if( addresses.empty() )	return addresses;
	std::sort( addresses.begin(), addresses.end() );
	addresses.erase( std::unique( addresses.begin(), addresses.end() ), addresses.end() );		// Code on two pages
	ParkAddresses( addresses );
	return addresses;
}

//*************************************************************************************
//	Called at a safe point. Banjo-Tooie clears cache lines several times per second and nearly nothing changes:
//	setting everything aside, comparing it and linking it again took half of its time.
//*************************************************************************************
u32 CFragmentCache::ParkRange( u32 address, u32 length )
{
	const u32	lo( address & 0x1FFFFFFF );
	const u32	hi( lo + length );
	SortFragments();
	std::vector< u32 >	addresses;
	for( const SFragmentEntry & entry : mFragments )
	{
		const CFragment *	p_fragment( entry.Fragment );
		const u32	frag_lo( p_fragment->GetMinAddress() & 0x1FFFFFFF );
		if( frag_lo < hi && frag_lo + ( p_fragment->GetMaxAddress() - p_fragment->GetMinAddress() ) > lo && !p_fragment->IsPatch() )
			addresses.push_back( entry.Address );
	}
	if( !addresses.empty() )	ParkAddresses( addresses );
	return addresses.size();
}

CFragmentCache::FragmentVec CFragmentCache::RemoveActive( const std::vector< u32 > & addresses )
{
	SortFragments();
	FragmentVec	stale;
	stale.reserve( addresses.size() );
	FragmentVec::iterator	out( mFragments.begin() );
	std::vector< u32 >::const_iterator	next( addresses.begin() );
	for( const SFragmentEntry & entry : mFragments )
	{
		if( next != addresses.end() && entry.Address == *next )
		{
			stale.push_back( entry );
			++next;
		}
		else
		{
			*out++ = entry;
		}
	}
	mFragments.erase( out, mFragments.end() );
	mSortedCount = mFragments.size();

	for( const SFragmentEntry & entry : stale )
	{
		const CFragment *	p_fragment( entry.Fragment );
		UnlinkJumpsFrom( p_fragment );		// First: one of them may go to the fragment itself
		UnlinkJumpsTo( entry.Address );

		const u32	ix( MakeHashIdx( entry.Address ) );
		if( mpCacheHashTable[ix].addr == entry.Address )
		{
			mpCacheHashTable[ix].addr = 0;
			mpCacheHashTable[ix].ptr = 0;
		}
		RemoveMapped( p_fragment );
		mMemoryUsage -= std::min( mMemoryUsage, p_fragment->GetMemoryUsage() );
		mInputLength -= std::min( mInputLength, p_fragment->GetInputLength() );
		mOutputLength -= std::min( mOutputLength, p_fragment->GetOutputLength() );
	}
	mCachedFragmentAddress = 0;
	mpCachedFragment = nullptr;
	IndirectExitMap_ForgetTargets();
	return stale;
}

void CFragmentCache::ParkAddresses( const std::vector< u32 > & addresses )
{
	FragmentVec	stale( RemoveActive( addresses ) );

	// Code that can't be compared can't be put back either
	stale.erase( std::remove_if( stale.begin(), stale.end(), [ this ]( const SFragmentEntry & entry )
	{
		if( entry.Fragment->CanCheckSource() )	return false;
		DeleteFragment( entry.Fragment );
		return true;
	} ), stale.end() );

	// Leave out the places of those that were taken out again
	FragmentVec	parked;
	parked.reserve( mParkedCount + stale.size() );
	FragmentVec::const_iterator	new_it( stale.begin() );
	for( const SFragmentEntry & entry : mParked )
	{
		if( entry.Fragment == nullptr )	continue;
		for( ; new_it != stale.end() && new_it->Address <= entry.Address; ++new_it )	parked.push_back( *new_it );
		parked.push_back( entry );
	}
	parked.insert( parked.end(), new_it, stale.cend() );
	mParked.swap( parked );
	mParkedCount = mParked.size();
}

void CFragmentCache::DeleteFragment( CFragment * p_fragment )
{
	mBlocks[ p_fragment->GetBlockNumber() - mFirstBlockNumber ].Fragment = nullptr;
	delete p_fragment;
}

//*************************************************************************************
//	Called at a safe point. Majora's Mask fills the code buffer after some minutes. Throwing everything away then
//	made it compile 5000 fragments again within two seconds, at less than half speed. The buffer is a ring instead:
//	what is still in use of the oldest code is compiled again a little at a time.
//*************************************************************************************
bool CFragmentCache::EvictOldest( u32 max_fragments )
{
	static const u32	kExtra = 64 * 1024;		// At a time: every call has to go through the whole list once

	if( !mpCodeBufferManager->CanReuse() )	return false;

	// The replacements of OS functions are written first and never go away
	if( !mBlocksReused )
	{
		u32		end[2];
		bool	any( false );
		while( !mBlocks.empty() && mBlocks.front().Fragment != nullptr && mBlocks.front().Fragment->IsPatch() )
		{
			mBlocks.pop_front();
			++mFirstBlockNumber;
			any = true;
		}
		if( any )
		{
			if( !mBlocks.empty() )	std::copy( mBlocks.front().Start, mBlocks.front().Start + 2, end );
			else					mpCodeBufferManager->GetEnd( end );
			mpCodeBufferManager->KeepUpTo( end );
		}
		mBlocksReused = true;
	}

	const u32				goal( max_fragments - std::min< u32 >( max_fragments, 128 ) );
	std::vector< u32 >		addresses;
	std::vector< CFragment * >	evicted;
	while( GetTotalSize() - evicted.size() > goal || !mpCodeBufferManager->MakeRoom( mBlocks.empty() ? nullptr : mBlocks.front().Start, kExtra ) )
	{
		if( mBlocks.empty() )	break;
		CFragment *	p_fragment( mBlocks.front().Fragment );
		if( p_fragment != nullptr )
		{
			if( p_fragment->IsPatch() )	return false;		// Installed later than the others
			evicted.push_back( p_fragment );
		}
		mBlocks.pop_front();
		++mFirstBlockNumber;
	}

	for( const CFragment * p_fragment : evicted )
	{
		const u32	address( p_fragment->GetEntryAddress() );
		if( FindFragment( address ) == p_fragment )
		{
			addresses.push_back( address );
			continue;
		}
		for( FragmentVec::iterator it = std::lower_bound( mParked.begin(), mParked.end(), SFragmentEntry( address, nullptr ) );
			 it != mParked.end() && it->Address == address; ++it )
		{
			if( it->Fragment != p_fragment )	continue;
			it->Fragment = nullptr;
			--mParkedCount;
			break;
		}
	}
	if( mParkedCount == 0 )	mParked.clear();
	if( !addresses.empty() )
	{
		std::sort( addresses.begin(), addresses.end() );
		RemoveActive( addresses );
	}
	for( CFragment * p_fragment : evicted )	delete p_fragment;
	return true;
}

void CFragmentCache::AddMapped( const CFragment * p_fragment )
{
	std::vector< u32 >	pages;
	p_fragment->GetMappedPages( pages );
	for( u32 page : pages )	mMappedPages[ page ].push_back( p_fragment );
}

void CFragmentCache::RemoveMapped( const CFragment * p_fragment )
{
	std::vector< u32 >	pages;
	p_fragment->GetMappedPages( pages );
	for( u32 page : pages )
	{
		MappedPageMap::iterator	it( mMappedPages.find( page ) );
		if( it == mMappedPages.end() )	continue;
		std::vector< const CFragment * > &	fragments( it->second );
		fragments.erase( std::remove( fragments.begin(), fragments.end(), p_fragment ), fragments.end() );
		if( fragments.empty() )	mMappedPages.erase( it );
	}
}

template< typename Visitor > bool CFragmentCache::VisitMapped( u32 start, u32 end, Visitor visitor ) const
{
	if( mMappedPages.empty() || end <= start )	return false;
	const u32	first( start >> 12 );
	const u32	last( ( end - 1 ) >> 12 );
	if( last - first >= mMappedPages.size() )		// Large range: look through the pages with code instead
	{
		for( const auto & page : mMappedPages )
		{
			if( page.first < first || page.first > last )	continue;
			for( const CFragment * p_fragment : page.second )	if( visitor( p_fragment ) )	return true;
		}
		return false;
	}
	for( u32 page = first; page <= last; ++page )
	{
		const MappedPageMap::const_iterator	it( mMappedPages.find( page ) );
		if( it == mMappedPages.end() )	continue;
		for( const CFragment * p_fragment : it->second )	if( visitor( p_fragment ) )	return true;
	}
	return false;
}

bool CFragmentCache::HasMappedCode( u32 start, u32 end ) const
{
	return VisitMapped( start, end, [&]( const CFragment * p_fragment ) { return p_fragment->HasMappedCode( start, end, false ); } );
}

bool CFragmentCache::HasStaleMappedCode( u32 start, u32 end ) const
{
	return VisitMapped( start, end, [&]( const CFragment * p_fragment ) { return p_fragment->HasMappedCode( start, end, true ); } );
}

bool CFragmentCache::NeedsRoom( u32 max_fragments ) const
{
	return GetTotalSize() > max_fragments || !mpCodeBufferManager->MakeRoom( mBlocks.empty() ? nullptr : mBlocks.front().Start, 0 );
}

//*************************************************************************************
//	Selective invalidation (mupen64plus invalidates per page instead of flushing all code).
//	Called at a safe point (no fragment executing, no trace being recorded).
//*************************************************************************************
u32 CFragmentCache::InvalidateRange( u32 address, u32 length )
{
	// Compare in KSEG0/KSEG1-independent physical space
	const u32 lo = address & 0x1FFFFFFF;
	const u32 hi = lo + length;

	SortFragments();
	u32 removed = 0;
	for( FragmentVec::iterator it = mFragments.begin(); it != mFragments.end(); )
	{
		CFragment * p_fragment = it->Fragment;
		const u32 frag_lo = p_fragment->GetMinAddress() & 0x1FFFFFFF;
		const u32 frag_hi = frag_lo + ( p_fragment->GetMaxAddress() - p_fragment->GetMinAddress() );
		if( frag_hi <= lo || frag_lo >= hi )
		{
			++it;
			continue;
		}

		const u32 entry_address = it->Address;

		// Drop it from the lookup caches
		u32 ix = MakeHashIdx( entry_address );
		if( mpCacheHashTable[ix].addr == entry_address )
		{
			mpCacheHashTable[ix].addr = 0;
			mpCacheHashTable[ix].ptr = 0;
		}

		// Unlink every jump that was patched to enter it; they go back to the exit stub and
		// will be relinked if this address is compiled again.
		LinkedJumpMap::iterator linked_it = mLinkedJumps.find( entry_address );
		if( linked_it != mLinkedJumps.end() )
		{
			JumpList & pending = mJumpMap[ entry_address ];
			for( const SLinkedJump & linked : linked_it->second )
			{
				RestoreJumpOpAndFlush( linked.Jump, linked.OriginalOp );
				pending.push_back( linked.Jump );
			}
			mLinkedJumps.erase( linked_it );
		}

		RemoveMapped( p_fragment );
		mMemoryUsage -= std::min( mMemoryUsage, p_fragment->GetMemoryUsage() );
		mInputLength -= std::min( mInputLength, p_fragment->GetInputLength() );
		mOutputLength -= std::min( mOutputLength, p_fragment->GetOutputLength() );

		// Its code stays in the code buffer (dead) until its turn comes in EvictOldest().
		DeleteFragment( p_fragment );
		it = mFragments.erase( it );
		--mSortedCount;
		++removed;
	}

	if( removed > 0 )
	{
		IndirectExitMap_ForgetTargets();
		mCachedFragmentAddress = 0;
		mpCachedFragment = nullptr;
	}
	return removed;
}




//*************************************************************************************
//
//*************************************************************************************
#define AddressToIndex( addr ) ((addr - BASE_ADDRESS) >> MEM_USAGE_SHIFT)

//*************************************************************************************
//
//*************************************************************************************
void CFragmentCacheCoverage::ExtendCoverage( u32 address, u32 len )
{
	u32 first_entry = AddressToIndex( address );
	u32 last_entry = AddressToIndex( address + len );

	// Mark all entries as true
	for( u32 i = first_entry; i <= last_entry && i < NUM_MEM_USAGE_ENTRIES; ++i )
	{
		mCacheCoverage[ i ] = true;
	}
}

//*************************************************************************************
//
//*************************************************************************************
bool CFragmentCacheCoverage::IsCovered( u32 address, u32 len ) const
{
	#ifdef DAEDALUS_DEBUG_CONSOLE
	if((address - BASE_ADDRESS) == 0)
	{
		DBGConsole_Msg( 0, "Cache coverage address is overlapping" );
		return true;
	}
#endif
	u32 first_entry = AddressToIndex( address );
	u32 last_entry = AddressToIndex( address + len );

	// Mark all entries as true
	for( u32 i = first_entry; i <= last_entry && i < NUM_MEM_USAGE_ENTRIES; ++i )
	{
		if( mCacheCoverage[ i ] )
			return true;
	}

	return false;
}

//*************************************************************************************
//
//*************************************************************************************

#ifdef DAEDALUS_DEBUG_DYNAREC
//*************************************************************************************
//
//*************************************************************************************
struct SDescendingCyclesSort
{
     bool operator()(CFragment* const & a, CFragment* const & b)
     {
		return b->GetCyclesExecuted() < a->GetCyclesExecuted();
     }
};

//*************************************************************************************
//
//*************************************************************************************
void CFragmentCache::DumpStats( const std::filesystem::path outputdir ) const
{

	using FragmentList = std::vector< CFragment *>;
	
	FragmentList		all_fragments;

	all_fragments.reserve( mFragments.size() );

	u32		total_cycles( 0 );

	// Sort in order of expended cycles
	for(FragmentVec::const_iterator it = mFragments.begin(); it != mFragments.end(); ++it)
	{
		all_fragments.push_back( it->Fragment );
		total_cycles += it->Fragment->GetCyclesExecuted();
	}

	std::sort( all_fragments.begin(), all_fragments.end(), SDescendingCyclesSort() );


	std::filesystem::path filename = "fragments.html";
	std::filesystem::path fragments_dir = setbasePath("fragments");
	fragments_dir /= filename;


	std::ofstream fh(filename);
    if (fh.is_open())
	 {
        fh << "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" \"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">\n";
        fh << "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n";
        fh << "<head><title>Fragments</title>\n";
        fh << "<link rel=\"stylesheet\" href=\"default.css\" type=\"text/css\" media=\"all\" />\n";
        fh << "</head><body>\n";

        fh << "<h1>Fragments</h1>\n";
        fh << "<div align=\"center\"><table>\n";
        fh << "<tr><th>Address</th><th>Loops</th><th>Cycle Count</th><th>Cycle %</th><th>Hit Count</th><th>Input Bytes</th><th>Output Bytes</th><th>Expansion Ratio</th></tr>\n";

        for (auto it = all_fragments.begin(); it != all_fragments.end(); ++it) {
            const CFragment* fragment = *it;

            if (fragment->GetCyclesExecuted() == 0)
                continue;

            fh << "<tr>";
            fh << "<td><a href=\"fragments//" << std::hex << std::setw(8) << std::setfill('0') << fragment->GetEntryAddress() << ".html\">"
               << "0x" << std::hex << std::setw(8) << std::setfill('0') << fragment->GetEntryAddress() << "</a></td>";
            fh << "<td>" << (fragment->GetEntryAddress() == fragment->GetExitAddress() ? "*" : "&nbsp;") << "</td>";
            fh << "<td>" << fragment->GetCyclesExecuted() << "</td>";
            fh << "<td>" << std::fixed << std::setprecision(2) << (static_cast<float>(fragment->GetCyclesExecuted()) * 100.0f / total_cycles) << "%</td>";
            fh << "<td>" << fragment->GetHitCount() << "</td>";
            fh << "<td>" << fragment->GetInputLength() << "</td>";
            fh << "<td>" << fragment->GetOutputLength() << "</td>";
            fh << "<td>" << std::fixed << std::setprecision(2) << (static_cast<float>(fragment->GetOutputLength()) / fragment->GetInputLength()) << "</td>";
            fh << "</tr>\n";

            std::string fragment_name = fragments_dir + "/" + std::to_string(fragment->GetEntryAddress()) + ".html";
            std::ofstream fragment_fh(fragment_name);
            if (fragment_fh.is_open()) {
                fragment->DumpFragmentInfoHtml(fragment_fh, total_cycles);
                fragment_fh.close();
            }
        }

        fh << "</table></div>\n";
        fh << "</body></html>\n";
	}
}
#endif // DAEDALUS_DEBUG_DYNAREC

void CFragmentCacheCoverage::Reset( )
{
	std::fill(std::begin(mCacheCoverage), std::end(mCacheCoverage), 0);
		// std::memset( mCacheCoverage.data(), false, mCacheCoverage.size() * sizeof( mCacheCoverage ) );
}
