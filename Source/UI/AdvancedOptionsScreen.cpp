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
#include "AdvancedOptionsScreen.h"

#include "Menu.h"
#include "UIContext.h"
#include "UITheme.h"
#include "UIScreen.h"
#include "UISetting.h"
#include "UISpacer.h"
#include "UICommand.h"

#include "Interface/ConfigOptions.h"
#include "Core/ROM.h"
#include "RomFile/RomSettings.h"
#include "Graphics/ColourValue.h"
#include "Input/InputManager.h"
#include "DrawTextUtilities.h"
#include "Interface/Preferences.h"



class IAdvancedOptionsScreen : public CAdvancedOptionsScreen, public CUIScreen
{
	public:

		IAdvancedOptionsScreen( CUIContext * p_context, const RomID & rom_id );
		~IAdvancedOptionsScreen();

		// CAdvancedOptionsScreen
		virtual void				Run();

		// CUIScreen
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual bool				IsFinished() const									{ return mIsFinished; }

	private:
				void				OnBack();

	private:
		RomID						mRomID;
		std::string					mRomName;
		SRomPreferences				mRomPreferences;

		bool						mIsFinished;
	bool						mChanged = false;

		CUIElementBag				mElements;
};

CAdvancedOptionsScreen::~CAdvancedOptionsScreen() {}

std::unique_ptr<CAdvancedOptionsScreen>	CAdvancedOptionsScreen::Create( CUIContext * p_context, const RomID & rom_id )
{
	return std::make_unique<IAdvancedOptionsScreen>( p_context, rom_id );
}


IAdvancedOptionsScreen::IAdvancedOptionsScreen( CUIContext * p_context, const RomID & rom_id )
:	CUIScreen( p_context )
,	mRomID( rom_id )
,	mRomName( "?" )
,	mIsFinished( false )
{
	CPreferences::Get()->GetRomPreferences( mRomID, &mRomPreferences );

	RomSettings			settings;
	if ( CRomSettingsDB::Get()->GetSettings( rom_id, &settings ) )
	{
 		mRomName = settings.GameName;
	}

	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.DynarecEnabled, "Recompiler", "Turns N64 code into PSP code. Without it games are many times slower.", "On", "Off" ) );
#ifndef DAEDALUS_PSP	// The PSP recompiler always checks addresses
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.MemoryAccessOptimisation, "Fast Memory", "Faster. Turn off if this game crashes or freezes.", "On", "Off" ) );
#endif
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.PatchesEnabled, "Fast System Calls", "Replaces parts of the N64's system code. Faster. Turn off if this game crashes or freezes.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.DynarecLoopOptimisation, "Fast Loops", "Faster. Turn off if this game crashes or freezes.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.DynarecDoublesOptimisation, "Fast Math", "Faster, less exact calculations. Turn off if things in this game move wrongly.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.DoubleDisplayEnabled, "Double Display Lists", "Faster. Turn off if the picture flickers.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.CleanSceneEnabled, "Clear Screen", "Clears the screen before each frame. Turn on if garbage stays on the screen.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.ClearDepthFrameBuffer, "Clear Depth Buffer", "For sun glare in Zelda and the camera in Donkey Kong 64. Leave off elsewhere.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.VideoRateMatch, "Match Video Rate", "Can make sluggish games react faster, such as Rayman 2 and Earthworm Jim.", "On", "Off" ) );
	mElements.Add( std::make_unique<CBoolSetting>( &mRomPreferences.AudioRateMatch, "Match Sound Rate", "When a game runs slowly, plays its sound slower and lower instead of leaving gaps.", "On", "Off" ) );
}


IAdvancedOptionsScreen::~IAdvancedOptionsScreen() {}


void	IAdvancedOptionsScreen::Update( float elapsed_time [[maybe_unused]],  const glm::vec2 & stick [[maybe_unused]], u32 old_buttons, u32 new_buttons )
{
	if(old_buttons != new_buttons)
	{
		// Newly pressed only: a held button must not act again when another one changes
		const u32 pressed = new_buttons & ~old_buttons;

		if( pressed & PSP_CTRL_CIRCLE )
		{
			OnBack();
			return;
		}
		if( pressed & PSP_CTRL_UP )
		{
			mElements.SelectPrevious();
		}
		if( pressed & PSP_CTRL_DOWN )
		{
			mElements.SelectNext();
		}

		auto	element = mElements.GetSelectedElement();
		if( element != NULL )
		{
			if( pressed & PSP_CTRL_LEFT )
			{
				element->OnPrevious();
				mChanged = true;
			}
			if( pressed & PSP_CTRL_RIGHT )
			{
				element->OnNext();
				mChanged = true;
			}
			if( pressed & (PSP_CTRL_CROSS|PSP_CTRL_START) )
			{
				element->OnSelected();
				mChanged = true;
			}
		}
	}
}

void	IAdvancedOptionsScreen::Render()
{
	std::vector<UITheme::Hint> hints = UITheme::ElementHints( mElements.GetSelectedElement() );
	hints.push_back( { UITheme::G_CIRCLE, "Back" } );

	UITheme::DrawBackground( mpContext );
	mpContext->SetFontStyle( CUIContext::FS_REGULAR );

	mElements.Draw( mpContext, UITheme::kMarginX, SCREEN_WIDTH - UITheme::kMarginX - 6 * multipler, AT_LEFT, UITheme::kContentTop );

	if( auto element = mElements.GetSelectedElement(); element != nullptr )
	{
		UITheme::DrawInfo( mpContext, element->GetDescription() );
	}

	UITheme::DrawTitleHeader( mpContext, "Advanced Settings", mRomName.c_str() );
	UITheme::DrawFooter( mpContext, hints );
}


void	IAdvancedOptionsScreen::Run()
{
	CUIScreen::Run();
}


// Changes are kept when leaving the page. The card is only written when something changed.
void	IAdvancedOptionsScreen::OnBack()
{
	if( mChanged )
	{
		CPreferences::Get()->SetRomPreferences( mRomID, mRomPreferences );
		CPreferences::Get()->Commit();
		mRomPreferences.Apply();
	}
	mIsFinished = true;
}
