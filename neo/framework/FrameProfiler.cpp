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
#include "framework/StatSystem.h"
#include "renderer/RenderSystem.h"
#include "sys/sys_imgui.h"
#include "sys/sys_public.h"

#include "framework/FrameProfiler.h"

static idStatGroup stat_unit( "unit", "how long a frame takes on the CPU and the graphics card, and what limits the frame rate" );
static idStatGroup stat_unitGraph( "unitGraph", "the same as a graph of the last frames" );
static idStatGroup stat_cpu( "cpu", "how long the parts of the CPU's work take" );
static idStatGroup stat_gpu( "gpu", "how long the passes of the renderer take on the graphics card" );

// the numbers couldn't be read if they changed in every frame
static const double UPDATE_MSEC = 500.0;

idFrameProfiler	frameProfiler;

/*
==================
ShowFrameRate
==================
*/
static const int FPS_FRAMES = 64;
static const float FPS_MAX_FRAME_MSEC = 2000.0f;
static void ShowFrameRate( void ) {
	static float previousTimes[FPS_FRAMES];
	static int	index;
	static double previous;

	// don't use serverTime, because that will be drifting to
	// correct for internet lag changes, timescales, timedemos, etc
	double t = Sys_MillisecondsPrecise();
	float frameTime = t - previous;
	previous = t;

	// nothing was drawn for a while, for example because it was switched off
	if ( frameTime > FPS_MAX_FRAME_MSEC ) {
		index = 0;
		// the level editor goes on drawing as long as there is something to show
		common->ShowDebugStat( "Frame rate", "fps", "-" );
		return;
	}

	previousTimes[index % FPS_FRAMES] = frameTime;
	index++;

	// average multiple frames together to smooth changes out a bit
	const int numFrames = Min( index, FPS_FRAMES );
	float total = 0.0f;
	float minTime = FPS_MAX_FRAME_MSEC;
	float maxTime = 0;
	for ( int i = 0 ; i < numFrames ; i++ ) {
		float pt = previousTimes[i];
		total += pt;
		minTime = Min( minTime, pt );
		maxTime = Max( maxTime, pt );
	}
	if ( total == 0.0f ) {
		total = 0.1f;
	}

	common->ShowDebugStat( "Frame rate", "fps", "%.2f", 1000.0f * numFrames / total );
	common->ShowDebugStat( "Frame rate", "average", "%.2f ms", total / numFrames );
	common->ShowDebugStat( "Frame rate", "shortest", "%.2f ms", minTime );
	common->ShowDebugStat( "Frame rate", "longest", "%.2f ms", maxTime );
}

static idStatGroup stat_fps( "fps", "frames per second, and how long they take", ShowFrameRate );

/*
================
idFrameProfiler::idFrameProfiler
================
*/
idFrameProfiler::idFrameProfiler( void ) {
	enabled = false;
	frame = 0;
	Clear();
}

/*
================
idFrameProfiler::Clear
================
*/
void idFrameProfiler::Clear( void ) {
	numFrames = -1;
	frameStart = 0.0;
	lastUpdate = 0.0;
	cpu.numRows = 0;
	waits.numRows = 0;
	gpu.numRows = 0;
	depth = 0;
	averageFrame = 0.0f;
	highestFrame = 0.0f;
	averageGpu = -1.0f;
	highestGpu = 0.0f;
	fullHeight = 0.0f;
	lastScale = 1.0f;
	for ( int i = 0; i < NUM_PROFILE_WAITS; i++ ) {
		averageWait[i] = 0.0f;
	}
	for ( int i = 0; i < HISTORY; i++ ) {
		frameMsec[i] = 0.0f;
		waitMsec[i] = 0.0f;
		gpuMsec[i] = -1.0f;
	}
}

/*
================
idFrameProfiler::BeginFrame
================
*/
void idFrameProfiler::BeginFrame( void ) {
	const bool wanted = stat_unit.IsShown() || stat_unitGraph.IsShown() || stat_cpu.IsShown() || stat_gpu.IsShown();
	if ( !wanted ) {
		enabled = false;
		return;
	}

	const double now = Sys_MillisecondsPrecise();
	if ( !enabled ) {
		Clear();
		enabled = true;
	} else {
		frameMsec[frame % HISTORY] = (float)( now - frameStart );
		numFrames = Min( numFrames + 1, HISTORY - 1 );
		if ( numFrames > 0 && now - lastUpdate >= UPDATE_MSEC ) {
			lastUpdate = now;
			Update();
		}
	}

	frame++;
	frameStart = now;
	depth = 0;		// an error can have ended the last frame early
	const int slot = frame % HISTORY;
	frameMsec[slot] = 0.0f;
	waitMsec[slot] = 0.0f;
	gpuMsec[slot] = -1.0f;
	if ( !D3::ImGuiHooks::IsImguiEnabled() ) {
		ShowWithoutImGui();
	}
	table_t * const tables[3] = { &cpu, &waits, &gpu };
	for ( table_t *table : tables ) {
		for ( int i = 0; i < table->numRows; i++ ) {
			table->rows[i].msec[slot] = 0.0f;
		}
	}
}

/*
================
idFrameProfiler::FindRow

Adds it if there is none. Names are copied, because those of the game go away with its library
================
*/
int idFrameProfiler::FindRow( table_t &table, const char *name, int parent, profileWait_t wait ) {
	for ( int i = 0; i < table.numRows; i++ ) {
		if ( table.rows[i].parent == parent && idStr::Cmp( table.rows[i].name, name ) == 0 ) {
			return i;
		}
	}
	if ( table.numRows == MAX_ROWS ) {
		return -1;
	}
	row_t &row = table.rows[table.numRows];
	row.name = name;
	row.parent = parent;
	row.wait = wait;
	row.average = 0.0f;
	row.highest = 0.0f;
	for ( int i = 0; i < HISTORY; i++ ) {
		row.msec[i] = 0.0f;
	}
	return table.numRows++;
}

/*
================
idFrameProfiler::BeginScope
================
*/
void idFrameProfiler::BeginScope( const char *name, profileWait_t wait ) {
	if ( !enabled ) {
		return;
	}
	if ( depth < MAX_DEPTH ) {
		scope_t &scope = scopes[depth];
		const int parent = depth > 0 ? scopes[depth - 1].row : -1;
		scope.row = wait == PROFILE_WORK ? FindRow( cpu, name, parent, wait ) : FindRow( waits, name, -1, wait );
		scope.wait = wait;
		scope.waited = 0.0;
		scope.start = Sys_MillisecondsPrecise();
	}
	depth++;
}

/*
================
idFrameProfiler::EndScope
================
*/
void idFrameProfiler::EndScope( void ) {
	if ( !enabled || depth == 0 ) {
		return;
	}
	depth--;
	if ( depth >= MAX_DEPTH ) {
		return;
	}
	const scope_t &scope = scopes[depth];
	const double msec = Sys_MillisecondsPrecise() - scope.start;
	if ( scope.wait != PROFILE_WORK ) {
		AddWait( scope.row, msec );
		return;
	}
	if ( scope.row != -1 ) {
		cpu.rows[scope.row].msec[frame % HISTORY] += (float)( msec - scope.waited );
	}
	if ( depth > 0 ) {
		scopes[depth - 1].waited += scope.waited;
	}
}

/*
================
idFrameProfiler::AddWait
================
*/
void idFrameProfiler::AddWait( int row, double msec ) {
	if ( row != -1 ) {
		waits.rows[row].msec[frame % HISTORY] += (float)msec;
	}
	waitMsec[frame % HISTORY] += (float)msec;
	if ( depth > 0 ) {
		scopes[Min( depth, MAX_DEPTH ) - 1].waited += msec;
	}
}

/*
================
idFrameProfiler::AddTime
================
*/
void idFrameProfiler::AddTime( const char *name, profileWait_t wait, double msec ) {
	if ( !enabled ) {
		return;
	}
	if ( wait != PROFILE_WORK ) {
		AddWait( FindRow( waits, name, -1, wait ), msec );
		return;
	}
	const int parent = depth > 0 ? scopes[Min( depth, MAX_DEPTH ) - 1].row : -1;
	const int row = FindRow( cpu, name, parent, wait );
	if ( row != -1 ) {
		cpu.rows[row].msec[frame % HISTORY] += (float)msec;
	}
}

/*
================
idFrameProfiler::AddGpuTime
================
*/
void idFrameProfiler::AddGpuTime( int gpuFrame, const char *pass, double msec ) {
	// it can be from before the profiler was switched off and on again
	if ( !enabled || gpuFrame > frame || gpuFrame < frame - numFrames ) {
		return;
	}
	const int slot = gpuFrame % HISTORY;
	const int row = FindRow( gpu, pass, -1, PROFILE_WORK );
	if ( row != -1 ) {
		gpu.rows[row].msec[slot] += (float)msec;
	}
	gpuMsec[slot] = Max( gpuMsec[slot], 0.0f ) + (float)msec;
}

/*
================
idFrameProfiler::UpdateRows

Known has a negative number for each frame without times
================
*/
void idFrameProfiler::UpdateRows( table_t &table, int numAveraged, const float *known ) {
	for ( int i = 0; i < table.numRows; i++ ) {
		row_t &row = table.rows[i];
		float sum = 0.0f;
		int num = 0;
		row.highest = 0.0f;
		for ( int j = 0; j < numFrames; j++ ) {
			const int slot = ( frame - j ) % HISTORY;
			if ( known[slot] < 0.0f ) {
				continue;
			}
			if ( j < numAveraged ) {
				sum += row.msec[slot];
				num++;
			}
			row.highest = Max( row.highest, row.msec[slot] );
		}
		row.average = num > 0 ? sum / num : 0.0f;
	}
}

/*
================
idFrameProfiler::Update

Averages are from the last frames before now, and the highest numbers from the whole history
================
*/
void idFrameProfiler::Update( void ) {
	int		numAveraged = 0;
	float	sum = 0.0f;
	while ( numAveraged < numFrames && sum < UPDATE_MSEC ) {
		sum += frameMsec[( frame - numAveraged ) % HISTORY];
		numAveraged++;
	}
	averageFrame = sum / numAveraged;

	float	gpuSum = 0.0f;
	int		numGpu = 0;
	int		numGpuAveraged = numAveraged;
	highestFrame = 0.0f;
	highestGpu = 0.0f;
	averageGpu = -1.0f;
	for ( int i = 0; i < numFrames; i++ ) {
		const int slot = ( frame - i ) % HISTORY;
		highestFrame = Max( highestFrame, frameMsec[slot] );
		highestGpu = Max( highestGpu, gpuMsec[slot] );
		// the times of the last few frames aren't there yet, which can be all of them if they are slow
		if ( gpuMsec[slot] >= 0.0f && ( i < numAveraged || numGpu == 0 ) ) {
			gpuSum += gpuMsec[slot];
			numGpu++;
			averageGpu = gpuSum / numGpu;
			numGpuAveraged = Max( numGpuAveraged, i + 1 );
		}
	}
	UpdateRows( cpu, numAveraged, frameMsec );
	UpdateRows( waits, numAveraged, frameMsec );
	UpdateRows( gpu, numGpuAveraged, gpuMsec );

	for ( int i = 0; i < NUM_PROFILE_WAITS; i++ ) {
		averageWait[i] = 0.0f;
	}
	for ( int i = 0; i < waits.numRows; i++ ) {
		averageWait[waits.rows[i].wait] += waits.rows[i].average;
	}
}

/*
================
idFrameProfiler::GetLimit

What would have to be faster for more frames per second
================
*/
const char *idFrameProfiler::GetLimit( void ) const {
	const float enough = averageFrame * 0.1f;		// to be more than noise

	if ( averageGpu >= averageFrame - enough ) {
		return "the graphics card";
	}
	if ( averageWait[PROFILE_WAIT_LIMIT] > enough ) {
		return "the frame rate limit (com_engineHz)";
	}
	if ( averageGpu < 0.0f && averageWait[PROFILE_WAIT_GPU] > enough ) {
		return "the graphics card";
	}
	if ( averageWait[PROFILE_WAIT_DISPLAY] > enough ) {
		return "the display (vsync) or the graphics driver";
	}
	if ( averageWait[PROFILE_WAIT_GPU] > enough ) {
		return "the graphics card";
	}
	return "the CPU";
}

/*
================
idFrameProfiler::ShowRowsWithoutImGui
================
*/
void idFrameProfiler::ShowRowsWithoutImGui( const char *section, const table_t &table ) const {
	for ( int i = 0; i < table.numRows; i++ ) {
		const row_t &row = table.rows[i];
		if ( row.highest >= 0.05f ) {
			common->ShowDebugStat( section, row.name, "%.2f ms", row.average );
		}
	}
}

/*
================
idFrameProfiler::ShowWithoutImGui

Only the averages, as text in the debug overlay
================
*/
void idFrameProfiler::ShowWithoutImGui( void ) const {
	if ( averageFrame <= 0.0f ) {
		return;
	}
	if ( stat_unit.IsShown() || stat_unitGraph.IsShown() ) {
		float averageWaits = 0.0f;
		for ( int i = 0; i < NUM_PROFILE_WAITS; i++ ) {
			averageWaits += averageWait[i];
		}
		common->ShowDebugStat( "Frame", "limited by", "%s", GetLimit() );
		common->ShowDebugStat( "Frame", "all", "%.2f ms", averageFrame );
		common->ShowDebugStat( "Frame", "CPU", "%.2f ms", averageFrame - averageWaits );
		common->ShowDebugStat( "Frame", "graphics card", "%s", averageGpu >= 0.0f ? va( "%.2f ms", averageGpu ) : "unknown" );
	}
	if ( stat_cpu.IsShown() ) {
		ShowRowsWithoutImGui( "CPU", cpu );
		ShowRowsWithoutImGui( "CPU waits", waits );
	}
	if ( stat_gpu.IsShown() ) {
		ShowRowsWithoutImGui( "Graphics card", gpu );
	}
}

#ifndef IMGUI_DISABLE

// blue and orange can also be told apart by people who are color blind
static const ImVec4 COLOR_CPU( 0.42f, 0.69f, 1.0f, 1.0f );
static const ImVec4 COLOR_GPU( 1.0f, 0.65f, 0.2f, 1.0f );
static const ImVec4 COLOR_WAIT( 0.6f, 0.6f, 0.6f, 1.0f );

// of the text, smaller can't be read
static const float MIN_SCALE = 0.7f;
// in letters
static const float PROFILER_WIDTH = 31.0f;

/*
================
idFrameProfiler::DrawGraph

A gray bar for each frame, with a line for the CPU and one for the graphics card
================
*/
void idFrameProfiler::DrawGraph( void ) const {
	const ImVec2 start = ImGui::GetCursorScreenPos();
	const ImVec2 size( ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 5.0f );
	ImDrawList *list = ImGui::GetWindowDrawList();
	const float right = start.x + size.x;
	const float bottom = start.y + size.y;

	// one long frame, like when a level was loaded, must not make all others invisible
	const float top = Max( Min( highestFrame, averageFrame * 4.0f ) * 1.15f, 10.0f );
	const float step = size.x / ( HISTORY - 1 );

	list->AddRectFilled( start, ImVec2( right, bottom ), IM_COL32( 0, 0, 0, 90 ) );
	list->PushClipRect( start, ImVec2( right, bottom ), true );
	// frame is the current one, which has no times yet
	for ( int i = 1; i <= numFrames; i++ ) {
		const int slot = ( frame - i ) % HISTORY;
		const float x = right - i * step;
		list->AddRectFilled( ImVec2( x, bottom - frameMsec[slot] / top * size.y ), ImVec2( x + step, bottom ), IM_COL32( 130, 130, 130, 110 ) );
	}
	for ( int line = 0; line < 2; line++ ) {
		const ImU32 color = ImGui::GetColorU32( line == 0 ? COLOR_CPU : COLOR_GPU );
		ImVec2 last;
		bool hasLast = false;
		for ( int i = 1; i <= numFrames; i++ ) {
			const int slot = ( frame - i ) % HISTORY;
			const float msec = line == 0 ? frameMsec[slot] - waitMsec[slot] : gpuMsec[slot];
			if ( msec < 0.0f ) {
				hasLast = false;
				continue;
			}
			const ImVec2 point( right - ( i - 0.5f ) * step, bottom - msec / top * size.y );
			if ( hasLast ) {
				list->AddLine( last, point, color, 1.5f );
			}
			last = point;
			hasLast = true;
		}
	}
	// what 60 and 30 frames per second need
	const float marks[2] = { 1000.0f / 60.0f, 1000.0f / 30.0f };
	float labelTop = bottom;
	for ( const float msec : marks ) {
		const float y = bottom - msec / top * size.y;
		if ( y > start.y && y + ImGui::GetFontSize() <= labelTop ) {
			list->AddLine( ImVec2( start.x, y ), ImVec2( right, y ), IM_COL32( 255, 255, 255, 60 ) );
			list->AddText( ImVec2( start.x + 2.0f, y ), IM_COL32( 255, 255, 255, 140 ), va( "%.1f ms", msec ) );
			labelTop = y;
		}
	}
	list->PopClipRect();
	ImGui::Dummy( size );
}

/*
================
idFrameProfiler::DrawRow
================
*/
void idFrameProfiler::DrawRow( const char *name, int indent, float average, float highest ) const {
	const float fontSize = ImGui::GetFontSize();

	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::SetCursorPosX( ImGui::GetCursorPosX() + indent * fontSize );
	ImGui::TextUnformatted( name );
	ImGui::TableNextColumn();
	ImGui::Text( "%7.2f", average );
	ImGui::TableNextColumn();
	ImGui::Text( "%7.2f", highest );
	ImGui::TableNextColumn();
	const ImVec2 start = ImGui::GetCursorScreenPos();
	const float width = ImGui::GetContentRegionAvail().x * idMath::ClampFloat( 0.0f, 1.0f, average / averageFrame );
	ImGui::GetWindowDrawList()->AddRectFilled( ImVec2( start.x, start.y + fontSize * 0.2f ), ImVec2( start.x + width, start.y + fontSize * 0.8f ),
		ImGui::GetColorU32( ImGuiCol_PlotHistogram ) );
}

/*
================
idFrameProfiler::DrawRows
================
*/
void idFrameProfiler::DrawRows( const table_t &table, int parent, int indent, bool withChildren ) const {
	for ( int i = 0; i < table.numRows; i++ ) {
		const row_t &row = table.rows[i];
		// what is always this short only takes space
		if ( row.parent == parent && row.highest >= 0.05f ) {
			DrawRow( row.name, indent, row.average, row.highest );
			if ( withChildren ) {
				DrawRows( table, i, indent + 1, true );
			}
		}
	}
}

/*
================
idFrameProfiler::DrawTable

With the sum of all rows at the top. The table can be NULL for only that
================
*/
void idFrameProfiler::DrawTable( const char *name, const ImVec4 &color, float average, float highest, const table_t *table, bool withChildren ) const {
	ImGui::PushStyleColor( ImGuiCol_PlotHistogram, color );
	ImGui::PushStyleColor( ImGuiCol_Text, color );
	DrawRow( name, 0, average, highest );
	ImGui::PopStyleColor();
	if ( table ) {
		DrawRows( *table, -1, 1, withChildren );
	}
	ImGui::PopStyleColor();
}

#endif

/*
================
idFrameProfiler::DrawImGui
================
*/
void idFrameProfiler::DrawImGui( float overlayLeft, float overlayBottom ) {
#ifndef IMGUI_DISABLE
	if ( !enabled || averageFrame <= 0.0f ) {
		return;
	}

	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	const float normalSize = ImGui::GetFontSize();
	const float border = normalSize * 0.5f;
	float right = viewport->WorkPos.x + viewport->WorkSize.x - border;
	float y = Max( overlayBottom, viewport->WorkPos.y ) + border;

	// all of it has to be visible, because it can't be scrolled
	float space = viewport->WorkPos.y + viewport->WorkSize.y - border - y;
	if ( fullHeight * MIN_SCALE > space ) {
		// rather over the debug overlay than outside of the screen
		right = Max( overlayLeft - border, viewport->WorkPos.x + normalSize * PROFILER_WIDTH + border );
		y = viewport->WorkPos.y + border;
		space = viewport->WorkSize.y - border * 2.0f;
	}
	const float wantedScale = fullHeight > space ? Max( space / fullHeight, MIN_SCALE ) : 1.0f;
	// only whole pixels, because every size needs its own images of the letters
	const float scale = idMath::Floor( normalSize * wantedScale ) / normalSize;

	ImGui::SetNextWindowPos( ImVec2( right, y ), ImGuiCond_Always, ImVec2( 1.0f, 0.0f ) );
	ImGui::SetNextWindowSize( ImVec2( normalSize * scale * PROFILER_WIDTH, 0.0f ) );
	ImGui::SetNextWindowBgAlpha( 0.7f );
	ImGui::PushFont( NULL, ImGui::GetStyle().FontSizeBase * scale );
	ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( border * 0.5f, 0.0f ) );
	ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( border * 0.5f, 0.0f ) );

	// like the debug overlay, it must never take the mouse or the keyboard away from the game
	const int flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
	if ( ImGui::Begin( "Profiler", NULL, flags ) ) {
		const float fontSize = ImGui::GetFontSize();

		const bool showUnit = stat_unit.IsShown();
		const bool showCpu = stat_cpu.IsShown();
		const bool showGpu = stat_gpu.IsShown();

		if ( showUnit ) {
			ImGui::Text( "Limited by %s", GetLimit() );
			ImGui::Text( "%i x %i", renderSystem->GetScreenWidth(), renderSystem->GetScreenHeight() );
		}
		if ( stat_unitGraph.IsShown() ) {
			DrawGraph();
			if ( !showUnit && !showCpu && !showGpu ) {
				// the table would explain the colors
				ImGui::TextColored( COLOR_CPU, "CPU" );
				ImGui::SameLine();
				ImGui::TextColored( COLOR_GPU, "Graphics card" );
				ImGui::SameLine();
				ImGui::TextColored( COLOR_WAIT, "Frame" );
			}
		}

		float averageWaits = 0.0f;
		for ( int i = 0; i < NUM_PROFILE_WAITS; i++ ) {
			averageWaits += averageWait[i];
		}
		float highestCpu = 0.0f;
		float highestWaits = 0.0f;
		for ( int i = 1; i <= numFrames; i++ ) {
			const int slot = ( frame - i ) % HISTORY;
			highestCpu = Max( highestCpu, frameMsec[slot] - waitMsec[slot] );
			highestWaits = Max( highestWaits, waitMsec[slot] );
		}

		if ( ( showUnit || showCpu || showGpu ) && ImGui::BeginTable( "times", 4 ) ) {
			ImGui::TableSetupColumn( "name", ImGuiTableColumnFlags_WidthStretch );
			ImGui::TableSetupColumn( "average", ImGuiTableColumnFlags_WidthFixed, fontSize * 4.0f );
			ImGui::TableSetupColumn( "highest", ImGuiTableColumnFlags_WidthFixed, fontSize * 4.0f );
			ImGui::TableSetupColumn( "bar", ImGuiTableColumnFlags_WidthFixed, fontSize * 5.0f );

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TableNextColumn();
			ImGui::TextColored( COLOR_WAIT, "%7s", "ms" );
			ImGui::TableNextColumn();
			ImGui::TextColored( COLOR_WAIT, "%7s", "highest" );

			if ( showUnit ) {
				DrawTable( "Frame", COLOR_WAIT, averageFrame, highestFrame, NULL, false );
			}
			if ( ( showUnit || showGpu ) && averageGpu >= 0.0f ) {
				DrawTable( "Graphics card", COLOR_GPU, averageGpu, highestGpu, showGpu ? &gpu : NULL, true );
			}
			if ( showUnit || showCpu ) {
				DrawTable( "CPU", COLOR_CPU, averageFrame - averageWaits, highestCpu, &cpu, showCpu );
				DrawTable( "CPU waits", COLOR_WAIT, averageWaits, highestWaits, showCpu ? &waits : NULL, true );
			}
			ImGui::EndTable();
		}
		if ( ( showUnit || showGpu ) && averageGpu < 0.0f ) {
			ImGui::TextColored( COLOR_GPU, "No times from the graphics driver" );
		}
	}
	// ImGui sets the height to what the last frame needed
	fullHeight = ImGui::GetWindowHeight() / lastScale;
	lastScale = scale;
	ImGui::End();
	ImGui::PopStyleVar( 2 );
	ImGui::PopFont();
#endif
}
