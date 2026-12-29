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

#ifndef DYNAREC_FRAGMENT_H_
#define DYNAREC_FRAGMENT_H_



#include "Core/R4300Instruction.h"

#include "DynaRec/AssemblyUtils.h"
#include "DynaRec/Trace.h"
#include "DynaRec/RegisterSpan.h"

#include <vector>
#include <memory>
//*************************************************************************************
//	Enable this to allow simulation of the buffer rather than direct execution
//*************************************************************************************
//#define FRAGMENT_SIMULATE_EXECUTION

//
//	This determines whether we retain the trace and the branch details
//
#if defined( FRAGMENT_SIMULATE_EXECUTION ) || defined( DAEDALUS_DEBUG_DYNAREC )
	#define FRAGMENT_RETAIN_ADDITIONAL_INFO
#endif

//*************************************************************************************
//
//*************************************************************************************
class CFragmentCache;
class CCodeGenerator;
class CCodeBufferManager;
class CIndirectExitMap;

struct SFragmentPatchDetails
{
	u32				Address;
	CJumpLocation	Jump;
};
using FragmentPatchList = std::vector<SFragmentPatchDetails>;

//*************************************************************************************
//
//*************************************************************************************
class CFragment
{
	using TraceBuffer = std::vector<STraceEntry>;
	using BranchBuffer = std::vector<SBranchDetails>;
public:
		CFragment( std::shared_ptr<CCodeBufferManager> p_manager, u32 entry_address, u32 exit_address,
			const TraceBuffer & trace, SRegisterUsageInfo &	register_usage, const BranchBuffer & branch_details, bool need_indirect_exit_map );
#ifdef DAEDALUS_ENABLE_OS_HOOKS
		CFragment(std::shared_ptr<CCodeBufferManager> p_manager, u32 entry_address, u32 input_length, void* function_Ptr, u32 num_instructions);
		void		Assemble( std::shared_ptr<CCodeBufferManager> p_manager, CCodeLabel native_function, u32 num_instructions);
#endif
		~CFragment();

		void		Execute();

#ifdef DAEDALUS_DEBUG_DYNAREC
		void		DumpFragmentInfoHtml( FILE * fh, u64 total_cycles ) const;
#endif

		u32			GetEntryAddress() const						{ return mEntryAddress; }
		CCodeLabel	GetEntryTarget() const						{ return mEntryPoint; }

		u32			GetMemoryUsage() const;
		u32			GetInputLength() const						{ return mInputLength; }
		// Lowest / one-past-highest N64 address of the instructions this fragment was built from
		u32			GetMinAddress() const						{ return mMinAddress; }
		u32			GetMaxAddress() const						{ return mMaxAddress; }
		u32			GetOutputLength() const						{ return mOutputLength; }

		void		SetCache( const CFragmentCache * p_cache );

		// Does N64 memory still hold the instructions this fragment was built from?
		bool		SourceUnchanged() const;
		bool		StartUnchanged() const;		// Only the first run of its code: quick
		bool		CanCheckSource() const						{ return mCanCheckSource; }
		bool		IsMapped() const							{ return mIsMapped; }		// Has code at TLB-mapped addresses
		void		GetMappedPages( std::vector< u32 > & pages ) const;		// The 4KB pages of that code
		bool		HasMappedCode( u32 start, u32 end, bool only_stale ) const;	// ... in this range. Stale: not what is mapped there now
		bool		IsPatch() const								{ return mIsPatch; }		// OS function replacement

		const FragmentPatchList &	GetPatchList() const		{ return mPatchList; }

		// Its number in the order in which code was written, from 1. See CFragmentCache::EvictOldest
		u32			GetBlockNumber() const						{ return mBlockNumber; }
		void		SetBlockNumber( u32 number )				{ mBlockNumber = number; }

#ifdef FRAGMENT_RETAIN_ADDITIONAL_INFO
		u32			GetHitCount() const							{ return mHitCount; }
		u32			GetCyclesExecuted() const					{ return mHitCount * mOutputLength / 4; }

		u32			GetExitAddress() const						{ return mExitAddress; }
#endif

private:
		void		Analyse( const std::vector< STraceEntry > & trace, SRegisterUsageInfo & register_usage );
		void		Assemble( std::shared_ptr<CCodeBufferManager> p_manager, u32 exit_address, const std::vector< STraceEntry > & trace, const std::vector<SBranchDetails> & branch_details, const SRegisterUsageInfo & register_usage );

		void		AddPatch( u32 address, CJumpLocation jump_location );

#ifdef FRAGMENT_SIMULATE_EXECUTION
		CFragment *	Simulate();
#endif

private:
		u32								mEntryAddress;
		u32								mMinAddress;
		u32								mMaxAddress;

		// The source instructions: runs of consecutive addresses, and a hash over all of them
		struct SSourceRun
		{
			u32		Address;
			u32		Count;
			u32		Hash[2];
		};
		std::vector< SSourceRun >		mSourceRuns;
		static bool						SameSource( const SSourceRun & run, const u32 * p_op );
		bool							mCanCheckSource {false};
		bool							mIsMapped {false};
		bool							mIsPatch {false};
		u32								mBlockNumber {0};

		std::vector< SFragmentPatchDetails >	mPatchList;

		CCodeLabel						mEntryPoint;
		u32								mInputLength;
		u32								mOutputLength;		// Essentially the same as mFragmentFunctionLength, but takes into account additional debugging instructions etc
		u32								mFragmentFunctionLength;

		CIndirectExitMap *				mpIndirectExitMap;

#ifdef FRAGMENT_RETAIN_ADDITIONAL_INFO
		u32								mHitCount;
		TraceBuffer						mTraceBuffer;
		BranchBuffer					mBranchBuffer;

		std::vector< const u8 * >		mInstructionStartLocations;	// For each entry in the trace, this holds the first instruction in the output buffer

		SRegisterUsageInfo				mRegisterUsage;

		u32								mExitAddress;
#endif
#ifdef FRAGMENT_SIMULATE_EXECUTION
		const CFragmentCache *			mpCache;
#endif

};

#endif // DYNAREC_FRAGMENT_H_
