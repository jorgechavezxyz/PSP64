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


#include <string>

#include "Core/CPU.h"
#include "Core/ROM.h"
#include "RomFile/RomSettings.h"
#include "Interface/SaveState.h"
#include "Graphics/ColourValue.h"
#include "Graphics/GraphicsContext.h"
#include "Utility/MathUtil.h"
#include "DrawTextUtilities.h"
#include "AboutComponent.h"
#include "GlobalSettingsComponent.h"
#include "MainMenuScreen.h"
#include "Menu.h"
#include "RomSelectorComponent.h"
#include "SelectedRomComponent.h"
#include "SavestateSelectorComponent.h"
#include "UIContext.h"
#include "UIScreen.h"
#include "SplashScreen.h"
#include "System/SystemInit.h"
#include "Interface/Preferences.h"
#include "Dialogs.h"
#include "UITheme.h"


namespace
{

	enum EMenuOption
	{
		MO_ROMS = 0,
		MO_SAVESTATES,
		MO_GLOBAL_SETTINGS,
		MO_ABOUT,
		NUM_MENU_OPTIONS,
	};

	const char * const	gMenuOptionNames[ NUM_MENU_OPTIONS ] =
	{
		"Games",
		"Save States",
		"Settings",
		"About",
	};
}

class IMainMenuScreen : public CMainMenuScreen, public CUIScreen
{
	public:

		IMainMenuScreen( CUIContext * p_context );
		~IMainMenuScreen();

		// CMainMenuScreen
		virtual void				Run();

		// CUIScreen
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual bool				IsFinished() const									{ return mIsFinished; }


	private:
				bool				SelectRom( const char * rom_filename );
				void				OnRomPlay( const char * rom_filename );
				void				OnRomOptions( const char * rom_filename );
				void				OnSavestateSelected( const char * savestate_filename );
				void				OnStartEmulation();

	private:
		bool						mIsFinished;

		u32							mCurrentOption;
		bool						mShowRomOptions;		// page of the chosen game, over the Games tab

		CUIComponent *				mOptionComponents[ NUM_MENU_OPTIONS ];
		CSelectedRomComponent *		mSelectedRomComponent;

		std::string					mRomFilename;
		RomID						mRomID;
};


CMainMenuScreen::~CMainMenuScreen() {}

std::unique_ptr<CMainMenuScreen>	CMainMenuScreen::Create( CUIContext * p_context )
{
	return std::make_unique<IMainMenuScreen>( p_context );
}


IMainMenuScreen::IMainMenuScreen( CUIContext * p_context )
:	CUIScreen( p_context )
,	mIsFinished( false )
,	mCurrentOption( MO_ROMS )
,	mShowRomOptions( false )
{
	for( u32 i = 0; i < NUM_MENU_OPTIONS; ++i )
	{
		mOptionComponents[ i ] = nullptr;
	}

	mSelectedRomComponent = CSelectedRomComponent::Create( mpContext, [this]() { this->OnStartEmulation(); });

	mOptionComponents[ MO_GLOBAL_SETTINGS ]	= CGlobalSettingsComponent::Create( mpContext );
	mOptionComponents[ MO_ROMS ] 			= CRomSelectorComponent::Create( mpContext, [this](const char *rom ) { this->OnRomPlay(rom); }, [this](const char *rom ) { this->OnRomOptions(rom); } );
	mOptionComponents[ MO_SAVESTATES ]		= CSavestateSelectorComponent::Create( mpContext, CSavestateSelectorComponent::AT_LOADING,[this](const char* savestate) { this->OnSavestateSelected(savestate); }, std::filesystem::path());
	mOptionComponents[ MO_ABOUT ]			= CAboutComponent::Create( mpContext );

}

IMainMenuScreen::~IMainMenuScreen()
{
	for( u32 i = 0; i < NUM_MENU_OPTIONS; ++i )
	{
		delete mOptionComponents[ i ];
	}
	delete mSelectedRomComponent;
}

void	IMainMenuScreen::Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons )
{
	const u32 pressed = new_buttons & ~old_buttons;

	if( mShowRomOptions )
	{
		if( pressed & PSP_CTRL_CIRCLE )
			mShowRomOptions = false;
		else
			mSelectedRomComponent->Update( elapsed_time, stick, old_buttons, new_buttons );
		return;
	}

	if( pressed & PSP_CTRL_LTRIGGER )
		mCurrentOption = ( mCurrentOption + NUM_MENU_OPTIONS - 1 ) % NUM_MENU_OPTIONS;
	if( pressed & PSP_CTRL_RTRIGGER )
		mCurrentOption = ( mCurrentOption + 1 ) % NUM_MENU_OPTIONS;

	mOptionComponents[ mCurrentOption ]->Update( elapsed_time, stick, old_buttons, new_buttons );
}


void	IMainMenuScreen::Render()
{
	UITheme::DrawBackground( mpContext );
	mpContext->SetFontStyle( CUIContext::FS_REGULAR );

	if( mShowRomOptions )
	{
		mSelectedRomComponent->Render();
		UITheme::DrawTitleHeader( mpContext, mSelectedRomComponent->GetRomName().c_str(), nullptr );
		std::vector<UITheme::Hint> hints = mSelectedRomComponent->GetHints();
		hints.push_back( { UITheme::G_CIRCLE, "Back" } );
		UITheme::DrawFooter( mpContext, hints );
		return;
	}

	mOptionComponents[ mCurrentOption ]->Render();
	UITheme::DrawTabHeader( mpContext, gMenuOptionNames, NUM_MENU_OPTIONS, mCurrentOption );
	std::vector<UITheme::Hint> hints = mOptionComponents[ mCurrentOption ]->GetHints();
	hints.push_back( { UITheme::G_LR, "Tabs" } );
	UITheme::DrawFooter( mpContext, hints );
}

void	IMainMenuScreen::Run()
{
	mIsFinished = false;
	CUIScreen::Run();

	// switch back to the emulator display
	CGraphicsContext::Get()->SwitchToChosenDisplay();

	// Clear everything to black - looks a bit tidier
	CGraphicsContext::Get()->ClearAllSurfaces();
}

bool	IMainMenuScreen::SelectRom( const char * rom_filename )
{
	u32			rom_size;
	ECicType	boot_type;

	if( !ROM_GetRomDetailsByFilename( rom_filename, &mRomID, &rom_size, &boot_type ) )
	{
		gShowDialog->Render( mpContext, "This file is not a readable N64 ROM", true );
		return false;
	}

	mRomFilename = rom_filename;
	mSelectedRomComponent->SetRomID( mRomID );
	return true;
}


void	IMainMenuScreen::OnRomPlay( const char * rom_filename )
{
	if( SelectRom( rom_filename ) )
		OnStartEmulation();
}


void	IMainMenuScreen::OnRomOptions( const char * rom_filename )
{
	mShowRomOptions = SelectRom( rom_filename );
}


// This feature is not really stable

void	IMainMenuScreen::OnSavestateSelected( const char * savestate_filename )
{
	// If the CPU is running we need to queue a request to load the state
	// (and possibly switch roms). Otherwise we just load the rom directly
	if( CPU_IsRunning() )
	{
		if( CPU_RequestLoadState( savestate_filename ) )
		{
			mIsFinished = true;
		}
		else
		{
			// Should report some kind of error
		}
	}
	else
	{
		const std::filesystem::path rom_filename = SaveState_GetRom(savestate_filename);

		if( rom_filename.empty() )
		{
			gShowDialog->Render( mpContext, "The game for this save state was not found", true );
			return;
		}
		if( !System_Open( rom_filename ) )
		{
			gShowDialog->Render( mpContext, "This game could not be opened", true );
			return;
		}
		if( !SaveState_LoadFromFile( savestate_filename ) )
		{
			System_Close();
			gShowDialog->Render( mpContext, "This save state could not be loaded", true );
			return;
		}

		mIsFinished = true;
	}
}


void	IMainMenuScreen::OnStartEmulation()
{
	if( !System_Open( mRomFilename ) )
	{
		gShowDialog->Render( mpContext, "This game could not be opened", true );
		return;
	}
	mIsFinished = true;
}

void DisplayRomsAndChoose(bool show_splash)
{
	// switch back to the LCD display
	CGraphicsContext::Get()->SwitchToLcdDisplay();

	auto	p_context =  CUIContext::Create();

	if(p_context != NULL)
	{
		p_context->ClearBackground(c32::Red);

		if( show_splash )
		{
			auto p_splash = CSplashScreen::Create( p_context );
			p_splash->Run();
		}

		auto p_main_menu = CMainMenuScreen::Create( p_context );
		p_main_menu->Run();
	}

	delete p_context;
}

