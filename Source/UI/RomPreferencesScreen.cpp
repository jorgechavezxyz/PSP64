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

#include <stdio.h>


#include "Interface/ConfigOptions.h"
#include "Core/ROM.h"
#include "RomFile/RomSettings.h"
#include "Graphics/ColourValue.h"
#include "Input/InputManager.h"
#include "DrawTextUtilities.h"
#include "Menu.h"
#include "RomPreferencesScreen.h"
#include "UIContext.h"
#include "UITheme.h"
#include "UIScreen.h"
#include "UISetting.h"
#include "UISpacer.h"
#include "UICommand.h"
#include "Interface/Preferences.h"
#include "HLEAudio/AudioPlugin.h"


namespace
{

	class CTextureHashFrequency : public CUISetting
	{
	public:
		CTextureHashFrequency( ETextureHashFrequency * setting, const std::string name, const char * description )
			:	CUISetting( name, description )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting = ETextureHashFrequency( ( *mSetting + 1 ) % NUM_THF ); }
		virtual	void			OnPrevious()			{ *mSetting = ETextureHashFrequency( ( *mSetting + NUM_THF - 1 ) % NUM_THF ); }

		virtual const char *	GetSettingName() const	{ return Preferences_GetTextureHashFrequencyDescription( *mSetting ); }

	private:
		ETextureHashFrequency *	mSetting;
	};



	class CAdjustControllerSetting : public CUISetting
	{
	public:
		CAdjustControllerSetting( u32 * setting, const char * name )
			:	CUISetting( name, "" )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting = (*mSetting + 1) % CInputManager::Get()->GetNumConfigurations(); }
		virtual	void			OnPrevious()			{ *mSetting = (*mSetting + CInputManager::Get()->GetNumConfigurations() - 1) % CInputManager::Get()->GetNumConfigurations(); }

		virtual const char *	GetSettingName() const	{ return CInputManager::Get()->GetConfigurationName( *mSetting ); }
		virtual const std::string	GetDescription() const	{ return CInputManager::Get()->GetConfigurationDescription( *mSetting ); }

	private:
		u32 *					mSetting;
	};


	class CAudioSetting : public CUISetting
	{
	public:
		CAudioSetting( EAudioPluginMode * setting, const char * name, const char * description )
			:	CUISetting( name, description )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting = (*mSetting < APM_ENABLED_SYNC) ? static_cast<EAudioPluginMode>(*mSetting + 1) : APM_DISABLED; }
		virtual	void			OnPrevious()			{ *mSetting = (*mSetting > APM_DISABLED)     ? static_cast<EAudioPluginMode>(*mSetting - 1) : APM_ENABLED_SYNC; }

		virtual const char *	GetSettingName() const
		{
			switch ( *mSetting )
			{
				case APM_DISABLED:			return "Off";
#if defined(DAEDALUS_PSP) && defined(DAEDALUS_PSP_USE_ME)
				case APM_ENABLED_ASYNC:
					switch( gMediaEngineState )
					{
						case MES_RUNNING:		return "On (Media Engine running)";
						case MES_FAILED:		return "On (Media Engine failed)";
						case MES_NOT_STARTED:	break;
					}
					return "On";
#else
				case APM_ENABLED_ASYNC:		return "On";
#endif
				case APM_ENABLED_SYNC:		return "On (main CPU)";
			}
			return "Unknown";
		}

#if defined(DAEDALUS_PSP) && defined(DAEDALUS_PSP_USE_ME)
		virtual const std::string	GetDescription() const
		{
			if( *mSetting != APM_ENABLED_ASYNC )
				return CUISetting::GetDescription();
			switch( gMediaEngineState )
			{
				case MES_RUNNING:		return "Sound is on. The PSP's second processor, the Media Engine, does the work.";
				case MES_FAILED:		return std::string( "The Media Engine is not running (" ) + gMediaEngineError + "), so the main CPU does the sound work. Restart PSP64 to try again.";
				case MES_NOT_STARTED:	break;
			}
			return "Fastest way to have sound: the PSP's second processor, the Media Engine, does the work.";
		}
#endif

	private:
		EAudioPluginMode		*mSetting;
	};

	class CZoomSetting : public CUISetting
	{
	public:
		CZoomSetting( f32 * setting, const char * name, const char * description )
			:	CUISetting( name, description )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting += 0.01f; *mSetting = *mSetting > 1.5f ? 1.5f : *mSetting;}
		virtual	void			OnPrevious()			{ *mSetting -= 0.01f; *mSetting = *mSetting < 1.0f ? 1.0f : *mSetting;}

		virtual const char *	GetSettingName() const	{ snprintf( mString, sizeof(mString), "%.0f%%", (double)(*mSetting*100.0f) ); return mString; }

	private:
		float *			mSetting;
		mutable char 	mString[8];
	};



	class CAdjustFrameskipSetting : public CUISetting
	{
	public:
		CAdjustFrameskipSetting( EFrameskipValue * setting, const char * name, const char * description )
			:	CUISetting( name, description )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting = EFrameskipValue( (*mSetting + 1) % NUM_FRAMESKIP_VALUES ); }
		virtual	void			OnPrevious()			{ *mSetting = EFrameskipValue( (*mSetting + NUM_FRAMESKIP_VALUES - 1) % NUM_FRAMESKIP_VALUES ); }

		virtual const char *	GetSettingName() const	{ return Preferences_GetFrameskipDescription( *mSetting ); }

	private:
		EFrameskipValue *		mSetting;
	};

	class CFSkipSetting : public CUISetting
	{
	public:
		CFSkipSetting( u32 * setting, const char * name, const char * description )
			:	CUISetting( name, description )
			,	mSetting( setting )
		{
		}

		virtual	void			OnNext()				{ *mSetting = (*mSetting < 2) ? (*mSetting + 1) : 0; }
		virtual	void			OnPrevious()			{ *mSetting = (*mSetting > 0) ? (*mSetting - 1) : 2; }

		virtual const char *	GetSettingName() const
		{
			switch ( *mSetting )
			{
				case 0:		return "Off";
				case 1:		return "Full speed";
				case 2:		return "Half speed";
			}
			return "?";
		}

	private:
		u32		*mSetting;
	};
}


//

class IRomPreferencesScreen : public CRomPreferencesScreen, public CUIScreen
{
	public:

		IRomPreferencesScreen( CUIContext * p_context, const RomID & rom_id );
		~IRomPreferencesScreen();

		// CRomPreferencesScreen
		virtual void				Run();

		// CUIScreen
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual bool				IsFinished() const									{ return mIsFinished; }

	private:
				void				OnBack();
				void				ResetDefaults();

	private:
		RomID						mRomID;
		std::string					mRomName;
		SRomPreferences				mRomPreferences;

		bool						mIsFinished;
	bool						mChanged = false;

		CUIElementBag				mElements;
};


CRomPreferencesScreen::~CRomPreferencesScreen() {}


std::unique_ptr<CRomPreferencesScreen>	CRomPreferencesScreen::Create( CUIContext * p_context, const RomID & rom_id )
{
	return std::make_unique<IRomPreferencesScreen>( p_context, rom_id );
}


IRomPreferencesScreen::IRomPreferencesScreen( CUIContext * p_context, const RomID & rom_id )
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

	mElements.Add(std::make_unique<CAudioSetting>( &mRomPreferences.AudioEnabled, "Sound", "Off is fastest. On uses the PSP's second processor. On (main CPU) is slower: try it if sound is wrong." ) );
	mElements.Add(std::make_unique<CAdjustControllerSetting>( &mRomPreferences.ControllerIndex, "Controls" ) );
	mElements.Add(std::make_unique<CAdjustFrameskipSetting>( &mRomPreferences.Frameskip, "Frame Skip", "Draws fewer frames. Can help heavy games, but movement gets less smooth." ) );
	mElements.Add(std::make_unique<CFSkipSetting>( &mRomPreferences.SpeedSyncEnabled, "Speed Limit", "Keeps games from running faster than on an N64." ) );
	mElements.Add(std::make_unique<CZoomSetting>( &mRomPreferences.ZoomX, "Zoom", "Makes the picture larger, for games with black borders." ) );
	mElements.Add(std::make_unique<CBoolSetting>( &mRomPreferences.FogEnabled, "Distance Fog", "Draws fog where games use it. Slower. Some games always have it on.", "On", "Off" ) );
	mElements.Add(std::make_unique<CTextureHashFrequency>( &mRomPreferences.CheckTextureHashFrequency, "Texture Check", "Looks for textures that changed. Slower. Try it if pictures in a game are wrong or old." ) );
	mElements.Add(std::make_unique<CUISpacer>( 6 ) );
	mElements.Add(std::make_unique<CUICommandImpl>(std::bind(&IRomPreferencesScreen::ResetDefaults, this ), "Restore Defaults", "Puts all settings of this game back, the advanced ones too. The defaults are the fastest." ) );
}


IRomPreferencesScreen::~IRomPreferencesScreen() {}



void	IRomPreferencesScreen::Update( float elapsed_time[[maybe_unused]], const glm::vec2 & stick[[maybe_unused]], u32 old_buttons, u32 new_buttons )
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

		auto element = mElements.GetSelectedElement();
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

void	IRomPreferencesScreen::Render()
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

	UITheme::DrawTitleHeader( mpContext, "Game Settings", mRomName.c_str() );
	UITheme::DrawFooter( mpContext, hints );
}


void	IRomPreferencesScreen::Run()
{
	CUIScreen::Run();
}


// Changes are kept when leaving the page. The card is only written when something changed.
void	IRomPreferencesScreen::OnBack()
{
	if( mChanged )
	{
		CPreferences::Get()->SetRomPreferences( mRomID, mRomPreferences );
		CPreferences::Get()->Commit();
		mRomPreferences.Apply();
	}
	mIsFinished = true;
}


void	IRomPreferencesScreen::ResetDefaults()
{
	const bool cheats = mRomPreferences.CheatsEnabled;	// Has its own page
	mRomPreferences.Reset();
	mRomPreferences.CheatsEnabled = cheats;
	mChanged = true;
}
