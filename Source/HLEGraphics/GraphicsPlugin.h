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

#pragma once

#ifndef PLUGINS_GRAPHICSPLUGIN_H_
#define PLUGINS_GRAPHICSPLUGIN_H_

class CGraphicsPlugin
{
	public:
		virtual ~CGraphicsPlugin();

		virtual bool		StartEmulation() = 0;

		virtual void		ViStatusChanged() = 0;
		virtual void		ViWidthChanged() = 0;
		virtual void		ProcessDList() = 0;

		virtual void		UpdateScreen() = 0;

		// The game goes on to draw another image. finished is the one it has drawn since the last picture was shown.
		virtual void		DrawImageChanged( u32 finished [[maybe_unused]], u32 next [[maybe_unused]], u32 size [[maybe_unused]] ) {}

		// The VI shows an image and the game has not run a single graphics task: the CPU draws the pictures (Namco Museum 64)
		virtual void		ShowCPUPicture( u32 origin [[maybe_unused]] ) {}

		// Draw what the CPU put into the image being drawn (width: in pixels, size: bytes per pixel) under what follows
		virtual void		DrawCPUBackground( u32 address [[maybe_unused]], u32 width [[maybe_unused]], u32 size [[maybe_unused]] ) {}

		virtual void		RomClosed() = 0;
};

//
//	This needs to be defined for all targets.
//
std::unique_ptr<CGraphicsPlugin> CreateGraphicsPlugin();
extern std::unique_ptr<CGraphicsPlugin> gGraphicsPlugin;

#endif // PLUGINS_GRAPHICSPLUGIN_H_
