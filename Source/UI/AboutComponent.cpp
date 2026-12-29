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
#include "AboutComponent.h"

#include "UIContext.h"
#include "UITheme.h"
#include "UIScreen.h"
#include <iostream>
#include "Graphics/ColourValue.h"
#include "Graphics/NativeTexture.h"
#include "Utility/MathUtil.h"
#include "DrawTextUtilities.h"

#include "Base/Macros.h"
#include "Utility/Translate.h"
#include "Menu.h"

#include <cstring>

class IAboutComponent : public CAboutComponent
{
	public:

		IAboutComponent( CUIContext * p_context );
		~IAboutComponent();

		// CUIComponent
		virtual void				Update( f32 elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();

	private:
		std::shared_ptr<CNativeTexture>		mpTexture;
};


CAboutComponent::CAboutComponent( CUIContext * p_context )
:	CUIComponent( p_context )
 {}


CAboutComponent::~CAboutComponent() {}


CAboutComponent *	CAboutComponent::Create( CUIContext * p_context )
{
	return new IAboutComponent( p_context );
}

IAboutComponent::IAboutComponent( CUIContext * p_context )
:	CAboutComponent( p_context )
,	mpTexture( CNativeTexture::CreateFromPng( LOGO_FILENAME, TexFmt_8888 ) )
{}


IAboutComponent::~IAboutComponent() {}

void	IAboutComponent::Update( float elapsed_time [[maybe_unused]], const glm::vec2 & stick [[maybe_unused]], u32 old_buttons [[maybe_unused]], u32 new_buttons [[maybe_unused]] ) {}


void	IAboutComponent::Render()
{
	auto centred = [this]( s32 y, const std::string & text, c32 colour )
	{
		const s32 w = s32( mpContext->GetTextWidth( text.c_str() ) * UITheme::kSmallScale );
		mpContext->DrawTextScale( ( SCREEN_WIDTH - w ) / 2, y, UITheme::kSmallScale, text, colour );
	};

	s32 y = UITheme::kContentTop + 26 * multipler;
	mpContext->SetFontStyle( CUIContext::FS_HEADING );
	mpContext->DrawTextAlign( 0, SCREEN_WIDTH, AT_CENTRE, y, DAEDALUS_VERSION_TEXT, UITheme::TextSelected() );
	mpContext->SetFontStyle( CUIContext::FS_REGULAR );

	const s32 line_height = 14 * multipler;
	y += 16 * multipler;
	static const std::string build = DAEDALUS_BUILD_TEXT + __DATE__;
	centred( y, build, UITheme::TextDim() );
	y += 10 * multipler;
	mpContext->DrawRect( SCREEN_WIDTH / 2 - 30 * multipler, y, 60 * multipler, 2 * multipler, UITheme::Accent() );
	y += 18 * multipler;

	for( const auto& str : INFO_TEXT )
	{
		centred( y, str, UITheme::Text() );
		y += line_height;
	}

	y += 8 * multipler;
	centred( y, URL_TEXT_1, UITheme::Accent() );	y += line_height;
	centred( y, URL_TEXT_2, UITheme::Accent() );
}
