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

#include "Graphics/ColourValue.h"

// #include "AdjustDeadzoneScreen.h"
#include "GlobalSettingsComponent.h"
#include "DrawTextUtilities.h"
#include "Dialogs.h"
#include "UIContext.h"
#include "UITheme.h"
#include "UIScreen.h"
#include "UISetting.h"
#include "UICommand.h"
#include "UISpacer.h"
#include "Menu.h"


#include "System/Thread/Thread.h"
#include "Utility/FramerateLimiter.h"
#include "Interface/Preferences.h"

#include "Utility/Paths.h"
#include "Utility/Translate.h"

#include "Input/InputManager.h"


extern int HAVE_DVE;
extern int PSP_TV_CABLE;
extern bool PSP_IS_SLIM;


namespace
{

	class CViewPortSetting : public CUISetting
	{
	public:
		CViewPortSetting( const char * name, const char * description )
			:	CUISetting( name, description )
		{
		}

		virtual	void	OnNext()				{ gGlobalPreferences.ViewportType = EViewportType( (gGlobalPreferences.ViewportType+1) % NUM_VIEWPORT_TYPES ); }
		virtual	void	OnPrevious()			{ gGlobalPreferences.ViewportType = EViewportType( (gGlobalPreferences.ViewportType + NUM_VIEWPORT_TYPES - 1) % NUM_VIEWPORT_TYPES ); }

		virtual const char *	GetSettingName() const
		{
			if ( gGlobalPreferences.TVEnable )
			{
				if ( gGlobalPreferences.TVType == TT_4_3 )
				{
					switch( gGlobalPreferences.ViewportType )
					{
					case VT_UNSCALED_4_3:	return "4:3 no overscan (640x448)";
					case VT_SCALED_4_3:		return "4:3 overscan (658x460)";
					case VT_FULLSCREEN:		return "Full screen (720x460)";
					case VT_FULLSCREEN_HD:	return "Widescreen (720x460)";
					}
					#ifdef DAEDALUS_DEBUG_CONSOLE
					DAEDALUS_ERROR( "Unhandled viewport type" );
					#endif
					return "?";
				}
				else
				{
					switch( gGlobalPreferences.ViewportType )
					{
					case VT_UNSCALED_4_3:	return "4:3 no overscan (528x448)";
					case VT_SCALED_4_3:		return "4:3 overscan (542x460)";
					case VT_FULLSCREEN:		return "Full screen (720x460)";
					case VT_FULLSCREEN_HD:	return "Widescreen (720x460)";
					}
						#ifdef DAEDALUS_DEBUG_CONSOLE
					DAEDALUS_ERROR( "Unhandled viewport type" );
					#endif
					return "?";
				}
			}
			else
			{
				switch( gGlobalPreferences.ViewportType )
				{
				case VT_UNSCALED_4_3:	return "Original (320x240)";
				case VT_SCALED_4_3:		return "4:3 (362x272)";
				case VT_FULLSCREEN:		return "Full screen (480x272)";
				case VT_FULLSCREEN_HD:	return "Widescreen (480x272)";
				}
					#ifdef DAEDALUS_DEBUG_CONSOLE
				DAEDALUS_ERROR( "Unhandled viewport type" );
				#endif
				return "?";
			}
		}
	};

	class CTVTypeSetting : public CUISetting
	{
	public:
		CTVTypeSetting( const char * name, const char * description )
			:	CUISetting( name, description )
		{
		}

		virtual	void	OnNext()				{ gGlobalPreferences.TVType = ETVType( gGlobalPreferences.TVType ^ 1 ); }
		virtual	void	OnPrevious()			{ gGlobalPreferences.TVType = ETVType( gGlobalPreferences.TVType ^ 1 ); }

		virtual const char *	GetSettingName() const
		{
			switch( gGlobalPreferences.TVType )
			{
			case TT_4_3:			return "4:3 SDTV";
			case TT_WIDESCREEN:		return "16:9 HDTV";
			}
				#ifdef DAEDALUS_DEBUG_CONSOLE
			DAEDALUS_ERROR( "Unhandled TV type" );
			#endif
			return "?";
		}
	};

	class CLanguage : public CUISetting
	{
	public:
		CLanguage(  const char * name, const char * description )
			:	CUISetting( name, description )
		{
		}

		virtual	void		OnNext()		{ Choose( gGlobalPreferences.Language < Translate_Number() ? gGlobalPreferences.Language + 1 : 0 ); }
		virtual	void		OnPrevious()	{ Choose( gGlobalPreferences.Language > 0 ? gGlobalPreferences.Language - 1 : Translate_Number() ); }

		static void			Choose( u32 language )
		{
			gGlobalPreferences.Language = language;
			Translate_Read( language, "Languages/" );	// English has no file: this only unloads the last one
		}
		virtual const char *	GetSettingName() const
		{
			return Translate_Name( gGlobalPreferences.Language );
		}
	};


	class CColorSetting : public CUISetting
	{
	public:
		CColorSetting(  const char * name, const char * description )
			:	CUISetting( name, description )
		{
		}

		virtual	void		OnNext()		{ gGlobalPreferences.GuiColor = EGuiColor( (gGlobalPreferences.GuiColor+1) % NUM_COLOR_TYPES ); }
		virtual	void		OnPrevious()	{ gGlobalPreferences.GuiColor = EGuiColor( (gGlobalPreferences.GuiColor + NUM_COLOR_TYPES - 1) % NUM_COLOR_TYPES ); }

		virtual const char *	GetSettingName() const
		{
			switch ( gGlobalPreferences.GuiColor )
			{
				case BLACK:		return "Default";
				case RED:		return "Red";
				case GREEN:		return "Green";
				case MAGENTA:	return "Magenta";
				case BLUE:		return "Blue";
				case TURQUOISE:	return "Turquoise";
				case ORANGE:	return "Orange";
				case PURPLE:	return "Purple";
				case GREY:		return "Grey";
			}
				#ifdef DAEDALUS_DEBUG_CONSOLE
			DAEDALUS_ERROR( "Unknown Color" );
			#endif
			return "?";
		}
	};

}

class IGlobalSettingsComponent : public CGlobalSettingsComponent
{
	public:

		IGlobalSettingsComponent( CUIContext * p_context );
		~IGlobalSettingsComponent();

		// CUIComponent
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual std::vector<UITheme::Hint>	GetHints() const				{ return UITheme::ElementHints( mElements.GetSelectedElement() ); }

	private:
		void						ResetSettings();

		CUIElementBag				mElements;
};


CGlobalSettingsComponent::CGlobalSettingsComponent( CUIContext * p_context )
:	CUIComponent( p_context )
{}


CGlobalSettingsComponent::~CGlobalSettingsComponent() {}


CGlobalSettingsComponent *	CGlobalSettingsComponent::Create( CUIContext * p_context )
{
	return new IGlobalSettingsComponent( p_context );
}

IGlobalSettingsComponent::IGlobalSettingsComponent( CUIContext * p_context )
:	CGlobalSettingsComponent( p_context )
{

	mElements.Add(std::make_unique<CViewPortSetting>( "Screen Size", "The size and shape of the picture." ) );
#if DAEDALUS_PSP
	if (HAVE_DVE && PSP_TV_CABLE > 0)
	{
		mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.TVEnable, "TV Output", "Shows the picture on a TV connected by cable. Restart PSP64 after turning this on.", "On", "Off" ) );
		mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.TVLaced, "TV Interlaced", "For TVs that need an interlaced picture.", "On", "Off" ) );
		mElements.Add(std::make_unique<CTVTypeSetting>( "TV Type", "The shape of the TV." ) );
	}
	else
	{
		gGlobalPreferences.TVEnable = false;
	}
#endif
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.DisplayFramerate, "Show Speed", "Shows the speed and the frame rate while you play.", "On", "Off" ) );
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.ForceLinearFilter, "Smooth Textures", "Softens textures that games draw with sharp edges.", "On", "Off" ) );
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.RumblePak, "Controller Pak", "What is plugged into the N64 controller. Many games save to the Memory Pak.", "Rumble Pak", "Memory Pak" ) );

#if DAEDALUS_PSP
	if (PSP_IS_SLIM)
		mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.LargeROMBuffer, "Load Games", "Completely: starts slower, plays smoothest. While playing: starts faster, can stutter. Used from the next game on.", "While playing", "Completely" ) );
#endif

#ifdef DAEDALUS_DEBUG_DISPLAYLIST
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.HighlightInexactBlendModes, "Highlight Inexact Blend Modes",	"Replace inexact blend modes with a placeholder texture.", "Yes", "No" ) );
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.CustomBlendModes, "Use Custom Blend Modes",	"Debugging tool to disable custom blendmodes.", "Yes", "No" ) );
#endif
	mElements.Add(std::make_unique<CBoolSetting>( &gGlobalPreferences.BatteryWarning, "Low Battery Warning", "Tells you when the battery is almost empty.", "On", "Off" ) );
	mElements.Add(std::make_unique<CColorSetting>( "Menu Color", "The color of these menus." ) );
	mElements.Add(std::make_unique<CLanguage>( "Language", "The language of these menus." ) );
	mElements.Add(std::make_unique<CUISpacer>( 6 ) );
	mElements.Add(std::make_unique<CUICommandImpl>( std::bind( &IGlobalSettingsComponent::ResetSettings, this ), "Reset All Settings", "Puts the settings of PSP64 and of every game back. Your saves stay. PSP64 closes afterwards." ) );
}


IGlobalSettingsComponent::~IGlobalSettingsComponent() {}


void	IGlobalSettingsComponent::ResetSettings()
{
	if( !gShowDialog->Render( mpContext, "Reset all settings?", false ) )
		return;

	std::filesystem::remove( setBasePath( "Preferences.ini" ) );
	std::filesystem::remove( setBasePath( "rom.db" ) );		// The list of known games is made again
	ThreadSleepMs( 1000 );	// Let the card finish

	gShowDialog->Render( mpContext, "Done. PSP64 will close now.", true );
	exit( 0 );
}


void	IGlobalSettingsComponent::Update( float elapsed_time [[maybe_unused]], const glm::vec2 & stick [[maybe_unused]], u32 old_buttons, u32 new_buttons )
{
	if(old_buttons != new_buttons)
	{
		// Newly pressed only: a held button must not act again when another one changes
		const u32 pressed = new_buttons & ~old_buttons;

		if( pressed & PSP_CTRL_UP )
		{
			mElements.SelectPrevious();
		}
		if( pressed & PSP_CTRL_DOWN )
		{
			mElements.SelectNext();
		}


		auto element =   mElements.GetSelectedElement();
		if( element != NULL )
		{
			if( pressed & PSP_CTRL_LEFT )
			{
				element->OnPrevious();
			} 
			if( pressed & PSP_CTRL_RIGHT )
			{
				element->OnNext();
			}
			if( pressed & (PSP_CTRL_CROSS|PSP_CTRL_START) )
			{
				element->OnSelected();
			}
		}
	}
}


void	IGlobalSettingsComponent::Render()
{
	mElements.Draw( mpContext, UITheme::kMarginX, SCREEN_WIDTH - UITheme::kMarginX - 6 * multipler, AT_LEFT, UITheme::kContentTop );

	if( auto element = mElements.GetSelectedElement(); element != nullptr )
	{
		UITheme::DrawInfo( mpContext, element->GetDescription() );
	}
}
