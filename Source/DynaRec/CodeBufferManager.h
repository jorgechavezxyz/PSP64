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

#ifndef DYNAREC_CODEBUFFERMANAGER_H_
#define DYNAREC_CODEBUFFERMANAGER_H_

#include "Base/Types.h"
#include <memory> 

class CCodeGenerator;

class CCodeBufferManager
{
public:
	virtual							~CCodeBufferManager() {}
	virtual	bool					Initialise() = 0;
	virtual void					Reset() = 0;
	virtual	void					Finalise() = 0;

	virtual	std::shared_ptr<CCodeGenerator>		StartNewBlock() = 0;
	virtual	u32						FinaliseCurrentBlock() = 0;
	// True when little space is left behind the last block
	virtual bool					IsNearlyFull() const		{ return false; }

	// Reusing the oldest code: see CFragmentCache::EvictOldest. Positions are the start of a block in each of the two buffers.
	virtual void					GetLastBlock( u32 start[2] ) const		{ start[0] = start[1] = 0; }
	virtual void					GetEnd( u32 end[2] ) const				{ end[0] = end[1] = 0; }
	virtual void					KeepUpTo( const u32 end[2] [[maybe_unused]] ) {}		// Never write below this until Reset()
	// Is there room for a block, plus extra bytes, without touching anything from the oldest block (null: none) on?
	virtual bool					MakeRoom( const u32 * p_oldest [[maybe_unused]], u32 extra [[maybe_unused]] ) { return !IsNearlyFull(); }
	virtual bool					CanReuse() const						{ return false; }

public:
	static	std::shared_ptr<CCodeBufferManager>	Create();
};


#endif // DYNAREC_CODEBUFFERMANAGER_H_
