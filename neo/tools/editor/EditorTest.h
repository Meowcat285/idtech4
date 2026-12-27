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

#ifndef __EDITORTEST_H__
#define __EDITORTEST_H__

#include <QtCore/QDir>
#include <QtCore/QString>

class idEditorWindow;

/*
===============================================================================

	Self tests of the editor, so that build machines can check it

===============================================================================
*/

							// Copies samples/relay and adds a decl type in a script with an error.
							// Returns the project file
QString						CreateTestProject( const QString &engine, const QString &folder );
							// changes the files of the project while the editor shows it
bool						TestEditor( idEditorWindow &window, const QString &content, const QDir &pictures );

							// The prototype of the engine's rendered view, with a scene and a self test of its own.
							// Has its own main() because it can't use the same QApplication
int							ViewportTest( int argc, char **argv );

#endif /* !__EDITORTEST_H__ */
