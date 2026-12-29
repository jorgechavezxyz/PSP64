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


#include "Base/Types.h"


#include <filesystem>

#include <chrono>
#include <iostream>
#include <string_view>
#include <vector>

#include "Core/ROM.h"
#include "Interface/SaveState.h"
#include "Graphics/NativeTexture.h"
#include "DrawTextUtilities.h"
#include "UICommand.h"
#include "UIContext.h"
#include "UITheme.h"
#include "UIElement.h"
#include "UIScreen.h"
#include "Menu.h"
#include "Dialogs.h"
#include "SavestateSelectorComponent.h"
#include "Utility/AtomicFile.h"
#include "Utility/Paths.h"
#include "Utility/Stream.h"
#include "Utility/Translate.h"


class ISavestateSelectorComponent : public CSavestateSelectorComponent
{
	public:

		ISavestateSelectorComponent( CUIContext * p_context, EAccessType accetype, std::function<void (const char *)> on_slot_selected, const std::filesystem::path& running_rom );
		~ISavestateSelectorComponent();

		// CUIScreen
		virtual void				Update( float elapsed_time, const glm::vec2 & stick, u32 old_buttons, u32 new_buttons );
		virtual void				Render();
		virtual bool				IsFinished() const									{ return mIsFinished; }
		virtual std::vector<UITheme::Hint>	GetHints() const;
	public:
		std::filesystem::path			current_slot_path;
		bool					isGameRunning;
	
	private:
		void				OnSlotSelected( u32 slot_idx );
		void				OnFolderSelected( u32 index );
		void				LoadFolders();
		void				LoadSlots();
		void				deleteSlot(u32 id_ss);
		bool					isDeletionAllowed;

	private:
		EAccessType				mAccessType;
		std::function<void(const char *)> 	mOnSlotSelected;

		u32					mSelectedSlot;
		bool					mIsFinished;

		CUIElementBag				mElements;
		std::vector<std::string> 		mElementTitle;
		bool					mSlotEmpty[ NUM_SAVESTATE_SLOTS ];
		std::filesystem::path		mPVFilename[ NUM_SAVESTATE_SLOTS ];
		std::filesystem::path		mPVScreenShot [ NUM_SAVESTATE_SLOTS ];
		s8						mPVExists[ NUM_SAVESTATE_SLOTS ];	//0=skip, 1=file exists, -1=show no preview
		std::shared_ptr<CNativeTexture>	mPreviewTexture;
		u32						mLastPreviewLoad;
		std::vector<u32>		mElementSlot;		// slot shown by each list row (empty slots are hidden when loading)

};


CSavestateSelectorComponent::~CSavestateSelectorComponent() {}


CSavestateSelectorComponent::CSavestateSelectorComponent( CUIContext * p_context )
:	CUIComponent( p_context )
{}


CSavestateSelectorComponent *	CSavestateSelectorComponent::Create( CUIContext * p_context, EAccessType accetype, std::function<void( const char *)>  on_slot_selected, const std::filesystem::path& running_rom )
{
	return new ISavestateSelectorComponent( p_context, accetype, on_slot_selected, running_rom );
}

namespace
{
	   void MakeSaveSlotPath(std::filesystem::path& path, std::filesystem::path& png_path, u32 slot_idx, const std::filesystem::path& slot_path)
    {
		//XXXX Todo Add support for alternative directories
        std::filesystem::path save_directory = setBasePath("SaveStates");
		// Some game names have characters a folder name can't ("v1.1/v1.2", ':')
		std::string folder = slot_path.string();
		for( char & ch : folder )
			if( strchr( "\\/:*?\"<>|", ch ) ) ch = '_';
        std::filesystem::path full_directory = save_directory / folder;

		std::string filename_png = FORMAT_NAMESPACE::format("saveslot{}.ss.png", slot_idx);
        std::string filename_ss = FORMAT_NAMESPACE::format("saveslot{}.ss", slot_idx);

        path = full_directory / filename_ss;
        png_path = full_directory / filename_png;
    }
}

ISavestateSelectorComponent::ISavestateSelectorComponent( CUIContext * p_context, EAccessType accetype, std::function<void (const char *)> on_slot_selected, const std::filesystem::path& running_rom )
:	CSavestateSelectorComponent( p_context )
,	mAccessType( accetype )
,	mOnSlotSelected( on_slot_selected )
,	mSelectedSlot( INVALID_SLOT )
,	mIsFinished( false )
{

	if(!running_rom.empty()){
		isGameRunning = true;
		current_slot_path = running_rom;
		LoadSlots();
		isDeletionAllowed=true;
	} else {
		isGameRunning = false;
		LoadFolders();
		isDeletionAllowed=false;
	}
}

void ISavestateSelectorComponent::LoadFolders() {
    u32 folderIndex = 0;
    const char* const description_text = "Show the savestates of this game.";

    // Clear unused vector or perform any other necessary cleanup
    mElements.Clear();
    mElementSlot.clear();
    mElementTitle.clear();
    mPreviewTexture = nullptr;

    // Clear variables if needed
    for (u32 i = 0; i < NUM_SAVESTATE_SLOTS; ++i) {
        mPVExists[i] = 0;
        mLastPreviewLoad = ~0;
    }
		std::filesystem::path saveStateDir = setBasePath("SaveStates");
		std::error_code ec;	// a missing SaveStates folder is an empty list, not an exit
		std::filesystem::create_directories( saveStateDir, ec );
		for( const auto& entry : std::filesystem::directory_iterator(saveStateDir, ec))
		{
			if (entry.is_directory()) 
			{
				std::string directoryName = entry.path().filename().string();
				if ((directoryName.size() > 2) && (directoryName != ".git"))
				{
					std::string str = directoryName;
					auto onSelected = [this, folderIndex]() { OnFolderSelected(folderIndex); };
					std::function<void()> functor = onSelected;
					auto element = std::make_unique<CUICommandImpl>(functor, str, description_text);
					mElements.Add(std::move(element));
					mElementTitle.push_back(directoryName);
					folderIndex++; 
				}
			}
		}
}
void ISavestateSelectorComponent::LoadSlots() {
    const char* description_text = (mAccessType == AT_SAVING) ? "Select the slot in which to save." : "Select the slot from which to load.";
    char date_string[30];
    
    // Clear unused vector
    mElements.Clear();
    mElementSlot.clear();
    mLastPreviewLoad = ~0;

    for (u32 i = 0; i < NUM_SAVESTATE_SLOTS; ++i) {
       std::string str = std::string("Slot ") + std::to_string(i + 1);
		 
        // std::filesystem::path filename_ss;
        MakeSaveSlotPath(mPVFilename [i], mPVScreenShot[i], i, current_slot_path);
		// Is outputting filenames correctly
        mPVExists[i] = std::filesystem::exists(mPVFilename[i]) ? 1 : -1;

		// Don't show unused slots on loading
		if (mAccessType == AT_LOADING && mPVExists[i]  != 1)
		{
			continue;
		}
        if (mPVExists[i] == 1) {

            mSlotEmpty[i] = false;
         } else {
             str += "  -  empty";
             mSlotEmpty[i] = true;
        }

        // Create UI elements based on slot availability
        std::unique_ptr<CUIElement> element = nullptr;
        if (mAccessType == AT_LOADING && mSlotEmpty[i]) {
            element = std::make_unique<CUICommandDummy>(str.c_str(), description_text);
        } else {
            auto onSelected = [this, i]() { OnSlotSelected(i); };
            std::function<void()> functor = onSelected;
            element = std::make_unique<CUICommandImpl>(functor, str.c_str(), description_text);
        }

        mElements.Add(std::move(element));
        mElementSlot.push_back(i);
    }
}



ISavestateSelectorComponent::~ISavestateSelectorComponent() {}


void	ISavestateSelectorComponent::Update( float elapsed_time [[maybe_unused]], const glm::vec2 & stick [[maybe_unused]], [[maybe_unused]] u32 old_buttons, u32 new_buttons )
{
	//	Trigger the save on the first update AFTER mSelectedSlot was set.
	//	This ensures we get at least one frame where we can display "Saving..." etc.
	if( mSelectedSlot != INVALID_SLOT && !mIsFinished )
	{
		mIsFinished = true;

		std::filesystem::path filename_ss;
		std::filesystem::path filename_png;
		MakeSaveSlotPath( filename_ss, filename_png, mSelectedSlot, current_slot_path );

		mOnSlotSelected( filename_ss.string().c_str());
	}

	// Newly pressed only: a held button must not act again when another one changes
	const u32 pressed = new_buttons & ~old_buttons;
	if( pressed == 0 || mIsFinished )
		return;

	// Before anything that needs a row: this must also work with an empty list
	if( pressed & (PSP_CTRL_CIRCLE|PSP_CTRL_SELECT) )
	{
		if( isGameRunning )
		{
			mIsFinished = true;
		}
		else if( isDeletionAllowed )		// in a game's slots: back to the list of games
		{
			LoadFolders();
			isDeletionAllowed = false;
		}
		return;
	}

	if( pressed & PSP_CTRL_UP )
		mElements.SelectPrevious();
	if( pressed & PSP_CTRL_DOWN )
		mElements.SelectNext();

	if( mElements.GetSelectedElement() == nullptr )
		return;

	if( pressed & (PSP_CTRL_CROSS|PSP_CTRL_START) )
	{
		// Copies: selecting a game rebuilds the list, which destroys the element being run
		const u32 row = mElements.GetSelectedIndex();
		if( isDeletionAllowed )
		{
			if( row < mElementSlot.size() )
				OnSlotSelected( mElementSlot[ row ] );
		}
		else
		{
			OnFolderSelected( row );
		}
	}
	else if( ( pressed & PSP_CTRL_SQUARE ) && mAccessType == AT_LOADING && isDeletionAllowed )
	{
		const u32 row = mElements.GetSelectedIndex();
		if( row < mElementSlot.size() )
		{
			const std::string prompt = "Delete slot " + std::to_string( mElementSlot[ row ] + 1 ) + "?";
			if( gShowDialog->Render( mpContext, prompt.c_str(), false ) )
				deleteSlot( mElementSlot[ row ] );
		}
	}
}

std::vector<UITheme::Hint> ISavestateSelectorComponent::GetHints() const
{
	std::vector<UITheme::Hint> hints;
	if( mElements.GetSelectedElement() != nullptr )
	{
		if( !isDeletionAllowed )
			hints.push_back( { UITheme::G_CROSS, "Open" } );
		else if( mAccessType == AT_SAVING )
			hints.push_back( { UITheme::G_CROSS, "Save" } );
		else
		{
			hints.push_back( { UITheme::G_CROSS, "Load" } );
			hints.push_back( { UITheme::G_SQUARE, "Delete" } );
		}
	}
	if( isGameRunning || isDeletionAllowed )
		hints.push_back( { UITheme::G_CIRCLE, "Back" } );
	return hints;
}

// Copyright (C) 2026 jorgechavezxyz (PSP64: savestate delete and preview slot mapping)
void	ISavestateSelectorComponent::deleteSlot(u32 slot_idx)
{
	if( slot_idx >= NUM_SAVESTATE_SLOTS )
		return;
	std::error_code ec;
	std::filesystem::remove( mPVFilename[ slot_idx ], ec );
	std::filesystem::remove( AtomicFile_TempName( mPVFilename[ slot_idx ] ), ec );	// or it would be recovered
	std::filesystem::remove( mPVScreenShot[ slot_idx ], ec );
	mPreviewTexture = nullptr;
	LoadSlots();
}
void	ISavestateSelectorComponent::Render()
{
	if( mSelectedSlot != INVALID_SLOT )
	{
		// One frame of "Saving..." / "Loading..." while the state is written
		const char * status_text = mAccessType == AT_SAVING ? SAVING_STATUS_TEXT : LOADING_STATUS_TEXT;
		mpContext->DrawTextAlign( 0, SCREEN_WIDTH, AT_CENTRE, SCREEN_HEIGHT / 2, status_text, UITheme::TextSelected() );
		return;
	}

	mElements.Draw( mpContext, UITheme::kMarginX, UITheme::kListRight, AT_LEFT, UITheme::kContentTop );

	auto element = mElements.GetSelectedElement();
	if( element == nullptr )
	{
		if( mElements.GetNumElements() == 0 )
		{
			mpContext->DrawText( UITheme::kMarginX, UITheme::kContentTop + UITheme::kRowH, isGameRunning || isDeletionAllowed ? "No savestates for this game" : "No savestates yet", UITheme::TextSelected() );
			mpContext->DrawTextArea( UITheme::kMarginX, UITheme::kContentTop + UITheme::kRowH + 6 * multipler, SCREEN_WIDTH - 2 * UITheme::kMarginX, UITheme::kRowH, "To make one, press SELECT during a game and choose Save State.", UITheme::TextDim(), VA_TOP );
		}
		return;
	}

	const u32 row = mElements.GetSelectedIndex();
	const u32 idx = row < mElementSlot.size() ? mElementSlot[ row ] : NUM_SAVESTATE_SLOTS;
	if( idx < NUM_SAVESTATE_SLOTS && mPVExists[ idx ] == 1 )
	{
		if( idx != mLastPreviewLoad )
		{
			mPreviewTexture = std::filesystem::exists( mPVScreenShot[ idx ] ) ? CNativeTexture::CreateFromPng( mPVScreenShot[ idx ], TexFmt_8888 ) : nullptr;
			mLastPreviewLoad = idx;
		}
		UITheme::DrawPreviewBox( mpContext, mPreviewTexture, 255, "No preview" );
	}
	else if( idx < NUM_SAVESTATE_SLOTS && mPVExists[ idx ] == -1 )
	{
		UITheme::DrawPreviewBox( mpContext, nullptr, 255, "Empty slot" );
	}

	UITheme::DrawInfo( mpContext, element->GetDescription() );
}


void	ISavestateSelectorComponent::OnSlotSelected( u32 slot_idx )
{
	if( slot_idx >= NUM_SAVESTATE_SLOTS )
		return;

	// Don't allow empty slots to be loaded
	if( mAccessType == AT_LOADING && mSlotEmpty[ slot_idx ] )
		return;

	if( mAccessType == AT_SAVING )
	{
		std::error_code ec;
		std::filesystem::create_directories( mPVFilename[ slot_idx ].parent_path(), ec );
	}

	mSelectedSlot = slot_idx;
}

void	ISavestateSelectorComponent::OnFolderSelected( u32 index )
{
	if( index >= mElementTitle.size() )
		return;
	current_slot_path = mElementTitle[index];
	LoadSlots();
	isDeletionAllowed=true;
}
