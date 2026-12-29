// Copyright (C) 2026 jorgechavezxyz (PSP64)
// Replace a file without ever leaving it truncated: write "<name>.tmp" completely, then swap it
// in. The PSP can't rename onto an existing file, so there is a moment with only the .tmp;
// AtomicFile_Recover() picks it up.

#pragma once

#include <cstdio>
#include <filesystem>
#include <string>

inline std::filesystem::path AtomicFile_TempName( const std::filesystem::path & path )
{
	return std::filesystem::path( path.string() + ".tmp" );
}

inline bool AtomicFile_Move( const std::string & from, const std::string & to )
{
	if( rename( from.c_str(), to.c_str() ) == 0 )
		return true;

	// rename refused: copy instead, keeping 'from' unless the copy is complete
	FILE * in = fopen( from.c_str(), "rb" );
	if( !in )
		return false;
	FILE * out = fopen( to.c_str(), "wb" );
	bool ok = out != nullptr;
	char buffer[ 4096 ];
	size_t n;
	while( ok && (n = fread( buffer, 1, sizeof( buffer ), in )) > 0 )
		ok = fwrite( buffer, 1, n, out ) == n;
	ok = ok && !ferror( in );
	fclose( in );
	if( out && fclose( out ) != 0 )
		ok = false;
	if( ok )
		remove( from.c_str() );
	return ok;
}

// If a swap was interrupted after the old file was removed, finish it. Call before reading.
inline void AtomicFile_Recover( const std::filesystem::path & path )
{
	std::error_code ec;
	const std::filesystem::path tmp( AtomicFile_TempName( path ) );
	if( !std::filesystem::exists( path, ec ) && std::filesystem::exists( tmp, ec ) )
		AtomicFile_Move( tmp.string(), path.string() );
}

// Swap the finished "<path>.tmp" into place.
inline bool AtomicFile_Commit( const std::filesystem::path & path )
{
	remove( path.string().c_str() );
	return AtomicFile_Move( AtomicFile_TempName( path ).string(), path.string() );
}

// False (and the old file untouched) if the data could not be written, e.g. a full card.
inline bool AtomicFile_Write( const std::filesystem::path & path, const void * data, size_t size )
{
	AtomicFile_Recover( path );
	const std::string tmp( AtomicFile_TempName( path ).string() );
	FILE * f = fopen( tmp.c_str(), "wb" );
	if( !f )
		return false;
	bool ok = fwrite( data, 1, size, f ) == size;
	if( fclose( f ) != 0 )
		ok = false;
	if( !ok )
	{
		remove( tmp.c_str() );
		return false;
	}
	return AtomicFile_Commit( path );
}
