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

#ifndef __PROJECTFILE_H__
#define __PROJECTFILE_H__

/*
===============================================================================

	Gives the Qt side of the launcher access to idProject.

	Neither side includes the other's headers: idlib redefines common names
	(strcmp, Min, Max, ...) that Qt also uses, and the engine is built as C++11
	while Qt 6 needs C++17. So only plain types are allowed in here.

	All texts are UTF-8. This works on the text of a project file and leaves
	reading and writing the file to Qt, which can open every path on Windows.

===============================================================================
*/

class idProject;

class idProjectFile {
public:
							idProjectFile();
							~idProjectFile();

							// starts and stops idLib, has to be around all other calls
	static void				InitLib();
	static void				ShutdownLib();

							// the name is used in error messages
	bool					Parse( const char *text, int length, const char *name );
							// the result is valid until the next call
	const char *			Write();
							// why the last Parse or Validate failed
	const char *			GetError() const;

							// an empty string if the key doesn't exist
	const char *			GetString( const char *key ) const;
							// the name of the save folder, which can be made from the project's name
	const char *			GetFolder() const;
	void					SetString( const char *key, const char *value );
	void					Delete( const char *key );
							// call this after changing keys
	bool					Validate();

private:
	idProject *				project;
	char *					text;

							idProjectFile( const idProjectFile & );
	void					operator=( const idProjectFile & );
};

#endif /* !__PROJECTFILE_H__ */
