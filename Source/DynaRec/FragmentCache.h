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

#ifndef DYNAREC_FRAGMENTCACHE_H_
#define DYNAREC_FRAGMENTCACHE_H_

#include "Base/Types.h"


class	CFragment;
class	CJumpLocation;
class	CCodeBufferManager;

#include <deque>
#include <map>
#include <unordered_map>
#include "DynaRec/AssemblyUtils.h"
#include <vector>
#include <array>
#include <memory>
#include <filesystem>

struct FHashT
{
	u32	addr;
	uintptr_t ptr;
};

//*************************************************************************************
//
//*************************************************************************************
class CFragmentCacheCoverage
{
public:
	CFragmentCacheCoverage() { Reset(); }

	void			ExtendCoverage( u32 address, u32 len );
	bool			IsCovered( u32 address, u32 len ) const;

	void			Reset();

private:
	static u32		AddressToIndex( u32 address );

private:
	static const u32 BASE_ADDRESS = 0x80000000;

	static const u32 MEMORY_8_MEG = 8*1024*1024;
	static const u32 MEM_USAGE_SHIFT = 12;		// 4k
	static const u32 NUM_MEM_USAGE_ENTRIES = MEMORY_8_MEG >> MEM_USAGE_SHIFT;

	std::array<bool, NUM_MEM_USAGE_ENTRIES> mCacheCoverage;

};

//*************************************************************************************
//
//*************************************************************************************
class CFragmentCache
{
public:
	CFragmentCache();
	~CFragmentCache();

#ifdef DAEDALUS_DEBUG_DYNAREC
	CFragment *				LookupFragment( u32 address ) const;
#endif
	CFragment *				LookupFragmentQ( u32 address ) const;
	void					InsertFragment( CFragment * p_fragment );

	u32						GetCacheSize() const					{ return mFragments.size(); }
	u32						GetTotalSize() const					{ return mFragments.size() + mParkedCount; }
	void					Clear();

	// The game invalidated the instruction cache. Instead of deleting everything, set the fragments
	// aside: nothing can enter them until Unpark() has compared their code with memory, which is when
	// a real N64 would fetch it again. Returns false, with nothing done, if too few can be kept.
	bool					ParkAll();
	// True if a sample of the compiled code (every 64th fragment, others each call) no longer matches memory.
	bool					SampleIsStale() const;
	// Puts only the fragments aside whose mapped code in this range changed. Returns their addresses.
	std::vector< u32 >		ParkStaleMappedCode( u32 start, u32 end );
	// Puts only the fragments aside that have code in this range of KSEG0. The rest stays linked.
	u32						ParkRange( u32 address, u32 length );
	// Is there code from TLB-mapped addresses in this range which isn't what is mapped there now?
	bool					HasStaleMappedCode( u32 start, u32 end ) const;
	bool					HasMappedCode( u32 start, u32 end ) const;
	bool					HasParked() const						{ return mParkedCount != 0; }
	CFragment *				Unpark( u32 address );

#ifdef DAEDALUS_DEBUG_DYNAREC
	void					DumpStats( const std::filesystem::path outputdir ) const;
#endif

	u32						GetMemoryUsage() const					{ return mMemoryUsage; }

	std::shared_ptr<CCodeBufferManager>	GetCodeBufferManager() const			{ return mpCodeBufferManager; }

	bool					ShouldInvalidateOnWrite( u32 address, u32 length ) const;

	// Remove only the fragments built from code in [address, address + length) instead of
	// flushing everything. Returns the number of fragments removed.
	u32						InvalidateRange( u32 address, u32 length );
	bool					NeedsRoom( u32 max_fragments ) const;		// Before the next fragment is compiled

	// Makes room for the next fragment by throwing away the oldest ones, active or set aside. Call it at a safe point.
	// Returns false, if that isn't possible: then everything has to go.
	bool					EvictOldest( u32 max_fragments );

private:
	struct SFragmentEntry
	{
		SFragmentEntry( u32 address, CFragment * fragment )
			:	Address( address )
			,	Fragment( fragment )
		{
		}

		bool operator<( const SFragmentEntry & rhs ) const
		{
			return Address < rhs.Address;
		}

		u32			Address;
		CFragment *	Fragment;
	};
	using FragmentVec = std::vector<SFragmentEntry>;

	// The first mSortedCount are sorted on Address. New ones are added behind them and sorted in together:
	// moving half of the list for each of thousands of fragments took most of the time to put them back.
	static const u32		kMaxUnsorted = 64;
	FragmentVec				mFragments;
	u32						mSortedCount {0};
	CFragment *				FindFragment( u32 address ) const;
	void					SortFragments();		// Before going through all of them
	FragmentVec				mParked;			// Sorted on Address. Null once taken out
	u32						mParkedCount {0};
	// Active fragments with code at TLB-mapped addresses, by 4KB page. GoldenEye writes TLB entries all the time.
	using MappedPageMap = std::unordered_map< u32, std::vector< const CFragment * > >;
	MappedPageMap			mMappedPages;
	void					AddMapped( const CFragment * p_fragment );
	void					RemoveMapped( const CFragment * p_fragment );
	template< typename Visitor > bool	VisitMapped( u32 start, u32 end, Visitor visitor ) const;		// Until it returns true

	u32						mMemoryUsage;
	u32						mInputLength;
	u32						mOutputLength;
	using JumpList = std::vector< CJumpLocation >;
	using JumpMap = std::map< u32, JumpList >;
	JumpMap					mJumpMap;

	// Jumps that have been patched to branch straight into a fragment, keyed by that fragment's
	// address, with the instruction they held before patching (so they can be unlinked).
	struct SLinkedJump
	{
		CJumpLocation	Jump;
		u32				OriginalOp;
	};
	using LinkedJumpMap = std::map< u32, std::vector< SLinkedJump > >;
	LinkedJumpMap			mLinkedJumps;

	void					ParkAddresses( const std::vector< u32 > & addresses );		// Sorted
	FragmentVec				RemoveActive( const std::vector< u32 > & addresses );		// Sorted. Unlinks them

	// Every fragment in the order in which its code was written. Null once deleted: the space comes back in its turn
	struct SCodeBlock
	{
		CFragment *	Fragment;
		u32			Start[2];
	};
	std::deque< SCodeBlock >	mBlocks;
	u32						mFirstBlockNumber {1};
	bool					mBlocksReused {false};		// Something was written over since Clear()
	void					DeleteFragment( CFragment * p_fragment );
	void					UnlinkJumpsTo( u32 address );
	void					UnlinkJumpsFrom( const CFragment * p_fragment );
	void					LinkJump( u32 target_address, CJumpLocation jump, CCodeLabel target );

	mutable u32				mCachedFragmentAddress;
	mutable CFragment *		mpCachedFragment;

	static const u32 HASH_TABLE_BITS = 15;
	static const u32 HASH_TABLE_SIZE = 1<<HASH_TABLE_BITS;

	//Low 2 bits will always be 0, remove this redundancy (the amount of folding depends on the hash table size)
	//#define MakeHashIdx( addr ) (((addr >> (2 * HASH_TABLE_BITS + 2)) ^ (addr >> (HASH_TABLE_BITS + 2)) ^ addr >> 2 ) & (HASH_TABLE_SIZE-1))
	#define MakeHashIdx( addr ) (((addr >> (HASH_TABLE_BITS + 2)) ^ addr >> 2 ) & (HASH_TABLE_SIZE-1))

	mutable std::array<FHashT, HASH_TABLE_SIZE> mpCacheHashTable;
	// mutable FHashT			mpCacheHashTable[HASH_TABLE_SIZE];

	std::shared_ptr<CCodeBufferManager>	mpCodeBufferManager;

	CFragmentCacheCoverage	mCacheCoverage;
};

extern CFragmentCache				gFragmentCache;
#endif // DYNAREC_FRAGMENTCACHE_H_
