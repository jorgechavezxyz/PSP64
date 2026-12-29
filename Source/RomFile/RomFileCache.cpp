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


#include <malloc.h>
#include <cstring>
#include <algorithm>
#include "Base/Types.h"

#include "Debug/DBGConsole.h"
#include "Utility/MathUtil.h"
#include "RomFile/RomFile.h"
#include "RomFile/RomFileCache.h"
#include "Utility/BenchTimers.h"
#include "RomFile/RomFileMemory.h"


#ifdef DAEDALUS_PSP
extern bool PSP_IS_SLIM;
#endif

namespace
{
	static  u32	CACHE_SIZE;
	static  u32 CHUNK_SIZE;
	static  u32	STORAGE_BYTES;

	static const u32	INVALID_ADDRESS = u32( ~0 );
	static const u32	MAX_READ_CHUNKS = 8;	// Most chunks read from storage at once
	static u32			sRomSizeHint = 0;	// Size of the ROM about to be cached (0 = unknown)
}

void ROMFileCache::SetRomSizeHint( u32 rom_size )
{
	sRomSizeHint = rom_size;
}

struct SChunkInfo
{
	u32				StartOffset;
	mutable u32		LastUseIdx;

	bool		ContainsAddress( u32 address ) const
	{
		return address >= StartOffset && address < StartOffset + CHUNK_SIZE;
	}

	bool		InUse() const
	{
		return StartOffset != INVALID_ADDRESS;
	}

};


//*****************************************************************************
//
//*****************************************************************************
ROMFileCache::ROMFileCache()
:	mpROMFile( nullptr )
,	mpReadBuffer( NULL )
,	mChunkMapEntries( 0 )
,	mpChunkMap( NULL )
,	mMRUIdx( 0 )
{
#ifdef DAEDALUS_PSP
	CHUNK_SIZE = 8 * 1024;
	if( PSP_IS_SLIM )
	{
		// PSP-2000/3000/Go: use the memory left after the emulator's reserve, up to 32MB
		// (ROMs that fit in RAM are loaded whole and don't use this cache). Without the
		// extended memory layout only a few MB are free, so never go below the reserve.
		const u32 kMinCache = 1 * 1024 * 1024;
		const u32 kMaxCache = 32 * 1024 * 1024;
		u32 available = CROMFileMemory::Get()->GetCapacity();
		u32 cache_bytes = available < kMinCache ? kMinCache : (available > kMaxCache ? kMaxCache : available);
		// No point caching more than the whole ROM: then every chunk is read from storage once.
		if( sRomSizeHint != 0 )
		{
			const u32 rom_bytes = AlignPow2( sRomSizeHint, CHUNK_SIZE );
			if( cache_bytes > rom_bytes ) cache_bytes = rom_bytes;
		}
		CACHE_SIZE = cache_bytes / CHUNK_SIZE;
	}
	else
	{
		// PSP-1000: as much as RomFileMemory found room for (1 to 4MB)
		CACHE_SIZE = CROMFileMemory::Get()->GetCapacity() / CHUNK_SIZE;
	}
#else
	CHUNK_SIZE = 2 * 1024;
	CACHE_SIZE = 1024;
#endif

	STORAGE_BYTES = CACHE_SIZE * CHUNK_SIZE;
#ifdef DAEDALUS_ENABLE_ASSERTS
	DAEDALUS_ASSERT( (1<<(sizeof(CacheIdx)*8)) > CACHE_SIZE, "Need to increase size of CacheIdx typedef to allow sufficient entries to be indexed" );
#endif
	mpStorage   = (u8*)CROMFileMemory::Get()->Alloc( STORAGE_BYTES );
	// Shrink the cache if memory is tighter than expected
	while( mpStorage == nullptr && CACHE_SIZE > 64 )
	{
		CACHE_SIZE /= 2;
		STORAGE_BYTES = CACHE_SIZE * CHUNK_SIZE;
		mpStorage = (u8*)CROMFileMemory::Get()->Alloc( STORAGE_BYTES );
	}
	mpChunkInfo = new SChunkInfo[ CACHE_SIZE ];
	mpReadBuffer = (u8*)memalign( 64, MAX_READ_CHUNKS * CHUNK_SIZE );
}

//*****************************************************************************
//
//*****************************************************************************
ROMFileCache::~ROMFileCache()
{
	CROMFileMemory::Get()->Free( mpStorage );

	free( mpReadBuffer );
	delete [] mpChunkInfo;
}

//*****************************************************************************
//
//*****************************************************************************
bool	ROMFileCache::Open( std::shared_ptr<ROMFile> p_rom_file )
{
	mpROMFile = p_rom_file;

	u32		rom_size( p_rom_file->GetRomSize() );
	u32		rom_chunks( AlignPow2( rom_size, CHUNK_SIZE ) / CHUNK_SIZE );

	mChunkMapEntries = rom_chunks;
	mpChunkMap = new CacheIdx[ rom_chunks ];

	// Invalidate all entries
	for(u32 i = 0; i < rom_chunks; ++i)
	{
		mpChunkMap[ i ] = INVALID_IDX;
	}

	for(u32 i = 0; i < CACHE_SIZE; ++i)
	{
		mpChunkInfo[ i ].StartOffset = INVALID_ADDRESS;
		mpChunkInfo[ i ].LastUseIdx = 0;
	}

	return true;
}

//*****************************************************************************
//
//*****************************************************************************
void	ROMFileCache::Close()
{
	delete [] mpChunkMap;
	mpChunkMap = NULL;
	mChunkMapEntries = 0;
	mpROMFile = NULL;
}

//*****************************************************************************
//
//*****************************************************************************
inline u32 AddressToChunkMapIndex( u32 address )
{
	return address / CHUNK_SIZE;
}

//*****************************************************************************
//
//*****************************************************************************
inline u32 GetChunkStartAddress( u32 address )
{
	return ( address / CHUNK_SIZE ) * CHUNK_SIZE;
}


//*****************************************************************************
//
//*****************************************************************************
void	ROMFileCache::PurgeChunk( CacheIdx cache_idx )
{
	#ifdef DAEDALUS_ENABLE_ASSERTS
	DAEDALUS_ASSERT( cache_idx < CACHE_SIZE, "Invalid chunk index" );
	#endif

	SChunkInfo &		chunk_info( mpChunkInfo[ cache_idx ] );
	u32		current_chunk_address( chunk_info.StartOffset );
	if( chunk_info.InUse() )
	{
		//DBGConsole_Msg( 0, "[CRomCache - purging %02x %08x-%08x", cache_idx, chunk_info.StartOffset, chunk_info.StartOffset + CHUNK_SIZE );
		u32		chunk_map_idx( AddressToChunkMapIndex( current_chunk_address ) );
		#ifdef DAEDALUS_ENABLE_ASSERTS
		DAEDALUS_ASSERT( chunk_map_idx < mChunkMapEntries, "Chunk address is out of range?" );
		DAEDALUS_ASSERT( mpChunkMap[ chunk_map_idx ] == cache_idx, "Chunk map inconsistancy" );
		#endif
		// Scrub down the chunk map to show it's no longer cached
		mpChunkMap[ chunk_map_idx ] = INVALID_IDX;
	}
	else
	{
		//DBGConsole_Msg( 0, "[CRomCache - purging %02x (unused)", cache_idx );
	}

	// Scrub these down
	chunk_info.StartOffset = INVALID_ADDRESS;
	chunk_info.LastUseIdx = 0;
}

//*****************************************************************************
//	Takes the least recently used entry for the chunk at this address. The caller fills it.
//*****************************************************************************
ROMFileCache::CacheIdx	ROMFileCache::AddChunk( u32 address )
{
	CacheIdx	selected_idx( 0 );
	u32			oldest_timestamp( mpChunkInfo[ 0 ].LastUseIdx );

	for(CacheIdx i = 1; i < CACHE_SIZE; ++i)
	{
		u32		timestamp( mpChunkInfo[ i ].LastUseIdx );
		if(timestamp < oldest_timestamp)
		{
			oldest_timestamp = timestamp;
			selected_idx = i;
		}
	}

	PurgeChunk( selected_idx );

	SChunkInfo &		chunk_info( mpChunkInfo[ selected_idx ] );
	chunk_info.StartOffset = GetChunkStartAddress( address );
	chunk_info.LastUseIdx = ++mMRUIdx;
	mpChunkMap[ AddressToChunkMapIndex( address ) ] = selected_idx;
	return selected_idx;
}

//*****************************************************************************
//
//*****************************************************************************
void	ROMFileCache::Prefetch( u32 rom_offset, u32 length )
{
	if( mpReadBuffer == NULL || length == 0 || rom_offset >= mChunkMapEntries * CHUNK_SIZE )
		return;

	u32			first( AddressToChunkMapIndex( rom_offset ) );
	const u32	last( std::min( AddressToChunkMapIndex( rom_offset + length - 1 ), mChunkMapEntries - 1 ) );
	// The start of a copy that is larger than the cache would be gone again before it is used
	if( last - first >= CACHE_SIZE / 2 )
		return;

	while( first <= last )
	{
		u32		count( 0 );
		while( first + count <= last && count < MAX_READ_CHUNKS && mpChunkMap[ first + count ] == INVALID_IDX )
			++count;

		if( count >= 2 )
		{
			BENCH_SCOPE( BENCH_ROMREAD );
			gBenchRomCacheMisses++;
			if( !mpROMFile->ReadChunk( first * CHUNK_SIZE, mpReadBuffer, count * CHUNK_SIZE ) )
				return;		// GetChunk tries again

			for( u32 i = 0; i < count; ++i )
			{
				const CacheIdx	idx( AddChunk( ( first + i ) * CHUNK_SIZE ) );
				memcpy( mpStorage + idx * CHUNK_SIZE, mpReadBuffer + i * CHUNK_SIZE, CHUNK_SIZE );
			}
		}
		first += count > 0 ? count : 1;
	}
}

//*****************************************************************************
//
//*****************************************************************************
ROMFileCache::CacheIdx	ROMFileCache::GetCacheIndex( u32 address )
{
	u32		chunk_map_idx( AddressToChunkMapIndex( address ) );
	#ifdef DAEDALUS_ENABLE_ASSERTS
	DAEDALUS_ASSERT( chunk_map_idx < mChunkMapEntries, "Chunk address is out of range?" );
	#endif
	//
	//	Check if this chunk is already cached, load if necessary
	//
	CacheIdx	idx( mpChunkMap[ chunk_map_idx ] );
	if(idx == INVALID_IDX)
	{
		// Purge the least recently used chunk, and load up the new one
		const CacheIdx		selected_idx( AddChunk( address ) );
		SChunkInfo &		chunk_info( mpChunkInfo[ selected_idx ] );

		u32		storage_offset( selected_idx * CHUNK_SIZE );
		u8 *	p_dst( mpStorage + storage_offset );

		//DBGConsole_Msg( 0, "[CRomCache - loading %02x, %08x-%08x", selected_idx, chunk_info.StartOffset, chunk_info.StartOffset + CHUNK_SIZE );
		{
			BENCH_SCOPE( BENCH_ROMREAD );
			gBenchRomCacheMisses++;
			if( !mpROMFile->ReadChunk( chunk_info.StartOffset, p_dst, CHUNK_SIZE ) )
			{
				// Don't keep a bad chunk: read it again next time
				mpChunkMap[ chunk_map_idx ] = INVALID_IDX;
				chunk_info.StartOffset = INVALID_ADDRESS;
				chunk_info.LastUseIdx = 0;
				return selected_idx;
			}
		}

		idx = selected_idx;
	}

	return idx;
}

//*****************************************************************************
//
//*****************************************************************************
bool	ROMFileCache::GetChunk( u32 rom_offset, u8 ** p_p_chunk_base, u32 * p_chunk_offset, u32 * p_chunk_size )
{
	u32		chunk_map_idx( AddressToChunkMapIndex( rom_offset ) );

	if(chunk_map_idx < mChunkMapEntries)
	{
		CacheIdx	idx( GetCacheIndex( rom_offset ) );
		#ifdef DAEDALUS_ENABLE_ASSERTS
		DAEDALUS_ASSERT( idx < CACHE_SIZE, "Invalid chunk index!" );
		#endif

		const SChunkInfo &	chunk_info( mpChunkInfo[ idx ] );

		#ifdef DAEDALUS_ENABLE_ASSERTS
		DAEDALUS_ASSERT( AddressToChunkMapIndex( chunk_info.StartOffset ) == chunk_map_idx, "Inconsistant map indices" );
		DAEDALUS_ASSERT( chunk_info.ContainsAddress( rom_offset ), "Address is out of range for chunk" );
		#endif

		u32		storage_offset( idx * CHUNK_SIZE );

		*p_p_chunk_base = mpStorage + storage_offset;
		*p_chunk_offset = GetChunkStartAddress( rom_offset );	// StartOffset is unset after a failed read
		*p_chunk_size = CHUNK_SIZE;					// XXXX if last chunk, adjust this?

		chunk_info.LastUseIdx = ++mMRUIdx;
		return true;
	}
	else
	{
		// Invalid address, no chunk available
		return false;
	}
}
