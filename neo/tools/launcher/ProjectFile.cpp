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
#include "idlib/Lib.h"
#include "idlib/Heap.h"
#include "framework/Common.h"
#include "framework/Project.h"

#include "tools/launcher/ProjectFile.h"

// idLib refers to this for its fatal errors, there is no engine behind it in the launcher
idCommon *common = NULL;

/*
================
idProjectFile::idProjectFile
================
*/
idProjectFile::idProjectFile() : project( new idProject ), text( NULL ) {
}

/*
================
idProjectFile::~idProjectFile
================
*/
idProjectFile::~idProjectFile() {
	Mem_Free( text );
	delete project;
}

/*
================
idProjectFile::InitLib
================
*/
void idProjectFile::InitLib() {
	idLib::Init();
}

/*
================
idProjectFile::ShutdownLib
================
*/
void idProjectFile::ShutdownLib() {
	idLib::ShutDown();
}

/*
================
idProjectFile::Parse
================
*/
bool idProjectFile::Parse( const char *text, int length, const char *name ) {
	return project->Parse( text, length, name );
}

/*
================
idProjectFile::Write
================
*/
const char *idProjectFile::Write() {
	idStr result;

	project->Write( result );
	Mem_Free( text );
	text = Mem_CopyString( result );
	return text;
}

/*
================
idProjectFile::GetError
================
*/
const char *idProjectFile::GetError() const {
	return project->GetError();
}

/*
================
idProjectFile::GetString
================
*/
const char *idProjectFile::GetString( const char *key ) const {
	return project->settings.GetString( key );
}

/*
================
idProjectFile::GetFolder
================
*/
const char *idProjectFile::GetFolder() const {
	return project->GetFolder();
}

/*
================
idProjectFile::SetString
================
*/
void idProjectFile::SetString( const char *key, const char *value ) {
	project->settings.Set( key, value );
}

/*
================
idProjectFile::Delete
================
*/
void idProjectFile::Delete( const char *key ) {
	project->settings.Delete( key );
}

/*
================
idProjectFile::Validate
================
*/
bool idProjectFile::Validate() {
	return project->Validate();
}
