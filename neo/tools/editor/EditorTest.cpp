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

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QMimeData>
#include <QtGui/QClipboard>
#include <QtGui/QDropEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QScreen>
#include <QtGui/QVector3D>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QTreeWidget>

#include <cmath>
#include <cstdio>
#include <type_traits>

#include "tools/editor/AssetDialogs.h"
#include "tools/editor/AssetWindow.h"
#include "tools/editor/BlockTree.h"
#include "tools/editor/PickBox.h"
#include "tools/editor/CommandSearch.h"
#include "tools/editor/DeclEditor.h"
#include "tools/editor/EditorEngine.h"
#include "tools/editor/EditorTest.h"
#include "tools/editor/FlagsBox.h"
#include "tools/editor/LevelCheckPanel.h"
#include "tools/editor/LevelEditor.h"
#include "tools/editor/ViewportEngine.h"
#include "tools/editor/TableEditor.h"
#include "tools/editor/EditorWindow.h"
#include "tools/style/EditorStyle.h"

// newer versions of Qt take a QPointF and mark the QPoint as deprecated, older ones only have that
typedef std::conditional<std::is_constructible<QDragEnterEvent, QPointF, Qt::DropActions, const QMimeData *, Qt::MouseButtons, Qt::KeyboardModifiers>::value,
							QPointF, QPoint>::type dragPoint_t;

static const char *weaponScript =
	"class WeaponStage {\n"
	"\t[field]\n"
	"\tidStr\tname;\n"
	"\t[field]\n"
	"\tfloat\ttime = 1;\n"
	"}\n"
	"[decl \"a weapon for the test\"]\n"
	"class WeaponDef : idDecl {\n"
	"\t[field \"health that a hit takes\" min 0]\n"
	"\tint\t\tdamage = 10;\n"
	"\t[field]\n"
	"\tbool\tautomatic;\n"
	"\t[field]\n"
	"\tidVec3\toffset;\n"
	"\t[field]\n"
	"\tarray<WeaponStage@>\tstage;\n"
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

	QDirIterator it( source.path(), { "*.idproject", "*.decl", "*.gui", "*.level", "*.prefab", "*.gltf", "*.cm", "*.as", "*.wav", "*.ogg", "*.tga" }, QDir::Files, QDirIterator::Subdirectories );
	while ( it.hasNext() ) {
		const QString target = folder + '/' + source.relativeFilePath( it.next() );
		QDir().mkpath( QFileInfo( target ).path() );
		QFile::copy( it.filePath(), target );
	}
	WriteFile( folder + "/content/script/WeaponDef.as", QByteArray( weaponScript ).replace( "int", "nothing" ) );
	WriteFile( folder + "/content/script/GameDamage.as", "class GameDamage : idDeclDamage {\n\t[field \"seconds that it burns\" min 0]\n\tfloat\t\tburnTime = 3;\n}\n" );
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
	WriteFile( script, QByteArray( weaponScript ).replace( ": idDecl", "" ) );
	window.Refresh();
	Check( "only decl types can have a description", window.console->NumLines( idConsolePanel::LEVEL_ERROR ) > 0 );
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
ReadFile
================
*/
static QByteArray ReadFile( const QString &path ) {
	QFile file( path );
	return file.open( QIODevice::ReadOnly ) ? file.readAll() : QByteArray();
}

/*
================
TestForm

Everything that the form changes has to leave the rest of the text alone
================
*/
static void TestForm( idEditorWindow &window, const QString &content ) {
	const QString rifle = content + "/decls/weapons/rifle.decl";
	const QByteArray start = "// first\r\nWeaponDef rifle {\r\n\t\"damage\"\t\t\"30\"\t// strong\r\n\tunknown\t\tkept\r\n\r\n\t// fast\r\n\tstage \"one\" {\r\n\t\ttime\t2\r\n\t}\r\n}\r\n\r\nWeaponDef sniper {\r\n}\r\n";

	WriteFile( rifle, start );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "WeaponDef", "rifle" );
	Check( "find a decl", asset && window.browser->ShowAsset( asset->Key() ) );
	window.browser->onOpen( *window.browser->Selected() );
	Check( "opening it shows the decl editor", window.decls->Current() && window.decls->isVisible() );
	idDeclEditor *editor = window.decls->Current();
	if ( !editor ) {
		return;
	}
	idDeclForm &form = *editor->form;
	idDeclDocument &document = editor->document;
	const auto edit = [&form]( const QString &key ) {
		idValueEdit *control = form.FindEdit( key );
		Check( qPrintable( QString( "the form has %1" ).arg( key ) ), control != NULL );
		return control ? control : new idValueEdit( fieldInfo_t(), NULL );
	};

	Check( "values of the decl and defaults", edit( "damage" )->Value() == "30" && form.IsSet( "damage" ) && !form.IsSet( "automatic" ) && edit( "unknown" )->Value() == "kept" );
	edit( "damage" )->Enter( "45" );
	Check( "a value is replaced in place", document.Text().contains( "\t\"damage\"\t\t\"45\"\t// strong\n" ) );
	edit( "automatic" )->Enter( "1" );
	Check( "a new key looks like the one before it", document.Text().contains( "\tunknown\t\tkept\n\tautomatic\t1\n\n\t// fast" ) );
	edit( "offset" )->Enter( "1 2 3" );
	Check( "a value with spaces", edit( "offset" )->Value() == "1 2 3" && document.Error().isEmpty() );
	form.Reset( "offset" );
	form.Reset( "automatic" );
	Check( "reset removes the key", !form.IsSet( "automatic" ) && document.Text().contains( "\tunknown\t\tkept\n\n\t// fast" ) );
	window.undoAction->trigger();
	Check( "undo", form.IsSet( "automatic" ) && document.IsModified() );
	window.redoAction->trigger();
	Check( "redo", !form.IsSet( "automatic" ) );

	form.search->setText( "health" );
	Check( "the search also finds descriptions", form.NumVisible() == 1 );
	form.search->clear();
	form.changedAction->setChecked( true );
	Check( "only what is set", form.NumVisible() == 2 );
	form.changedAction->setChecked( false );

	Check( "readable names", idDeclForm::DisplayName( "source_radius" ) == "Source Radius" && idDeclForm::DisplayName( "highlightDecl" ) == "Highlight Decl" && idDeclForm::DisplayName( "_color" ) == "Color"
			&& idDeclForm::DisplayName( "pm_*" ) == "Pm" && idDeclForm::DisplayName( "FXName" ) == "FX Name" );
	const QStringList order = form.VisibleKeys();
	Check( "add a favorite", form.ClickMenu( "automatic", "Add to Favorites" ) && order.first() != "automatic" && form.VisibleKeys().first() == "automatic" && form.VisibleKeys().size() == order.size() );
	Check( "remove a favorite", form.ClickMenu( "automatic", "Remove from Favorites" ) && form.VisibleKeys() == order );
	form.sortAction->trigger();
	QStringList sorted = form.VisibleKeys();
	Check( "sort by name", sorted != order && sorted.size() == order.size() );
	form.declarationAction->trigger();
	Check( "and back", form.VisibleKeys() == order );
	Check( "revert with the menu", form.ClickMenu( "damage", "Revert to Default" ) && !form.IsSet( "damage" ) && !form.ClickMenu( "damage", "Revert to Default" ) );
	window.undoAction->trigger();

	// blocks
	const auto names = [&document]() {
		QStringList all;
		for ( const docBlock_t &block : document.Root().blocks ) {
			all.append( block.name );
		}
		return all.join( ' ' );
	};
	idBlockTree &blocks = *editor->blocks;
	const auto selected = [&blocks]() { return blocks.tree->selectedItems().size(); };
	Check( "the tree has the blocks", blocks.isVisible() && blocks.tree->topLevelItem( 0 )->childCount() == 1 && blocks.tree->topLevelItem( 0 )->child( 0 )->text( 0 ) == "stage one" && !form.FindEdit( "time" ) );
	blocks.tree->setCurrentItem( blocks.tree->topLevelItem( 0 )->child( 0 ) );
	Check( "the form of a block", edit( "time" )->Value() == "2" && form.FindEdit( "stage[0].time" ) && !form.FindEdit( "damage" ) && blocks.nameField->text() == "one" );
	blocks.Duplicate();
	Check( "duplicate a block", names() == "one one" && blocks.Current() == blockPath_t( { 1 } ) );
	const auto rename = [&blocks]( const QString &name ) {
		blocks.nameField->setText( name );
		blocks.nameField->setModified( true );
		Q_EMIT blocks.nameField->editingFinished();
	};
	rename( "two" );
	edit( "time" )->Enter( "5" );
	Check( "a copy of a block", names() == "one two" && document.Block( { 0 } )->values[ 0 ].value == "2" && document.Block( { 1 } )->values[ 0 ].value == "5" );
	blocks.MoveBy( -1 );
	Check( "blocks change places with their comments", names() == "two one" && document.Text().indexOf( "// fast" ) > document.Text().indexOf( "two" ) );
	Check( "a block stays selected when it moves", edit( "time" )->Value() == "5" && blocks.Current() == blockPath_t( { 0 } ) );
	// a stage can't have blocks, so this adds one beside it
	Check( "a block can be added while another one is selected", blocks.addButton->isEnabled() );
	blocks.addButton->click();
	rename( "three" );
	blocks.addButton->click();
	rename( "four" );
	Check( "add blocks", names() == "two one three four" );
	blocks.Select( { { 0 }, { 2 } } );
	Check( "select several blocks", selected() == 2 );
	blocks.MoveTo( 4 );
	Check( "move several blocks", names() == "one four two three" && selected() == 2 && blocks.Current() == blockPath_t( { 3 } ) );
	window.undoAction->trigger();
	Check( "undo moving them", names() == "two one three four" );
	blocks.Select( { { 0 }, { 2 }, { 3 } } );
	const int steps = document.undo.index();
	blocks.Remove();
	Check( "remove several blocks in one step", names() == "one" && document.undo.index() == steps + 1 && blocks.Current() == blockPath_t( { 0 } ) );
	blocks.Copy();
	Check( "a block is copied as text", QApplication::clipboard()->text().startsWith( "stage" ) );
	blocks.Paste();
	Check( "copy and paste a block", names() == "one one" && document.Error().isEmpty() );
	window.undoAction->trigger();
	blocks.Select( { {} } );
	form.Copy( { "damage" } );
	Check( "the decl itself can't be moved or removed", !blocks.nameField->isEnabled() );
	blocks.Remove();
	blocks.MoveBy( 1 );
	Check( "and stays", names() == "one" && edit( "damage" )->Value() == "45" );

	Check( "nothing is written before saving", ReadFile( rifle ) == start );
	Check( "save", window.decls->Save( editor ) && !document.IsModified() );
	Check( "only the changed value is different in the file", ReadFile( rifle ) == QByteArray( start ).replace( "\"30\"", "\"45\"" ) );
	window.Refresh();
	Check( "the engine has the new text", QByteArray( editorEngine->GetDeclText( "WeaponDef", "rifle" ) ).contains( "\"45\"" ) && document.undo.canUndo() );
}

/*
================
TestText
================
*/
static void TestText( idEditorWindow &window, const QString &content ) {
	const QString	rifle = content + "/decls/weapons/rifle.decl";
	idDeclEditor *	editor = window.decls->Current();
	QMessageBox::StandardButton answer = QMessageBox::Cancel;
	int				questions = 0;

	if ( !editor ) {
		return;
	}
	const auto oldAsk = window.decls->ask;
	window.decls->ask = [&]( const QString &, QMessageBox::StandardButtons ) {
		questions++;
		return answer;
	};

	editor->ShowText( true );
	const QString good = editor->text->toPlainText();
	Check( "the text", good.contains( "\"45\"" ) );
	editor->text->setPlainText( QString( good ).replace( "45", "50" ) );
	editor->ShowText( false );
	Check( "typed text gets into the form", editor->form->FindEdit( "damage" ) && editor->form->FindEdit( "damage" )->Value() == "50" );
	editor->ShowText( true );
	editor->text->setPlainText( good + "\n}" );
	const QByteArray saved = ReadFile( rifle );
	Check( "a decl with an error isn't saved", !window.decls->Save( editor ) && questions == 1 && ReadFile( rifle ) == saved );
	editor->text->setPlainText( QString( good ).replace( "45", "50" ) );

	// another program changes the same decl
	WriteFile( rifle, "WeaponDef rifle {\n\tdamage 1\n}\n\nWeaponDef sniper {\n}\n" );
	window.Refresh();
	Check( "changes that aren't saved stay", editor->document.IsModified() && editor->text->toPlainText().contains( "50" ) );
	Check( "a conflict asks first", !window.decls->Save( editor ) && questions == 2 && ReadFile( rifle ).contains( "damage 1\n" ) );
	answer = QMessageBox::Save;
	Check( "overwriting only replaces the one decl", window.decls->Save( editor ) && ReadFile( rifle ).contains( "\"50\"" ) && !ReadFile( rifle ).contains( "damage 1\n" ) && ReadFile( rifle ).contains( "WeaponDef sniper" ) );
	WriteFile( rifle, "WeaponDef rifle {\n\tdamage 2\n}\n" );
	window.Refresh();
	Check( "without changes the new version is loaded", editor->text->toPlainText().contains( "damage 2" ) );

	editor->ShowText( false );
	editor->form->FindEdit( "damage" )->Enter( "3" );
	answer = QMessageBox::Cancel;
	Check( "closing can be cancelled", !window.close() && !window.decls->Close( editor ) && window.decls->NumOpen() == 1 );
	answer = QMessageBox::Discard;
	Check( "close without saving", window.decls->Close( editor ) && window.decls->NumOpen() == 0 && ReadFile( rifle ).contains( "damage 2" ) );
	window.decls->ask = oldAsk;
}

/*
================
PressKey
================
*/
static void PressKey( QWidget *widget, int key ) {
	QKeyEvent press( QEvent::KeyPress, key, Qt::NoModifier );
	QApplication::sendEvent( widget, &press );
}

/*
================
TestFlags
================
*/
static void TestFlags( idEditorWindow &window, const QDir &pictures ) {
	QString error;

	Check( "a decl with flags", window.decls->Create( "articulatedFigure", "test_flags", "af/test_flags.decl", "articulatedFigure test_flags {\n\tcontents \"Corpse, extra\"\n}\n", error ) );
	idDeclEditor *	editor = window.decls->Current();
	idDeclForm &	form = *editor->form;
	if ( !form.FindEdit( "contents" ) || !form.FindEdit( "contents" )->FlagsBox() ) {
		Check( "contents are flags", false );
		return;
	}
	const auto value = [&form]( const QString &key ) { return form.FindEdit( key )->Value(); };
	const auto box = [&form]( const QString &key ) { return form.FindEdit( key )->FlagsBox(); };

	Check( "the closed field shows the flags", box( "contents" )->currentText() == "Corpse, extra" && box( "clipMask" )->currentText() == "solid, corpse" && !form.IsSet( "clipMask" ) );
	box( "contents" )->showPopup();
	QPointer<QListWidget> list = box( "contents" )->list;
	Check( "every flag has a checkbox, also an unknown one", list->count() == 6 && list->item( 2 )->checkState() == Qt::Checked && list->item( 0 )->checkState() == Qt::Unchecked && list->item( 5 )->text() == "extra" );
	box( "contents" )->Toggle( list->item( 0 ) );
	Check( "the list stays open", list && list->isVisible() && list->item( 0 )->checkState() == Qt::Checked );
	Check( "a flag is added in the order of the options", value( "contents" ) == "solid corpse extra" );
	Wait( 100 );
	box( "contents" )->popup->grab().save( pictures.filePath( "flags.png" ) );
	box( "contents" )->Toggle( list->item( 2 ) );
	box( "contents" )->Toggle( list->item( 5 ) );
	Check( "flags are removed", value( "contents" ) == "solid" );
	PressKey( list, Qt::Key_Space );
	Check( "the last one leaves none", value( "contents" ) == "none" && editor->document.Text().contains( "none" ) );
	PressKey( list, Qt::Key_Return );
	Check( "Enter closes the list", !box( "contents" )->popup || !box( "contents" )->popup->isVisible() );

	box( "clipMask" )->CheckAll( true );
	Check( "check all", value( "clipMask" ) == "solid body corpse playerclip monsterclip" && form.IsSet( "clipMask" ) );
	box( "clipMask" )->CheckAll( false );
	Check( "uncheck all", value( "clipMask" ) == "none" && box( "clipMask" )->currentText() == "none" );
	window.undoAction->trigger();
	window.undoAction->trigger();
	Check( "undo gives the default back", value( "clipMask" ) == "solid corpse" && !form.IsSet( "clipMask" ) );
	Check( "the engine reads it", window.decls->Save( editor ) );
	window.decls->Close( editor );
}

/*
================
TestNewDecls
================
*/
static void TestNewDecls( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const auto		noQuestions = window.decls->ask;
	QString			error;

	window.decls->ask = []( const QString &question, QMessageBox::StandardButtons ) {
		Check( qPrintable( "no question: " + question ), false );
		return QMessageBox::Cancel;
	};

	Check( "a name that exists is refused", !window.decls->Create( "WeaponDef", "pistol", "decls/other.decl", QByteArray(), error ) );
	Check( "a file that the engine doesn't find is refused", !window.decls->Create( "WeaponDef", "bow", "decls/../../bow.decl", QByteArray(), error )
			&& !window.decls->Create( "WeaponDef", "bow", "../bow.decl", QByteArray(), error ) && !window.decls->Create( "WeaponDef", "bow", "/bow.decl", QByteArray(), error )
			&& !window.decls->Create( "WeaponDef", "bow", "decls/bow.def", QByteArray(), error ) );
	Check( "a decl in any folder", window.decls->Create( "WeaponDef", "hammer", "maps/test/hammer.decl", QByteArray(), error )
			&& window.decls->Create( "material", "test/hammer", "hammer.decl", QByteArray(), error ) && FindAsset( window.assets, "material", "test/hammer" ) );

	// every type has to work with the file that the editor suggests, and materials have their own format
	for ( int i = 0; i < editorEngine->NumDeclTypes(); i++ ) {
		const QString type = QString::fromUtf8( editorEngine->GetDeclTypeName( i ) );
		const QString file = idDeclPanel::FileForDecl( type, "test/new_" + type );
		if ( file.isEmpty() ) {
			continue;
		}
		error.clear();
		const bool created = window.decls->Create( type, "test/new_" + type, file, QByteArray(), error );
		Check( qPrintable( QString( "a new %1 in %2 %3" ).arg( type, file, error ) ), created && ( type == "table" ? !window.decls->Active()->IsModified() : window.decls->Current()->HasForm() == ( type != "material" ) ) );
	}
	window.decls->SaveAll();
	while ( window.decls->Active() && window.decls->Close( window.decls->Active() ) ) {
	}

	Check( "the file for a new decl", idDeclPanel::FileForDecl( "WeaponDef", "bow", "decls/weapons" ) == "decls/weapons/bow.decl" && idDeclPanel::FileForDecl( "WeaponDef", "weapons/bow", "decls/weapons" ) == "decls/weapons/bow.decl"
			&& idDeclPanel::FileForDecl( "WeaponDef", "bow" ) == "decls/bow.decl" && idDeclPanel::FileForDecl( "WeaponDef", "bow", "maps" ) == "maps/bow.decl"
			&& idDeclPanel::FileForDecl( "material", "textures/a/b", "materials/textures" ) == "materials/textures/a/b.decl" );
	// nothing is chosen for the user
	bool askedType = false;
	QTimer::singleShot( 0, &window, [&]() {
		QWidget *dialog = QApplication::activeModalWidget();
		if ( !dialog ) {
			return;
		}
		// its boxes have no Q_OBJECT, so they can only be found as what they inherit from
		idPickBox *types = static_cast<idPickBox *>( dialog->findChild<QComboBox *>() );
		QPushButton *create = dialog->findChild<QDialogButtonBox *>()->button( QDialogButtonBox::Ok );
		const QList<QLineEdit *> edits = dialog->findChildren<QLineEdit *>();
		Check( "the open folder is shown before anything is chosen", edits[ 1 ]->text().isEmpty() && edits[ 1 ]->placeholderText() == "maps/name.decl" && edits[ 1 ]->isEnabled() );
		edits[ 0 ]->setText( "bow" );
		askedType = types->Name().isEmpty() && !create->isEnabled() && edits[ 1 ]->text() == "maps/bow.decl";
		types->showPopup();
		idListPopup *popup = types->popup;
		const auto row = [popup]( const QString &type ) {
			const QList<QTreeWidgetItem *> found = popup->list->findItems( type, Qt::MatchExactly | Qt::MatchCaseSensitive );
			return found.size() == 1 ? found.first() : new QTreeWidgetItem;
		};
		Check( "the types of the engine and of scripts are listed", row( "WeaponDef" )->text( 2 ) == "Script" && row( "material" )->text( 2 ) == "C++" && row( "damage" )->text( 2 ) == "C++"
				&& popup->list->topLevelItem( 0 )->text( 2 ) == "Script" );
		Check( "a type from a script has its description", row( "WeaponDef" )->text( 1 ) == "a weapon for the test" );
		for ( int i = 0; i < popup->list->topLevelItemCount(); i++ ) {
			const QTreeWidgetItem *type = popup->list->topLevelItem( i );
			Check( qPrintable( QString( "%1 has a description" ).arg( type->text( 0 ) ) ), type->text( 2 ) == "Script" || !type->text( 1 ).isEmpty() );
		}
		Wait( 100 );
		popup->grab().save( pictures.filePath( "decl_types.png" ) );
		popup->search->setText( "for the test" );
		popup->PickCurrent();
		askedType &= types->Name() == "WeaponDef" && create->isEnabled() && edits[ 1 ]->text() == "maps/bow.decl";
		Wait( 100 );
		dialog->grab().save( pictures.filePath( "new_decl.png" ) );
		dialog->close();
	} );
	window.decls->CreateWithDialog( "maps", NULL );
	Check( "a new decl asks for its type", askedType );

	Check( "duplicate", window.decls->Create( "WeaponDef", "pistol2", "decls/pistol2.decl", editorEngine->GetDeclText( "WeaponDef", "pistol" ), error )
			&& ReadFile( content + "/decls/pistol2.decl" ) == "WeaponDef pistol2 {\n\tdamage 25\n}\n" );

	// what an entityDef inherits
	WriteFile( content + "/def/test_lamp.decl", "entityDef test_lamp {\n\t\"spawnclass\"\t\"idVolumeLight\"\n\t\"size\"\t\"64 64 64\"\n\t\"my_key\"\t\"1\"\n}\n" );
	WriteFile( content + "/def/test_lamp_red.decl", "entityDef test_lamp_red {\n\t\"inherit\"\t\"test_lamp\"\n\t\"_color\"\t\"1 0 0\"\n}\n" );
	window.Refresh();
	const asset_t *lamp = FindAsset( window.assets, "entityDef", "test_lamp_red" );
	Check( "open an entityDef", lamp && window.decls->Open( asset_t( *lamp ) ) );
	idDeclForm &form = *window.decls->Current()->form;
	bool agree = false;
	int questions = 0;
	QString told;
	form.ask = [&]( const QString & ) { questions++; return agree; };
	form.tell = [&]( const QString &message ) { told = message; };
	const auto value = [&form]( const QString &key ) { return form.FindEdit( key ) ? form.FindEdit( key )->Value() : QString( "none" ); };
	Check( "inherited values", value( "size" ) == "64 64 64" && value( "my_key" ) == "1" && value( "spawnclass" ) == "idVolumeLight" && !form.IsSet( "size" ) );
	Check( "its own values", value( "_color" ) == "1 0 0" && form.IsSet( "_color" ) );

	// the list of classes
	const auto classBox = [&form]() { return form.FindEdit( "spawnclass" )->ClassBox(); };
	const auto openClasses = [&]( const QString &search ) {
		classBox()->showPopup();
		idListPopup *popup = classBox()->popup;
		popup->search->setText( search );
		return popup;
	};
	const auto isListed = []( const idListPopup *popup, const QString &name, const QString &made ) {
		const QList<QTreeWidgetItem *> found = popup->list->findItems( name, Qt::MatchExactly | Qt::MatchCaseSensitive );
		return found.size() == 1 && found.first()->text( 2 ) == made;
	};
	idListPopup *popup = openClasses( "" );
	Check( "the classes of the engine and of scripts are listed", isListed( popup, "idMover", "C++" ) && isListed( popup, "RelayCore", "Script" ) && popup->list->topLevelItem( 0 )->text( 2 ) == "Script" );
	Check( "classes that can't be an entity aren't", popup->list->findItems( "idEntity", Qt::MatchExactly ).isEmpty() && popup->list->findItems( "idPhysics", Qt::MatchStartsWith ).isEmpty()
			&& popup->list->findItems( "WeaponDef", Qt::MatchExactly ).isEmpty() );
	Check( "the current class is selected", popup->list->currentItem() != NULL );
	popup->search->setText( "relaycore" );
	Wait( 100 );
	popup->grab().save( pictures.filePath( "classes.png" ) );
	popup->PickCurrent();
	Check( "a class from the list is set, with its fields", value( "spawnclass" ) == "RelayCore" && form.IsSet( "spawnclass" ) && form.FindEdit( "pickupDistance" ) );
	window.undoAction->trigger();
	Check( "undo the class", value( "spawnclass" ) == "idVolumeLight" && !form.IsSet( "spawnclass" ) && classBox()->IsKnown() );
	window.decls->Current()->document.AddValue( {}, "spawnclass", "idNothing" );
	Check( "an unknown class stays and is marked", value( "spawnclass" ) == "idNothing" && !classBox()->IsKnown() );
	window.undoAction->trigger();

	// choosing an asset
	const auto buttonFor = [&form]( const QString &key, const QString &tip ) {
		for ( QToolButton *b : form.FindEdit( key )->findChildren<QToolButton *>() ) {
			if ( b->toolTip() == tip ) {
				return b;
			}
		}
		Check( qPrintable( QString( "%1 has the button %2" ).arg( key, tip ) ), false );
		return new QToolButton;
	};
	const auto oldPicker = window.runPicker;
	bool onlyFitting = true;
	window.runPicker = [&]( idAssetPickDialog &dialog ) {
		for ( int row = 0; row < dialog.browser->model.rowCount(); row++ ) {
			const asset_t *found = dialog.browser->model.Asset( dialog.browser->model.index( row, 0 ) );
			onlyFitting &= !found || found->type == "entityDef";
		}
		const asset_t *relay = FindAsset( window.assets, "entityDef", "relay_core" );
		return relay && dialog.browser->ShowAsset( relay->Key() ) ? QDialog::Accepted : QDialog::Rejected;
	};
	buttonFor( "inherit", "Choose an asset" )->click();
	Check( "choose an asset, with only those that fit", onlyFitting && value( "inherit" ) == "relay_core" );
	window.undoAction->trigger();
	window.runPicker = []( idAssetPickDialog & ) { return (int)QDialog::Rejected; };
	buttonFor( "inherit", "Choose an asset" )->click();
	Check( "cancel choosing", value( "inherit" ) == "test_lamp" );
	window.runPicker = oldPicker;
	buttonFor( "inherit", "Clear parent decl" )->click();
	Check( "clear the parent", value( "inherit" ).isEmpty() );
	window.undoAction->trigger();

	// the parent
	form.FindEdit( "inherit" )->Enter( "test_lamp_red" );
	Check( "a decl can't inherit from itself", told.contains( "itself" ) && value( "inherit" ) == "test_lamp" );
	WriteFile( content + "/def/test_lamp_child.decl", "entityDef test_lamp_child {\n\t\"inherit\"\t\"test_lamp_red\"\n}\n" );
	window.Refresh();
	form.FindEdit( "inherit" )->Enter( "test_lamp_child" );
	Check( "or from one that inherits from it", told.contains( "test_lamp_child already" ) && value( "inherit" ) == "test_lamp" );
	questions = 0;
	form.FindEdit( "inherit" )->Enter( "relay_core" );
	Check( "a new parent asks for the properties", questions == 1 && value( "inherit" ) == "relay_core" && form.IsSet( "_color" ) );
	window.undoAction->trigger();
	agree = true;
	form.FindEdit( "inherit" )->Enter( "relay_core" );
	Check( "all properties of the new parent", value( "inherit" ) == "relay_core" && !form.IsSet( "_color" ) );
	window.undoAction->trigger();
	Check( "undo it in one step", value( "inherit" ) == "test_lamp" && form.IsSet( "_color" ) );
	agree = false;

	// dragging an asset to a value
	const auto drop = [&]( const QString &type, const QString &name ) {
		const asset_t *		asset = FindAsset( window.assets, type, name );
		idValueEdit *		target = form.FindEdit( "inherit" );
		Check( qPrintable( "browse to " + name ), asset && window.browser->ShowAsset( asset->Key() ) );
		const QModelIndex	index = window.browser->model.Find( asset->Key() );
		QScopedPointer<QMimeData> data( window.browser->model.mimeData( { index } ) );
		QDragEnterEvent		enter( dragPoint_t( 5, 5 ), Qt::CopyAction, data.data(), Qt::LeftButton, Qt::NoModifier );
		QApplication::sendEvent( target, &enter );
		if ( !( window.browser->model.flags( index ) & Qt::ItemIsDragEnabled ) || !enter.isAccepted() ) {
			return false;
		}
		QDropEvent			dropped( QPointF( 5, 5 ), Qt::CopyAction, data.data(), Qt::LeftButton, Qt::NoModifier );
		QApplication::sendEvent( target, &dropped );
		Wait( 20 );
		return true;
	};
	Check( "drop an asset on a value", drop( "entityDef", "relay_core" ) && value( "inherit" ) == "relay_core" );
	window.undoAction->trigger();
	Check( "one that doesn't fit is refused", !drop( "WeaponDef", "pistol" ) && value( "inherit" ) == "test_lamp" );

	QString selected;
	const auto oldSelect = form.onSelect;
	form.onSelect = [&]( const QString &key, const QString &path ) { selected = key + ' ' + path; };
	form.Select( "size" );
	Check( "select a property", selected == "size size" );
	form.onSelect = oldSelect;

	// a list of values
	QUndoStack &undo = window.decls->Current()->document.undo;
	const int before = undo.index();
	form.Reset( "target*" );
	form.Reset( "target*" );
	form.Reset( "target*" );
	for ( const char *key : { "target", "target1", "target2" } ) {
		form.FindEdit( key )->Enter( QString( "%1_value" ).arg( key ) );
	}
	form.MoveItems( "target*", { 2 }, 0 );
	Check( "the values of a list change places", value( "target" ) == "target2_value" && value( "target1" ) == "target_value" && value( "target2" ) == "target1_value" );
	Check( "duplicate a value", form.ClickMenu( "target", "Duplicate" ) && value( "target1" ) == "target2_value" && value( "target3" ) == "target1_value" );
	form.SelectItems( "target*", { 3 } );
	Wait( 50 );
	Check( "the button to remove an item is also beside the one under the mouse", form.Hover( "target1" ) && !form.Hover( "target3" ) && !form.Hover( "size" ) );
	if ( QToolButton *remove = form.Hover( "target1" ) ) {
		remove->click();
	}
	Check( "it only removes that one", value( "target" ) == "target2_value" && !form.IsSet( "target1" ) && value( "target2" ) == "target_value" && value( "target3" ) == "target1_value" );
	window.undoAction->trigger();
	form.SetCount( "target*", 5 );
	Check( "more items with the count", form.IsSet( "target4" ) );
	const int askedBefore = questions;
	agree = false;
	form.SetCount( "target*", 0 );
	Check( "removing all asks first", questions == askedBefore + 1 && form.IsSet( "target4" ) );
	form.SetCount( "target*", 4 );
	Check( "fewer items", !form.IsSet( "target4" ) && form.IsSet( "target3" ) );
	Check( "insert an item", form.ClickMenu( "target1", "Insert Above" ) && value( "target1" ).isEmpty() && value( "target2" ) == "target2_value" );
	window.undoAction->trigger();

	// with the mouse, which only works for what can be seen
	form.search->setText( "target" );
	Wait( 200 );
	idPropertyLabel *label = form.FindLabel( "target3" );
	const auto mouse = []( QWidget *widget, QEvent::Type type, const QPoint &position ) {
		QMouseEvent event( type, widget->mapFromGlobal( position ), position, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier );
		QApplication::sendEvent( widget, &event );
	};
	const QPoint from = label->mapToGlobal( label->rect().center() );
	const QPoint to = form.FindLabel( "target" )->mapToGlobal( QPoint( 40, 2 ) );
	mouse( label, QEvent::MouseButtonPress, from );
	mouse( label, QEvent::MouseMove, ( from + to ) / 2 );
	mouse( label, QEvent::MouseMove, to );
	mouse( label, QEvent::MouseButtonRelease, to );
	Check( "drag an item", value( "target" ) == "target1_value" && value( "target1" ) == "target2_value" );
	window.undoAction->trigger();
	form.search->clear();
	form.SelectItems( "target*", { 0, 1, 2, 3 } );
	Check( "remove several values", form.ClickMenu( "target", "Remove" ) && !form.IsSet( "target" ) && !form.IsSet( "target3" ) );
	undo.setIndex( before );

	// copy and paste
	form.FindEdit( "size" )->Enter( "1 2 3" );
	form.Reset( "target*" );
	form.FindEdit( "target" )->Enter( "door" );
	form.Copy( { "size", "_color", "target*" } );
	Check( "properties are copied as text", QApplication::clipboard()->text().contains( "size\t1 2 3\n" ) && QApplication::clipboard()->text().count( '\n' ) == 3 );
	form.FindEdit( "size" )->Enter( "4 5 6" );
	const int beforePaste = undo.index();
	form.Paste( "_color" );
	Check( "paste them, with one more item in the list", value( "size" ) == "1 2 3" && value( "target" ) == "door" && value( "target1" ) == "door" && undo.index() == beforePaste + 1 );
	undo.setIndex( before );

	const int unfolded = form.NumVisible();
	form.Fold( "idVolumeLight" );
	Check( "fold a class", form.NumVisible() < unfolded && !form.VisibleKeys().contains( "size" ) );
	form.search->setText( "width of the box" );
	Check( "the search looks into it", form.VisibleKeys() == QStringList( { "size" } ) );
	form.search->clear();
	form.Fold( "idVolumeLight" );
	Check( "unfold it", form.NumVisible() == unfolded );

	form.FindEdit( "inherit" )->Enter( "" );
	Check( "without inherit the fields are different", !form.FindEdit( "size" ) );
	window.undoAction->trigger();
	Check( "and they come back", form.FindEdit( "size" ) != NULL );
	Wait( 200 );
	window.grab().save( pictures.filePath( "decl_editor.png" ) );

	// a type of the engine that a script adds a field to
	Check( "a new damage decl", window.decls->Create( "damage", "fire", "decls/damage/fire.decl", QByteArray(), error ) );
	idDeclForm &damageForm = *window.decls->Current()->form;
	Check( "it has the fields of the engine and of the script", damageForm.FindEdit( "damage" ) && damageForm.FindEdit( "damage" )->Value() == "20"
			&& damageForm.FindEdit( "burnTime" ) && damageForm.FindEdit( "burnTime" )->Value() == "3" );
	const asset_t *trigger = FindAsset( window.assets, "entityDef", "trigger_hurt" );
	bool onlyDamage = false;
	if ( trigger && window.decls->Open( asset_t( *trigger ) ) ) {
		window.runPicker = [&]( idAssetPickDialog &dialog ) {
			onlyDamage = true;
			for ( int row = 0; row < dialog.browser->model.rowCount(); row++ ) {
				const asset_t *found = dialog.browser->model.Asset( dialog.browser->model.index( row, 0 ) );
				onlyDamage &= !found || found->type == "damage";
			}
			const asset_t *fire = FindAsset( window.assets, "damage", "fire" );
			return fire && dialog.browser->ShowAsset( fire->Key() ) ? QDialog::Accepted : QDialog::Rejected;
		};
		for ( QToolButton *b : window.decls->Current()->form->FindEdit( "def_damage" )->findChildren<QToolButton *>() ) {
			if ( b->toolTip() == "Choose an asset" ) {
				b->click();
				break;
			}
		}
		window.runPicker = oldPicker;
		onlyDamage &= window.decls->Current()->form->FindEdit( "def_damage" )->Value() == "fire";
		window.undoAction->trigger();
	}
	Check( "only damage decls are offered for damage", onlyDamage );

	// an engine decl gets into the project
	const asset_t *engineAsset = NULL;
	for ( int i = 0; i < window.assets.Num() && !engineAsset; i++ ) {
		if ( window.assets[ i ].root == ROOT_ENGINE && window.assets[ i ].type == "entityDef" ) {
			engineAsset = &window.assets[ i ];
		}
	}
	Check( "the engine has an entityDef", engineAsset != NULL );
	if ( engineAsset ) {
		const asset_t engine = *engineAsset;
		const QByteArray before = ReadFile( engine.path );
		window.decls->Open( engine );
		idDeclEditor *editor = window.decls->Current();
		editor->document.AddValue( {}, "my_key", "2" );
		Check( "saving an engine decl writes to the project", window.decls->Save( editor ) && ReadFile( content + '/' + engine.file ).contains( "my_key" ) && ReadFile( engine.path ) == before );
		const asset_t *now = FindAsset( window.assets, "entityDef", engine.name );
		Check( "it belongs to the project now", now && now->root == ROOT_PROJECT );
	}

	// opening from the list, and in place of the one in front
	const auto pick = [&window]( const QString &name ) {
		window.decls->OpenWithList();
		window.decls->popup->search->setText( name );
		window.decls->popup->PickCurrent();
		return window.decls->Current() && window.decls->Current()->document.Asset().name == name;
	};
	const int open = window.decls->NumOpen();
	Check( "open from the list", pick( "pistol" ) && window.decls->NumOpen() == open + 1 );
	window.decls->SetLocked( false );
	Check( "unlocked, a decl takes the place of the one in front", pick( "relay_core" ) && window.decls->NumOpen() == open + 1 );
	window.decls->Current()->document.AddValue( {}, "my_key", "1" );
	int asked = 0;
	window.decls->ask = [&asked]( const QString &, QMessageBox::StandardButtons ) {
		asked++;
		return QMessageBox::Cancel;
	};
	Check( "but only if the user agrees to lose changes", !pick( "pistol" ) && asked == 1 && window.decls->Current()->document.IsModified() );
	window.decls->Current()->document.undo.undo();
	window.decls->SetLocked( true );

	window.decls->ask = noQuestions;
}

/*
================
TestReferences
================
*/
static void TestReferences( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QDir	project( content + "/.." );
	QString		newName;
	int			places = -1;
	int			unchecked = -1;

	window.references.trash = []( const QString &path ) { return QFile::remove( path ); };
	window.runDialog = [&]( idAssetDialog &dialog ) {
		places = dialog.list->topLevelItemCount();
		if ( dialog.name ) {
			dialog.name->setText( newName );
			if ( unchecked >= 0 ) {
				dialog.list->topLevelItem( unchecked )->setCheckState( 0, Qt::Unchecked );
			}
		}
		dialog.show();
		Wait( 100 );
		dialog.grab().save( pictures.filePath( dialog.name ? "rename.png" : "delete.png" ) );
		if ( !dialog.okButton->isEnabled() ) {
			return (int)QDialog::Rejected;
		}
		dialog.okButton->click();
		return dialog.result();
	};
	const auto find = [&window]( const QString &type, const QString &name ) {
		const asset_t *asset = FindAsset( window.assets, type, name );
		Check( qPrintable( QString( "there is a %1 %2" ).arg( type, name ) ), asset != NULL );
		return asset ? *asset : asset_t();
	};

	// the name is in a comment, a longer name, code, a header, and three times where it counts
	WriteFile( content + "/decls/sword.decl", "WeaponDef sword {\n}\n" );
	WriteFile( content + "/decls/users.decl", "// sword\nWeaponDef users {\n\tother\t\"sword\" // sword\n\tmore\tsword2\n}\n\nWeaponDef last {\n\tother\tSWORD\n}\n" );
	WriteFile( content + "/script/Sword.as", "int sword = 1;\nvoid UseSword() {\n\tFindDecl( \"WeaponDef\", \"sword\" );\n}\n" );
	window.Refresh();
	Check( "places with the name", window.references.Find( find( "WeaponDef", "sword" ) ).size() == 3 );

	newName = "pistol";
	window.RenameAsset( find( "WeaponDef", "sword" ) );
	Check( "a name that exists isn't possible", FindAsset( window.assets, "WeaponDef", "sword" ) != NULL );
	newName = "blades/katana";
	window.decls->Open( find( "WeaponDef", "sword" ) );
	window.RenameAsset( find( "WeaponDef", "sword" ) );
	Check( "rename a decl and its file", places == 3 && ReadFile( content + "/decls/blades/katana.decl" ) == "WeaponDef blades/katana {\n}\n" && !QFile::exists( content + "/decls/sword.decl" ) );
	Check( "the places are renamed", ReadFile( content + "/decls/users.decl" ) == "// sword\nWeaponDef users {\n\tother\t\"blades/katana\" // sword\n\tmore\tsword2\n}\n\nWeaponDef last {\n\tother\tblades/katana\n}\n"
			&& ReadFile( content + "/script/Sword.as" ).contains( "int sword = 1;" ) && ReadFile( content + "/script/Sword.as" ).contains( "\"blades/katana\"" ) );
	Check( "the engine and the browser have the new name", !FindAsset( window.assets, "WeaponDef", "sword" ) && window.browser->Selected() && window.browser->Selected()->name == "blades/katana" );
	newName = "axe";
	unchecked = 0;
	window.RenameAsset( find( "WeaponDef", "blades/katana" ) );
	Check( "a place that isn't checked stays", ReadFile( content + "/decls/users.decl" ).contains( "\"blades/katana\"" ) && ReadFile( content + "/decls/users.decl" ).contains( "\taxe\n" ) );
	unchecked = -1;

	// a material and its image have the same name
	const asset_t	wall = find( "material", "textures/relay/wall" );
	const int		faces = ReadFile( content + "/maps/relay/hall.prefab" ).replace( "\r\n", "\n" ).count( " textures/relay/wall\n" );
	newName = "textures/relay/brick";
	window.RenameAsset( wall );
	Check( "rename a material in a level, but not its image", faces > 0 && places > faces && ReadFile( content + "/maps/relay/hall.prefab" ).replace( "\r\n", "\n" ).count( " textures/relay/brick\n" ) == faces
			&& QByteArray( editorEngine->GetDeclText( "material", "textures/relay/brick" ) ).contains( "textures/relay/wall.tga" ) );
	newName = "textures/relay/stone";
	window.RenameAsset( find( "Image", "wall.tga" ) );
	Check( "rename an image in its material", QFile::exists( content + "/textures/relay/stone.tga" ) && QByteArray( editorEngine->GetDeclText( "material", "textures/relay/brick" ) ).contains( "textures/relay/stone.tga" ) );
	newName = "sound/stone";
	window.RenameAsset( find( "Image", "stone.tga" ) );
	Check( "an image stays in textures", QFile::exists( content + "/textures/relay/stone.tga" ) );

	newName = "maps/station";
	window.RenameAsset( find( "Level", "relay.level" ) );
	Check( "rename a level with its prefabs and compiled files", QFile::exists( content + "/maps/station.level" ) && QFile::exists( content + "/maps/station/hall.prefab" ) && ReadFile( content + "/maps/station.level" ).count( "maps/station/" ) == 4 && QFile::exists( content + "/maps/station.cm" ) && !QFile::exists( content + "/maps/relay.cm" ) );
	newName = "prefabs/lamps/ceiling";
	window.RenameAsset( find( "Prefab", "hall_lamp.prefab" ) );
	Check( "rename a prefab where it is placed", places == 4 && QFile::exists( content + "/prefabs/lamps/ceiling.prefab" ) && ReadFile( content + "/maps/station/hall.prefab" ).replace( "\r\n", "\n" ).count( "source\tprefabs/lamps/ceiling\n" ) == 4 );
	Check( "the project starts with the renamed map", ReadFile( project.filePath( "Relay.idproject" ) ).contains( "\"startMap\"\t\t\"station\"" )
			&& ReadFile( project.filePath( "Relay.idproject" ) ).contains( "\"Relay\"" ) );

	Check( "a word in a sentence stays", ReadFile( content + "/guis/hud.gui" ).contains( "\"Relay online\"" ) );

	window.DeleteAsset( find( "WeaponDef", "users" ) );
	Check( "delete one of two decls in a file", ReadFile( content + "/decls/users.decl" ).startsWith( "WeaponDef last {" ) && !FindAsset( window.assets, "WeaponDef", "users" ) && FindAsset( window.assets, "WeaponDef", "last" ) );
	window.DeleteAsset( find( "WeaponDef", "last" ) );
	Check( "delete the last decl with its file", !QFile::exists( content + "/decls/users.decl" ) && !FindAsset( window.assets, "WeaponDef", "last" ) );
}

/*
================
TestTables
================
*/
static void TestTables( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString	file = content + "/materials/tables/fade.decl";
	const auto		open = [&window]( const QString &name ) -> idTableEditor * {
		const asset_t *asset = FindAsset( window.assets, "table", name );
		return asset && window.decls->Open( asset_t( *asset ) ) ? dynamic_cast<idTableEditor *>( window.decls->Active() ) : NULL;
	};
	const int		numDecls = window.decls->NumOpen();
	QString			error;

	Check( "a new table", window.decls->Create( "table", "effects/fade", "materials/tables/fade.decl", QByteArray(), error ) );
	idTableEditor *table = dynamic_cast<idTableEditor *>( window.decls->Active() );
	Check( "it opens beside the asset browser", table && table->isVisible() && !window.browser->isVisible() && window.decls->NumOpen() == numDecls && table->Title() == "Table Editor: /.../fade" );
	if ( !table ) {
		return;
	}
	idCurveView &		view = *table->view;
	idDeclDocument &	document = table->document;
	Wait( 100 );

	const auto mouse = [&view]( QEvent::Type type, const QPointF &position, Qt::MouseButton button = Qt::LeftButton, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		QMouseEvent event( type, position, view.mapToGlobal( position ), button, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons( button ), modifiers );
		QCoreApplication::sendEvent( &view, &event );
	};
	const auto click = [&]( double x, double y, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		mouse( QEvent::MouseButtonPress, view.ToScreen( QPointF( x, y ) ), Qt::LeftButton, modifiers );
		mouse( QEvent::MouseButtonRelease, view.ToScreen( QPointF( x, y ) ), Qt::LeftButton, modifiers );
	};
	const auto dragTo = [&]( const QPointF &from, const QPointF &to, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		const QPointF start = view.ToScreen( from ), end = view.ToScreen( to );
		mouse( QEvent::MouseButtonPress, start );
		mouse( QEvent::MouseMove, ( start + end ) / 2, Qt::LeftButton, modifiers );
		mouse( QEvent::MouseMove, end, Qt::LeftButton, modifiers );
		mouse( QEvent::MouseButtonRelease, end, Qt::LeftButton, modifiers );
	};
	const auto add = [&]( double x, double y ) {
		mouse( QEvent::MouseButtonDblClick, view.ToScreen( QPointF( x, y ) ) );
	};
	const auto near = []( double a, double b ) { return std::fabs( a - b ) < 0.006; };
	const auto pointAt = [&]( int index, double x, double y ) {
		const QList<curvePoint_t> &points = view.Curve().points;
		return index < points.size() && near( points[ index ].x, x ) && near( points[ index ].y, y );
	};

	add( 0.5, 0.25 );
	Check( "a double-click adds a point, and a range to a new table", view.Curve().points.size() == 1 && pointAt( 0, 0.5, 0.25 ) && document.Text().contains( "xMax\t1\n" ) && document.Text().contains( "yMax\t1\n" ) );
	Check( "all of that is one step", document.undo.count() == 1 );
	add( 1.0, 0.8 );
	add( 0.0, 0.9 );
	const docBlock_t &root = document.Root();
	Check( "points are sorted in the text", view.Curve().points.size() == 3 && pointAt( 0, 0, 0.9 ) && pointAt( 2, 1, 0.8 )
			&& root.values[ root.Find( "point" ) ].value.startsWith( "0 " ) && root.values.last().value.startsWith( "1 " ) );
	Check( "a new point is selected", view.Selection().size() == 1 && table->pointFields.size() == 2 && table->pointFields[ 0 ]->text() == "0" );

	const int steps = document.undo.count();
	dragTo( QPointF( 0.5, 0.25 ), QPointF( 0.3, 0.6 ) );
	Check( "drag a point", pointAt( 1, 0.3, 0.6 ) && document.undo.count() == steps + 1 && table->pointFields[ 0 ]->text().toDouble() == view.Curve().points[ 1 ].x );
	dragTo( QPointF( 0.3, 0.6 ), QPointF( 1.1, 1.1 ) );
	Check( "a point stays in the range and before the next one", pointAt( 1, 1, 1 ) );
	document.undo.undo();
	Check( "undo moves it back", pointAt( 1, 0.3, 0.6 ) );
	dragTo( QPointF( 0.3, 0.6 ), QPointF( 0.41, 0.52 ), Qt::ControlModifier );
	// on a small screen the grid is coarser
	const QPointF grid = view.Grid();
	Check( "Ctrl puts it on the grid", std::fabs( view.Curve().points[ 1 ].x - std::round( 0.41 / grid.x() ) * grid.x() ) < 1e-6
			&& std::fabs( view.Curve().points[ 1 ].y - std::round( 0.52 / grid.y() ) * grid.y() ) < 1e-6 );

	click( 0, 0.9, Qt::ShiftModifier );
	Check( "select several points", view.Selection().size() == 2 && table->pointFields.size() == 4 );
	for ( const auto &[ field, text ] : { std::pair( 2, "0.4" ), std::pair( 3, "0.25" ) } ) {
		table->pointFields[ field ]->setText( text );
		table->pointFields[ field ]->setModified( true );
		Q_EMIT table->pointFields[ field ]->editingFinished();
	}
	Check( "type the place of a point", view.Curve().points[ 1 ].y == 0.25 && document.Text().contains( "point\t0.4 0.25\n" ) && view.Selection().size() == 2 );
	table->pointFields[ 0 ]->setText( "nothing" );
	table->pointFields[ 0 ]->setModified( true );
	Q_EMIT table->pointFields[ 0 ]->editingFinished();
	Check( "something else than a number is refused", table->pointFields[ 0 ]->text() == "0" );

	mouse( QEvent::MouseMove, view.ToScreen( QPointF( 0.7, 0.05 ) ), Qt::NoButton );
	Check( "the value under the mouse, linear", near( view.CursorValue(), 0.25 + 0.55 / 2 ) );
	table->form->FindEdit( "type" )->Enter( "step" );
	Check( "step", near( view.CursorValue(), 0.25 ) );
	table->form->FindEdit( "type" )->Enter( "spline" );
	Check( "spline", view.CursorValue() > 0.26 && view.CursorValue() < 0.8 && !near( view.CursorValue(), 0.525 ) );
	const double onCurve = view.CursorValue();
	add( view.FromScreen( view.ToScreen( QPointF( 0.7, 0 ) ) ).x(), onCurve + 0.004 );
	Check( "a point close to the curve goes on it", view.Curve().points.size() == 4 && std::fabs( view.Curve().points[ 2 ].y - onCurve ) < 0.002 );
	Check( "the points aren't in the form", !table->form->VisibleKeys().contains( "point" ) && table->form->VisibleKeys().contains( "xMin" ) );
	Wait( 100 );
	window.grab().save( pictures.filePath( "table_editor.png" ) );
	PressKey( &view, Qt::Key_Delete );
	Check( "Delete removes the selected point", view.Curve().points.size() == 3 && view.Selection().isEmpty() );
	dragTo( QPointF( 0.2, 0.05 ), QPointF( 0.95, 0.95 ) );
	Check( "a box selects what is in it", view.Selection().size() == 1 && pointAt( 1, 0.4, 0.25 ) );

	Check( "the window's menu works on it", window.undoAction->isEnabled() && window.undoAction->text().contains( "Remove point" ) );
	window.saveAction->trigger();
	Check( "save", !document.IsModified() && ReadFile( file ).contains( "type\tspline" ) && ReadFile( file ).contains( "point\t0.4 0.25" ) );
	WriteFile( file, "table effects/fade {\n\t// a comment\n\tpoint 2 1 // at the end\n\tpoint 0 3\n\tpoint broken\n}\n" );
	window.Refresh();
	Check( "a changed file, without a range and not sorted", view.Curve().points.size() == 2 && view.Curve().points[ 0 ].y == 3 );
	dragTo( QPointF( 0, 3 ), QPointF( 0, 1.5 ) );
	Check( "comments stay", document.Text().contains( "// a comment\n\tpoint 2 1 // at the end\n\tpoint 0 1.5" ) );

	const asset_t *asset = FindAsset( window.assets, "table", "effects/fade" );
	const auto oldAsk = window.decls->ask;
	window.decls->ask = []( const QString &, QMessageBox::StandardButtons ) { return QMessageBox::Cancel; };
	Check( "closing can be cancelled", !window.decls->CanClose() && !window.decls->Close( table ) );
	window.decls->ask = []( const QString &, QMessageBox::StandardButtons ) { return QMessageBox::Discard; };
	Check( "open it as a decl instead", asset && window.decls->Open( asset_t( *asset ), true ) && window.decls->NumOpen() == numDecls + 1 && window.browser->isVisible()
			&& window.decls->Current()->form->VisibleKeys().contains( "point" ) );
	window.decls->Close( window.decls->Current() );
	window.decls->ask = oldAsk;

	idTableEditor *sine = open( "sintable" );
	Check( "a table of the engine", sine && sine->view->Curve().points.size() == 17 );
	if ( sine ) {
		window.decls->Close( sine );
	}
	Check( "only the browser is left", window.browser->isVisible() );
}

/*
================
TestConsole
================
*/
static void TestConsole( idEditorWindow &window, const QDir &pictures ) {
	idConsolePanel &	console = *window.console;
	idCommandSearch &	search = *console.search;
	QLineEdit *			input = console.input;

	const auto press = [&console]( int key, const QString &text = QString() ) {
		// an open popup gets all keys, like from the system
		QWidget *target = console.matches->isVisible() ? static_cast<QWidget *>( console.matches ) : console.input;
		QKeyEvent event( QEvent::KeyPress, key, Qt::NoModifier, text );
		QCoreApplication::sendEvent( target, &event );
	};
	const auto row = [&search]( const QString &name ) {
		const QList<QTreeWidgetItem *> items = search.list->findItems( name, Qt::MatchExactly );
		return items.isEmpty() ? NULL : items.first();
	};

	input->setText( "listCvars com_engineHz" );
	press( Qt::Key_Return );
	Check( "a console command", console.text->toPlainText().contains( "com_engineHz" ) );

	QGuiApplication::clipboard()->setText( "echo pasted one\n\techo pasted two\n" );
	input->paste();
	press( Qt::Key_Return );
	const QStringList printed = console.text->toPlainText().split( '\n' );
	const auto isPrinted = [&printed]( const QString &line ) {
		return std::any_of( printed.begin(), printed.end(), [&line]( const QString &text ) { return text.trimmed() == line; } );
	};
	Check( "pasted lines run as separate commands", isPrinted( "pasted one" ) && isPrinted( "pasted two" ) );

	input->setFocus();
	input->setText( "COM_ENGINEH" );
	press( Qt::Key_Tab );
	Check( "Tab completes a cvar", input->text() == "com_engineHz " || input->text() == "com_engineHz" );
	input->setText( "listC" );
	press( Qt::Key_Tab );
	const int num = console.matches->model()->rowCount();
	Check( "Tab shows several matches", console.matches->isVisible() && num >= 2 && input->text().startsWith( "listC", Qt::CaseInsensitive ) );
	console.matches->grab().save( pictures.filePath( "console_matches.png" ) );
	press( Qt::Key_Tab );
	const QString first = input->text();
	press( Qt::Key_Tab );
	Check( "Tab goes through the matches", first != input->text() && console.matches->isVisible() );
	press( Qt::Key_Backtab );
	Check( "Shift+Tab goes back", input->text() == first );
	input->setText( "listC" );
	press( Qt::Key_V, "v" );
	Check( "typing narrows the matches", input->text() == "listCv" && console.matches->model()->rowCount() < num );
	press( Qt::Key_Escape );
	Check( "Escape closes the matches", !console.matches->isVisible() && input->text() == "listCv" );
	input->setText( "com_purgeAll" );
	press( Qt::Key_Tab );
	Check( "Tab shows the arguments", console.matches->isVisible() && console.matches->model()->rowCount() == 2 );
	press( Qt::Key_Tab );
	Check( "Tab fills in an argument", input->text() == "com_purgeAll 0" );
	press( Qt::Key_Escape );
	input->setText( "noSuchCommand" );
	press( Qt::Key_Tab );
	Check( "Tab leaves unknown text alone", input->text() == "noSuchCommand" && !console.matches->isVisible() );
	input->clear();

	console.searchButton->click();
	Check( "the search shows commands and cvars", search.isVisible() && row( "listCvars" ) && row( "com_engineHz" ) );
	search.kind->setCurrentIndex( KIND_CVARS );
	Check( "only cvars", !row( "listCvars" ) && row( "com_engineHz" ) );
	search.kind->setCurrentIndex( KIND_COMMANDS );
	Check( "only commands", row( "listCvars" ) && !row( "com_engineHz" ) );
	search.kind->setCurrentIndex( KIND_BOOL );
	Check( "only bool cvars", row( "com_purgeAll" ) && !row( "com_engineHz" ) && !row( "fs_project" ) && !row( "listCvars" ) );
	search.kind->setCurrentIndex( KIND_INTEGER );
	Check( "only integer cvars", !row( "com_purgeAll" ) && row( "com_engineHz" ) && !row( "fs_project" ) );
	search.search->setText( "purge" );
	Check( "the type and the text both count", !row( "com_purgeAll" ) );
	search.kind->setCurrentIndex( KIND_BOOL );
	Check( "the text is kept for another type", row( "com_purgeAll" ) );
	search.search->clear();
	search.kind->setCurrentIndex( KIND_STRING );
	Check( "only string cvars", !row( "com_purgeAll" ) && !row( "com_engineHz" ) && row( "fs_project" ) );
	search.kind->setCurrentIndex( KIND_ALL );
	search.search->setText( "LISTS cvars" );
	Check( "the search finds words in descriptions", row( "listCvars" ) && !row( "com_engineHz" ) );
	search.search->setText( "hz engine" );
	Check( "the search finds parts of names", search.list->topLevelItemCount() > 0 && search.list->topLevelItem( 0 )->text( 0 ) == "com_engineHz"
			&& search.details->text().contains( "Default: " ) );
	Wait( 200 );
	search.grab().save( pictures.filePath( "console_search.png" ) );
	search.search->setText( "no such command" );
	Check( "a search without a result", search.list->topLevelItemCount() == 0 && !search.useButton->isEnabled() );
	search.search->setText( "com_engineHz" );
	QKeyEvent enter( QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier );
	QCoreApplication::sendEvent( search.search, &enter );
	Check( "a result goes to the console", !search.isVisible() && input->text() == "com_engineHz " );
	input->clear();

	QScrollBar *bar = console.text->verticalScrollBar();
	input->setText( "listCvars" );
	press( Qt::Key_Return );
	Check( "new text scrolls to the end", bar->maximum() > 0 && bar->value() == bar->maximum() );
	const int position = bar->value();
	console.autoScroll->setChecked( false );
	input->setText( "listCmds" );
	press( Qt::Key_Return );
	Check( "without Auto Scroll the text stays", bar->value() == position && bar->maximum() > position );
	console.autoScroll->setChecked( true );
	console.wrapLines->setChecked( false );
	Check( "lines don't have to wrap", console.text->lineWrapMode() == QPlainTextEdit::NoWrap );
	console.wrapLines->setChecked( true );
	Check( "wrap the lines again", console.text->lineWrapMode() == QPlainTextEdit::WidgetWidth );
	console.grab().save( pictures.filePath( "console.png" ) );
	console.clearButton->click();
	Check( "clear the console", console.text->toPlainText().isEmpty() );
}

/*
================
IsLit

True if this part of the picture isn't dark
================
*/
static bool IsLit( const QImage &image, double part ) {
	int lit = 0, total = 0;

	for ( int y = 0; y < image.height(); y += 4 ) {
		for ( int x = 0; x < image.width(); x += 4 ) {
			lit += ( image.pixelColor( x, y ).value() > 50 );
			total++;
		}
	}
	return total > 0 && lit > total * part;
}

/*
================
TestLevelBox

A box as a mesh, with its lowest corner at the origin
================
*/
static QByteArray TestLevelBox( const QByteArray &head, int x, int y, int z ) {
	// each axis has the size where the bit isn't set
	static const char *	faces[6] = {
		"1 1 0 0.0078125 0 0 0 0 -0.0078125 0 4 2 1 3",
		"2 1 0 -0.0078125 0 0 0 0 -0.0078125 0 6 8 7 5",
		"3 1 -0.0078125 0 0 0 0 0 -0.0078125 0 2 6 5 1",
		"4 1 0.0078125 0 0 0 0 0 -0.0078125 0 8 4 3 7",
		"5 1 0 0.0078125 0 0 0.0078125 0 0 0 3 1 5 7",
		"6 1 0 0.0078125 0 0 -0.0078125 0 0 0 8 6 2 4"
	};
	QByteArray			text = "\tmesh {\n" + head;

	for ( int i = 0; i < 8; i++ ) {
		text += QString( "\t\tvertex\t%1 %2 %3 %4\n" ).arg( i + 1 ).arg( i & 4 ? 0 : x ).arg( i & 2 ? 0 : y ).arg( i & 1 ? 0 : z ).toUtf8();
	}
	for ( const char *face : faces ) {
		text += QByteArray( "\t\tface\t" ) + face + '\n';
	}
	return text + "\t}\n";
}

/*
================
CheckMesh

Counts the edges that don't have as many faces on one side as on the other, and gets the volume and the bounds from the text of
a mesh. The volume is negative if the faces point inward
================
*/
static int CheckMesh( const QByteArray &text, double &volume, double size[3] ) {
	QHash<int, QVector3D>		vertexes;
	QHash<QPair<int, int>, int>	edges;
	QVector3D					mins( 1e9f, 1e9f, 1e9f ), maxs( -1e9f, -1e9f, -1e9f );
	int							open = 0;

	volume = 0.0;
	for ( const QByteArray &line : text.split( '\n' ) ) {
		const QByteArrayList words = line.simplified().split( ' ' );
		if ( words[0] == "vertex" && words.size() == 5 ) {
			const QVector3D v( words[2].toFloat(), words[3].toFloat(), words[4].toFloat() );
			vertexes[ words[1].toInt() ] = v;
			for ( int i = 0; i < 3; i++ ) {
				mins[i] = qMin( mins[i], v[i] );
				maxs[i] = qMax( maxs[i], v[i] );
			}
		} else if ( words[0] == "face" ) {
			const int first = words.contains( "uv" ) ? 4 : 11;
			for ( int i = first; i < words.size(); i++ ) {
				const int a = words[i].toInt();
				const int b = words[ i + 1 < words.size() ? i + 1 : first ].toInt();
				edges[ qMakePair( a, b ) ]++;
				volume += QVector3D::dotProduct( vertexes[ words[ first ].toInt() ], QVector3D::crossProduct( vertexes[a], vertexes[b] ) ) / 6.0;
			}
		}
	}
	for ( auto i = edges.begin(); i != edges.end(); ++i ) {
		open += ( i.value() != edges.value( qMakePair( i.key().second, i.key().first ) ) );
	}
	for ( int i = 0; i < 3; i++ ) {
		size[i] = maxs[i] - mins[i];
	}
	return edges.isEmpty() ? -1 : open;
}

/*
================
TestLevelCreate

The create tool and the panel with the properties
================
*/
static void TestLevelCreate( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editorcreate.level";
	const QByteArray	levelText = "level {\n\tversion\t1\n\tsettings {\n\t}\n" + TestLevelBox( "\t\tid\ta000000000000010\n\t\torigin\t-512 -512 -16\n\t\tmaterial\t1 textures/dev/gray\n", 1024, 1024, 16 )
			+ "\tentity lamp {\n\t\tid\ta000000000000011\n\t\tclassname\tfunc_static\n\t\torigin\t-300 -300 32\n\t}\n"
			"\tentity button {\n\t\tid\ta000000000000012\n\t\tclassname\ttarget_show\n\t\torigin\t-300 300 32\n\t\ttarget0\tlamp\n\t}\n"
			"\tprefab box {\n\t\tid\ta000000000000013\n\t\tsource\tprefabs/editorcrate\n\t\torigin\t300 300 0\n\t}\n}\n";

	WriteFile( levelFile, levelText );
	WriteFile( content + "/prefabs/editorcrate.prefab", "prefab editorcrate {\n\tversion\t1\n" + TestLevelBox( "\t\tid\ta000000000000006\n\t\torigin\t-32 -32 0\n\t\tmaterial\t1 textures/dev/gray\n", 64, 64, 64 ) + "}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorcreate.level" );
	Check( "open a level to create things in", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	Wait( 500 );
	editor->snapButton->setChecked( true );
	editor->gridBox->setCurrentIndex( editor->gridBox->findText( "16" ) );
	for ( int i = LEVELVIEW_TOP; i < NUM_LEVELVIEWS; i++ ) {
		levelView_t &v = editor->views[i]->view;
		editor->views[i]->View();
		v.origin[0] = v.origin[1] = v.origin[2] = 0.0f;
		v.scale = qMin( v.width, v.height ) / 900.0f;
	}

	const auto text = [editor]() { return editor->Text( 0 ); };
	const auto place = [editor]( int view, float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->views[ view ]->View(), position, viewX, viewY );
		return QPointF( viewX, viewY );
	};
	const auto target = [editor]( int view ) { return view == LEVELVIEW_3D ? static_cast<QObject *>( editor->window ) : static_cast<QObject *>( editor->views[ view ]->Widget() ); };
	const auto mouse = [target]( int view, QEvent::Type type, const QPointF &position ) {
		const bool move = ( type == QEvent::MouseMove );
		QMouseEvent event( type, position, position, position, move ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier );
		QCoreApplication::sendEvent( target( view ), &event );
	};
	const auto click = [mouse]( int view, const QPointF &position ) {
		mouse( view, QEvent::MouseButtonPress, position );
		mouse( view, QEvent::MouseButtonRelease, position );
	};
	const auto dragTo = [mouse]( int view, const QPointF &from, const QPointF &to ) {
		mouse( view, QEvent::MouseButtonPress, from );
		mouse( view, QEvent::MouseMove, from + ( to - from ) * 0.5 );
		mouse( view, QEvent::MouseMove, to );
		mouse( view, QEvent::MouseButtonRelease, to );
	};
	const auto key = [target]( int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		QKeyEvent event( QEvent::KeyPress, code, modifiers );
		QCoreApplication::sendEvent( target( LEVELVIEW_TOP ), &event );
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info;
	};
	const auto block = [editor]() {
		levelBlock_t found;
		return editor->level->GetSelectedBlock( found ) ? editor->Text( found.file ).mid( found.start, found.length ) : QByteArray();
	};
	const auto edit = [editor]( const char *name ) { return editor->properties->form ? editor->properties->form->form->FindEdit( name ) : NULL; };
	const auto shapeEdit = [editor]( const char *name ) { return editor->create->shapeForm->form->FindEdit( name ); };
	const auto view3D = [editor]() {
		levelView_t &view = editor->window->view;
		view.origin[0] = -420.0f;
		view.origin[1] = -420.0f;
		view.origin[2] = 420.0f;
		view.pitch = 35.0f;
		view.yaw = 45.0f;
	};
	double volume, size[3];

	// a box, drawn in the top view and pulled up in the front one
	key( Qt::Key_B );
	Check( "B starts the create tool", editor->HasCreateTool() && editor->level->NeedsBox() && editor->create->isVisible() && !editor->create->createButton->isEnabled() );
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -65, -63, 0 ), place( LEVELVIEW_TOP, 66, 127, 0 ) );
	Check( "drag a box", editor->status->text().contains( QString::fromUtf8( "128 \xC3\x97 192" ) ) && text() == levelText );
	float mins[3] = {}, maxs[3] = {};
	editor->level->GetCreateBox( mins, maxs );
	dragTo( LEVELVIEW_FRONT, place( LEVELVIEW_FRONT, 0, 0, maxs[2] ), place( LEVELVIEW_FRONT, 0, 0, mins[2] + 95 ) );
	editor->level->GetCreateBox( mins, maxs );
	Check( "pull it up", maxs[2] - mins[2] == 96.0f && maxs[0] == 64.0f && mins[1] == -64.0f );
	Check( "the form shows the size", shapeEdit( "size" ) && shapeEdit( "size" )->Value() == "128 192 96" );
	if ( shapeEdit( "size" ) ) {
		shapeEdit( "size" )->Enter( "128 192 112" );
	}
	editor->level->GetCreateBox( mins, maxs );
	Check( "and changes it", maxs[2] - mins[2] == 112.0f );
	// something small has its handles around it, and the one in the middle still moves it
	const float flat[2][3] = { { -64, -64, 0 }, { 64, 128, 16 } };
	editor->level->SetCreateBox( flat[0], flat[1] );
	const QPointF middle = place( LEVELVIEW_FRONT, 0, 0, 8 );
	dragTo( LEVELVIEW_FRONT, middle, middle + place( LEVELVIEW_FRONT, 0, 0, 40 ) - place( LEVELVIEW_FRONT, 0, 0, 8 ) );
	editor->level->GetCreateBox( mins, maxs );
	Check( "move something flat", maxs[2] == 48.0f && mins[2] == 32.0f );
	editor->level->SetCreateBox( flat[0], flat[1] );
	dragTo( LEVELVIEW_FRONT, middle - QPointF( 0, 15 ), middle - QPointF( 0, 15 ) + place( LEVELVIEW_FRONT, 0, 0, 112 ) - place( LEVELVIEW_FRONT, 0, 0, 16 ) );
	editor->level->GetCreateBox( mins, maxs );
	Check( "pull something flat up", maxs[2] == 112.0f && mins[2] == 0.0f );
	Wait( 100 );
	levelWindow->grab().save( pictures.filePath( "level_create.png" ) );
	key( Qt::Key_Return );
	Check( "Enter creates it", !editor->HasCreateTool() && text().contains( "shape BoxShape" ) && text().startsWith( levelText.left( levelText.lastIndexOf( '}' ) ) ) && selected().num == 1 );
	Check( "it fits the box", CheckMesh( block(), volume, size ) == 0 && qAbs( volume - 128.0 * 192.0 * 112.0 ) < 1.0 && size[0] == 128.0 && size[1] == 192.0 && size[2] == 112.0 );
	Check( "its properties are shown", editor->properties->isVisible() && edit( "size" ) && edit( "inside" ) && edit( "size" )->Value() == "128 192 112" );
	const QByteArray created = text();
	levelWindow->undoAction->trigger();
	Check( "undo removes it", text() == levelText );
	levelWindow->redoAction->trigger();
	Check( "redo brings it back", text() == created );

	// another size
	if ( selected().num == 0 ) {
		click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 32, 96, 0 ) );
	}
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 64, 32, 0 ), place( LEVELVIEW_TOP, 127, 32, 0 ) );
	Check( "drag a side of it", CheckMesh( block(), volume, size ) == 0 && size[0] == 192.0 && size[1] == 192.0 && block().contains( "shape BoxShape" ) && edit( "size" ) && edit( "size" )->Value() == "192 192 112" );
	if ( edit( "size" ) ) {
		edit( "size" )->Enter( "64 32 16" );
	}
	Check( "type a size", CheckMesh( block(), volume, size ) == 0 && qAbs( volume - 64.0 * 32.0 * 16.0 ) < 1.0 );
	levelWindow->undoAction->trigger();
	key( Qt::Key_F, Qt::ShiftModifier );
	Check( "Shift+F turns the faces around", CheckMesh( block(), volume, size ) == 0 && volume < 0.0 && block().contains( "shape BoxShape" ) && editor->properties->form->form->IsSet( "inside" ) );
	levelWindow->undoAction->trigger();
	Check( "undo turns them back", CheckMesh( block(), volume, size ) == 0 && volume > 0.0 && size[0] == 192.0 );
	editor->properties->collisionEdit->onEdited( "hull" );
	Check( "change the collision", block().contains( "collision\thull" ) );
	editor->properties->collisionEdit->onEdited( "auto" );
	Check( "and change it back", !block().contains( "collision" ) );

	// moving corners ends the shape
	const QByteArray withShape = text();
	key( Qt::Key_1 );
	editor->level->SelectNone();
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 128, 128, 0 ) );
	key( Qt::Key_Right );
	Check( "moved corners remove the shape", selected().num == 2 && !text().contains( "shape BoxShape" ) && editor->hint->text().contains( "shape" ) );
	levelWindow->undoAction->trigger();
	Check( "undo brings it back", text() == withShape );
	key( Qt::Key_5 );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 0, -64, 0 ) );

	// copies
	key( Qt::Key_D, Qt::ControlModifier );
	Check( "duplicate", text().count( "shape BoxShape" ) == 2 && selected().num == 1 );
	key( Qt::Key_Left );
	Check( "only the copy moves", selected().maxs[0] == 112.0f && text().contains( withShape.mid( withShape.indexOf( "shape BoxShape" ), 60 ) ) );
	key( Qt::Key_Delete );
	Check( "delete", text() == withShape && selected().num == 0 );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 0, -64, 0 ) );
	key( Qt::Key_X, Qt::ControlModifier );
	Check( "cut", text() == levelText );
	key( Qt::Key_V, Qt::ControlModifier );
	Check( "paste", text().count( "shape BoxShape" ) == 1 && selected().num == 1 );
	key( Qt::Key_Delete );

	// every shape
	const float box[2][3] = { { -128, -64, 0 }, { 128, 64, 160 } };
	QStringList classes;
	levelShape_t shape;
	for ( int i = 0; levelEngine->GetShape( i, shape ); i++ ) {
		classes.append( QString::fromUtf8( shape.name ) );
	}
	Check( "the nine shapes are there", classes.size() >= 9 && classes.contains( "SpiralStairsShape" ) );
	for ( const QString &name : classes ) {
		for ( const char *up : { "z", "-x", "y" } ) {
			editor->SetCreating( true );
			editor->create->SetShape( name );
			editor->level->SetCreateBox( box[0], box[1] );
			editor->create->Apply();
			if ( shapeEdit( "up" ) ) {
				shapeEdit( "up" )->onEdited( up );
			} else if ( strcmp( up, "z" ) != 0 ) {
				continue;
			}
			editor->FinishCreate();
			const int open = CheckMesh( block(), volume, size );
			const QByteArray what = ( name + ", " + up ).toUtf8();
			// rings of an odd number of sides and round parts can be a bit smaller
			const bool fits = size[0] <= 256.01 && size[1] <= 128.01 && size[2] <= 160.01 && size[0] > 100.0 && size[1] > 60.0 && size[2] > 60.0;
			Check( ( "make the shape " + what ).constData(), block().contains( "shape" ) && open == 0 && volume > 1000.0 && fits );
			if ( open != 0 || volume <= 1000.0 || !fits ) {
				printf( "    %d open edges, volume %g, size %g %g %g, %s\n", open, volume, size[0], size[1], size[2], qPrintable( editor->hint->text() ) );
			}
			if ( editor->window && strcmp( up, "z" ) == 0 ) {
				view3D();
				if ( editor->window->DrawNow() ) {
					const QSize pixels = editor->window->PixelSize();
					QImage image( pixels, QImage::Format_RGBX8888 );
					viewportEngine->ReadPicture( pixels.width(), pixels.height(), image.bits() );
					image.transformed( QTransform::fromScale( 1.0, -1.0 ) ).convertToFormat( QImage::Format_RGB32 ).save( pictures.filePath( "shape_" + name + ".png" ) );
				}
			}
			key( Qt::Key_Delete );
		}
	}
	Check( "everything is gone again", text() == levelText );
	editor->create->SetShape( "BoxShape" );
	editor->SetCreating( false );

	// a volume that isn't convex isn't possible
	editor->SetCreating( true );
	editor->create->SetKind( CREATE_VOLUME );
	editor->create->SetShape( "ArchShape" );
	editor->level->SetCreateBox( box[0], box[1] );
	editor->create->Apply();
	Check( "an arch can't be a volume", editor->hint->text().contains( "convex" ) );
	editor->create->SetShape( "CylinderShape" );
	editor->FinishCreate();
	Check( "but a cylinder can", block().startsWith( "volume" ) && block().count( "side" ) == 18 && edit( "material" ) && edit( "material" )->Value() == "textures/common/clip" );
	key( Qt::Key_Delete );

	// entities
	editor->SetCreating( true );
	editor->create->SetShape( "BoxShape" );
	editor->create->SetKind( CREATE_ENTITY );
	editor->create->SetEntity( "trigger_multiple" );
	Check( "a trigger fills a box", editor->level->NeedsBox() );
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 0, 0, 0 ), place( LEVELVIEW_TOP, 128, 128, 0 ) );
	key( Qt::Key_Return );
	Check( "create a trigger", block().startsWith( "entity trigger_multiple_1 {" ) && block().contains( "textures/common/trigger" ) && editor->properties->classBox->Name() == "trigger_multiple" && editor->properties->nameEdit->text() == "trigger_multiple_1" );
	Check( "its fields come from its class", edit( "wait" ) != NULL && edit( "target*" ) == NULL );
	if ( edit( "wait" ) ) {
		edit( "wait" )->Enter( "3" );
	}
	Check( "change a key of an entity", block().contains( "wait\t3" ) || block().contains( "\"wait\"" ) );
	editor->ReplaceBlock( QByteArray( block() ).replace( "\t\torigin", "\t\ttarget0\tbutton\n\t\torigin" ), "Test" );
	Check( "an entity key", edit( "target0" ) != NULL );
	Wait( 100 );
	levelWindow->grab().save( pictures.filePath( "level_entity.png" ) );
	// the next click is for the key
	QToolButton *pick = NULL;
	for ( QToolButton *b : edit( "target0" ) ? edit( "target0" )->findChildren<QToolButton *>() : QList<QToolButton *>() ) {
		pick = b->text() == "Pick" ? b : pick;
	}
	Check( "it can be picked in a view", pick != NULL );
	if ( pick ) {
		pick->click();
		click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -300, -300, 0 ) );
		Check( "pick an entity", !editor->IsPicking() && block().contains( "target0\tlamp" ) && editor->properties->nameEdit->text() == "trigger_multiple_1" );
	}
	const QByteArray withTrigger = text();
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -300, -300, 0 ) );
	Check( "select the target", editor->properties->nameEdit->text() == "lamp" );
	Check( "rename it", editor->Rename( "torch" ) && text().count( "target0\ttorch" ) == 2 && !text().contains( "lamp" ) );
	Check( "a name can only be there once", !editor->Rename( "button" ) && editor->hint->text().contains( "already" ) );
	levelWindow->undoAction->trigger();
	Check( "undo the name", text() == withTrigger );

	// one that has no size
	editor->SetCreating( true );
	editor->create->SetEntity( "info_player_start" );
	Check( "a start point has no box", !editor->level->NeedsBox() && editor->level->IsCreating() );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 201, -199, 0 ) );
	Check( "a click places it", block().startsWith( "entity info_player_start_1 {" ) && block().contains( "origin\t208 -192" ) && !editor->HasCreateTool() );

	// a prefab
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 332, 300, 0 ) );
	Check( "the properties of a prefab", editor->properties->switchBox->isVisible() && editor->properties->switchBox->currentIndex() == 0 && edit( "source" ) && edit( "source" )->Value() == "prefabs/editorcrate" );
	editor->properties->switchBox->setCurrentIndex( 2 );
	Q_EMIT editor->properties->switchBox->activated( 2 );
	Check( "make it switchable", block().contains( "enabled\t0" ) );
	Q_EMIT editor->properties->switchBox->activated( 0 );
	Check( "and part of the level again", !block().contains( "enabled" ) );

	// assets from the browser
	const auto drop = [editor, &window]( const char *type, const char *name, int view, const QPointF &position ) {
		const asset_t *found = FindAsset( window.assets, type, name );
		QMimeData data;
		data.setData( idAssetModel::MIME_TYPE, found ? found->Key().toUtf8() : QByteArray() );
		QObject *to = view == LEVELVIEW_3D ? static_cast<QObject *>( editor->window ) : static_cast<QObject *>( editor->views[ view ]->Widget() );
		QDragEnterEvent enter( dragPoint_t( position.x(), position.y() ), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier );
		QCoreApplication::sendEvent( to, &enter );
		QDropEvent event( position, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier );
		QCoreApplication::sendEvent( to, &event );
	};
	drop( "Prefab", "editorcrate.prefab", LEVELVIEW_TOP, place( LEVELVIEW_TOP, -96, 200, 0 ) );
	Check( "drop a prefab", block().startsWith( "prefab editorcrate {" ) && block().contains( "source\tprefabs/editorcrate\n" ) );
	drop( "entityDef", "func_door", LEVELVIEW_TOP, place( LEVELVIEW_TOP, 0, -304, 0 ) );
	Check( "drop an entity", block().startsWith( "entity func_door_1 {" ) && block().contains( "shape BoxShape" ) );
	if ( editor->window ) {
		view3D();
		editor->window->View();
		drop( "Prefab", "editorcrate.prefab", LEVELVIEW_3D, place( LEVELVIEW_3D, -200, 0, 0 ) );
		Check( "drop a prefab in the 3D view", block().startsWith( "prefab editorcrate_2 {" ) && selected().mins[2] == 0.0f );
		// a box on the floor
		editor->SetCreating( true );
		editor->create->SetKind( CREATE_MESH );
		dragTo( LEVELVIEW_3D, place( LEVELVIEW_3D, -114, -114, 0 ), place( LEVELVIEW_3D, -34, -34, 0 ) );
		Check( "drag a box in the 3D view", editor->level->GetCreateBox( mins, maxs ) && mins[2] == 0.0f && maxs[0] - mins[0] == 80.0f );
		const float before = maxs[2];
		const QPointF top = place( LEVELVIEW_3D, ( mins[0] + maxs[0] ) * 0.5f, ( mins[1] + maxs[1] ) * 0.5f, maxs[2] );
		dragTo( LEVELVIEW_3D, top, place( LEVELVIEW_3D, ( mins[0] + maxs[0] ) * 0.5f, ( mins[1] + maxs[1] ) * 0.5f, maxs[2] + 64.0f ) );
		editor->level->GetCreateBox( mins, maxs );
		Check( "pull it up in the 3D view", maxs[2] >= before + 48.0f && maxs[2] <= before + 80.0f );
		Wait( 200 );
		levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_create_3d.png" ) );
		key( Qt::Key_Escape );
		Check( "Escape removes the box first", editor->HasCreateTool() && !editor->level->GetCreateBox( mins, maxs ) );
		key( Qt::Key_Escape );
		Check( "and then ends the tool", !editor->HasCreateTool() );
	}
	// in a prefab that is turned
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 332, 300, 0 ) );
	if ( edit( "angle" ) ) {
		edit( "angle" )->Enter( "90" );
	}
	Check( "turn a prefab", block().contains( "angle\t90" ) );
	const QPointF crate = place( LEVELVIEW_TOP, 332, 300, 0 );
	Check( "go into the prefab", editor->level->EnterPrefab( editor->views[ LEVELVIEW_TOP ]->View(), crate.x(), crate.y() ) );
	editor->SetOverriding( false );
	const float turned[2][3] = { { 304, 320, 64 }, { 400, 352, 96 } };
	editor->SetCreating( true );
	editor->create->SetKind( CREATE_MESH );
	editor->create->SetShape( "WedgeShape" );
	editor->level->SetCreateBox( turned[0], turned[1] );
	editor->create->Apply();
	editor->FinishCreate();
	levelSelection_t made = selected();
	bool same = ( made.num == 1 );
	for ( int i = 0; i < 3; i++ ) {
		same &= qAbs( made.mins[i] - turned[0][i] ) < 0.01f && qAbs( made.maxs[i] - turned[1][i] ) < 0.01f;
	}
	Check( "create something in a turned prefab", same && editor->Text( 1 ).contains( "WedgeShape" ) && !text().contains( "WedgeShape" ) && CheckMesh( block(), volume, size ) == 0 && volume > 0.0 );
	key( Qt::Key_D, Qt::ControlModifier );
	Check( "and duplicate it", editor->Text( 1 ).count( "WedgeShape" ) == 2 );
	levelWindow->undoAction->trigger();
	editor->Escape();
	editor->Escape();

	// a shape from the project
	const QString		scriptFile = content + "/script/EditorShape.as";
	const QByteArray	script = "[shape \"for the test\"]\nclass BlockShape : idMeshShape {\n\t[field \"part of the height\" min 0 max 1]\n\tfloat part = 0.5f;\n\n"
			"\tvoid Build( idMeshBuilder@ mesh, const idVec3 &in size ) {\n\t\tarray<idVec3> floor = { idVec3( 0, 0, 0 ), idVec3( size.x, 0, 0 ), idVec3( size.x, size.y, 0 ), idVec3( 0, size.y, 0 ) };\n"
			"\t\tmesh.Extrude( floor, idVec3( 0, 0, size.z * part ) );\n\t}\n}\n";
	const auto tall = [&block, &volume, &size]() { return CheckMesh( block(), volume, size ) == 0 ? size[2] : -1.0; };
	WriteFile( scriptFile, script );
	window.Refresh();
	Check( "a script adds a shape", idShapeBox::IsKnown( "BlockShape" ) );
	editor->SetCreating( true );
	editor->create->SetShape( "BlockShape" );
	editor->level->SetCreateBox( box[0], box[1] );
	editor->create->Apply();
	editor->FinishCreate();
	Check( "create it", tall() == 80.0 && edit( "part" ) );
	if ( edit( "part" ) ) {
		edit( "part" )->Enter( "0.25" );
	}
	Check( "change its setting", tall() == 40.0 );
	WriteFile( scriptFile, QByteArray( script ).replace( "size.z * part", "size.z * part * 2" ) );
	window.Refresh();
	Check( "another version of the script leaves the mesh alone", tall() == 40.0 );
	editor->RebuildShapes();
	Check( "until it's built again", tall() == 80.0 );
	editor->RebuildShapes();
	Check( "which does nothing the second time", editor->hint->text().contains( "already" ) );
	WriteFile( scriptFile, QByteArray( script ).replace( "mesh.Extrude(", "while ( size.x > 0 ) {}\n\t\tmesh.Extrude(" ) );
	window.Refresh();
	QElapsedTimer timer;
	timer.start();
	if ( edit( "part" ) ) {
		edit( "part" )->Enter( "1" );
	}
	Check( "a script that never ends is stopped", tall() == 80.0 && timer.elapsed() < 10000 && !editor->hint->text().isEmpty() && edit( "part" ) && edit( "part" )->Value() == "0.25" );
	QFile::remove( scriptFile );
	window.Refresh();
	Check( "without the script the mesh stays", !idShapeBox::IsKnown( "BlockShape" ) && tall() == 80.0 && editor->properties->message->isVisible() && !editor->properties->form->isEnabled() );
	Check( "save what was created", window.decls->Save( editor ) && ReadFile( levelFile ) == text() );
	window.decls->Close( editor );
	QFile::remove( levelFile );
	QFile::remove( content + "/prefabs/editorcrate.prefab" );
	window.Refresh();
}

/*
================
TestLevelPrefabs

The tree of the level, and what can be done with whole prefabs
================
*/
static void TestLevelPrefabs( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editorprefabs.level";
	const QString		madeFile = content + "/maps/editorprefabs/corner.prefab";
	const QByteArray	levelText = "level {\n\tversion\t1\n\tsettings {\n\t}\n" + TestLevelBox( "\t\tid\tb000000000000010\n\t\torigin\t-512 -512 -16\n\t\tmaterial\t1 textures/dev/gray\n", 1024, 1024, 16 )
			+ "\tentity button {\n\t\tid\tb000000000000011\n\t\tclassname\ttarget_show\n\t\torigin\t-300 300 32\n\t\ttarget0\tpost/stand\n\t\ttarget1\tpost/lamp/bulb\n\t}\n"
			"\tprefab post {\n\t\tid\tb000000000000012\n\t\tsource\tprefabs/editorpost\n\t\torigin\t200 100 0\n\t\tangle\t90\n\t}\n"
			"\tprefab post_1 {\n\t\tid\tb000000000000013\n\t\tsource\tprefabs/editorpost\n\t\torigin\t-200 0 0\n\t\tenabled\t0\n"
			"\t\toverride lamp/bulb {\n\t\t\thealth\t5\n\t\t}\n\t\toverride gone {\n\t\t\thealth\t1\n\t\t}\n\t}\n}\n";
	const QByteArray	postText = "prefab editorpost {\n\tversion\t1\n\tentity stand {\n\t\tid\tb000000000000021\n\t\tclassname\tfunc_static\n\t\torigin\t0 0 0\n\t\thealth\t3\n"
			+ TestLevelBox( "\t\tid\tb000000000000022\n\t\torigin\t0 0 0\n\t\tmaterial\t1 textures/dev/gray\n", 64, 32, 96 ).replace( "\n\t", "\n\t\t" ).prepend( '\t' )
			+ "\t}\n\tprefab lamp {\n\t\tid\tb000000000000023\n\t\tsource\tprefabs/editorbulb\n\t\torigin\t100 0 0\n\t}\n}\n";
	const QByteArray	bulbText = "prefab editorbulb {\n\tversion\t1\n\tentity bulb {\n\t\tid\tb000000000000031\n\t\tclassname\tfunc_static\n\t\torigin\t8 0 16\n\t\thealth\t2\n\t}\n}\n";

	WriteFile( levelFile, levelText );
	WriteFile( content + "/prefabs/editorpost.prefab", postText );
	WriteFile( content + "/prefabs/editorbulb.prefab", bulbText );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorprefabs.level" );
	Check( "open a level with prefabs", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	Wait( 300 );

	idLevelTree *tree = editor->tree;
	const auto file = [editor]( const char *name ) {
		for ( int i = 0; i < editor->level->NumFiles(); i++ ) {
			if ( QByteArray( editor->level->GetFileName( i ) ) == name ) {
				return editor->Text( i );
			}
		}
		return QByteArray();
	};
	const auto text = [editor]() { return editor->Text( 0 ); };
	const auto post = [file]() { return file( "prefabs/editorpost.prefab" ); };
	const auto bulb = [file]() { return file( "prefabs/editorbulb.prefab" ); };
	const auto flags = [tree]( const char *names ) {
		const QModelIndex index = tree->Find( names );
		return index.isValid() ? tree->model->Item( index ).flags : -1;
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info;
	};
	const auto edit = [editor]( const char *name ) { return editor->properties->form ? editor->properties->form->form->FindEdit( name ) : NULL; };
	const auto undo = [levelWindow]() { levelWindow->undoAction->trigger(); };
	const auto key = [editor]( int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		QKeyEvent event( QEvent::KeyPress, code, modifiers );
		QCoreApplication::sendEvent( editor->views[ LEVELVIEW_TOP ]->Widget(), &event );
	};

	// the tree
	Check( "the tree has everything", tree->Find( "Mesh" ).isValid() && tree->Find( "button" ).isValid() && tree->Find( "post/stand/Mesh" ).isValid() && tree->Find( "post_1/lamp/bulb" ).isValid() );
	Check( "a prefab that is switched off", ( flags( "post_1" ) & LEVELTREE_SWITCHABLE ) && ( flags( "post_1" ) & LEVELTREE_DISABLED ) && !( flags( "post" ) & LEVELTREE_SWITCHABLE ) );
	Check( "changed copies are marked", ( flags( "post_1/lamp/bulb" ) & LEVELTREE_CHANGED ) && !( flags( "post/lamp/bulb" ) & LEVELTREE_CHANGED ) && ( flags( "post_1" ) & LEVELTREE_CHANGED ) );
	Check( "and changes without a target", ( flags( "post_1" ) & LEVELTREE_MISSING ) && !( flags( "post" ) & LEVELTREE_MISSING ) );
	tree->Click( "post" );
	Check( "select a prefab in the tree", selected().num == 1 && ( flags( "post" ) & LEVELTREE_SELECTED ) && editor->properties->nameEdit->text() == "post" );
	tree->search->setText( "bulb" );
	Check( "search the tree", tree->view->model()->rowCount() == 2 );
	tree->search->clear();
	Check( "and show all of it again", tree->view->model()->rowCount() == 4 );
	Check( "nothing was changed by that", text() == levelText );

	Check( "the views have the keyboard first", !tree->search->hasFocus() );

	// one copy of a prefab
	tree->Click( "post_1" );
	Check( "a prefab lists its changes", editor->properties->message->text().contains( "lamp/bulb" ) && editor->properties->message->text().contains( "gone" ) && editor->properties->resetButton->isVisible() );
	// from outside
	tree->Click( "post/stand" );
	Check( "something in a prefab can't be changed from outside", ( flags( "post/stand" ) & LEVELTREE_SELECTED ) && !editor->properties->form && editor->properties->enterButton->isVisible() );
	key( Qt::Key_Right );
	key( Qt::Key_Delete );
	Check( "or moved or deleted", text() == levelText && post() == postText && editor->hint->text().contains( "entered" ) );
	key( Qt::Key_O );
	Check( "there is no override mode outside", !editor->level->IsOverriding() && !editor->overrideButton->isVisible() && editor->panes[ LEVELVIEW_3D ]->OutlineText().isEmpty() );

	// one copy
	const auto outline = [editor]() { return editor->panes[ LEVELVIEW_TOP ]->OutlineText(); };
	const int viewHeight = editor->views[ LEVELVIEW_TOP ]->ViewSize().height();
	editor->properties->enterButton->click();
	Check( "enter the prefab", ( flags( "post" ) & LEVELTREE_ACTIVE ) && ( flags( "post/stand" ) & LEVELTREE_SELECTED ) && selected().num == 1 );
	Check( "it starts in override mode", editor->level->IsOverriding() && editor->overrideButton->isChecked() && outline() == "Overriding this copy of editorpost (post)" && selected().num == 1 );
	key( Qt::Key_O );
	Check( "edit mode", !editor->level->IsOverriding() && editor->editButton->isChecked() && outline() == "Editing editorpost, 2 copies" && editor->panes[ LEVELVIEW_3D ]->OutlineText() == outline() );
	Check( "the views keep their size", editor->views[ LEVELVIEW_TOP ]->ViewSize().height() == viewHeight );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_edit.png" ) );
	key( Qt::Key_O );
	Check( "and back to override mode", editor->level->IsOverriding() && editor->overrideButton->isChecked() && outline() == "Overriding this copy of editorpost (post)" && selected().num == 1 );
	Check( "it has the values of the prefab", edit( "health" ) && edit( "health" )->Value() == "3" && !editor->properties->form->form->IsSet( "health" ) && !editor->properties->resetButton->isVisible() );
	if ( edit( "health" ) ) {
		edit( "health" )->Enter( "7" );
	}
	Check( "change one copy", text().contains( "\t\toverride stand {\n\t\t\thealth\t7\n\t\t}\n\t}\n" ) && post() == postText && ( flags( "post/stand" ) & LEVELTREE_CHANGED ) && !( flags( "post_1/stand" ) & LEVELTREE_CHANGED ) );
	Check( "it stays selected", edit( "health" ) && edit( "health" )->Value() == "7" && editor->properties->resetButton->isVisible() );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_override.png" ) );
	if ( edit( "health" ) ) {
		edit( "health" )->Enter( "8" );
	}
	Check( "change it again", text().count( "override stand" ) == 1 && text().contains( "health\t8" ) );
	editor->properties->resetButton->click();
	Check( "reset it", text() == levelText && edit( "health" ) && edit( "health" )->Value() == "3" );
	undo();
	Check( "undo the reset", text().contains( "health\t8" ) );
	undo();
	undo();
	Check( "undo the changes", text() == levelText && editor->level->IsOverriding() );

	// this prefab is turned by 90 degrees, so its X axis is the Y axis of the level
	const levelSelection_t still = selected();
	const float distance[3] = { 0.0f, 16.0f, 0.0f };
	editor->Move( distance );
	const levelSelection_t moved = selected();
	Check( "move one copy", text().contains( "\t\toverride stand {\n\t\t\torigin\t16 0 0\n\t\t}\n" ) && post() == postText );
	Check( "it moves in the right direction", qAbs( moved.mins[1] - still.mins[1] - 16.0f ) < 0.01f && qAbs( moved.mins[0] - still.mins[0] ) < 0.01f );
	editor->Move( distance );
	Check( "move it again", text().count( "override stand" ) == 1 && text().contains( "origin\t32 0 0" ) );
	const auto itemMins = [editor, tree]( const char *names ) {
		// from outside, which leaves the prefab
		levelSelection_t info;
		editor->SelectPaths( { tree->model->Item( tree->Find( names ) ).path } );
		editor->level->GetSelection( info );
		return info.mins[0];
	};
	const float other = itemMins( "post_1/stand" );
	Check( "leaving the prefab ends the mode", !editor->level->IsOverriding() && outline().isEmpty() );
	undo();
	undo();
	Check( "the other copy stays where it is", text() == levelText && itemMins( "post_1/stand" ) == other );

	// what one copy can't have
	editor->OpenPath( tree->model->Item( tree->Find( "post/stand" ) ).path );
	key( Qt::Key_Delete );
	Check( "the views say what to do instead", outline().contains( "press O" ) && editor->hint->text().contains( "Press O" ) );
	editor->SelectionChanged();
	Check( "until something else happens", outline() == "Overriding this copy of editorpost (post)" );
	key( Qt::Key_D, Qt::ControlModifier );
	Check( "nothing can be deleted or duplicated in one copy", text() == levelText && post() == postText && editor->hint->text().contains( "all copies" ) );
	Check( "or renamed", !editor->Rename( "pole" ) && post() == postText );
	key( Qt::Key_B );
	Check( "or created", !editor->HasCreateTool() );
	key( Qt::Key_1 );
	Check( "only objects can be selected", editor->level->GetSelectMode() == SELECT_OBJECTS );
	tree->Click( "post/lamp" );
	key( Qt::Key_Right );
	Check( "a prefab in it can't be moved in one copy", text() == levelText && post() == postText && !editor->properties->form );

	// in a prefab in the prefab, the level still has the change
	editor->OpenPath( tree->model->Item( tree->Find( "post/lamp/bulb" ) ).path );
	Check( "a prefab in it", editor->level->IsOverriding() && outline() == "Overriding this copy of editorbulb (lamp)" );
	if ( edit( "health" ) ) {
		edit( "health" )->Enter( "6" );
	}
	Check( "change something further inside", text().contains( "\t\toverride lamp/bulb {\n\t\t\thealth\t6\n" ) && post() == postText && bulb() == bulbText );
	key( Qt::Key_O );
	Check( "edit mode mentions what the copy overrides", !editor->level->IsOverriding() && editor->properties->message->text().contains( "overrides" ) && edit( "health" ) && edit( "health" )->Value() == "2" );
	undo();
	Check( "undo it", text() == levelText );
	tree->Click( "button" );
	tree->Click( "post_1" );
	editor->properties->resetButton->click();
	Check( "reset a whole prefab", !text().contains( "override" ) && !( flags( "post_1" ) & ( LEVELTREE_CHANGED | LEVELTREE_MISSING ) ) );
	undo();
	Check( "undo that", text() == levelText );

	// all copies
	editor->OpenPath( tree->model->Item( tree->Find( "post/stand" ) ).path );
	key( Qt::Key_O );
	Check( "open the prefab around something", ( flags( "post" ) & LEVELTREE_ACTIVE ) && selected().num == 1 && editor->properties->nameEdit->text() == "stand" );
	if ( edit( "health" ) ) {
		edit( "health" )->Enter( "9" );
	}
	Check( "change all copies", post().contains( "health\t9" ) && text() == levelText );
	undo();
	Check( "a new name", editor->Rename( "pole" ) && post().contains( "entity pole {" ) && text().contains( "target0\tpost/pole" ) );
	undo();
	Check( "undo changes both files", post() == postText && text() == levelText );
	editor->OpenPath( tree->model->Item( tree->Find( "post_1/lamp/bulb" ) ).path );
	Check( "another prefab starts in override mode again", editor->level->IsOverriding() );
	key( Qt::Key_O );
	Check( "rename what a copy changes", editor->Rename( "light" ) && text().contains( "override lamp/light {" ) && text().contains( "target1\tpost/lamp/light" ) && bulb().contains( "entity light {" ) );
	undo();
	Check( "undo changes three files", text() == levelText && bulb() == bulbText );
	tree->Click( "button" );
	Check( "back to the level", ( flags( "post_1" ) & LEVELTREE_OPEN ) == 0 && selected().num == 1 && editor->properties->nameEdit->text() == "button" );

	// hidden and locked
	tree->Click( "post", idLevelTreeModel::COLUMN_VISIBLE );
	Check( "hide a prefab", ( flags( "post" ) & LEVELTREE_HIDDEN ) && tree->model->Item( tree->Find( "post/lamp/bulb" ) ).faint );
	Check( "it can't be selected", !editor->SelectPaths( { tree->model->Item( tree->Find( "post" ) ).path } ) && !editor->hint->text().isEmpty() );
	key( Qt::Key_H, Qt::ShiftModifier );
	Check( "show it again", !( flags( "post" ) & LEVELTREE_HIDDEN ) );
	tree->Click( "button" );
	key( Qt::Key_H );
	Check( "H hides the selection", ( flags( "button" ) & LEVELTREE_HIDDEN ) && selected().num == 0 );
	editor->ShowAll();
	tree->Click( "post", idLevelTreeModel::COLUMN_LOCKED );
	Check( "lock a prefab", ( flags( "post" ) & LEVELTREE_LOCKED ) && !editor->SelectPaths( { tree->model->Item( tree->Find( "post/stand" ) ).path } ) );
	tree->Click( "post", idLevelTreeModel::COLUMN_LOCKED );
	Check( "unlock it", !( flags( "post" ) & LEVELTREE_LOCKED ) && text() == levelText );

	// with the mouse
	const auto treeMouse = [tree]( const char *names, int column, QEvent::Type type ) {
		const QSortFilterProxyModel *filter = static_cast<QSortFilterProxyModel *>( tree->view->model() );
		const QModelIndex index = filter->mapFromSource( tree->Find( names ).siblingAtColumn( column ) );
		tree->view->scrollTo( index );
		const QPointF position = tree->view->visualRect( index ).center();
		const QPointF global = tree->view->viewport()->mapToGlobal( position );
		QMouseEvent event( type, position, position, global, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier );
		QCoreApplication::sendEvent( tree->view->viewport(), &event );
	};
	tree->Click( "button" );
	treeMouse( "post_1", idLevelTreeModel::COLUMN_LOCKED, QEvent::MouseButtonPress );
	treeMouse( "post_1", idLevelTreeModel::COLUMN_LOCKED, QEvent::MouseButtonRelease );
	Check( "click on a lock", ( flags( "post_1" ) & LEVELTREE_LOCKED ) && ( flags( "button" ) & LEVELTREE_SELECTED ) );
	editor->SetTreeState( tree->model->Item( tree->Find( "post_1" ) ).path, LEVELTREE_LOCKED, false );
	treeMouse( "post_1", idLevelTreeModel::COLUMN_NAME, QEvent::MouseButtonPress );
	treeMouse( "post_1", idLevelTreeModel::COLUMN_NAME, QEvent::MouseButtonRelease );
	Check( "click on a name", ( flags( "post_1" ) & LEVELTREE_SELECTED ) && !( flags( "button" ) & LEVELTREE_SELECTED ) );
	const auto menuText = [tree]( const char *names ) {
		QMenu menu;
		QStringList enabled;
		tree->FillMenu( menu, tree->Find( names ) );
		for ( const QAction *action : menu.actions() ) {
			if ( action->isEnabled() && !action->isSeparator() ) {
				enabled.append( action->text() );
			}
		}
		return enabled;
	};
	Check( "the menu enters a prefab", menuText( "post_1" ).contains( "Enter Prefab" ) && menuText( "post_1/stand" ).contains( "Edit All Copies" ) && !menuText( "button" ).contains( "Enter Prefab" ) );
	Check( "the menu of a prefab", menuText( "post_1" ).contains( "Replace with Its Contents" ) && menuText( "post_1" ).contains( "Reset All Changes in This Copy" ) && menuText( "post_1" ).contains( "Rename" ) );
	tree->Click( "post_1/stand" );
	Check( "the menu of something in it", !menuText( "post_1/stand" ).contains( "Rename" ) && menuText( "post_1/stand" ).contains( "Hide" ) );
	tree->Click( "button" );
	tree->model->setData( tree->Find( "button" ), "switch", Qt::EditRole );
	Wait( 50 );
	Check( "rename in the tree", text().contains( "entity switch {" ) && ( flags( "switch" ) & LEVELTREE_SELECTED ) );
	undo();
	Check( "undo the new name", text() == levelText );
	treeMouse( "post_1", idLevelTreeModel::COLUMN_NAME, QEvent::MouseButtonDblClick );
	Check( "double-click opens a prefab", ( flags( "post_1" ) & LEVELTREE_ACTIVE ) != 0 );
	editor->Escape();
	editor->Escape();
	Check( "Escape goes back", ( flags( "post_1" ) & LEVELTREE_OPEN ) == 0 );

	// a prefab becomes a part of the level
	tree->Click( "post_1" );
	const levelSelection_t before = selected();
	editor->Collapse();
	Check( "replace a prefab with its contents", !text().contains( "prefab post_1" ) && text().contains( "\tentity stand {" ) && text().contains( "\tprefab lamp {" ) && post() == postText );
	Check( "what it changed goes with it", text().contains( "\t\toverride bulb {\n\t\t\thealth\t5\n" ) && !text().contains( "gone" ) );
	const levelSelection_t after = selected();
	Check( "in the same place", after.num == 2 && qAbs( after.mins[0] - before.mins[0] ) < 0.01f && qAbs( after.mins[1] - before.mins[1] ) < 0.01f && qAbs( after.maxs[2] - before.maxs[2] ) < 0.01f );
	undo();
	Check( "undo it", text() == levelText );
	tree->Click( "post" );
	const levelSelection_t turned = selected();
	editor->Collapse();
	const levelSelection_t parts = selected();
	bool same = ( parts.num == 2 );
	for ( int i = 0; i < 3; i++ ) {
		same &= qAbs( parts.mins[i] - turned.mins[i] ) < 0.01f && qAbs( parts.maxs[i] - turned.maxs[i] ) < 0.01f;
	}
	Check( "replace one that is turned", same && !text().contains( "prefab post {" ) );
	Check( "names point to the parts", text().contains( "target0\tstand" ) && text().contains( "target1\tlamp/bulb" ) );

	// and back
	Check( "make a prefab", editor->MakePrefab( "maps/editorprefabs/corner.prefab" ) && text().contains( "\tprefab corner {" ) && text().contains( "source\tmaps/editorprefabs/corner\n" ) && !text().contains( "entity stand" ) );
	Check( "names point into it", text().contains( "target0\tcorner/stand" ) && text().contains( "target1\tcorner/lamp/bulb" ) );
	const levelSelection_t made = selected();
	same = ( made.num == 1 );
	for ( int i = 0; i < 3; i++ ) {
		same &= qAbs( made.mins[i] - turned.mins[i] ) < 0.01f && qAbs( made.maxs[i] - turned.maxs[i] ) < 0.01f;
	}
	Check( "it's in the same place", same && tree->Find( "corner/lamp/bulb" ).isValid() && !QFile::exists( madeFile ) );
	Check( "a prefab isn't overwritten", !editor->MakePrefab( "prefabs/editorbulb.prefab" ) && editor->hint->text().contains( "exists" ) );
	undo();
	Check( "undo removes the old hint", editor->hint->text().isEmpty() );
	Check( "undo empties its file", !file( "maps/editorprefabs/corner.prefab" ).contains( "entity" ) && text().contains( "\tentity stand {" ) );
	levelWindow->redoAction->trigger();
	Check( "redo fills it again", file( "maps/editorprefabs/corner.prefab" ).contains( "entity stand {" ) );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_tree.png" ) );
	Check( "save the new prefab", window.decls->Save( editor ) && ReadFile( madeFile ) == file( "maps/editorprefabs/corner.prefab" ) && ReadFile( levelFile ) == text() );
	Check( "other files aren't touched", ReadFile( content + "/prefabs/editorpost.prefab" ) == postText );
	window.decls->Close( editor );
	QFile::remove( levelFile );
	QFile::remove( madeFile );
	QDir( content + "/maps" ).rmdir( "editorprefabs" );
	QFile::remove( content + "/prefabs/editorpost.prefab" );
	QFile::remove( content + "/prefabs/editorbulb.prefab" );
	window.Refresh();
}

/*
================
TestLevelSpecial
================
*/
static void TestLevelSpecial( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const auto volume = []( const char *id, const char *material, int x, int y ) {
		return QString( "volume {\n\t\tid\t%1\n\t\tmaterial\t%2\n\t\tside\t1 0 0 %3\n\t\tside\t-1 0 0 %4\n\t\tside\t0 1 0 %5\n\t\tside\t0 -1 0 %6\n"
				"\t\tside\t0 0 1 -128\n\t\tside\t0 0 -1 0\n\t}\n" ).arg( id ).arg( material ).arg( -x - 64 ).arg( x - 64 ).arg( -y - 64 ).arg( y - 64 ).toUtf8();
	};
	WriteFile( content + "/maps/editorspecial.level", "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelBox( "\t\tid\ta000000000000020\n\t\torigin\t-512 -512 -16\n\t\tmaterial\t1 textures/dev/gray\n", 1024, 1024, 16 )
			+ TestLevelBox( "\t\tid\ta000000000000021\n\t\torigin\t-64 128 0\n\t\tmaterial\t1 textures/common/nodraw\n", 128, 128, 128 )
			+ "\t" + volume( "a000000000000022", "textures/common/clip", 0, 0 )
			+ "\tentity zone {\n\t\tid\ta000000000000023\n\t\tclassname\ttrigger_multiple\n\t" + volume( "a000000000000024", "textures/common/trigger", 192, 0 ) + "\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorspecial.level" );
	Check( "open a level with special materials", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
		editor->SetShowSpecial( i, false );
	}
	Wait( 500 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = -260.0f;
	camera.origin[1] = -260.0f;
	camera.origin[2] = 260.0f;
	camera.pitch = 30.0f;
	camera.yaw = 45.0f;

	const auto pixel = [editor]( float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->window->DrawNow();
		const QSize size = editor->window->PixelSize();
		QImage image( size, QImage::Format_RGBX8888 );
		viewportEngine->ReadPicture( size.width(), size.height(), image.bits() );
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		const double ratio = size.width() / (double)editor->window->width();
		// it starts at the bottom
		return image.pixelColor( qBound( 0, int( viewX * ratio ), size.width() - 1 ), qBound( 0, size.height() - 1 - int( viewY * ratio ), size.height() - 1 ) );
	};
	const auto differs = []( const QColor &a, const QColor &b ) { return qAbs( a.red() - b.red() ) + qAbs( a.green() - b.green() ) + qAbs( a.blue() - b.blue() ) > 40; };
	const auto topPixel = [editor]( float x, float y ) {
		const float position[3] = { x, y, 0.0f };
		float viewX = 0.0f, viewY = 0.0f;
		const QImage image = editor->views[ LEVELVIEW_TOP ]->Widget()->grab().toImage();
		editor->level->GetViewPosition( editor->views[ LEVELVIEW_TOP ]->View(), position, viewX, viewY );
		return image.pixelColor( qBound( 0, int( viewX * image.devicePixelRatio() ), image.width() - 1 ), qBound( 0, int( viewY * image.devicePixelRatio() ), image.height() - 1 ) );
	};
	const auto click = [editor]( float x, float y, float z ) {
		const float position[3] = { x, y, z };
		levelSelection_t info;
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->SelectNone();
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		editor->level->Select( editor->window->View(), viewX, viewY, CHANGE_SELECT, false );
		editor->level->GetSelection( info );
		return info;
	};
	const auto key = [editor]( int view ) {
		QKeyEvent event( QEvent::KeyPress, Qt::Key_T, Qt::NoModifier );
		QCoreApplication::sendEvent( view == LEVELVIEW_3D ? static_cast<QObject *>( editor->window ) : static_cast<QObject *>( editor->views[ view ]->Widget() ), &event );
	};
	editor->SetMode( SELECT_MESHES );
	// on the left sides of the boxes, beside the words
	const QColor clip = pixel( -64, 24, 100 ), trigger = pixel( 192 - 24, -64, 100 ), nodraw = pixel( -64, 216, 100 ), top = topPixel( 21, 43 );
	const bool isFloor = click( -64, 24, 100 ).mins[2] == -16.0f;

	key( LEVELVIEW_3D );
	Check( "T shows special materials", editor->window->view.showSpecial && editor->specialActions[ LEVELVIEW_3D ]->isChecked() );
	Check( "only in this view", !editor->views[ LEVELVIEW_TOP ]->view.showSpecial && !differs( topPixel( 21, 43 ), top ) );
	Check( "a clip is drawn", differs( pixel( -64, 24, 100 ), clip ) );
	Check( "a trigger too", differs( pixel( 192 - 24, -64, 100 ), trigger ) );
	Check( "and a mesh that isn't drawn", differs( pixel( -64, 216, 100 ), nodraw ) );
	const levelSelection_t info = click( -64, 24, 100 );
	Check( "it can be clicked", isFloor && info.num == 1 && info.mins[0] == -64.0f && info.maxs[2] == 128.0f );
	editor->specialActions[ LEVELVIEW_TOP ]->trigger();
	Check( "the menu switches it for another view", editor->views[ LEVELVIEW_TOP ]->view.showSpecial && differs( topPixel( 21, 43 ), top ) );
	Check( "it is saved", QSettings().value( "levelEditor/specialMaterials" ).toString() == "3D,Top" );

	// it follows the clip
	const QColor shown = pixel( -64, 24, 100 );
	const float distance[3] = { 0.0f, -192.0f, 0.0f };
	click( -64, 24, 100 );
	editor->Move( distance );
	Check( "it moves", differs( pixel( -64, 24, 100 ), shown ) );
	levelWindow->undoAction->trigger();
	Check( "and back", !differs( pixel( -64, 24, 100 ), shown ) );
	editor->SetMode( SELECT_OBJECTS );
	Wait( 100 );
	editor->window->DrawNow();
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_special.png" ) );
	key( LEVELVIEW_3D );
	Check( "T hides them again", !differs( pixel( -64, 24, 100 ), clip ) && !differs( pixel( -64, 216, 100 ), nodraw ) );
	editor->SetShowSpecial( LEVELVIEW_TOP, false );

	// view modes, with the floor in front of the boxes
	const float floor[3] = { -140.0f, -140.0f, 0.0f };
	const auto altKey = [editor]( int number ) {
		QKeyEvent event( QEvent::KeyPress, number, Qt::AltModifier );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	const auto floorPixel = [&]() { return pixel( floor[0], floor[1], floor[2] ); };
	const auto setMode = [editor]( const char *name ) {
		levelViewMode_t mode;
		for ( int i = 0; levelEngine->GetViewMode( i, mode ); i++ ) {
			if ( !strcmp( mode.name, name ) ) {
				editor->viewModeActions[i]->trigger();
				return true;
			}
		}
		return false;
	};
	altKey( Qt::Key_4 );
	const QColor lit = floorPixel();
	Check( "a view starts with the lit mode", editor->window->view.mode == 0 && editor->viewModeActions[0]->isChecked() && editor->panes[ LEVELVIEW_3D ]->Name() == "3D" );
	altKey( Qt::Key_2 );
	Check( "Alt+2 shows wireframes", !editor->viewModeActions[0]->isChecked() && editor->panes[ LEVELVIEW_3D ]->Name() == "3D: Wireframe" );
	Check( "it is saved too", QSettings().value( "levelEditor/viewMode" ).toString() == "wireframe" );
	Check( "nothing is filled", differs( floorPixel(), lit ) && editor->level->GetSelectMode() == SELECT_OBJECTS );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_wireframe.png" ) );
	Check( "the menu shows normals", setMode( "worldNormal" ) );
	const QColor normal = floorPixel();
	Check( "the floor's normal is up", qAbs( normal.red() - 128 ) < 12 && qAbs( normal.green() - 128 ) < 12 && normal.blue() > 240 );
	setMode( "metallic" );
	Check( "the floor isn't metal", floorPixel().value() < 12 );
	setMode( "occlusion" );
	Check( "and has no occlusion", floorPixel().value() > 240 );
	setMode( "lightComplexity" );
	// one of its lines can be there
	editor->gridButton->setChecked( false );
	// in a small view the legend covers the other place
	Check( "no lights reach it", pixel( 100, -200, 0 ).value() < 12 );
	editor->gridButton->setChecked( true );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_light_complexity.png" ) );
	QMenu *menu = editor->panes[ LEVELVIEW_3D ]->findChild<QToolButton *>( "viewMenu" )->menu();
	menu->popup( editor->panes[ LEVELVIEW_3D ]->mapToGlobal( QPoint( 0, 24 ) ) );
	Wait( 200 );
	menu->grab().save( pictures.filePath( "level_view_menu.png" ) );
	menu->hide();
	altKey( Qt::Key_4 );
	Check( "Alt+4 is the normal picture again", !differs( floorPixel(), lit ) && editor->panes[ LEVELVIEW_3D ]->Name() == "3D" );
}

/*
================
TestLevelLights
================
*/
static void TestLevelLights( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString levelFile = content + "/maps/editorlights.level";

	WriteFile( content + "/prefabs/editorlamp.prefab", "prefab {\n\tversion\t1\n\tentity bulb {\n\t\tid\ta000000000000041\n\t\tclassname\tlight_point\n\t\torigin\t0 0 64\n\t\tradius\t96\n\t}\n}\n" );
	WriteFile( levelFile, "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelBox( "\t\tid\ta000000000000030\n\t\torigin\t-512 -512 -16\n\t\tmaterial\t1 textures/dev/gray\n", 1024, 1024, 16 )
			+ "\tentity point {\n\t\tid\ta000000000000031\n\t\tclassname\tlight_point\n\t\torigin\t-256 0 64\n\t\tradius\t128 // small\n\t}\n"
			"\tentity spot {\n\t\tid\ta000000000000032\n\t\tclassname\tlight_spot\n\t\torigin\t0 0 128\n\t\tradius\t256\n\t}\n"
			"\tentity panel {\n\t\tid\ta000000000000033\n\t\tclassname\tlight_rect\n\t\torigin\t0 256 128\n\t\twidth\t192\n\t\theight\t64\n\t\tradius\t128\n\t\trotation\t0 0 -1 0 1 0 1 0 0\n\t}\n"
			"\tentity tube {\n\t\tid\ta000000000000034\n\t\tclassname\tlight_capsule\n\t\torigin\t0 -256 64\n\t\tlength\t96\n\t\tradius\t128\n\t}\n"
			"\tprefab lamp {\n\t\tid\ta000000000000035\n\t\torigin\t256 -256 0\n\t\tangle\t90\n\t\tsource\tprefabs/editorlamp\n\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorlights.level" );
	Check( "open a level with lights", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	editor->SetMode( SELECT_OBJECTS );
	Wait( 300 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = -400.0f;
	camera.origin[1] = -500.0f;
	camera.origin[2] = 500.0f;
	camera.pitch = 38.0f;
	camera.yaw = 52.0f;

	const auto text = [editor]() {
		int length;
		const char *data = editor->level->GetFileText( 0, length );
		return QString::fromUtf8( data, length );
	};
	const auto select = [editor]( const char *names ) {
		editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( names ) ).path } );
	};
	// presses the button at one place in the world and releases it at another. Returns the text that the drag shows
	const auto drag = [editor]( int type, float x1, float y1, float z1, float x2, float y2, float z2, float grid ) {
		const levelView_t	view = type == LEVELVIEW_3D ? editor->window->View() : editor->views[ type ]->View();
		const float			from[3] = { x1, y1, z1 };
		const float			to[3] = { x2, y2, z2 };
		float				x = 0.0f, y = 0.0f;
		QString				result;

		editor->level->GetViewPosition( view, from, x, y );
		const int axes = editor->level->FindMove( view, x, y );
		if ( !( axes & MOVE_LIGHT ) ) {
			return QString( "no handle" );
		}
		editor->level->BeginMove( view, x, y, axes );
		editor->level->GetViewPosition( view, to, x, y );
		editor->level->DragMove( view, x, y, grid );
		result = editor->level->GetMoveText();
		editor->EndMove();
		return result;
	};
	QString result;

	select( "point" );
	const QString before = text();
	result = drag( LEVELVIEW_TOP, -256 + 128, 0, 64, -256 + 199, 0, 64, 16 );
	Check( "drag the radius of a light", result == "radius 192" && text() == QString( before ).replace( "128 // small", "192 // small" ) );
	levelWindow->undoAction->trigger();
	Check( "undo it", text() == before );
	result = drag( LEVELVIEW_3D, -256, 0, 64 + 128, -256, 0, 64 + 160, 16 );
	Check( "and in the 3D view", result == "radius 160" && text().contains( "radius\t160 // small" ) );
	levelWindow->undoAction->trigger();

	select( "spot" );
	const float side = 256.0f * qSin( qDegreesToRadians( 45.0f ) );
	result = drag( LEVELVIEW_TOP, side, side, 128, 256.0f * qCos( qDegreesToRadians( 60.0f ) ), 256.0f * qSin( qDegreesToRadians( 60.0f ) ), 128, 16 );
	Check( "drag the cone of a spot light", result == "outer angle 60 degrees" && text().contains( "outer_angle\t60" ) );
	levelWindow->undoAction->trigger();
	// where the arrow ends depends on the zoom
	const float arrow = 120.0f / editor->views[ LEVELVIEW_TOP ]->View().scale;
	result = drag( LEVELVIEW_TOP, arrow, 0, 128, 0, 200, 128, 16 );
	Check( "turn it", result == "pitch 0, yaw 90" && text().contains( "rotation\t0 1 0 -1 0 0 0 0 1\n" ) );
	select( "spot" );
	const levelView_t view = editor->window->View();
	float x = 0.0f, y = 0.0f;
	int handle = 0;
	// the arrow points along Y
	for ( int i = 1; i < 800 && handle != MOVE_LIGHT; i++ ) {
		const float point[3] = { 0.0f, (float)i, 128.0f };
		editor->level->GetViewPosition( view, point, x, y );
		handle = editor->level->FindMove( view, x, y );		// the first one of a light, without any other bits
	}
	const float floorPoint[3] = { 0.0f, 0.0f, 0.0f };
	editor->level->BeginMove( view, x, y, handle );
	editor->level->GetViewPosition( view, floorPoint, x, y );
	editor->level->DragMove( view, x, y, 16 );
	result = editor->level->GetMoveText();
	editor->window->DrawNow();
	editor->EndMove();
	Check( "aim it at the floor in the 3D view", result.startsWith( "pitch 90" ) && text().contains( QRegularExpression( "rotation\\t0 0 -1 [-0-9. ]+ 0\\n" ) ) );
	editor->window->DrawNow();
	Wait( 200 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_lights.png" ) );

	select( "panel" );
	result = drag( LEVELVIEW_TOP, 0, 256 + 96, 128, 0, 256 + 128, 128, 16 );
	Check( "drag the side of a rect", result == "width 256" && text().contains( "width\t256" ) );
	select( "tube" );
	result = drag( LEVELVIEW_TOP, 48, -256, 64, 80, -256, 64, 16 );
	Check( "and the end of a capsule", result == "length 160" && text().contains( "length\t160" ) );
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_lights2.png" ) );

	editor->OpenPath( editor->tree->model->Item( editor->tree->Find( "lamp/bulb" ) ).path );
	result = drag( LEVELVIEW_TOP, 256 + 96, -256, 64, 256 + 128, -256, 64, 16 );
	Check( "drag a light in one copy of a prefab", result == "radius 128" && text().contains( QRegularExpression( "override bulb \\{\\s+radius\\s+128\\s+\\}" ) ) );
	result = drag( LEVELVIEW_TOP, 256 + 128, -256, 64, 256 + 160, -256, 64, 16 );
	Check( "again", result == "radius 160" && text().contains( QRegularExpression( "override bulb \\{\\s+radius\\s+160\\s+\\}" ) ) );
	editor->level->LeavePrefabs( 0 );
	for ( int i = 0; i < 20 && levelWindow->undoAction->isEnabled(); i++ ) {
		levelWindow->undoAction->trigger();
	}
	Check( "undo everything", text() == before );
}

/*
================
TestLevelTransform

Turning, scaling and mirroring
================
*/
static void TestLevelTransform( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editorturn.level";
	const QByteArray	material = "\t\tmaterial\t1 textures/dev/gray\n";
	QByteArray			child = TestLevelBox( "\t\tid\ta000000000000064\n\t\torigin\t-8 -40 0\n" + material, 16, 80, 32 );

	child.replace( "\n\t", "\n\t\t" );
	WriteFile( content + "/prefabs/editorturn.prefab", "prefab {\n\tversion\t1\n" + TestLevelBox( "\t\tid\ta000000000000071\n\t\torigin\t16 0 0\n" + material, 64, 32, 32 )
			+ "\tentity lamp {\n\t\tid\ta000000000000072\n\t\tclassname\tlight_point\n\t\torigin\t32 64 0\n\t\tradius\t32\n\t}\n}\n" );
	WriteFile( levelFile, "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelBox( "\t\tid\ta000000000000061\n\t\torigin\t0 0 0\n" + material, 128, 64, 32 )
			+ "\tvolume {\n\t\tid\ta000000000000062\n\t\tmaterial\ttextures/common/clip\n\t\tside\t1 0 0 -320\n\t\tside\t-1 0 0 256\n\t\tside\t0 1 0 -128\n\t\tside\t0 -1 0 0\n\t\tside\t0 0 1 -32\n\t\tside\t0 0 -1 0\n\t}\n"
			"\tentity door {\n\t\tid\ta000000000000063\n\t\tclassname\tfunc_static\n\t\torigin\t-256 0 0\n\t\tmodel\tdoor\n\t" + child + "\t}\n"
			"\tprefab house {\n\t\tid\ta000000000000065\n\t\torigin\t0 -256 0\n\t\tangle\t90\n\t\tsource\tprefabs/editorturn\n\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorturn.level" );
	Check( "open a level to turn things in", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	Wait( 300 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = -300.0f;
	camera.origin[1] = -300.0f;
	camera.origin[2] = 400.0f;
	camera.pitch = 42.0f;
	camera.yaw = 45.0f;
	// in a small window, handles at the side would be outside of the view
	editor->views[ LEVELVIEW_TOP ]->view.scale *= 0.5f;

	const auto text = [editor]( int file = 0 ) { return editor->Text( file ); };
	const auto undo = [levelWindow]() { levelWindow->undoAction->trigger(); };
	const auto key = [editor]( int code ) {
		QKeyEvent event( QEvent::KeyPress, code, Qt::NoModifier );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info;
	};
	const auto select = [editor]( const QByteArray &names ) { editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( names ) ).path } ); };
	const auto pick = [editor]( int type, float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->views[ type ]->View(), position, viewX, viewY );
		editor->Select( editor->views[ type ]->View(), viewX, viewY, CHANGE_SELECT, false );
	};
	const auto isSame = []( const levelSelection_t &a, const levelSelection_t &b ) {
		bool same = ( a.num == b.num );
		for ( int i = 0; i < 3; i++ ) {
			same &= ( qAbs( a.mins[i] - b.mins[i] ) < 0.02f && qAbs( a.maxs[i] - b.maxs[i] ) < 0.02f );
		}
		return same;
	};
	// Drags a handle in the view from the top, from one angle and distance around the pivot to another. What is shown before the
	// button is released has to be what comes out of it
	const float handle = 80.0f;
	bool isAsShown = true;
	const auto drag = [&]( float pivotX, float pivotY, float fromAngle, float fromSize, float toAngle, float toSize, float grid ) {
		const levelView_t	view = editor->views[ LEVELVIEW_TOP ]->View();
		const float			pivot[3] = { pivotX, pivotY, 0.0f };
		float				x = 0.0f, y = 0.0f;

		editor->level->GetViewPosition( view, pivot, x, y );
		const auto mouse = [x, y, handle]( float angle, float size ) {
			return QPointF( x + qCos( qDegreesToRadians( angle ) ) * size * handle, y - qSin( qDegreesToRadians( angle ) ) * size * handle );
		};
		const QPointF	start = mouse( fromAngle, fromSize );
		const QPointF	end = mouse( toAngle, toSize );
		const int		axes = editor->level->FindMove( view, start.x(), start.y() );
		if ( !( axes & ( MOVE_ROTATE | MOVE_SCALE ) ) ) {
			return QString( "no handle" );
		}
		editor->level->BeginMove( view, start.x(), start.y(), axes );
		editor->level->DragMove( view, end.x(), end.y(), grid );
		const QString			result = editor->level->GetMoveText();
		const levelSelection_t	shown = selected();
		editor->EndMove( "Rotate" );
		if ( !isSame( shown, selected() ) ) {
			const levelSelection_t now = selected();
			qWarning( "%s: shown %f %f %f to %f %f %f, but it is %f %f %f to %f %f %f", qPrintable( result ), shown.mins[0], shown.mins[1], shown.mins[2], shown.maxs[0], shown.maxs[1], shown.maxs[2],
					now.mins[0], now.mins[1], now.mins[2], now.maxs[0], now.maxs[1], now.maxs[2] );
			isAsShown = false;
		}
		return result;
	};
	const auto bounds = [selected]( float x1, float y1, float x2, float y2 ) {
		const levelSelection_t info = selected();
		return qAbs( info.mins[0] - x1 ) < 0.02f && qAbs( info.mins[1] - y1 ) < 0.02f && qAbs( info.maxs[0] - x2 ) < 0.02f && qAbs( info.maxs[1] - y2 ) < 0.02f;
	};
	const auto volume = [text]() {
		const QByteArray	all = text();
		const int			start = all.lastIndexOf( "mesh {", all.indexOf( "a000000000000061" ) );
		double				result = 0.0, size[3];
		return CheckMesh( all.mid( start, all.indexOf( "\n\t}", start ) - start ), result, size ) == 0 ? result : -1.0;
	};
	const QByteArray	before = text();
	const double		box = 128.0 * 64.0 * 32.0;
	QString				result;

	// whole objects
	editor->SetMode( SELECT_OBJECTS );
	pick( LEVELVIEW_3D, 64, 32, 32 );
	key( Qt::Key_R );
	Check( "R turns things", editor->level->GetTransform() == TRANSFORM_ROTATE && editor->transformButton->text() == "Rotate" );
	result = drag( 64, 32, 10, 1, 103, 1, 16 );
	Check( "turn a mesh in steps", result == "turned by 90 degrees" && bounds( 32, -32, 96, 96 ) && text().contains( "rotation\t0 1 0 -1 0 0 0 0 1" ) );
	Check( "its corners stay in the file", text().count( "vertex" ) == before.count( "vertex" ) && qAbs( volume() - box ) < 1.0 );
	undo();
	Check( "undo it", text() == before );
	result = drag( 64, 32, 10, 1, 47, 1, 0 );
	Check( "turn it freely", result.startsWith( "turned by 3" ) && result != "turned by 30 degrees" );
	undo();
	pick( LEVELVIEW_3D, 64, 32, 32 );
	drag( 64, 32, 10, 1, 40, 1, 16 );
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_turn.png" ) );
	undo();

	editor->SetShowSpecial( LEVELVIEW_3D, true );
	select( "Volume" );
	result = drag( 288, 64, 10, 1, 100, 1, 16 );
	Check( "turn a volume", result == "turned by 90 degrees" && bounds( 224, 32, 352, 96 ) && text().contains( "side\t0 1 0 -96" ) );
	undo();
	select( "Volume" );
	drag( 288, 64, 10, 1, 40, 1, 16 );
	undo();

	select( "door" );
	result = drag( -256, 0, 10, 1, 100, 1, 16 );
	Check( "turn an entity with a mesh around its origin", result == "turned by 90 degrees" && bounds( -296, -8, -216, 8 ) );
	undo();
	select( "door" );
	drag( -256, 0, 10, 1, 40, 1, 16 );
	undo();

	select( "house" );
	result = drag( 0, -256, 10, 1, 100, 1, 16 );
	Check( "turn a prefab", result == "turned by 90 degrees" && text().contains( "rotation\t-1 0 0 0 -1 0 0 0 1" ) && !text().contains( "angle" ) );
	undo();
	select( "house" );
	drag( 0, -256, 10, 1, 40, 1, 16 );
	Check( "what is shown while turning is what comes out", isAsShown );
	undo();
	Check( "undo all of that", text() == before );

	// only one copy of a prefab
	select( "house" );
	editor->EnterSelected();
	editor->SetOverriding( true );
	select( "house/lamp" );
	isAsShown = true;
	result = drag( -64, -224, 10, 1, 100, 1, 16 );
	Check( "turn an entity in one copy of a prefab", result == "turned by 90 degrees" && text().contains( "override" ) && isAsShown );
	undo();
	// all copies, and the prefab is turned itself
	editor->SetOverriding( false );
	editor->SetMode( SELECT_OBJECTS );
	pick( LEVELVIEW_3D, -16, -208, 32 );
	isAsShown = true;
	result = drag( -16, -208, 10, 1, 40, 1, 16 );
	Check( "turn a mesh in a turned prefab", result == "turned by 30 degrees" && isAsShown && text() == before );
	undo();
	key( Qt::Key_Escape );
	key( Qt::Key_Escape );

	// parts
	editor->SetMode( SELECT_FACES );
	pick( LEVELVIEW_3D, 64, 32, 32 );
	isAsShown = true;
	result = drag( 64, 32, 10, 1, 40, 1, 16 );
	Check( "turn a face", result == "turned by 30 degrees" && isAsShown && !text().contains( "rotation" ) && volume() > 0.0 && volume() < box );
	undo();
	key( Qt::Key_E );
	pick( LEVELVIEW_3D, 64, 32, 32 );
	result = drag( 64, 32, 0, 1, 0, 1.5f, 16 );
	Check( "scale a face along X", result == "scaled to 150%" && bounds( -32, 0, 160, 64 ) && isAsShown && qAbs( volume() - box * 1.25 ) < 1.0 );
	undo();
	pick( LEVELVIEW_3D, 64, 32, 32 );
	result = drag( 64, 32, 0, 0, 0, 100.0f / handle, 16 );
	Check( "and in all directions", result == "scaled to 200%" && bounds( -64, -32, 192, 96 ) && isAsShown );
	undo();
	pick( LEVELVIEW_3D, 64, 32, 32 );
	result = drag( 64, 32, 0, 1, 180, 3, 16 );
	Check( "never to nothing", result == "scaled to 12.5%" && volume() > 0.0 );
	undo();
	Check( "undo the parts", text() == before );
	editor->SetMode( SELECT_OBJECTS );
	Check( "whole objects move instead", editor->level->GetTransform() == TRANSFORM_MOVE );
	key( Qt::Key_W );

	// mirror
	editor->SetMode( SELECT_FACES );
	pick( LEVELVIEW_3D, 64, 32, 32 );
	editor->mirrorActions[0]->trigger();
	Check( "a face can't be mirrored", text() == before && editor->hint->text().contains( "whole meshes" ) );
	editor->SetMode( SELECT_CORNERS );
	pick( LEVELVIEW_TOP, 128, 64, 32 );
	const float distance[3] = { 0.0f, 0.0f, 32.0f };
	editor->Move( distance );
	const double cut = volume();
	editor->SetMode( SELECT_OBJECTS );
	pick( LEVELVIEW_3D, 32, 32, 32 );
	const levelSelection_t	size = selected();
	const QByteArray		uneven = text();
	editor->mirrorActions[0]->trigger();
	Check( "mirror a mesh", text() != uneven && isSame( size, selected() ) && qAbs( volume() - cut ) < 1.0 );
	editor->mirrorActions[0]->trigger();
	Check( "twice gives the same shape", isSame( size, selected() ) && qAbs( volume() - cut ) < 1.0 );
	while( levelWindow->undoAction->isEnabled() ) {
		undo();
	}
	select( "Volume" );
	editor->mirrorActions[1]->trigger();
	Check( "mirror a volume", bounds( 256, 0, 320, 128 ) );
	select( "house" );
	const QByteArray last = text();
	editor->mirrorActions[0]->trigger();
	Check( "a prefab can't be mirrored", text() == last && editor->hint->text().contains( "Only meshes" ) );
	while( levelWindow->undoAction->isEnabled() ) {
		undo();
	}
	Check( "undo everything that was turned", text() == before );
}

/*
================
TestLevelClip
================
*/
static void TestLevelClip( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editorclip.level";
	const QByteArray	material = "\t\tmaterial\t1 textures/dev/gray\n";
	QByteArray			child = TestLevelBox( "\t\tid\ta000000000000084\n\t\torigin\t-32 -32 0\n" + material, 64, 64, 64 );
	QByteArray			tube = "\tmesh {\n\t\tid\ta000000000000085\n\t\torigin\t-256 0 0\n" + material;

	child.replace( "\n\t", "\n\t\t" );
	// a box of 96 with a square hole of 32 from top to bottom
	for ( int i = 0; i < 16; i++ ) {
		static const int corners[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
		const int start = i & 4 ? 32 : 0;
		const int size = i & 4 ? 32 : 96;
		tube += QString( "\t\tvertex\t%1 %2 %3 %4\n" ).arg( i + 1 ).arg( start + corners[ i & 3 ][0] * size ).arg( start + corners[ i & 3 ][1] * size ).arg( i & 8 ? 96 : 0 ).toUtf8();
	}
	for ( int i = 0; i < 4; i++ ) {
		const int next = ( i + 1 ) % 4;
		const int faces[4][4] = { { i, next, next + 8, i + 8 }, { next + 4, i + 4, i + 12, next + 12 }, { i + 8, next + 8, next + 12, i + 12 }, { next, i, i + 4, next + 4 } };
		for ( int j = 0; j < 4; j++ ) {
			tube += QString( "\t\tface\t%1 1 0 0.0078125 0 0 0.0078125 0 0 0 %2 %3 %4 %5\n" ).arg( i * 4 + j + 1 ).arg( faces[j][0] + 1 ).arg( faces[j][1] + 1 ).arg( faces[j][2] + 1 ).arg( faces[j][3] + 1 ).toUtf8();
		}
	}
	tube += "\t}\n";
	WriteFile( content + "/prefabs/editorclip.prefab", "prefab {\n\tversion\t1\n" + TestLevelBox( "\t\tid\ta000000000000091\n\t\torigin\t0 0 0\n" + material, 64, 128, 64 ) + "}\n" );
	WriteFile( levelFile, "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelBox( "\t\tid\ta000000000000081\n\t\torigin\t0 0 0\n" + material, 128, 64, 64 )
			+ "\tvolume {\n\t\tid\ta000000000000082\n\t\tmaterial\ttextures/common/clip\n\t\tside\t1 0 0 -320\n\t\tside\t-1 0 0 256 // left\n\t\tside\t0 1 0 -64\n\t\tside\t0 -1 0 0\n\t\tside\t0 0 1 -64\n\t\tside\t0 0 -1 0\n\t}\n"
			"\tentity door {\n\t\tid\ta000000000000083\n\t\tclassname\tfunc_static\n\t\torigin\t0 256 0\n\t\tmodel\tdoor\n\t" + child + "\t}\n" + tube
			+ "\tprefab house {\n\t\tid\ta000000000000086\n\t\torigin\t256 256 0\n\t\tangle\t30\n\t\tsource\tprefabs/editorclip\n\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorclip.level" );
	Check( "open a level to clip meshes in", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	Wait( 300 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = -250.0f;
	camera.origin[1] = -300.0f;
	camera.origin[2] = 450.0f;
	camera.pitch = 45.0f;
	camera.yaw = 45.0f;

	const auto text = [editor]( int file = 0 ) { return editor->Text( file ); };
	const auto undo = [levelWindow]() { levelWindow->undoAction->trigger(); };
	const auto key = [editor]( int code ) {
		QKeyEvent event( QEvent::KeyPress, code, Qt::NoModifier );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info;
	};
	const auto pick = [editor]( float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		editor->Select( editor->window->View(), viewX, viewY, CHANGE_SELECT, false );
	};
	const auto line = [editor]( int type, float x1, float y1, float z1, float x2, float y2, float z2 ) {
		const levelView_t	view = editor->views[ type ]->View();
		const float			from[3] = { x1, y1, z1 };
		const float			to[3] = { x2, y2, z2 };
		float				x = 0.0f, y = 0.0f;

		editor->level->GetViewPosition( view, from, x, y );
		const int axes = editor->level->FindMove( view, x, y );
		editor->level->BeginMove( view, x, y, axes );
		editor->level->GetViewPosition( view, to, x, y );
		editor->level->DragMove( view, x, y, 8.0f );
		editor->EndMove( "Move" );
		return ( axes & MOVE_CLIP ) != 0;
	};
	// the volumes of all closed meshes in the file, or nothing if one is open
	const auto volumes = [text]( int file ) {
		const QByteArray	all = text( file );
		QList<double>		result;

		for ( int start = all.indexOf( "mesh {" ); start != -1; start = all.indexOf( "mesh {", start + 1 ) ) {
			double volume, size[3];
			if ( CheckMesh( all.mid( start, all.indexOf( "}", start ) - start ), volume, size ) != 0 ) {
				return QList<double>();
			}
			result.append( qRound( volume ) );
		}
		return result;
	};
	const QByteArray	before = text();
	const double		box = 128.0 * 64.0 * 64.0;
	const double		cube = 64.0 * 64.0 * 64.0;
	const double		ring = ( 96.0 * 96.0 - 32.0 * 32.0 ) * 96.0;

	Check( "the meshes are closed", volumes( 0 ) == QList<double>( { box, cube, ring } ) );
	editor->SetMode( SELECT_OBJECTS );
	pick( 64, 32, 64 );
	key( Qt::Key_C );
	Check( "C starts the clip tool", editor->clipButton->isChecked() && editor->level->GetClip() == CLIP_BOTH && editor->hint->text().contains( "divides" ) );
	key( Qt::Key_Return );
	Check( "it needs a line", text() == before && editor->hint->text().contains( "Drag a line" ) );
	Check( "drag one", line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 ) && editor->level->HasClipLine() );
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_clip.png" ) );
	key( Qt::Key_Return );
	Check( "Enter divides a mesh", volumes( 0 ) == QList<double>( { box * 0.25, box * 0.75, cube, ring } ) && selected().num == 2 );
	Check( "both have an id", text().count( "id\ta000000000000081" ) == 1 && text().count( "\tid\t" ) == before.count( "\tid\t" ) + 1 );
	Check( "the tool is still there", editor->level->GetClip() == CLIP_BOTH && !editor->level->HasClipLine() );
	undo();
	Check( "undo it", text() == before );

	pick( 64, 32, 64 );
	key( Qt::Key_C );
	line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 );
	key( Qt::Key_Return );
	Check( "keep the left side", volumes( 0 ).value( 0 ) == box * 0.25 && volumes( 0 ).size() == 3 );
	undo();
	pick( 64, 32, 64 );
	key( Qt::Key_C );
	line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 );
	key( Qt::Key_Return );
	Check( "keep the right side", editor->level->GetClip() == CLIP_RIGHT && volumes( 0 ).value( 0 ) == box * 0.75 );
	undo();
	pick( 64, 32, 64 );
	line( LEVELVIEW_FRONT, 0, 0, 0, 64, 0, 64 );
	key( Qt::Key_Return );
	Check( "cut in another view, at an angle", volumes( 0 ).value( 0 ) == box * 0.75 );
	undo();
	pick( 64, 32, 64 );
	line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 );
	key( Qt::Key_Escape );
	Check( "Escape removes the line", !editor->level->HasClipLine() && editor->level->GetClip() == CLIP_RIGHT && selected().num == 1 );
	line( LEVELVIEW_TOP, 128, -32, 0, 128, 96, 0 );
	key( Qt::Key_Return );
	Check( "a line beside it does nothing", text() == before && editor->hint->text().contains( "doesn't cross" ) );
	key( Qt::Key_Escape );
	key( Qt::Key_C );
	Check( "C starts over with both", editor->level->GetClip() == CLIP_BOTH );

	// a mesh with a hole
	pick( -240, 16, 96 );
	line( LEVELVIEW_FRONT, -300, 0, 32, -100, 0, 32 );
	key( Qt::Key_Return );
	Check( "cut a tube into two rings", volumes( 0 ) == QList<double>( { box, cube, ring / 3.0, ring * 2.0 / 3.0 } ) || volumes( 0 ) == QList<double>( { box, cube, ring * 2.0 / 3.0, ring / 3.0 } ) );
	Check( "no face goes around the hole", !text().contains( "nan" ) && text().count( "face\t" ) == before.count( "face\t" ) + 12 );
	undo();
	pick( -240, 16, 96 );
	line( LEVELVIEW_TOP, -208, -32, 0, -208, 128, 0 );
	key( Qt::Key_Return );
	Check( "cut it along the hole", volumes( 0 ) == QList<double>( { box, cube, ring * 0.5, ring * 0.5 } ) );
	undo();
	pick( -240, 16, 96 );
	line( LEVELVIEW_TOP, -224, -32, 0, -224, 128, 0 );
	key( Qt::Key_Return );
	Check( "cut it along a side of the hole", volumes( 0 ).size() == 4 && qAbs( volumes( 0 )[2] + volumes( 0 )[3] - ring ) < 1.0 && qMin( volumes( 0 )[2], volumes( 0 )[3] ) == 32.0 * 96.0 * 96.0 );
	undo();

	// volumes and what is in entities and prefabs
	editor->SetShowSpecial( LEVELVIEW_3D, true );
	editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( "Volume" ) ).path } );
	line( LEVELVIEW_TOP, 288, -32, 0, 288, 96, 0 );
	key( Qt::Key_Return );
	Check( "divide a volume", text().count( "volume {" ) == 2 && text().contains( "side\t1 0 0 -288" ) && text().contains( "side\t-1 0 0 288" ) && text().count( "side\t" ) == 12 && selected().num == 2 );
	undo();
	editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( "Volume" ) ).path } );
	line( LEVELVIEW_TOP, 256, 32, 0, 288, 0, 0 );
	key( Qt::Key_Return );
	Check( "cut off a corner of one", text().count( "side\t" ) == 7 + 5 && text().count( "// left" ) == 2 );
	undo();
	editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( "door" ) ).path } );
	line( LEVELVIEW_TOP, 0, 200, 0, 0, 320, 0 );
	key( Qt::Key_Return );
	Check( "divide the mesh of an entity", volumes( 0 ) == QList<double>( { box, cube * 0.5, cube * 0.5, ring } ) && selected().num == 1 && editor->level->GetSelectMode() == SELECT_OBJECTS );
	undo();
	Check( "undo all cuts", text() == before );
	key( Qt::Key_Escape );
	Check( "Escape ends the tool", editor->level->GetClip() == CLIP_NONE && !editor->clipButton->isChecked() );
	editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( "house" ) ).path } );
	editor->EnterSelected();
	key( Qt::Key_C );
	Check( "not in one copy of a prefab", editor->level->GetClip() == CLIP_NONE && !editor->clipButton->isChecked() );
	editor->SetOverriding( false );
	editor->SelectPaths( { editor->tree->model->Item( editor->tree->Find( "house/Mesh" ) ).path } );
	key( Qt::Key_C );
	line( LEVELVIEW_TOP, 200, 320, 0, 360, 320, 0 );
	key( Qt::Key_Return );
	Check( "cut a mesh in a turned prefab", volumes( 1 ).size() == 2 && qAbs( volumes( 1 ).value( 0 ) + volumes( 1 ).value( 1 ) - 64.0 * 128.0 * 64.0 ) < 40.0 );
	undo();
	key( Qt::Key_Escape );
	key( Qt::Key_Escape );
	key( Qt::Key_Escape );

	// faces
	editor->SetMode( SELECT_FACES );
	pick( 64, 32, 64 );
	key( Qt::Key_C );
	line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 );
	key( Qt::Key_Return );
	Check( "cut only a face", text().count( "face\t" ) == before.count( "face\t" ) + 1 && volumes( 0 ).value( 0 ) == box && selected().num == 2 );
	undo();
	editor->SetMode( SELECT_EDGES );
	line( LEVELVIEW_TOP, 32, -32, 0, 32, 96, 0 );
	key( Qt::Key_Return );
	Check( "edges can't be cut", text() == before && editor->hint->text().contains( "whole meshes" ) );
	editor->SetClip( CLIP_NONE );
	while( levelWindow->undoAction->isEnabled() ) {
		undo();
	}
	Check( "undo everything that was cut", text() == before );
}

/*
================
TextureAtCorner

Where a corner of a face is in its texture, from the text of a mesh. The corner is given as its position in the world
================
*/
static bool TextureAtCorner( const QByteArray &text, int faceNum, const QVector3D &corner, double st[2] ) {
	QHash<int, QVector3D>	vertexes;
	QList<double>			rotation = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
	QList<double>			origin = { 0, 0, 0 };
	QStringList				face, coordinates;

	for ( const QString &line : QString::fromUtf8( text ).split( '\n' ) ) {
		const QStringList words = line.simplified().split( ' ' );
		if ( words[0] == "vertex" ) {
			vertexes.insert( words[1].toInt(), QVector3D( words[2].toFloat(), words[3].toFloat(), words[4].toFloat() ) );
		} else if ( words[0] == "face" && words[1].toInt() == faceNum ) {
			face = words.mid( 3 );
		} else if ( words[0] == "uv" && words[1].toInt() == faceNum ) {
			coordinates = words.mid( 2 );
		} else if ( words[0] == "origin" || words[0] == "rotation" ) {
			QList<double> &numbers = words[0] == "origin" ? origin : rotation;
			for ( int i = 0; i < numbers.size(); i++ ) {
				numbers[i] = words[ i + 1 ].toDouble();
			}
		}
	}
	if ( face.isEmpty() ) {
		return false;
	}
	const bool			isUnwrapped = ( face[0] == "uv" );
	const QStringList	corners = face.mid( isUnwrapped ? 1 : 8 );
	for ( int i = 0; i < corners.size(); i++ ) {
		const QVector3D	v = vertexes.value( corners[i].toInt() );
		QVector3D		position;
		for ( int j = 0; j < 3; j++ ) {
			position[j] = v.x() * rotation[j] + v.y() * rotation[ 3 + j ] + v.z() * rotation[ 6 + j ] + origin[j];
		}
		if ( ( position - corner ).length() > 0.05f ) {
			continue;
		}
		for ( int j = 0; j < 2; j++ ) {
			st[j] = isUnwrapped ? coordinates[ i * 2 + j ].toDouble()
						: v.x() * face[ j * 4 ].toDouble() + v.y() * face[ j * 4 + 1 ].toDouble() + v.z() * face[ j * 4 + 2 ].toDouble() + face[ j * 4 + 3 ].toDouble();
		}
		return true;
	}
	return false;
}

/*
================
TestLevelSheet

One face, which is open on all sides
================
*/
static QByteArray TestLevelSheet( const char *id, const char *origin, int width, int height, int lift ) {
	return "\tmesh {\n\t\tid\t" + QByteArray( id ) + "\n\t\torigin\t" + origin + "\n\t\tmaterial\t1 textures/dev/gray\n\t\tvertex\t1 0 0 0\n\t\tvertex\t2 " + QByteArray::number( width )
			+ " 0 0\n\t\tvertex\t3 " + QByteArray::number( width ) + ' ' + QByteArray::number( height ) + ' ' + QByteArray::number( lift ) + "\n\t\tvertex\t4 0 " + QByteArray::number( height )
			+ " 0\n\t\tface\t1 1 0.0078125 0 0 0 0 -0.0078125 0 0 1 2 3 4\n\t}\n";
}

/*
================
TestLevelCheck

The list of problems, and what the game gets to play with unsaved changes
================
*/
static void TestLevelCheck( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editorcheck.level";
	const QByteArray	levelText = "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelSheet( "a0000000000000c1", "0 0 0", 128, 128, 0 )
			// one corner is in the middle of an edge of the first one
			+ TestLevelSheet( "a0000000000000c2", "128 0 0", 64, 64, 0 )
			// too far to the left
			+ TestLevelSheet( "a0000000000000c3", "-64.1 0 0", 64, 128, 0 )
			// not flat
			+ TestLevelSheet( "a0000000000000c4", "0 512 0", 64, 64, 16 )
			+ TestLevelBox( "\t\tid\ta0000000000000c5\n\t\torigin\t0 -256 0\n\t\tmaterial\t1 textures/dev/missing_check\n", 64, 64, 64 )
			+ "\tprefab one {\n\t\tid\ta0000000000000c6\n\t\torigin\t-512 0 0\n\t\tsource\tprefabs/editorcheck\n\t}\n"
			"\tprefab two {\n\t\tid\ta0000000000000c7\n\t\torigin\t-512 256 0\n\t\tsource\tprefabs/editorcheck\n\t}\n}\n";

	WriteFile( content + "/prefabs/editorcheck.prefab", "prefab {\n\tversion\t1\n" + TestLevelSheet( "a0000000000000d1", "0 0 0", 64, 64, 0 ) + "}\n" );
	WriteFile( levelFile, levelText );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorcheck.level" );
	Check( "open a level with problems", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->move( 0, 0 );
	levelWindow->resize( 1280, 800 );

	const auto kinds = [editor]() {
		QList<int>		list;
		levelProblem_t	problem;
		for ( int i = 0; editor->level->GetProblem( i, problem ); i++ ) {
			list.append( problem.kind );
		}
		return list;
	};
	const auto where = [editor]( int index ) { return editor->check->list->topLevelItem( index )->text( 1 ); };
	const auto numSelected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info.num;
	};

	editor->checkButton->click();
	Wait( 300 );
	const QList<int> expected = { PROBLEM_START, PROBLEM_TWISTED, PROBLEM_MATERIAL, PROBLEM_GAP, PROBLEM_GAP, PROBLEM_TOUCH, PROBLEM_OPEN, PROBLEM_OPEN, PROBLEM_OPEN, PROBLEM_OPEN, PROBLEM_OPEN };
	const bool found = editor->check->isVisible() && kinds() == expected && editor->check->NumProblems() == expected.size();
	Check( "the problems of a level, with a prefab only once", found );
	if ( !found ) {
		for ( int i = 0; i < editor->check->NumProblems(); i++ ) {
			printf( "%s: %s\n", qPrintable( editor->check->list->topLevelItem( i )->text( 0 ) ), qPrintable( where( i ) ) );
		}
		return;
	}
	editor->check->Show( 0 );
	Check( "the player start is nowhere", numSelected() == 0 && !editor->hint->text().isEmpty() );
	editor->check->Show( 1 );
	Check( "go to a face that isn't flat", editor->level->GetSelectMode() == SELECT_FACES && numSelected() == 1 );
	Wait( 400 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_check.png" ) );
	editor->check->Show( 3 );
	Check( "go to corners that miss another mesh", editor->level->GetSelectMode() == SELECT_CORNERS && numSelected() == 2 );
	editor->check->Show( 5 );
	Check( "go to a corner in the middle of an edge", editor->level->GetSelectMode() == SELECT_CORNERS && numSelected() == 1 );
	editor->check->Show( 10 );
	Check( "go to open edges in a prefab", where( 10 ).startsWith( "one/" ) && editor->level->GetSelectMode() == SELECT_EDGES && numSelected() == 4 && editor->level->NumOpenPrefabs() == 2 );
	editor->level->LeavePrefabs( 0 );

	// what the game gets
	editor->check->Show( 1 );
	editor->Delete();
	Wait( 700 );
	Check( "the list follows changes", kinds().size() == expected.size() - 2 && !kinds().contains( PROBLEM_TWISTED ) );
	QTemporaryDir	copies;
	QByteArray		copy, saved;
	bool			any = false;
	Check( "copies of what isn't saved", window.decls->SaveCopies( copies.filePath( "content" ), any ) && any );
	QFile copyFile( copies.filePath( "content/maps/editorcheck.level" ) );
	QFile savedFile( levelFile );
	if ( copyFile.open( QIODevice::ReadOnly ) && savedFile.open( QIODevice::ReadOnly ) ) {
		copy = copyFile.readAll();
		saved = savedFile.readAll();
	}
	Check( "the game gets the changes, and the project doesn't", copy == editor->Text( 0 ) && saved == levelText && levelWindow->isWindowModified()
			&& !QFile::exists( copies.filePath( "content/prefabs/editorcheck.prefab" ) ) );
	Check( "where to play from", !editor->window || editor->PlayFrom().split( ',' ).size() == 5 );
	levelWindow->undoAction->trigger();
	Check( "nothing to copy without changes", window.decls->SaveCopies( copies.filePath( "none" ), any ) && !QFile::exists( copies.filePath( "none/maps/editorcheck.level" ) ) );
	editor->checkButton->click();
	window.decls->Close( editor );
}

/*
================
TestLevelLayers

Collision and navigation, which are made from what isn't saved yet
================
*/
static void TestLevelLayers( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	QString clipSides;
	for ( const char *side : { "1 0 0 -320", "-1 0 0 192", "0 1 0 -64", "0 -1 0 -64", "0 0 1 -128", "0 0 -1 0" } ) {
		clipSides += QString( "\t\tside\t%1\n" ).arg( side );
	}
	WriteFile( content + "/maps/editorlayers.level", "level {\n\tversion\t1\n\tsettings {\n\t}\n"
			+ TestLevelBox( "\t\tid\ta0000000000000e1\n\t\torigin\t-512 -512 -16\n\t\tmaterial\t1 textures/dev/gray\n", 1024, 1024, 16 )
			+ TestLevelBox( "\t\tid\ta0000000000000e2\n\t\torigin\t-64 -64 0\n\t\tmaterial\t1 textures/dev/gray\n", 128, 128, 128 )
			+ "\tvolume {\n\t\tid\ta0000000000000e3\n\t\tmaterial\ttextures/common/clip\n" + clipSides.toUtf8() + "\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editorlayers.level" );
	Check( "open a level for collision and navigation", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, i == LEVELVIEW_3D || i == LEVELVIEW_TOP );
		editor->SetShowSpecial( i, false );
	}
	Wait( 500 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = 100.0f;
	camera.origin[1] = -420.0f;
	camera.origin[2] = 300.0f;
	camera.pitch = 35.0f;
	camera.yaw = 90.0f;

	const auto pixel = [editor]( float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->window->DrawNow();
		const QSize size = editor->window->PixelSize();
		QImage image( size, QImage::Format_RGBX8888 );
		viewportEngine->ReadPicture( size.width(), size.height(), image.bits() );
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		const double ratio = size.width() / (double)editor->window->width();
		// it starts at the bottom
		return image.pixelColor( qBound( 0, int( viewX * ratio ), size.width() - 1 ), qBound( 0, size.height() - 1 - int( viewY * ratio ), size.height() - 1 ) );
	};
	const auto topPixel = [editor]( float x, float y ) {
		const float position[3] = { x, y, 0.0f };
		float viewX = 0.0f, viewY = 0.0f;
		const QImage image = editor->views[ LEVELVIEW_TOP ]->Widget()->grab().toImage();
		editor->level->GetViewPosition( editor->views[ LEVELVIEW_TOP ]->View(), position, viewX, viewY );
		return image.pixelColor( qBound( 0, int( viewX * image.devicePixelRatio() ), image.width() - 1 ), qBound( 0, int( viewY * image.devicePixelRatio() ), image.height() - 1 ) );
	};
	const auto isGreen = []( const QColor &color ) { return color.green() > color.red() + 20 && color.green() > color.blue() + 15; };
	const auto isBlue = []( const QColor &color ) { return color.blue() > color.red() + 20 && color.blue() > color.green(); };
	const auto isPurple = []( const QColor &color ) { return color.blue() > color.green() + 40 && color.red() > color.green() - 15; };

	// one of its lines can be where a color is checked
	editor->gridButton->setChecked( false );
	Check( "no collision at first", !isBlue( pixel( 10, -205, 0 ) ) && !isPurple( pixel( 250, -64, 60 ) ) );
	editor->collisionActions[ LEVELVIEW_3D ]->trigger();
	Wait( 200 );
	Check( "solid collision is blue", isBlue( pixel( 10, -205, 0 ) ) );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_collision.png" ) );
	Check( "a clip is purple", isPurple( pixel( 250, -64, 60 ) ) );
	Check( "not in the other view", !editor->views[ LEVELVIEW_TOP ]->view.showCollision && !isBlue( topPixel( 10, -205 ) ) );
	editor->SetShowCollision( LEVELVIEW_3D, false );
	Check( "it can be hidden again", !isBlue( pixel( 10, -205, 0 ) ) );

	Check( "there is a size for navigation", !editor->navigationActions[ LEVELVIEW_TOP ].isEmpty() );
	if ( editor->navigationActions[ LEVELVIEW_TOP ].isEmpty() ) {
		return;
	}
	editor->navigationActions[ LEVELVIEW_TOP ][0]->trigger();
	editor->navigationActions[ LEVELVIEW_3D ][0]->trigger();
	Wait( 500 );
	Check( "characters can walk on the floor", isGreen( topPixel( 10, -205 ) ) && isGreen( pixel( 10, -205, 0 ) ) );
	Check( "not close to a wall", !isGreen( topPixel( 10, -72 ) ) );
	Check( "and not next to a clip", !isGreen( topPixel( 250, -72 ) ) );
	Wait( 100 );
	editor->window->DrawNow();
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_layers.png" ) );

	// the box moves away, without saving
	const float	boxTop[3] = { 0.0f, 0.0f, 128.0f };
	const float	distance[3] = { 0.0f, 256.0f, 0.0f };
	float		viewX = 0.0f, viewY = 0.0f;
	editor->SetMode( SELECT_OBJECTS );
	editor->level->GetViewPosition( editor->window->View(), boxTop, viewX, viewY );
	editor->level->Select( editor->window->View(), viewX, viewY, CHANGE_SELECT, false );
	editor->Move( distance );
	Wait( editor->layerDelay + 1000 );
	Check( "navigation follows a change", editor->IsModified() && isGreen( topPixel( 10, -72 ) ) );
	Check( "nothing is written", QDir( content + "/maps" ).entryList( { "editorlayers*" } ).size() == 1 );
	Check( "it is saved for the next level", QSettings().value( "levelEditor/navigationViews" ).toString() == "3D,Top" && QSettings().value( "levelEditor/collision" ).toString().isEmpty() );
	levelWindow->undoAction->trigger();
	editor->navigationActions[ LEVELVIEW_TOP ][0]->trigger();
	editor->navigationActions[ LEVELVIEW_3D ][0]->trigger();
	Check( "navigation is hidden", !isGreen( topPixel( 10, -205 ) ) && !isGreen( pixel( 10, -205, 0 ) ) );
	editor->gridButton->setChecked( true );
}

/*
================
TestLevelTextures
================
*/
static void TestLevelTextures( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editortextures.level";
	const QByteArray	gray = "\t\tmaterial\t1 textures/dev/gray\n";
	QByteArray			box = TestLevelBox( "\t\tid\ta0000000000000a1\n\t\torigin\t0 0 0\n" + gray, 128, 64, 64 );
	QByteArray			turned = TestLevelBox( "\t\tid\ta0000000000000a2\n\t\torigin\t128 0 0\n\t\trotation\t0.70710677 0.70710677 0 -0.70710677 0.70710677 0 0 0 1\n" + gray, 96, 64, 64 );
	const QByteArray	sheet = "\tmesh {\n\t\tid\ta0000000000000a3\n\t\torigin\t0 -256 0\n" + gray + "\t\tvertex\t1 0 0 0\n\t\tvertex\t2 64 0 0\n\t\tvertex\t3 64 64 0\n\t\tvertex\t4 0 64 0\n"
			"\t\tface\t1 1 uv 1 2 3 4\n\t\tuv\t1 0 1 1 1 1 0 0 0\n\t}\n";

	box.insert( box.size() - 3, "\t\tshape BoxShape {\n\t\t\tsize\t128 64 64\n\t\t}\n" );
	WriteFile( content + "/prefabs/editortextures.prefab", "prefab {\n\tversion\t1\n" + TestLevelBox( "\t\tid\ta0000000000000b1\n\t\torigin\t0 0 0\n" + gray, 64, 64, 64 ) + "}\n" );
	WriteFile( levelFile, "level {\n\tversion\t1\n\tsettings {\n\t}\n" + box + turned + sheet
			+ "\tprefab house {\n\t\tid\ta0000000000000a4\n\t\torigin\t-256 0 0\n\t\tsource\tprefabs/editortextures\n\t}\n}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editortextures.level" );
	Check( "open a level to paint in", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, i == LEVELVIEW_3D );
	}
	Wait( 300 );
	levelView_t &camera = editor->window->view;
	camera.origin[0] = 100.0f;
	camera.origin[1] = -330.0f;
	camera.origin[2] = 260.0f;
	camera.pitch = 38.0f;
	camera.yaw = 90.0f;

	const auto text = [editor]( int file = 0 ) { return editor->Text( file ); };
	const auto undo = [levelWindow]() { levelWindow->undoAction->trigger(); };
	const auto key = [editor]( int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		QKeyEvent event( QEvent::KeyPress, code, modifiers );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	// the text of one mesh
	const auto mesh = [text]( const char *id ) {
		const QByteArray	all = text();
		const int			start = all.lastIndexOf( "mesh {", all.indexOf( id ) );
		return all.mid( start, all.indexOf( "\n\t}", start ) - start );
	};
	const auto materialOf = [mesh]( const char *id, int faceNum ) {
		QHash<int, QByteArray>	names;
		int						number = -1;
		for ( const QByteArray &line : mesh( id ).split( '\n' ) ) {
			const QList<QByteArray> words = line.simplified().split( ' ' );
			if ( words[0] == "material" ) {
				names.insert( words[1].toInt(), words[2] );
			} else if ( words[0] == "face" && words[1].toInt() == faceNum ) {
				number = words[2].toInt();
			}
		}
		return names.value( number );
	};
	const auto click = [editor]( float x, float y, float z, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		const QPointF point( viewX, viewY );
		QMouseEvent press( QEvent::MouseButtonPress, point, editor->window->mapToGlobal( point ), Qt::LeftButton, Qt::LeftButton, modifiers );
		QCoreApplication::sendEvent( editor->window, &press );
		QMouseEvent release( QEvent::MouseButtonRelease, point, editor->window->mapToGlobal( point ), Qt::LeftButton, Qt::NoButton, modifiers );
		QCoreApplication::sendEvent( editor->window, &release );
	};
	// if the texture has no seam between two faces at two corners. Whole repeats don't matter
	const auto continues = [mesh]( const char *id1, int face1, const char *id2, int face2, const QVector3D &a, const QVector3D &b ) {
		double st[4][2];
		if ( !TextureAtCorner( mesh( id1 ), face1, a, st[0] ) || !TextureAtCorner( mesh( id2 ), face2, a, st[1] )
				|| !TextureAtCorner( mesh( id1 ), face1, b, st[2] ) || !TextureAtCorner( mesh( id2 ), face2, b, st[3] ) ) {
			return false;
		}
		for ( int i = 0; i < 2; i++ ) {
			const double d1 = st[0][i] - st[1][i];
			const double d2 = st[2][i] - st[3][i];
			if ( qAbs( d1 - d2 ) > 0.0001 || qAbs( d1 - qRound( d1 ) ) > 0.0001 ) {
				return false;
			}
		}
		return true;
	};
	const auto isClose = []( double a, double b ) { return qAbs( a - b ) < 0.001; };
	const char *		BOX = "a0000000000000a1";
	const char *		TURNED = "a0000000000000a2";
	const char *		SHEET = "a0000000000000a3";
	const QByteArray	before = text();
	idTexturePanel &	panel = *editor->textures;

	// selected faces
	editor->SetMode( SELECT_FACES );
	click( 64, 0, 32 );
	Check( "the tools for textures are there with faces", panel.isVisible() && editor->meshTools->isVisible() );
	Check( "they show how the texture is", panel.valueBoxes[ TEXTURE_WIDTH ]->isEnabled() && isClose( panel.valueBoxes[ TEXTURE_WIDTH ]->value(), 128 ) && isClose( panel.valueBoxes[ TEXTURE_HEIGHT ]->value(), 128 ) );
	const int frontFace = 4, topFace = 5;
	panel.SetMaterial( "textures/dev/green" );
	key( Qt::Key_T, Qt::ShiftModifier );
	Check( "Shift+T puts the material on the face", materialOf( BOX, frontFace ) == "textures/dev/green" && materialOf( BOX, topFace ) == "textures/dev/gray" );
	Check( "that ends the shape", !mesh( BOX ).contains( "shape" ) );
	key( Qt::Key_T, Qt::ShiftModifier );
	undo();
	Check( "the same material again is no step", text() == before );
	panel.SetMaterial( "textures/dev/nothing" );
	panel.applyButton->click();
	Check( "a material that isn't there", text() == before && editor->hint->text().contains( "no material" ) );
	panel.takeButton->click();
	Check( "take the one of the face", panel.Material() == "textures/dev/gray" );

	double st[2], other[2];
	panel.valueBoxes[ TEXTURE_WIDTH ]->setValue( 32 );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 0 ), st );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 128, 0, 0 ), other );
	Check( "change the width", isClose( qAbs( other[0] - st[0] ), 4 ) && isClose( other[1], st[1] ) && isClose( panel.valueBoxes[ TEXTURE_WIDTH ]->value(), 32 ) );
	panel.valueBoxes[ TEXTURE_OFFSET_X ]->setValue( 8 );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 0 ), other );
	Check( "move it by a quarter", isClose( qAbs( std::remainder( other[0] - st[0], 1.0 ) ), 0.25 ) && isClose( panel.valueBoxes[ TEXTURE_OFFSET_X ]->value(), 8 ) );
	panel.valueBoxes[ TEXTURE_ROTATION ]->setValue( 90 );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 0 ), st );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 64 ), other );
	Check( "turn it", isClose( qAbs( other[0] - st[0] ), 2 ) && isClose( other[1], st[1] ) && isClose( panel.valueBoxes[ TEXTURE_ROTATION ]->value(), 90 ) );
	panel.valueBoxes[ TEXTURE_ROTATION ]->setValue( 30 );
	Check( "turn it to 30 degrees", isClose( panel.valueBoxes[ TEXTURE_ROTATION ]->value(), 30 ) && isClose( panel.valueBoxes[ TEXTURE_WIDTH ]->value(), 32 ) && isClose( panel.valueBoxes[ TEXTURE_HEIGHT ]->value(), 128 ) );
	panel.toolButtons[ TEXTURETOOL_FIT ]->click();
	double lowest[2] = { 9, 9 }, highest[2] = { -9, -9 };
	for ( int i = 0; i < 4; i++ ) {
		TextureAtCorner( mesh( BOX ), frontFace, QVector3D( i & 1 ? 128 : 0, 0, i & 2 ? 64 : 0 ), st );
		for ( int j = 0; j < 2; j++ ) {
			lowest[j] = qMin( lowest[j], st[j] );
			highest[j] = qMax( highest[j], st[j] );
		}
	}
	Check( "fit it", isClose( lowest[0], 0 ) && isClose( lowest[1], 0 ) && isClose( highest[0], 1 ) && isClose( highest[1], 1 ) );
	panel.toolButtons[ TEXTURETOOL_FACE ]->click();
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 64 ), st );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 128, 0, 0 ), other );
	Check( "straight from the upper left corner", isClose( st[0], 0 ) && isClose( st[1], 0 ) && other[0] > 0.1 && other[1] > 0.1 );
	panel.toolButtons[ TEXTURETOOL_WORLD ]->click();
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 0, 0, 0 ), st );
	TextureAtCorner( mesh( BOX ), frontFace, QVector3D( 128, 0, 64 ), other );
	Check( "align it to the world", isClose( other[0] - st[0], 1 ) && isClose( other[1] - st[1], -0.5 ) && isClose( st[0], qRound( st[0] ) ) && isClose( st[1], qRound( st[1] ) ) );
	while ( text() != before && levelWindow->undoAction->isEnabled() ) {
		undo();
	}
	Check( "undo all of it", text() == before );

	// over an edge
	click( 64, 0, 32 );
	panel.toolButtons[ TEXTURETOOL_CONTINUE ]->click();
	Check( "one face has nothing to continue to", text() == before && editor->hint->text().contains( "beside it" ) );
	panel.valueBoxes[ TEXTURE_ROTATION ]->setValue( 20 );
	click( 64, 32, 64, Qt::ShiftModifier );
	Check( "there is a seam", !continues( BOX, frontFace, BOX, topFace, QVector3D( 0, 0, 64 ), QVector3D( 128, 0, 64 ) ) );
	panel.toolButtons[ TEXTURETOOL_CONTINUE ]->click();
	Check( "continue over the edge", continues( BOX, frontFace, BOX, topFace, QVector3D( 0, 0, 64 ), QVector3D( 128, 0, 64 ) ) );

	// one with coordinates for each corner
	click( 32, -224, 0 );
	Check( "the size on a face with coordinates", isClose( panel.valueBoxes[ TEXTURE_WIDTH ]->value(), 64 ) && isClose( panel.valueBoxes[ TEXTURE_HEIGHT ]->value(), 64 ) );
	panel.valueBoxes[ TEXTURE_WIDTH ]->setValue( 32 );
	TextureAtCorner( mesh( SHEET ), 1, QVector3D( 0, -256, 0 ), st );
	TextureAtCorner( mesh( SHEET ), 1, QVector3D( 64, -256, 0 ), other );
	Check( "it keeps coordinates", mesh( SHEET ).contains( "uv\t1 " ) && isClose( other[0] - st[0], 2 ) && isClose( panel.valueBoxes[ TEXTURE_WIDTH ]->value(), 32 ) );
	panel.valueBoxes[ TEXTURE_ROTATION ]->setValue( 45 );
	Check( "turn it as well", mesh( SHEET ).contains( "uv\t1 " ) && isClose( panel.valueBoxes[ TEXTURE_ROTATION ]->value(), 45 ) && isClose( panel.valueBoxes[ TEXTURE_HEIGHT ]->value(), 64 ) );
	panel.toolButtons[ TEXTURETOOL_FIT ]->click();
	panel.toolButtons[ TEXTURETOOL_WORLD ]->click();
	Check( "align it to the world", !mesh( SHEET ).contains( "uv" ) );
	while ( text() != before && levelWindow->undoAction->isEnabled() ) {
		undo();
	}

	// painting
	editor->SetMode( SELECT_OBJECTS );
	editor->level->SelectNone();
	key( Qt::Key_X );
	Check( "X starts to paint", editor->paintButton->isChecked() && panel.isVisible() && !editor->meshTools->isVisible() );
	panel.SetMaterial( "textures/dev/green" );
	click( 64, 0, 32 );
	levelSelection_t info;
	editor->level->GetSelection( info );
	Check( "paint a face", materialOf( BOX, frontFace ) == "textures/dev/green" && materialOf( BOX, topFace ) == "textures/dev/gray" && info.num == 0 );
	undo();
	click( 64, 0, 32, Qt::ShiftModifier );
	Check( "paint a whole mesh", materialOf( BOX, frontFace ) == "textures/dev/green" && materialOf( BOX, topFace ) == "textures/dev/green" && mesh( BOX ).count( "material" ) == 1 );
	Check( "it keeps its shape", mesh( BOX ).contains( "shape BoxShape" ) );
	click( 32, -224, 0, Qt::ControlModifier );
	Check( "pick a material", panel.Material() == "textures/dev/gray" );
	undo();
	Check( "picking is no step", text() == before );
	click( 64, 0, 32 );
	click( 160, 32, 32, Qt::AltModifier );
	Check( "go on to another mesh that is turned", continues( BOX, frontFace, TURNED, frontFace, QVector3D( 128, 0, 0 ), QVector3D( 128, 0, 64 ) ) );
	click( 164, 82, 64, Qt::AltModifier );
	Check( "and from there", continues( TURNED, frontFace, TURNED, topFace, QVector3D( 128, 0, 64 ), QVector3D( 128 + 67.88225f, 67.88225f, 64 ) ) );
	while ( text() != before && levelWindow->undoAction->isEnabled() ) {
		undo();
	}
	click( -224, 32, 64 );
	Check( "not in a prefab", text() == before && editor->hint->text().contains( "Enter" ) );
	editor->window->DrawNow();
	Wait( 100 );

	// from the asset browser
	const asset_t *green = NULL;
	for ( int i = 0; i < window.assets.Num(); i++ ) {
		const asset_t &a = window.assets[i];
		if ( a.type.compare( "material", Qt::CaseInsensitive ) == 0 && a.name == "textures/dev/green" ) {
			green = &a;
		}
	}
	key( Qt::Key_Escape );
	Check( "Escape ends painting", !editor->paintButton->isChecked() && !panel.isVisible() );
	if ( green ) {
		QMimeData data;
		data.setData( idAssetModel::MIME_TYPE, green->Key().toUtf8() );
		const float position[3] = { 64, 0, 32 };
		float x = 0.0f, y = 0.0f;
		editor->level->GetViewPosition( editor->window->View(), position, x, y );
		Check( "a material can be dropped", idLevelEditor::CanDrop( &data ) );
		editor->Drop( &data, editor->window->View(), x, y );
		Check( "onto a whole mesh", materialOf( BOX, topFace ) == "textures/dev/green" );
		undo();
		editor->SetMode( SELECT_FACES );
		editor->Drop( &data, editor->window->View(), x, y );
		Check( "or onto a face", materialOf( BOX, frontFace ) == "textures/dev/green" && materialOf( BOX, topFace ) == "textures/dev/gray" );
	} else {
		Check( "find a material to drop", false );
	}

	// something to look at
	levelWindow->move( 0, 0 );
	editor->SetMode( SELECT_OBJECTS );
	editor->level->SelectNone();
	editor->lightButton->setChecked( false );
	camera.origin[0] = 110.0f;
	camera.origin[1] = -110.0f;
	camera.origin[2] = 140.0f;
	key( Qt::Key_X );
	panel.SetMaterial( "textures/relay/floor" );
	click( 64, 0, 32 );
	click( 160, 32, 32, Qt::AltModifier );
	click( 164, 82, 64, Qt::AltModifier );
	Check( "a material with more than one image", materialOf( TURNED, topFace ) == "textures/relay/floor" );
	key( Qt::Key_Escape );
	editor->SetMode( SELECT_FACES );
	click( 32, 32, 64 );
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_textures.png" ) );
	editor->lightButton->setChecked( true );
}

/*
================
TestLevelMeshTools

What changes the corners, edges and faces of meshes
================
*/
static void TestLevelMeshTools( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString levelFile = content + "/maps/editormesh.level";

	// the second mesh is two boxes with a gap of 64 units between them
	QByteArray two = TestLevelBox( "\t\tid\ta000000000000051\n\t\torigin\t0 512 0\n\t\tmaterial\t1 textures/dev/gray\n", 64, 64, 64 );
	two.chop( 3 );
	for ( const QByteArray &line : TestLevelBox( "", 64, 64, 64 ).split( '\n' ) ) {
		QList<QByteArray> words = line.trimmed().replace( '\t', ' ' ).split( ' ' );
		if ( words[0] == "vertex" ) {
			words[1] = QByteArray::number( words[1].toInt() + 8 );
			words[2] = QByteArray::number( words[2].toInt() + 128 );
		} else if ( words[0] == "face" ) {
			words[1] = QByteArray::number( words[1].toInt() + 6 );
			for ( int i = 11; i < words.size(); i++ ) {
				words[i] = QByteArray::number( words[i].toInt() + 8 );
			}
		} else {
			continue;
		}
		two += "\t\t" + words.join( '\t' ) + '\n';
	}
	two += "\t}\n";
	WriteFile( levelFile, "level {\n\tversion\t1\n\tsettings {\n\t}\n" + TestLevelBox( "\t\tid\ta000000000000050\n\t\torigin\t0 0 0\n\t\tmaterial\t1 textures/dev/gray\n", 64, 64, 64 ) + two + "}\n" );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editormesh.level" );
	Check( "open a level with meshes to change", asset && window.decls->Open( asset_t( *asset ) ) && !window.decls->Windows().isEmpty() );
	idLevelEditor *editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( !editor || !editor->window ) {
		return;
	}
	idAssetWindow *levelWindow = window.decls->Windows().last();
	levelWindow->resize( 1280, 800 );
	for ( int i = 1; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, false );
	}
	Wait( 300 );

	const auto look = [editor]( float x, float y, float z, float pitch, float yaw ) {
		levelView_t &camera = editor->window->view;
		camera.origin[0] = x;
		camera.origin[1] = y;
		camera.origin[2] = z;
		camera.pitch = pitch;
		camera.yaw = yaw;
	};
	const auto text = [editor]() { return editor->Text( 0 ); };
	const auto place = [editor]( float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->window->View(), position, viewX, viewY );
		return QPointF( viewX, viewY );
	};
	const auto pick = [editor, place]( float x, float y, float z, bool add = false ) {
		const QPointF position = place( x, y, z );
		editor->Select( editor->window->View(), position.x(), position.y(), add ? CHANGE_ADD : CHANGE_SELECT, false );
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info.num;
	};
	const auto mouse = [editor]( QEvent::Type type, const QPointF &position, Qt::KeyboardModifiers modifiers ) {
		QMouseEvent event( type, position, position, position, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, modifiers );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	const auto extrude = [mouse, place]( float x1, float y1, float z1, float x2, float y2, float z2 ) {
		mouse( QEvent::MouseButtonPress, place( x1, y1, z1 ), Qt::ShiftModifier );
		mouse( QEvent::MouseMove, place( ( x1 + x2 ) * 0.5f, ( y1 + y2 ) * 0.5f, ( z1 + z2 ) * 0.5f ), Qt::ShiftModifier );
		mouse( QEvent::MouseMove, place( x2, y2, z2 ), Qt::ShiftModifier );
		mouse( QEvent::MouseButtonRelease, place( x2, y2, z2 ), Qt::ShiftModifier );
	};
	const auto key = [editor]( int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		QKeyEvent event( QEvent::KeyPress, code, modifiers );
		QCoreApplication::sendEvent( editor->window, &event );
	};
	// if a mesh is closed, with this volume and number of corners and faces
	const auto isMesh = [text]( const char *id, double expected, int numVerts, int numFaces ) {
		const QByteArray	all = text();
		const int			start = all.lastIndexOf( "mesh {", all.indexOf( id ) );
		const QByteArray	mesh = all.mid( start, all.indexOf( "\n\t}", start ) - start );
		double				volume, size[3];
		const int			numOpen = CheckMesh( mesh, volume, size );
		const bool			result = ( numOpen == 0 && qAbs( volume - expected ) < 1.0 && mesh.count( "vertex" ) == numVerts && mesh.count( "face\t" ) == numFaces );
		if ( !result ) {
			qWarning( "%d open edges, volume %f, %d corners, %d faces", numOpen, volume, (int)mesh.count( "vertex" ), (int)mesh.count( "face\t" ) );
		}
		return result;
	};
	const auto undo = [levelWindow]() { levelWindow->undoAction->trigger(); };
	const char *	box = "a000000000000050";
	const double	cube = 64.0 * 64.0 * 64.0;
	const QByteArray before = text();

	editor->gridBox->setCurrentText( "16" );
	editor->meshTools->widthBox->setValue( 8.0 );
	editor->meshTools->stepsBox->setValue( 1 );
	editor->meshTools->angleBox->setValue( 40.0 );
	look( -120, -120, 180, 45, 45 );

	// faces
	editor->SetMode( SELECT_FACES );
	Check( "the tools for faces are there", editor->meshTools->isVisible() && editor->meshTools->buttons[ MESHTOOL_BRIDGE ]->isEnabled() && !editor->meshTools->buttons[ MESHTOOL_BEVEL ]->isEnabled() );
	pick( 8, 8, 64 );
	extrude( 8, 8, 64, 8, 8, 96 );
	Check( "extrude a face with Shift", isMesh( box, cube * 1.5, 12, 10 ) && selected() == 1 );
	extrude( 8, 8, 96, 8, 8, 112 );
	Check( "and again", isMesh( box, cube * 1.75, 16, 14 ) && selected() == 1 );
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_extrude.png" ) );
	undo();
	Check( "undo keeps the face selected", isMesh( box, cube * 1.5, 12, 10 ) && selected() == 1 );
	undo();
	Check( "undo it all", text() == before && selected() == 1 );
	{
		// two sides would have no area
		const QPointF from = place( 32, 32, 64 ), to = place( 64, 32, 64 );
		editor->level->BeginMove( editor->window->View(), from.x(), from.y(), MOVE_EXTRUDE | MOVE_X );
		editor->level->DragMove( editor->window->View(), to.x(), to.y(), 16 );
		editor->EndMove( "Extrude" );
		Check( "a face can't be extruded sideways", text() == before && selected() == 1 && editor->hint->text().contains( "no area" ) );
	}
	key( Qt::Key_Delete );
	const auto hasOpening = [text]() {
		const QByteArray all = text();
		double volume, size[3];
		return CheckMesh( all.left( all.indexOf( "\n\t}", all.indexOf( "mesh {" ) ) ), volume, size ) == 4;
	};
	Check( "delete a face", hasOpening() && selected() == 0 );

	// edges
	editor->SetMode( SELECT_EDGES );
	pick( 32, 0, 64 );
	key( Qt::Key_P );
	Check( "fill the opening again", isMesh( box, cube, 8, 6 ) && editor->level->GetSelectMode() == SELECT_FACES && selected() == 1 );
	undo();
	editor->SetMode( SELECT_EDGES );
	pick( 32, 0, 64 );
	const QPointF arrow = place( 32, 0, 64 );
	const int axes = editor->level->FindExtrude( editor->window->View(), arrow.x(), arrow.y() );
	Check( "the arrows of an edge can extrude it", ( axes & MOVE_EXTRUDE ) != 0 );
	const QPointF top = place( 32, 0, 80 );
	editor->level->BeginMove( editor->window->View(), arrow.x(), arrow.y(), MOVE_EXTRUDE | MOVE_Z );
	editor->level->DragMove( editor->window->View(), top.x(), top.y(), 16 );
	editor->EndMove( "Extrude" );
	Check( "extrude an open edge", text().count( "vertex" ) == 26 && text().count( "face\t" ) == 18 && selected() == 1 );
	undo();
	undo();
	Check( "and back", text() == before );

	pick( 32, 0, 64 );
	key( Qt::Key_L );
	Check( "bevel an edge", isMesh( box, cube - 64.0 * 32.0, 10, 7 ) && selected() == 2 );
	undo();
	pick( 32, 0, 64 );
	pick( 0, 32, 64, true );
	pick( 32, 64, 64, true );
	pick( 64, 32, 64, true );
	key( Qt::Key_L );
	Check( "bevel all edges of a side", isMesh( box, 64.0 * 64.0 * 56.0 + 8.0 / 3.0 * ( 64.0 * 64.0 + 48.0 * 48.0 + 64.0 * 48.0 ), 12, 10 ) );
	undo();
	editor->meshTools->stepsBox->setValue( 4 );
	pick( 32, 0, 64 );
	key( Qt::Key_L );
	// what the four parts of a quarter circle leave open
	Check( "round an edge", isMesh( box, cube - 64.0 * ( 64.0 - 4.0 * 32.0 * qSin( qDegreesToRadians( 22.5 ) ) ), 16, 10 ) && text().count( "soft\t" ) == 5 );
	undo();
	pick( 32, 0, 64 );
	pick( 0, 32, 64, true );
	pick( 0, 0, 32, true );
	key( Qt::Key_L );
	Check( "round a corner", text().count( "vertex" ) > 40 && text() != before );
	{
		double volume, size[3];
		const QByteArray all = text();
		Check( "which stays closed", CheckMesh( all.left( all.indexOf( "\n\t}", all.indexOf( "mesh {" ) ) ), volume, size ) == 0 && volume < cube && volume > cube * 0.97 );
	}
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_bevel.png" ) );
	undo();
	editor->meshTools->widthBox->setValue( 80.0 );
	pick( 32, 0, 64 );
	key( Qt::Key_L );
	Check( "a bevel that is too wide", text() == before && editor->hint->text().contains( "too wide" ) );
	editor->meshTools->widthBox->setValue( 8.0 );
	editor->meshTools->stepsBox->setValue( 1 );

	pick( 32, 0, 64 );
	key( Qt::Key_S );
	Check( "make an edge soft", text().count( "soft\t" ) == 1 && selected() == 1 );
	key( Qt::Key_S );
	Check( "and hard again", text().count( "soft\t" ) == 0 && selected() == 1 );
	undo();
	undo();

	pick( 32, 0, 64 );
	pick( 32, 64, 64, true );
	key( Qt::Key_V );
	Check( "cut a face between two edges", isMesh( box, cube, 10, 7 ) && selected() == 1 );
	key( Qt::Key_Delete, Qt::ShiftModifier );
	Check( "dissolve that", isMesh( box, cube, 8, 6 ) );
	undo();
	undo();
	pick( 32, 0, 64 );
	key( Qt::Key_Delete, Qt::ShiftModifier );
	Check( "an edge that has to stay", text() == before && !editor->hint->text().isEmpty() );
	key( Qt::Key_M );
	Check( "merge an edge", isMesh( box, cube * 0.75, 7, 6 ) && editor->level->GetSelectMode() == SELECT_CORNERS && selected() == 1 );
	undo();

	// corners
	editor->SetMode( SELECT_CORNERS );
	pick( 0, 0, 64 );
	pick( 64, 64, 64, true );
	key( Qt::Key_V );
	Check( "cut a face between two corners", isMesh( box, cube, 8, 7 ) && selected() == 2 );
	undo();

	// two boxes in one mesh
	const char *boxes = "a000000000000051";
	editor->SetMode( SELECT_FACES );
	look( 96, 300, 32, 0, 60 );
	pick( 128, 544, 32 );
	look( 96, 300, 32, 0, 120 );
	pick( 64, 544, 32, true );
	key( Qt::Key_J );
	Check( "connect two faces", isMesh( boxes, cube * 3.0, 16, 14 ) && selected() == 4 );
	look( -60, 380, 200, 40, 50 );
	editor->window->DrawNow();
	Wait( 100 );
	levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level_bridge.png" ) );
	undo();
	Check( "undo that too", text() == before );
	look( 96, 300, 32, 0, 60 );
	pick( 128, 544, 32 );
	look( 96, 300, 32, 0, 120 );
	pick( 64, 544, 32, true );
	key( Qt::Key_Delete );
	editor->SetMode( SELECT_EDGES );
	look( 96, 300, 32, 0, 60 );
	pick( 128, 512, 32 );
	look( 96, 300, 32, 0, 120 );
	pick( 64, 512, 32, true );
	editor->level->SelectLoop();
	Check( "select the edges of both openings", selected() == 8 );
	key( Qt::Key_J );
	Check( "connect two openings", isMesh( boxes, cube * 3.0, 16, 14 ) );
	for ( int i = 0; i < 20 && levelWindow->undoAction->isEnabled(); i++ ) {
		undo();
	}
	Check( "the level is like before", text() == before );
	levelWindow->close();
}

/*
================
TestLevels
================
*/
static void TestLevels( idEditorWindow &window, const QString &content, const QDir &pictures ) {
	const QString		levelFile = content + "/maps/editortest.level";
	const QString		crateFile = content + "/prefabs/editorcrate.prefab";
	const QByteArray	levelText = "level {\n\tversion\t1\n\tsettings {\n\t\tenvironment\trelay\n\t}\n\t// the ground\n"
			+ TestLevelBox( "\t\torigin -256   -256 -16 // low\n\t\tmaterial\t1 textures/relay/floor\n", 512, 512, 16 )
			+ "\tprefab crate_1 {\n\t\tid\ta000000000000001\n\t\torigin\t128 0 0 // left\n\t\tsource\tprefabs/editorcrate\n\t}\n"
			"\tprefab crate_2 { source prefabs/editorcrate\n\t\torigin\t-128 0 0\n\t\tangle\t90 }\n"
			"\tentity lamp {\n\t\tid\ta000000000000003\n\t\tclassname\tlight_point\n\t\torigin\t0 160 160\n\t\tbrightness\t10000\n\t\tradius\t800\n\t}\n"
			"\tentity zone {\n\t\tid\ta000000000000004\n\t\tclassname\ttrigger_multiple\n\t\tvolume {\n\t\t\tid\ta000000000000005\n\t\t\tmaterial\ttextures/common/trigger\n"
			"\t\t\tside\t1 0 0 -32\n\t\t\tside\t-1 0 0 -32\n\t\t\tside\t0 1 0 180\n\t\t\tside\t0 -1 0 -244\n\t\t\tside\t0 0 1 -64\n\t\t\tside\t0 0 -1 0\n\t\t}\n\t}\n}\n";
	const QByteArray	crateText = "prefab editorcrate {\n\tversion\t1\n" + TestLevelBox( "\t\tid\ta000000000000006\n\t\torigin\t-32 -32 0\n\t\tmaterial\t1 textures/relay/metal\n", 64, 64, 64 ) + "}\n";
	const auto			oldAsk = window.decls->ask;
	int					questions = 0;

	WriteFile( levelFile, levelText );
	WriteFile( crateFile, crateText );
	window.Refresh();
	const asset_t *asset = FindAsset( window.assets, "Level", "editortest.level" );
	if ( asset ) {
		window.browser->onOpen( asset_t( *asset ) );
	}
	idAssetWindow *levelWindow = window.decls->Windows().isEmpty() ? NULL : window.decls->Windows().last();
	idLevelEditor *editor = levelWindow ? dynamic_cast<idLevelEditor *>( levelWindow->Editor() ) : NULL;
	Check( "open a level", editor && editor->level && editor->level->NumFiles() == 2 && editor->isVisible() );
	if ( !editor ) {
		return;
	}
	Check( "it has a window of its own", window.browser->isVisible() && levelWindow->isVisible() && !levelWindow->isWindowModified() && window.decls->Active() != editor );
	Check( "opening it again shows the same window", asset && window.decls->Open( asset_t( *asset ) ) && window.decls->Windows().size() == 1 );
	levelWindow->resize( 1200, 760 );
	for ( int i = 0; i < NUM_LEVELVIEWS; i++ ) {
		editor->ShowView( i, true );
	}
	Wait( 700 );

	const auto text = [editor]( int file ) {
		int length;
		const char *start = editor->level->GetFileText( file, length );
		return QByteArray( start, length );
	};
	const auto target = [editor]( int view ) { return view == LEVELVIEW_3D ? static_cast<QObject *>( editor->window ) : static_cast<QObject *>( editor->views[ view ]->Widget() ); };
	const auto place = [editor]( int view, float x, float y, float z ) {
		const float position[3] = { x, y, z };
		float viewX = 0.0f, viewY = 0.0f;
		editor->level->GetViewPosition( editor->views[ view ]->View(), position, viewX, viewY );
		return QPointF( viewX, viewY );
	};
	const auto mouse = [target]( int view, QEvent::Type type, const QPointF &position, Qt::KeyboardModifiers modifiers = Qt::NoModifier, Qt::MouseButton button = Qt::LeftButton ) {
		const bool move = ( type == QEvent::MouseMove );
		QMouseEvent event( type, position, position, position, move ? Qt::NoButton : button, type == QEvent::MouseButtonRelease ? Qt::NoButton : button, modifiers );
		QCoreApplication::sendEvent( target( view ), &event );
	};
	const auto click = [mouse]( int view, const QPointF &position, Qt::KeyboardModifiers modifiers = Qt::NoModifier ) {
		mouse( view, QEvent::MouseButtonPress, position, modifiers );
		mouse( view, QEvent::MouseButtonRelease, position, modifiers );
	};
	const auto doubleClick = [mouse, click]( int view, const QPointF &position ) {
		click( view, position );
		mouse( view, QEvent::MouseButtonDblClick, position );
		mouse( view, QEvent::MouseButtonRelease, position );
	};
	const auto dragTo = [mouse]( int view, const QPointF &from, const QPointF &to, bool release = true ) {
		mouse( view, QEvent::MouseButtonPress, from );
		mouse( view, QEvent::MouseMove, from + ( to - from ) * 0.5 );
		mouse( view, QEvent::MouseMove, to );
		if ( release ) {
			mouse( view, QEvent::MouseButtonRelease, to );
		}
	};
	const auto key = [target]( int view, int code, const QString &letter = QString() ) {
		QKeyEvent event( QEvent::KeyPress, code, Qt::NoModifier, letter );
		QCoreApplication::sendEvent( target( view ), &event );
	};
	const auto selected = [editor]() {
		levelSelection_t info;
		editor->level->GetSelection( info );
		return info;
	};
	// how many lines are different
	const auto changedLines = []( const QByteArray &before, const QByteArray &after ) {
		const QList<QByteArray> a = before.split( '\n' );
		const QList<QByteArray> b = after.split( '\n' );
		int num = qAbs( a.size() - b.size() );
		for ( int i = 0; i < qMin( a.size(), b.size() ); i++ ) {
			num += ( a[i] != b[i] );
		}
		return num;
	};
	const auto picture = [&editor, &pictures]( const char *name ) {
		if ( !editor->window || !editor->window->DrawNow() ) {
			return QImage();
		}
		const QSize size = editor->window->PixelSize();
		QImage image( size, QImage::Format_RGBX8888 );
		viewportEngine->ReadPicture( size.width(), size.height(), image.bits() );
		// it starts at the bottom
		image = image.transformed( QTransform::fromScale( 1.0, -1.0 ) ).convertToFormat( QImage::Format_RGB32 );
		image.save( pictures.filePath( QString( name ) + ".png" ) );
		return image;
	};
	const auto setView = [editor]( int view ) {
		levelView_t &v = editor->views[ view ]->view;
		editor->views[ view ]->View();
		v.origin[0] = v.origin[1] = v.origin[2] = 0.0f;
		v.scale = qMin( v.width, v.height ) / 620.0f;
	};
	for ( int i = LEVELVIEW_TOP; i < NUM_LEVELVIEWS; i++ ) {
		setView( i );
	}
	editor->snapButton->setChecked( true );
	editor->gridBox->setCurrentIndex( editor->gridBox->findText( "16" ) );
	key( LEVELVIEW_TOP, Qt::Key_BracketLeft );
	Check( "[ makes the grid smaller", editor->Grid() == 8.0f );
	key( LEVELVIEW_TOP, Qt::Key_BracketRight );

	// the debug overlay
	const QImage withoutStats = picture( "level_without_stats" );
	if ( !withoutStats.isNull() ) {
		const QRect corner( withoutStats.width() * 2 / 3, 0, withoutStats.width() / 3, withoutStats.height() / 4 );
		// the 3D view draws the frames after the first one by itself
		const auto wait = []( bool shows ) {
			QElapsedTimer time;
			time.start();
			while ( time.elapsed() < 60000 && levelEngine->ShowsStats() != shows ) {
				QCoreApplication::processEvents( QEventLoop::AllEvents, 20 );
			}
			return levelEngine->ShowsStats() == shows;
		};
		editorEngine->ExecuteCommand( "stat fps" );
		idEngineWindow::DrawAllSoon();
		Check( "stat fps shows the frame rate in the 3D view", wait( true ) && picture( "level_stats" ).copy( corner ) != withoutStats.copy( corner ) );
		editorEngine->ExecuteCommand( "stat fps" );
		Check( "and it goes away again", wait( false ) && picture( "level_no_stats" ).copy( corner ) == withoutStats.copy( corner ) );
		editorEngine->ExecuteCommand( "stat unit gpu cpu" );
		idEngineWindow::DrawAllSoon();
		// it has no numbers at first
		bool showsProfiler = false;
		QElapsedTimer profilerTime;
		profilerTime.start();
		while ( !showsProfiler && profilerTime.elapsed() < 60000 ) {
			QCoreApplication::processEvents( QEventLoop::AllEvents, 100 );
			showsProfiler = picture( "level_profiler" ).copy( corner ) != withoutStats.copy( corner );
		}
		Check( "stat unit, gpu and cpu show the profiler there", showsProfiler && levelEngine->ShowsStats() );
		editorEngine->ExecuteCommand( "stat none" );
		Check( "and it goes away too", wait( false ) && picture( "level_no_stats" ).copy( corner ) == withoutStats.copy( corner ) );
	}

	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 160, 10, 0 ) );
	Check( "select a prefab in the top view", selected().num == 1 && editor->status->text().startsWith( "prefab crate_1" ) && selected().mins[0] == 96.0f && selected().maxs[2] == 64.0f );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -160, 10, 0 ), Qt::ShiftModifier );
	Check( "Shift adds another one", selected().num == 2 );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 160, 10, 0 ), Qt::ControlModifier );
	Check( "Ctrl removes one", selected().num == 1 && editor->status->text().startsWith( "prefab crate_2" ) );
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -200, 60, 0 ), place( LEVELVIEW_TOP, 200, -60, 0 ) );
	Check( "drag a rectangle around two", selected().num == 2 );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 80, -100, 0 ) );
	Check( "a click on nothing clears the selection", selected().num == 0 );

	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 160, 10, 0 ), place( LEVELVIEW_TOP, 197, 13, 0 ), false );
	Check( "nothing changes before the button is released", text( 0 ) == levelText && selected().mins[0] == 128.0f );
	key( LEVELVIEW_TOP, Qt::Key_Escape );
	mouse( LEVELVIEW_TOP, QEvent::MouseButtonRelease, place( LEVELVIEW_TOP, 197, 13, 0 ) );
	Check( "Escape cancels a move", text( 0 ) == levelText && selected().mins[0] == 96.0f && !editor->IsModified() );
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 160, 10, 0 ), place( LEVELVIEW_TOP, 197, 13, 0 ) );
	Check( "drag it along the grid", text( 0 ).contains( "\t\torigin\t160 0 0 // left\n" ) && editor->IsModified() && editor->Undo().count() == 1 );
	Check( "what has no id gets one", text( 0 ).count( "\tid\t" ) == 6 && text( 0 ).contains( "\t\torigin -256   -256 -16 // low\n" ) && text( 0 ).contains( "// the ground" ) );
	const QByteArray moved = text( 0 );
	levelWindow->undoAction->trigger();
	Check( "undo brings the old text back", text( 0 ) == levelText && selected().num == 1 && selected().mins[0] == 96.0f && !editor->IsModified() );
	levelWindow->redoAction->trigger();
	Check( "redo", text( 0 ) == moved && selected().mins[0] == 128.0f );
	Check( "save", window.decls->Save( editor ) && !editor->IsModified() && ReadFile( levelFile ) == moved && ReadFile( crateFile ) == crateText );

	key( LEVELVIEW_FRONT, Qt::Key_Up );
	Check( "an arrow key moves by a step", changedLines( moved, text( 0 ) ) == 1 && text( 0 ).contains( "origin\t160 0 16 // left" ) );
	levelWindow->undoAction->trigger();

	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 32, -230, 0 ) );
	Check( "select an entity by its volume", editor->status->text().startsWith( "entity zone (trigger_multiple)" ) );
	key( LEVELVIEW_TOP, Qt::Key_4, "4" );
	Check( "the volume of the entity", selected().num == 1 && editor->modeButtons[ SELECT_MESHES ]->isChecked() );
	key( LEVELVIEW_TOP, Qt::Key_Right );
	Check( "moving a volume changes its sides", changedLines( moved, text( 0 ) ) == 2 && text( 0 ).contains( "side\t1 0 0 -48\n" ) && text( 0 ).contains( "side\t-1 0 0 -16\n" ) );
	levelWindow->undoAction->trigger();

	// inside of a prefab that is turned by 90 degrees
	key( LEVELVIEW_TOP, Qt::Key_5, "5" );
	doubleClick( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -160, 10, 0 ) );
	Check( "a double-click goes into a prefab", editor->path.size() == 2 && editor->path.last()->text().contains( "crate_2" ) && editor->level->NumCopies() == 2 );
	Check( "without changing all copies", editor->level->IsOverriding() );
	key( LEVELVIEW_TOP, Qt::Key_O );
	key( LEVELVIEW_TOP, Qt::Key_1, "1" );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -96, 32, 0 ) );
	Check( "a corner in the top view is the one below it too", selected().num == 2 );
	dragTo( LEVELVIEW_TOP, place( LEVELVIEW_TOP, -96, 32, 0 ), place( LEVELVIEW_TOP, -64, 32, 0 ) );
	// x in the level is -y in the prefab
	Check( "move corners in a turned prefab", text( 0 ) == moved && changedLines( crateText, text( 1 ) ) == 2 && text( 1 ).contains( " 64 -32 64\n" ) && text( 1 ).contains( " 64 -32 0\n" ) );
	key( LEVELVIEW_TOP, Qt::Key_3, "3" );
	Check( "corners become the faces between them", selected().num == 0 );
	key( LEVELVIEW_TOP, Qt::Key_1, "1" );
	editor->level->SelectAll();
	key( LEVELVIEW_TOP, Qt::Key_2, "2" );
	Check( "all corners become all edges", selected().num == 12 );
	const QByteArray changedCrate = text( 1 );
	editor->SelectionChanged();
	Wait( 100 );
	levelWindow->grab().save( pictures.filePath( "level_prefab.png" ) );
	picture( "level_prefab_3d" );
	key( LEVELVIEW_TOP, Qt::Key_Escape );
	key( LEVELVIEW_TOP, Qt::Key_Escape );
	Check( "Escape goes back to the level", editor->path.size() == 1 && editor->level->NumOpenPrefabs() == 1 );
	Check( "saving only writes the prefab", window.decls->Save( editor ) && ReadFile( crateFile ) == changedCrate && ReadFile( levelFile ) == moved );
	key( LEVELVIEW_TOP, Qt::Key_5, "5" );

	// another program changes a file
	WriteFile( crateFile, crateText );
	window.Refresh();
	Check( "a prefab that another program changed", text( 1 ) == crateText && !editor->IsModified() );
	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 192, 10, 0 ) );
	key( LEVELVIEW_TOP, Qt::Key_Right );
	WriteFile( levelFile, levelText );
	window.Refresh();
	Check( "changes that aren't saved stay in a level", editor->IsModified() && text( 0 ).contains( "origin\t176 0 0" ) );
	window.decls->ask = [&questions]( const QString &, QMessageBox::StandardButtons ) { questions++; return QMessageBox::Cancel; };
	Check( "a conflict in a level asks first", !window.decls->Save( editor ) && questions == 1 && ReadFile( levelFile ) == levelText );
	window.decls->ask = [&questions]( const QString &, QMessageBox::StandardButtons ) { questions++; return QMessageBox::Save; };
	Check( "and overwrites it if the user wants that", window.decls->Save( editor ) && questions == 2 && ReadFile( levelFile ).contains( "origin\t176 0 0" ) );
	WriteFile( crateFile, "prefab editorcrate { broken" );
	window.Refresh();
	Check( "a file with an error keeps the last version", text( 1 ) == crateText && !editor->IsModified() );
	WriteFile( crateFile, crateText );
	window.Refresh();
	window.decls->ask = oldAsk;

	if ( editor->window ) {
		levelView_t &view = editor->window->view;

		editor->level->SelectNone();
		view.origin[0] = -300.0f;
		view.origin[1] = -300.0f;
		view.origin[2] = 330.0f;
		view.pitch = 38.0f;
		view.yaw = 45.0f;
		editor->window->View();
		editor->lightButton->setChecked( false );
		Check( "the camera's light shows the level", IsLit( picture( "level_camera_light" ), 0.25 ) );
		editor->lightButton->setChecked( true );
		Check( "the 3D view shows the level", IsLit( picture( "level_3d" ), 0.05 ) );
		key( LEVELVIEW_3D, Qt::Key_3, "3" );
		// between the lines of the grid
		const QPoint onFace = ( place( LEVELVIEW_3D, -40, -104, 0 ) * editor->window->devicePixelRatio() ).toPoint();
		editor->level->ClearHover();
		const QColor unselected = picture( "level_unselected" ).pixelColor( onFace );
		click( LEVELVIEW_3D, place( LEVELVIEW_3D, 0, -100, 0 ) );
		Check( "select a face in the 3D view", selected().num == 1 && selected().mins[2] == 0.0f && selected().maxs[2] == 0.0f && editor->status->text().contains( "textures/relay/floor" ) );
		const QColor faceColor = picture( "level_selected_face" ).pixelColor( onFace );
		Check( "a selected face is orange", faceColor.red() - faceColor.blue() > unselected.red() - unselected.blue() + 20 );
		const QByteArray before = text( 0 );
		// the handle that goes up from the middle
		const QPointF middle = place( LEVELVIEW_3D, 0, 0, 0 );
		const QPointF up = place( LEVELVIEW_3D, 0, 0, 30 );
		dragTo( LEVELVIEW_3D, up, up + ( place( LEVELVIEW_3D, 0, 0, 64 ) - middle ), false );
		picture( "level_move_face" );
		mouse( LEVELVIEW_3D, QEvent::MouseButtonRelease, up + ( place( LEVELVIEW_3D, 0, 0, 64 ) - middle ) );
		Check( "drag a face up", selected().mins[2] == selected().maxs[2] && selected().mins[2] >= 48.0f && selected().mins[2] <= 80.0f && changedLines( before, text( 0 ) ) == 4 );
		levelWindow->undoAction->trigger();
		click( LEVELVIEW_3D, place( LEVELVIEW_3D, 176, 0, 64 ) );
		Check( "what is in a prefab isn't selected from outside", !editor->level->Select( editor->window->View(), place( LEVELVIEW_3D, 176, 0, 64 ).x(), place( LEVELVIEW_3D, 176, 0, 64 ).y(), CHANGE_SELECT, false ) );
		key( LEVELVIEW_3D, Qt::Key_5, "5" );
		click( LEVELVIEW_3D, place( LEVELVIEW_3D, 176, 0, 64 ) );
		Check( "but the prefab is", editor->status->text().startsWith( "prefab crate_1" ) );
		picture( "level_selected" );

		// look around and fly
		mouse( LEVELVIEW_3D, QEvent::MouseButtonPress, QPointF( 50, 50 ), Qt::NoModifier, Qt::RightButton );
		mouse( LEVELVIEW_3D, QEvent::MouseMove, QPointF( 70, 40 ), Qt::NoModifier, Qt::RightButton );
		Check( "the right button turns the camera", view.yaw < 45.0f && view.pitch < 38.0f );
		key( LEVELVIEW_3D, Qt::Key_W, "w" );
		Wait( 200 );
		mouse( LEVELVIEW_3D, QEvent::MouseButtonRelease, QPointF( 70, 40 ), Qt::NoModifier, Qt::RightButton );
		Check( "W flies forward", view.origin[0] > -300.0f && view.origin[2] < 330.0f );
		const float stopped = view.origin[0];
		Wait( 100 );
		Check( "and only while the button is down", view.origin[0] == stopped );
	}

	click( LEVELVIEW_TOP, place( LEVELVIEW_TOP, 208, 10, 0 ) );
	key( LEVELVIEW_TOP, Qt::Key_F, "f" );
	Wait( 100 );
	const QPointF corner = place( LEVELVIEW_TOP, 208, 32, 0 );
	Check( "F shows the selection", corner.x() > 0 && corner.y() > 0 && corner.x() < editor->views[ LEVELVIEW_TOP ]->view.width && editor->views[ LEVELVIEW_TOP ]->view.scale > 1.0f );

	// closing with changes
	key( LEVELVIEW_TOP, Qt::Key_Right );
	Check( "the title shows what isn't saved", levelWindow->isWindowModified() && levelWindow->windowTitle().startsWith( "editortest.level" ) );
	questions = 0;
	window.decls->ask = [&questions]( const QString &, QMessageBox::StandardButtons ) { questions++; return QMessageBox::Cancel; };
	levelWindow->close();
	Check( "a window with changes asks before it closes", questions == 1 && levelWindow->isVisible() && window.decls->Windows().size() == 1 );
	Check( "and so does the main window", !window.decls->CanClose() && questions == 2 );
	window.decls->ask = []( const QString &, QMessageBox::StandardButtons ) { return QMessageBox::Discard; };
	// small enough for the screens of the build machines, because Qt makes a window smaller that doesn't fit
	levelWindow->resize( 800, 480 );
	levelWindow->move( levelWindow->screen()->availableGeometry().topLeft() + QPoint( 40, 60 ) );
	Wait( 200 );
	const QSize size = levelWindow->size();
	levelWindow->close();
	Check( "close the level", window.decls->Windows().isEmpty() && !window.decls->IsModified() );
	window.decls->ask = oldAsk;

	// one that is really used
	asset = FindAsset( window.assets, "Level", "relay.level" );
	if ( !asset ) {
		asset = FindAsset( window.assets, "Level", "station.level" );
	}
	Check( "open the level of the sample", asset && window.decls->Open( asset_t( *asset ) ) && window.decls->Windows().size() == 1 );
	editor = window.decls->Windows().isEmpty() ? NULL : dynamic_cast<idLevelEditor *>( window.decls->Windows().last()->Editor() );
	if ( editor ) {
		levelWindow = window.decls->Windows().last();
		Wait( 700 );
		Check( "the next window has the same size", levelWindow->size() == size );
		const float wide = editor->views[ LEVELVIEW_TOP ]->view.scale;
		editor->ShowView( LEVELVIEW_FRONT, false );
		editor->ShowView( LEVELVIEW_SIDE, false );
		Wait( 300 );
		Check( "a view shows the whole level again when it gets larger", editor->views[ LEVELVIEW_TOP ]->view.scale > wide * 1.2f );
		editor->ShowView( LEVELVIEW_FRONT, true );
		editor->ShowView( LEVELVIEW_SIDE, true );
		Wait( 300 );
		levelWindow->screen()->grabWindow( levelWindow->winId() ).save( pictures.filePath( "level.png" ) );
		if ( editor->window ) {
			Check( "the sample is drawn from the player's place", IsLit( picture( "level_sample" ), 0.05 ) );
		}
		window.decls->Close( editor );
	}
	QFile::remove( levelFile );
	QFile::remove( crateFile );
	window.Refresh();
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
	TestForm( window, content );
	TestText( window, content );
	QFile::remove( content + "/decls/weapons/rifle.decl" );
	window.Refresh();
	TestBrowser( window, pictures );
	TestNewDecls( window, content, pictures );
	TestFlags( window, pictures );
	TestReferences( window, content, pictures );

	TestTables( window, content, pictures );
	TestLevels( window, content, pictures );
	TestLevelCreate( window, content, pictures );
	TestLevelPrefabs( window, content, pictures );
	TestLevelSpecial( window, content, pictures );
	TestLevelLights( window, content, pictures );
	TestLevelTransform( window, content, pictures );
	TestLevelClip( window, content, pictures );
	TestLevelMeshTools( window, content, pictures );
	TestLevelTextures( window, content, pictures );
	TestLevelCheck( window, content, pictures );
	TestLevelLayers( window, content, pictures );
	TestConsole( window, pictures );
	Check( "the engine still runs", !editorEngine->HasFailed() );
	return testPassed;
}
