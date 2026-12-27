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

#include <QtCore/QDateTime>
#include <QtCore/QDirIterator>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>

#include <cstdio>

#include "tools/editor/EditorEngine.h"
#include "tools/editor/EditorTest.h"
#include "tools/editor/EditorWindow.h"

static const char *weaponScript =
	"class WeaponDef : idDecl {\n"
	"\t[field \"health that a hit takes\" min 0]\n"
	"\tint\t\tdamage = 10;\n"
	"}\n";

static bool testPassed = true;

/*
================
Check
================
*/
static void Check( const char *what, bool ok ) {
	printf( "selftest: %s: %s\n", ok ? "PASS" : "FAIL", what );
	testPassed &= ok;
}

/*
================
Wait
================
*/
static void Wait( int msec ) {
	QEventLoop loop;
	QTimer::singleShot( msec, &loop, &QEventLoop::quit );
	loop.exec();
}

/*
================
WriteFile

Every version of a file gets a newer time, because the engine compares whole seconds
================
*/
static void WriteFile( const QString &path, const QByteArray &text ) {
	static int seconds = 0;

	QDir().mkpath( QFileInfo( path ).path() );
	QFile file( path );
	seconds += 2;
	if ( !file.open( QIODevice::WriteOnly ) || file.write( text ) != text.size() || !file.flush()
			|| !file.setFileTime( QDateTime::currentDateTime().addSecs( seconds ), QFileDevice::FileModificationTime ) ) {
		Check( "write a test file", false );
	}
}

/*
================
CreateTestProject
================
*/
QString CreateTestProject( const QString &engine, const QString &folder ) {
	const QDir source( engine + "/samples/relay" );

	QDirIterator it( source.path(), { "*.idproject", "*.def", "*.gui", "*.level", "*.section", "*.proc", "*.cm", "*.as", "*.mtr", "*.sndshd", "*.wav", "*.ogg", "*.tga" }, QDir::Files, QDirIterator::Subdirectories );
	while ( it.hasNext() ) {
		const QString target = folder + '/' + source.relativeFilePath( it.next() );
		QDir().mkpath( QFileInfo( target ).path() );
		QFile::copy( it.filePath(), target );
	}
	WriteFile( folder + "/content/script/WeaponDef.as", QByteArray( weaponScript ).replace( "int", "nothing" ) );
	WriteFile( folder + "/content/decls/weapons/pistol.decl", "// a comment\n\nWeaponDef pistol {\n\tdamage 25\n}\n" );
	return folder;
}

/*
================
FindAsset
================
*/
static const asset_t *FindAsset( const idAssetList &assets, const QString &type, const QString &name ) {
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].type == type && assets[ i ].name == name ) {
			return &assets[ i ];
		}
	}
	return NULL;
}

/*
================
TestScripts
================
*/
static void TestScripts( idEditorWindow &window, const QString &content ) {
	const QString script = content + "/script/WeaponDef.as";

	Check( "the editor opens with a script error and shows it", window.console->NumLines( idConsolePanel::LEVEL_ERROR ) > 0
			&& window.console->text->toPlainText().contains( "WeaponDef.as" ) );
	Check( "the file of an unknown type is still listed", FindAsset( window.assets, "Text", "pistol.decl" ) != NULL );

	WriteFile( script, weaponScript );
	window.Refresh();
	const asset_t *pistol = FindAsset( window.assets, "WeaponDef", "pistol" );
	Check( "a corrected script adds its decl type", pistol && pistol->line == 3 && pistol->file == "decls/weapons/pistol.decl" );
	Check( "the type can be chosen", window.browser->typeBox->findData( "WeaponDef" ) >= 0 );

	window.console->Clear();
	WriteFile( script, "class WeaponDef : idDecl {\n" );
	window.Refresh();
	Check( "a new script error is shown", window.console->NumLines( idConsolePanel::LEVEL_ERROR ) > 0 );
	Check( "a script with an error keeps the old types", FindAsset( window.assets, "WeaponDef", "pistol" ) != NULL );
	WriteFile( script, weaponScript );
	window.console->Clear();
	window.Refresh();
	Check( "no error is left", window.console->NumLines( idConsolePanel::LEVEL_ERROR ) == 0 );
}

/*
================
TestFiles
================
*/
static void TestFiles( idEditorWindow &window, const QString &content ) {
	const QString rifle = content + "/decls/weapons/rifle.decl";

	Check( "nothing to do without changes", !window.assets.Refresh() );

	WriteFile( rifle, "WeaponDef rifle {\n}\n\nWeaponDef sniper {\n}\n" );
	window.Refresh();
	Check( "a new decl file", FindAsset( window.assets, "WeaponDef", "rifle" ) && FindAsset( window.assets, "WeaponDef", "sniper" ) );

	const asset_t *asset = FindAsset( window.assets, "WeaponDef", "sniper" );
	Check( "show an asset", asset && window.browser->ShowAsset( asset->Key() ) && window.browser->Selected() && window.browser->Selected()->name == "sniper" );
	Check( "the preview has its text", window.preview->text->toPlainText().contains( "WeaponDef sniper" ) );

	WriteFile( rifle, "WeaponDef sniper {\n\tdamage 90\n}\n" );
	window.Refresh();
	Check( "a decl that was removed from its file", !FindAsset( window.assets, "WeaponDef", "rifle" ) );
	Check( "a refresh keeps the selection", window.browser->Selected() && window.browser->Selected()->name == "sniper" && window.browser->Selected()->line == 1 );
	Check( "the preview is up to date", window.preview->text->toPlainText().contains( "damage 90" ) );

	QFile::rename( rifle, content + "/decls/sniper.decl" );
	window.Refresh();
	asset = FindAsset( window.assets, "WeaponDef", "sniper" );
	Check( "a moved decl", asset && asset->file == "decls/sniper.decl" );

	QFile::remove( content + "/decls/sniper.decl" );
	window.Refresh();
	Check( "a deleted decl file", !FindAsset( window.assets, "WeaponDef", "sniper" ) && FindAsset( window.assets, "WeaponDef", "pistol" ) );

	const asset_t *engineAsset = NULL;
	for ( int i = 0; i < window.assets.Num() && !engineAsset; i++ ) {
		if ( window.assets[ i ].root == ROOT_ENGINE && window.assets[ i ].kind == ASSET_GUI ) {
			engineAsset = &window.assets[ i ];
		}
	}
	const asset_t replaced = engineAsset ? *engineAsset : asset_t();
	WriteFile( content + '/' + replaced.file, "// from the project\n" );
	window.Refresh();
	asset = FindAsset( window.assets, "GUI", replaced.name );
	Check( "a file of the project replaces the engine's", engineAsset == NULL || ( asset && asset->root == ROOT_PROJECT ) );
	QFile::remove( content + '/' + replaced.file );
	window.Refresh();
	asset = FindAsset( window.assets, "GUI", replaced.name );
	Check( "without it the engine's is back", engineAsset != NULL && asset && asset->root == ROOT_ENGINE );
}

/*
================
TestBrowser
================
*/
static void TestBrowser( idEditorWindow &window, const QDir &pictures ) {
	idAssetBrowser &	browser = *window.browser;
	idAssetModel &		model = browser.model;

	browser.OpenFolder( ROOT_PROJECT, "" );
	Check( "the folders of the project", model.Find( "maps" ).isValid() && model.Find( "decls" ).isValid() );
	browser.OpenFolder( ROOT_PROJECT, "decls" );
	browser.OpenFolder( ROOT_PROJECT, "decls/weapons" );
	browser.Up();
	Check( "up selects the folder it came from", model.Find( "decls/weapons" ).isValid() && !model.Find( "maps" ).isValid() );
	browser.Back();
	Check( "back", model.NumAssets() == 1 );
	browser.Back();
	browser.Back();
	Check( "back to the start", model.Find( "maps" ).isValid() );
	browser.Forward();
	Check( "forward", model.Find( "decls/weapons" ).isValid() );

	browser.OpenFolder( ROOT_PROJECT, "" );
	browser.search->setText( "PIST" );
	Check( "a search finds assets in all folders below", model.NumAssets() == 1 && model.Asset( model.index( 0, 0 ) )->name == "pistol" );
	browser.search->clear();
	browser.typeBox->setCurrentIndex( browser.typeBox->findData( "Level" ) );
	Check( "a type shows assets in all folders below", model.NumAssets() == 1 && model.Asset( model.index( 0, 0 ) )->name == "relay.level" );
	browser.typeBox->setCurrentIndex( browser.typeBox->findData( "material" ) );
	Check( "materials are found", model.NumAssets() > 0 );
	Wait( 1000 );
	const asset_t material = *model.Asset( model.index( 0, 0 ) );
	browser.ShowAsset( material.Key() );
	Check( "a material has a picture", !window.preview->Picture().isNull() );
	window.grab().save( pictures.filePath( "editor.png" ) );

	browser.SetListMode( true );
	Wait( 300 );
	window.grab().save( pictures.filePath( "list.png" ) );
	browser.SetListMode( false );
}

/*
================
TestEditor
================
*/
bool TestEditor( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	pictures.mkpath( "." );
	Wait( 500 );
	window.grab().save( pictures.filePath( "script_error.png" ) );

	TestScripts( window, content );
	TestFiles( window, content );
	TestBrowser( window, pictures );

	window.console->input->setText( "listCvars com_engineHz" );
	QMetaObject::invokeMethod( window.console->input, "returnPressed" );
	Check( "a console command", window.console->text->toPlainText().contains( "com_engineHz" ) );
	Check( "the engine still runs", !editorEngine->HasFailed() );
	return testPassed;
}
