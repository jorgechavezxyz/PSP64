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

#include "CheatOptionsScreen.h"
#include "Menu.h"
#include "UIContext.h"
#include "UITheme.h"
#include "UIScreen.h"
#include "UISetting.h"
#include "UISpacer.h"
#include "UICommand.h"

#include "Interface/ConfigOptions.h"
#include "Interface/Cheats.h"
#include "Core/ROM.h"
#include "RomFile/RomSettings.h"
#include "Graphics/ColourValue.h"
#include "Input/InputManager.h"
#include "DrawTextUtilities.h"

#include "Interface/Preferences.h"
#include "Utility/Stream.h"



class ICheatOptionsScreen : public CCheatOptionsScreen, public CUIScreen
{
	public:

		ICheatOptionsScreen( CUIContext * p_context, const RomID & rom_id );
		~ICheatOptionsScreen();

		// CCheatOptionsScreen
		virtual void				Run();

		// CUIScreen
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual bool				IsFinished() const									{ return mIsFinished; }

	private:
				void				OnBack();
		RomID						mRomID;
		std::string					mRomName;
		SRomPreferences				mRomPreferences;
		bool						mIsFinished;
	bool						mChanged = false;
		CUIElementBag				mElements;
};

//

class CCheatType : public CUISetting
{
public:
	CCheatType( u32 i,const char * name, bool * cheat_enabled, const char * description )
		:	CUISetting( name, description )
		,	mIndex( i )
		,	mCheatEnabled( cheat_enabled )
	{
	}
	// Make read only the cheat list if enable cheat code option is disable
	virtual bool			IsReadOnly() const
	{
		if(!*mCheatEnabled)
		{
			//Disable all active cheat codes
			CheatCodes_Disable( mIndex );
			return true;
		}
		return false;
	}

	virtual bool			IsSelectable()	const	{ return !IsReadOnly(); }

	virtual	void			OnSelected()
	{

		if(!codegrouplist[mIndex].active)
		{
			codegrouplist[mIndex].active = true;
		}
		else
		{
			CheatCodes_Disable( mIndex);
		}

	}
	virtual const char *	GetSettingName() const
	{
		return codegrouplist[mIndex].active ? "On" : "Off";
	}

private:
	u32						mIndex;
	bool *					mCheatEnabled;
};




CCheatOptionsScreen::~CCheatOptionsScreen() {}

std::unique_ptr<CCheatOptionsScreen>	CCheatOptionsScreen::Create( CUIContext * p_context, const RomID & rom_id )
{
	return std::make_unique<ICheatOptionsScreen>( p_context, rom_id );
}


ICheatOptionsScreen::ICheatOptionsScreen( CUIContext * p_context, const RomID & rom_id )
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

	// HACK: if cheatcode feature is forced in roms.ini, force preference too
	// This is done mainly to reflect that cheat option is being forced
	// We should handle this in preferences.cpp, since is kind of confusing for the user that forced options in roms.ini don't reflect it in preferences menu
	if(settings.CheatsEnabled)
		mRomPreferences.CheatsEnabled = true;

	// Read hack code for this rom
	// We always parse the cheat file when the cheat menu is accessed, to always have cheats ready to be used by the user without hassle
	// Also we do this to make sure we clear any non-associated cheats, we only parse once per ROM access too :)
	//
	CheatCodes_Read( mRomName.c_str(), CheatCodes_FileName(), mRomID.CountryID );

	if( codegroupcount == 0 )
	{
		mElements.Add(std::make_unique<CUICommandDummy>( "No cheats for this game", "" ) );
		return;
	}

	mElements.Add(std::make_unique<CBoolSetting>( &mRomPreferences.CheatsEnabled, "Use Cheats", "Turn this on, then choose cheats below. Cheats can break games: save first.", "On", "Off" ) );
	mElements.Add(std::make_unique<CUISpacer>( 6 ) );

	// ToDo: add a dialog if cheatcodes were truncated, aka MAX_CHEATCODE_PER_GROUP is reached
	for( u32 i = 0; i < MAX_CHEATCODE_PER_LOAD && i < u32( codegroupcount ); i++ )
	{
		mElements.Add(std::make_unique<CCheatType>( i, codegrouplist[i].name, &mRomPreferences.CheatsEnabled, codegrouplist[i].note ) );
	}
}


//

ICheatOptionsScreen::~ICheatOptionsScreen()
{
}


//

void	ICheatOptionsScreen::Update( float elapsed_time [[maybe_unused]], const glm::vec2 & stick [[maybe_unused]], u32 old_buttons, u32 new_buttons )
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


void	ICheatOptionsScreen::Render()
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

	UITheme::DrawTitleHeader( mpContext, "Cheats", mRomName.c_str() );
	UITheme::DrawFooter( mpContext, hints );
}


//

void	ICheatOptionsScreen::Run()
{
	CUIScreen::Run();
}


// Changes are kept when leaving the page. The card is only written when something changed.
void	ICheatOptionsScreen::OnBack()
{
	if( mChanged )
	{
		CPreferences::Get()->SetRomPreferences( mRomID, mRomPreferences );
		CPreferences::Get()->Commit();
		mRomPreferences.Apply();
	}
	mIsFinished = true;
}
