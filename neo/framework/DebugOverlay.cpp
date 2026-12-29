/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "sys/platform.h"
#include "framework/DeclManager.h"
#include "renderer/RenderSystem.h"
#include "sys/sys_imgui.h"

#include "framework/DebugOverlay.h"

// the game doesn't run in every frame, so sections stay a bit longer to not flicker
static const int SECTION_KEEP_MSEC = 250;

idDebugOverlay	debugOverlay;

/*
================
idDebugOverlay::idDebugOverlay
================
*/
idDebugOverlay::idDebugOverlay( void ) {
	frame = 0;
	lastNumSections = 0;
	lastNumWindows = 0;
	for ( int i = 0; i < MAX_WINDOWS; i++ ) {
		lastWidth[i] = 0.0f;
	}
}

/*
================
idDebugOverlay::AddStat
================
*/
void idDebugOverlay::AddStat( const char *section, const char *name, const char *value ) {
	int i;

	for ( i = 0; i < sections.Num(); i++ ) {
		if ( sections[i].name == section ) {
			break;
		}
	}
	if ( i == sections.Num() ) {
		section_t &added = sections.Alloc();
		added.name = section;
		added.stats.Clear();
		added.frame = frame;
	}

	section_t &dest = sections[i];
	if ( dest.frame != frame ) {
		dest.stats.SetNum( 0, false );
		dest.frame = frame;
	}
	dest.time = Sys_Milliseconds();

	// the game can run more than once per frame
	for ( i = 0; i < dest.stats.Num(); i++ ) {
		if ( dest.stats[i].name == name ) {
			dest.stats[i].value = value;
			return;
		}
	}
	stat_t &stat = dest.stats.Alloc();
	stat.name = name;
	stat.value = value;
}

/*
================
idDebugOverlay::EndFrame
================
*/
void idDebugOverlay::EndFrame( void ) {
	const int now = Sys_Milliseconds();

	for ( int i = sections.Num() - 1; i >= 0; i-- ) {
		// a frame can take longer than that too
		if ( frame - sections[i].frame > 1 && now - sections[i].time > SECTION_KEEP_MSEC ) {
			sections.RemoveIndex( i );
		}
	}
	frame++;
}

/*
================
idDebugOverlay::DrawImGui
================
*/
void idDebugOverlay::DrawImGui( float &left, float &bottom ) {
#ifndef IMGUI_DISABLE
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	const float fontSize = ImGui::GetFontSize();
	const float border = fontSize * 0.5f;
	const float top = viewport->WorkPos.y + border;
	const float height = viewport->WorkSize.y - border * 2.0f - ImGui::GetStyle().WindowPadding.y * 2.0f;
	int numWindows = 0;

	left = viewport->WorkPos.x + viewport->WorkSize.x;
	bottom = viewport->WorkPos.y;

	// don't get narrower while the same sections are shown, so it doesn't move with every digit
	if ( sections.Num() != lastNumSections ) {
		lastNumSections = sections.Num();
		for ( int i = 0; i < MAX_WINDOWS; i++ ) {
			lastWidth[i] = 0.0f;
		}
	}

	// it must never take the mouse or the keyboard away from the game
	const int flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;

	for ( int first = 0; first < sections.Num() && numWindows < MAX_WINDOWS; numWindows++ ) {
		// as many sections as fit below each other, but at least one
		int end = first + 1;
		float used = ( sections[first].stats.Num() + 1 ) * fontSize;
		while ( end < sections.Num() && used + ( sections[end].stats.Num() + 1 ) * fontSize <= height ) {
			used += ( sections[end].stats.Num() + 1 ) * fontSize;
			end++;
		}

		ImGui::SetNextWindowPos( ImVec2( left - border, top ), ImGuiCond_Always, ImVec2( 1.0f, 0.0f ) );
		ImGui::SetNextWindowSizeConstraints( ImVec2( lastWidth[numWindows], 0.0f ), ImVec2( FLT_MAX, FLT_MAX ) );
		ImGui::SetNextWindowBgAlpha( 0.7f );
		ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( border, 0.0f ) );

		if ( ImGui::Begin( va( "DebugOverlay%i", numWindows ), NULL, flags ) && ImGui::BeginTable( "stats", 2, ImGuiTableFlags_SizingFixedFit ) ) {
			for ( int i = first; i < end; i++ ) {
				const section_t &section = sections[i];

				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextColored( ImVec4( 0.42f, 0.69f, 1.0f, 1.0f ), "%s", section.name.c_str() );

				for ( int j = 0; j < section.stats.Num(); j++ ) {
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::TextUnformatted( section.stats[j].name.c_str() );
					ImGui::TableNextColumn();
					ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + fontSize * 30.0f );
					ImGui::TextUnformatted( section.stats[j].value.c_str() );
					ImGui::PopTextWrapPos();
				}
			}
			ImGui::EndTable();
		}
		// a window has no useful size yet in the frame in which it appears
		if ( !ImGui::IsWindowAppearing() ) {
			lastWidth[numWindows] = ImGui::GetWindowWidth();
		}
		left = ImGui::GetWindowPos().x;
		bottom = Max( bottom, ImGui::GetWindowPos().y + ImGui::GetWindowHeight() );
		ImGui::End();
		ImGui::PopStyleVar();
		first = end;
	}
	if ( numWindows != lastNumWindows ) {
		lastNumWindows = numWindows;
		for ( int i = 0; i < MAX_WINDOWS; i++ ) {
			lastWidth[i] = 0.0f;
		}
	}
#endif
}

/*
================
idDebugOverlay::DrawWithoutImGui
================
*/
void idDebugOverlay::DrawWithoutImGui( void ) const {
	const idMaterial *font = declManager->FindMaterial( "textures/bigchars" );
	int y = 2;

	for ( int i = 0; i < sections.Num(); i++ ) {
		for ( int j = 0; j < sections[i].stats.Num(); j++ ) {
			const stat_t &stat = sections[i].stats[j];
			const idStr line = sections[i].name + ", " + stat.name + ": " + stat.value;
			const int x = idMath::Ftoi( renderSystem->GetVirtualWidth() ) - 5 - line.Length() * SMALLCHAR_WIDTH;

			renderSystem->DrawSmallStringExt( x, y, line.c_str(), colorWhite, true, font );
			y += SMALLCHAR_HEIGHT + 2;
		}
	}
}
