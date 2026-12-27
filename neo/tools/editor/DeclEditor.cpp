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

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtGui/QFontDatabase>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/DeclEditor.h"
#include "tools/editor/EditorEngine.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

/*
===============================================================================

	idDeclEditor

===============================================================================
*/

/*
================
PathToData

A tree item keeps the way to its block as text
================
*/
static QString PathToData( const blockPath_t &path ) {
	QStringList parts;

	for ( const int index : path ) {
		parts.append( QString::number( index ) );
	}
	return parts.join( '/' );
}

/*
================
DataToPath
================
*/
static blockPath_t DataToPath( const QString &data ) {
	blockPath_t path;

	for ( const QString &part : data.split( '/', Qt::SkipEmptyParts ) ) {
		path.append( part.toInt() );
	}
	return path;
}

/*
================
idDeclEditor::idDeclEditor
================
*/
idDeclEditor::idDeclEditor( const asset_t &asset, idAssetPicker *picker ) : document( asset ), hasForm( false ), updating( false ) {
	const auto readOnly = []( const QString &name ) {
		QLineEdit *field = new QLineEdit;
		QPalette faint;
		faint.setColor( QPalette::Text, idEditorStyle::Color( COLOR_TEXT_DISABLED ) );
		field->setPalette( faint );
		field->setReadOnly( true );
		field->setFocusPolicy( Qt::ClickFocus );
		field->setAccessibleName( name );
		return field;
	};
	nameField = readOnly( "Name" );
	fileField = readOnly( "File" );
	note = new QLabel( "This decl comes with the engine. Saving puts a copy of its file into the project." );
	note->setWordWrap( true );
	status = new QLabel;
	status->setTextFormat( Qt::PlainText );
	status->setTextInteractionFlags( Qt::TextSelectableByMouse );

	QButtonGroup *modes = new QButtonGroup( this );
	const auto mode = [this, modes]( const QString &name, bool showText ) {
		QToolButton *button = new QToolButton;
		button->setText( name );
		button->setCheckable( true );
		modes->addButton( button );
		connect( button, &QToolButton::clicked, this, [this, showText]() { ShowText( showText ); } );
		return button;
	};
	formButton = mode( "Form", false );
	textButton = mode( "Text", true );

	QHBoxLayout *nameLine = new QHBoxLayout;
	nameLine->setSpacing( 3 );
	nameLine->addWidget( nameField, 1 );
	nameLine->addWidget( formButton );
	nameLine->addWidget( textButton );
	header = new QFormLayout;
	header->setFieldGrowthPolicy( QFormLayout::AllNonFixedFieldsGrow );
	header->addRow( "Name", nameLine );
	if ( asset.type.compare( "entityDef", Qt::CaseInsensitive ) != 0 ) {
		// the type decides it. An entityDef has a list instead
		QLineEdit *classField = readOnly( "Class" );
		classField->setText( asset.type );
		header->addRow( "Class", classField );
	}
	header->addRow( "File", fileField );

	errorLabel = new QLabel;
	errorLabel->setTextFormat( Qt::PlainText );
	errorLabel->setWordWrap( true );
	QPalette red = errorLabel->palette();
	red.setColor( QPalette::WindowText, idEditorStyle::Color( COLOR_ERROR ) );
	errorLabel->setPalette( red );

	form = new idDeclForm( document, picker, header );
	form->onSelect = [this]( const QString &key, const QString &path ) {
		status->setText( QString( "Property: Name = '%1' Path = '%2'" ).arg( key, path ) );
	};
	text = new QPlainTextEdit;
	text->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
	text->setTabStopDistance( text->fontMetrics().horizontalAdvance( ' ' ) * 4 );
	text->setLineWrapMode( QPlainTextEdit::NoWrap );
	text->setAccessibleName( "Text of the decl" );
	// the document has the only list of steps
	text->setUndoRedoEnabled( false );
	text->installEventFilter( this );

	CreateBlockPanel();
	QSplitter *splitter = new QSplitter( Qt::Vertical );
	splitter->addWidget( blockPanel );
	splitter->addWidget( form );
	splitter->setStretchFactor( 0, 1 );
	splitter->setStretchFactor( 1, 3 );
	splitter->setChildrenCollapsible( false );

	pages = new QStackedWidget;
	pages->addWidget( splitter );
	pages->addWidget( text );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addLayout( header );
	layout->addWidget( note );
	layout->addWidget( errorLabel );
	layout->addWidget( pages, 1 );
	layout->addWidget( status );

	connect( text, &QPlainTextEdit::textChanged, this, [this]() {
		if ( !updating ) {
			document.SetText( text->toPlainText().toUtf8(), "Typing", true );
		}
	} );
	// these come after the text has changed
	const auto changed = [this]() {
		if ( onChanged ) {
			onChanged();
		}
	};
	connect( &document.undo, &QUndoStack::indexChanged, this, changed );
	connect( &document.undo, &QUndoStack::cleanChanged, this, changed );
	document.onChanged = [this]() { Changed(); };
}

/*
================
idDeclEditor::~idDeclEditor
================
*/
idDeclEditor::~idDeclEditor() {
	// clearing the steps would still report changes
	onChanged = NULL;
	document.onChanged = NULL;
}

/*
================
idDeclEditor::CreateBlockPanel
================
*/
void idDeclEditor::CreateBlockPanel() {
	blockPanel = new QWidget;
	tree = new QTreeWidget;
	tree->setHeaderHidden( true );
	tree->setMinimumHeight( 70 );
	tree->setAccessibleName( "Blocks of the decl" );

	const auto button = [this]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		connect( b, &QToolButton::clicked, this, action );
		return b;
	};
	addButton = button( ICON_ADD, "Add a block inside the selected one", [this]() {
		QMenu menu;
		for ( const QString &type : form->BlockTypes() ) {
			menu.addAction( type, this, [this, type]() {
				blockPath_t added = blockPath;
				added.append( document.Block( blockPath )->blocks.size() );
				document.AddBlock( blockPath, type, QString() );
				SelectBlock( added );
			} );
		}
		menu.exec( addButton->mapToGlobal( QPoint( 0, addButton->height() ) ) );
	} );
	duplicateButton = button( ICON_NEW, "Duplicate the block", [this]() {
		blockPath_t copy = blockPath;
		copy.last()++;
		document.DuplicateBlock( blockPath );
		SelectBlock( copy );
	} );
	const auto move = [this]( int direction ) {
		blockPath_t moved = blockPath;
		moved.last() += direction;
		if ( document.MoveBlock( blockPath, direction ) ) {
			SelectBlock( moved );
		}
	};
	upButton = button( ICON_UP, "Move the block up", [move]() { move( -1 ); } );
	downButton = button( ICON_DOWN, "Move the block down", [move]() { move( 1 ); } );
	removeButton = button( ICON_REMOVE, "Remove the block", [this]() { document.RemoveBlock( blockPath ); } );

	blockName = new QLineEdit;
	blockName->setPlaceholderText( "Name of the block" );
	blockName->setAccessibleName( "Name of the block" );
	connect( blockName, &QLineEdit::editingFinished, this, [this]() {
		if ( blockName->isModified() ) {
			blockName->setModified( false );
			document.RenameBlock( blockPath, blockName->text().trimmed() );
		}
	} );

	QHBoxLayout *bar = new QHBoxLayout;
	bar->addWidget( addButton );
	bar->addWidget( duplicateButton );
	bar->addWidget( upButton );
	bar->addWidget( downButton );
	bar->addWidget( removeButton );
	bar->addWidget( blockName, 1 );
	QVBoxLayout *layout = new QVBoxLayout( blockPanel );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->addLayout( bar );
	layout->addWidget( tree, 1 );

	connect( tree, &QTreeWidget::currentItemChanged, this, [this]( QTreeWidgetItem *item ) {
		if ( !updating && item ) {
			blockPath = DataToPath( item->data( 0, Qt::UserRole ).toString() );
			form->SetBlock( blockPath );
			UpdateBlockButtons();
		}
	} );
}

/*
================
idDeclEditor::Load
================
*/
bool idDeclEditor::Load() {
	const QString empty = document.Asset().type + " test {\n}\n";

	// checks what the type can do, not what is in this decl
	class idNoVisitor : public idDeclVisitor {
		virtual void BeginBlock( const char *, const char *, int, int, int ) override {}
		virtual void EndBlock() override {}
		virtual void Value( const char *, const char *, int, int, int ) override {}
	} visitor;
	hasForm = editorEngine->ParseDecl( document.Asset().type.toUtf8(), empty.toUtf8(), visitor );
	formButton->setVisible( hasForm );
	textButton->setVisible( hasForm );
	if ( !document.Load() ) {
		return false;
	}
	ShowText( !hasForm || !document.Error().isEmpty() );
	return true;
}

/*
================
idDeclEditor::Refresh
================
*/
void idDeclEditor::Refresh( const asset_t *asset ) {
	document.CheckFile( asset );
	// the fields of the type may be different now
	Changed();
}

/*
================
idDeclEditor::FinishTyping
================
*/
void idDeclEditor::FinishTyping() {
	QPointer<QLineEdit> edit = qobject_cast<QLineEdit *>( QApplication::focusWidget() );

	if ( edit && isAncestorOf( edit ) && edit->isModified() ) {
		edit->clearFocus();
		if ( edit && edit->isVisible() ) {
			edit->setFocus();
		}
	}
}

/*
================
idDeclEditor::ShowText
================
*/
void idDeclEditor::ShowText( bool show ) {
	formButton->setChecked( !show );
	textButton->setChecked( show );
	pages->setCurrentIndex( show ? 1 : 0 );
	form->ShowHeader( !show );
	Changed();
}

/*
================
idDeclEditor::Changed
================
*/
void idDeclEditor::Changed() {
	// only what can be seen, the other one is brought up to date when it's shown
	if ( pages->currentIndex() == 1 ) {
		UpdateText();
	} else if ( document.Error().isEmpty() ) {
		while ( !document.Block( blockPath ) ) {
			blockPath.removeLast();
		}
		form->SetBlock( blockPath );
		UpdateTree();
	}
	// materials don't have the common format, so there is nothing to say about them until they are saved
	const bool error = hasForm && !document.Error().isEmpty();
	errorLabel->setText( error ? document.Error() : QString() );
	errorLabel->setVisible( error );
	pages->widget( 0 )->setEnabled( !error );
	UpdateHeader();
	if ( onChanged ) {
		onChanged();
	}
}

/*
================
idDeclEditor::UpdateHeader
================
*/
void idDeclEditor::UpdateHeader() {
	const asset_t &asset = document.Asset();

	const auto show = []( QLineEdit *field, const QString &value ) {
		if ( field->text() != value ) {
			field->setText( value );
			field->setCursorPosition( 0 );
			field->setToolTip( value );
		}
	};
	show( nameField, asset.name );
	show( fileField, asset.file );
	note->setVisible( asset.root == ROOT_ENGINE );
	if ( status->text().isEmpty() || pages->currentIndex() == 1 ) {
		status->setText( QString( "Decl: %1:%2" ).arg( asset.type, asset.name ) );
	}
}

/*
================
idDeclEditor::AddTreeItems
================
*/
void idDeclEditor::AddTreeItems( QTreeWidgetItem *parent, const docBlock_t &block, const blockPath_t &path ) {
	parent->setText( 0, block.name.isEmpty() ? block.type : block.type + ' ' + block.name );
	parent->setData( 0, Qt::UserRole, PathToData( path ) );
	for ( int i = 0; i < (int)block.blocks.size(); i++ ) {
		blockPath_t child = path;
		child.append( i );
		AddTreeItems( new QTreeWidgetItem( parent ), block.blocks[ i ], child );
	}
}

/*
================
idDeclEditor::UpdateTree
================
*/
void idDeclEditor::UpdateTree() {
	const docBlock_t &root = document.Root();

	blockPanel->setVisible( !root.blocks.empty() || !blockPath.isEmpty() || !form->BlockTypes().isEmpty() );
	updating = true;
	tree->clear();
	AddTreeItems( new QTreeWidgetItem( tree ), root, blockPath_t() );
	tree->expandAll();
	QTreeWidgetItem *item = tree->topLevelItem( 0 );
	for ( const int index : blockPath ) {
		item = item->child( index );
	}
	tree->setCurrentItem( item );
	updating = false;
	UpdateBlockButtons();
}

/*
================
idDeclEditor::UpdateBlockButtons
================
*/
void idDeclEditor::UpdateBlockButtons() {
	const docBlock_t *	block = document.Block( blockPath );
	const bool			child = block && !blockPath.isEmpty();
	const int			siblings = child ? (int)document.Block( blockPath.mid( 0, blockPath.size() - 1 ) )->blocks.size() : 0;

	addButton->setEnabled( !form->BlockTypes().isEmpty() );
	duplicateButton->setEnabled( child );
	upButton->setEnabled( child && blockPath.last() > 0 );
	downButton->setEnabled( child && blockPath.last() < siblings - 1 );
	removeButton->setEnabled( child );
	blockName->setEnabled( child );
	const QString name = child ? block->name : QString();
	if ( blockName->text() != name ) {
		blockName->setText( name );
	}
}

/*
================
idDeclEditor::SelectBlock
================
*/
void idDeclEditor::SelectBlock( const blockPath_t &path ) {
	if ( document.Block( path ) ) {
		blockPath = path;
		form->SetBlock( blockPath );
		UpdateTree();
	}
}

/*
================
idDeclEditor::UpdateText

Only replaces what is different, so that the cursor and the view stay
================
*/
void idDeclEditor::UpdateText() {
	const QString	before = text->toPlainText();
	const QString	after = QString::fromUtf8( document.Text() );
	int				start = 0;
	int				same = 0;

	if ( before == after ) {
		return;
	}
	while ( start < before.size() && start < after.size() && before[ start ] == after[ start ] ) {
		start++;
	}
	while ( same < before.size() - start && same < after.size() - start && before[ before.size() - 1 - same ] == after[ after.size() - 1 - same ] ) {
		same++;
	}
	updating = true;
	QTextCursor cursor( text->document() );
	cursor.setPosition( start );
	cursor.setPosition( before.size() - same, QTextCursor::KeepAnchor );
	cursor.insertText( after.mid( start, after.size() - same - start ) );
	if ( !before.isEmpty() ) {
		text->setTextCursor( cursor );
	} else {
		text->moveCursor( QTextCursor::Start );
	}
	updating = false;
}

/*
================
idDeclEditor::eventFilter
================
*/
bool idDeclEditor::eventFilter( QObject *object, QEvent *event ) {
	if ( object == text && event->type() == QEvent::ShortcutOverride ) {
		// these belong to the menu of the window
		const QKeyEvent *key = static_cast<QKeyEvent *>( event );
		if ( key->matches( QKeySequence::Undo ) || key->matches( QKeySequence::Redo ) ) {
			event->ignore();
			return true;
		}
	}
	return QWidget::eventFilter( object, event );
}

/*
===============================================================================

	idDeclPanel

===============================================================================
*/

/*
================
idDeclPanel::idDeclPanel
================
*/
idDeclPanel::idDeclPanel( const idAssetList &assetList, idAssetPicker *assetPicker ) : assets( assetList ), picker( assetPicker ), locked( true ) {
	QLabel *hint = new QLabel( "Double-click a decl in the asset browser to edit it here" );
	hint->setAlignment( Qt::AlignCenter );
	hint->setWordWrap( true );
	hint->setEnabled( false );

	tabs = new QTabWidget;
	tabs->setTabsClosable( true );
	tabs->setMovable( true );
	tabs->setDocumentMode( true );
	tabs->setUsesScrollButtons( true );
	pages = new QStackedWidget;
	pages->addWidget( hint );
	pages->addWidget( tabs );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 0 );
	layout->addWidget( CreateToolBar() );
	layout->addWidget( pages, 1 );
	setMinimumWidth( 260 );
	UpdateToolBar();

	connect( tabs, &QTabWidget::tabCloseRequested, this, [this]( int index ) { Close( Editor( index ) ); } );
	connect( tabs, &QTabWidget::currentChanged, this, [this]() { Changed(); } );
	ask = [this]( const QString &question, QMessageBox::StandardButtons buttons ) {
		return QMessageBox::question( this, "Decl Editor", question, buttons );
	};
}

/*
================
idDeclPanel::CreateToolBar
================
*/
QWidget *idDeclPanel::CreateToolBar() {
	QWidget *bar = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( bar );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->setSpacing( 3 );

	const auto button = [this, layout]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		b->setFocusPolicy( Qt::NoFocus );
		connect( b, &QToolButton::clicked, this, action );
		layout->addWidget( b );
		return b;
	};
	// all steps that can be undone, the last one first
	const auto history = [this]( QToolButton *b, bool undo ) {
		QMenu *menu = new QMenu( b );
		b->setPopupMode( QToolButton::MenuButtonPopup );
		b->setMenu( menu );
		connect( menu, &QMenu::aboutToShow, this, [this, menu, undo]() {
			menu->clear();
			const idDeclEditor *editor = Current();
			if ( !editor ) {
				return;
			}
			const QUndoStack &	steps = editor->document.undo;
			const int			direction = undo ? -1 : 1;
			for ( int i = steps.index() + direction, n = 0; i >= 0 && i <= steps.count() && n < 20; i += direction, n++ ) {
				menu->addAction( steps.text( undo ? i : i - 1 ), this, [this, i]() {
					if ( Current() ) {
						Current()->document.undo.setIndex( i );
					}
				} );
			}
		} );
	};

	openButton = button( ICON_OPEN, "Open a decl", [this]() { OpenWithList(); } );
	QMenu *recent = new QMenu( openButton );
	openButton->setPopupMode( QToolButton::MenuButtonPopup );
	openButton->setMenu( recent );
	connect( recent, &QMenu::aboutToShow, this, [this, recent]() {
		recent->clear();
		for ( const QString &entry : QSettings().value( RecentKey() ).toStringList() ) {
			for ( int i = 0; i < assets.Num(); i++ ) {
				if ( assets[ i ].kind == ASSET_DECL && assets[ i ].type + ' ' + assets[ i ].name == entry ) {
					const asset_t asset = assets[ i ];
					recent->addAction( asset.type + ": " + asset.name, this, [this, asset]() { Open( asset ); } );
					break;
				}
			}
		}
		if ( recent->isEmpty() ) {
			recent->addAction( "No recent decls" )->setEnabled( false );
		}
	} );
	saveButton = button( ICON_SAVE, "Save", [this]() { Save( Current() ); } );
	saveAllButton = button( ICON_SAVE_ALL, "Save all", [this]() { SaveAll(); } );
	showButton = button( ICON_BROWSER, "Show in Asset Browser", [this]() {
		const asset_t &asset = Current()->document.Asset();
		picker->ShowAsset( { QString(), EDITFIELD_DECL, QString(), QString(), { asset.type }, 0.0f, 0.0f, false, QString() }, asset.name );
	} );
	layout->addSpacing( 8 );
	undoButton = button( ICON_UNDO, "Undo", [this]() { Current()->document.undo.undo(); } );
	history( undoButton, true );
	redoButton = button( ICON_REDO, "Redo", [this]() { Current()->document.undo.redo(); } );
	history( redoButton, false );
	layout->addStretch( 1 );
	lockButton = button( ICON_LOCKED, QString(), [this]() { SetLocked( !locked ); } );
	SetLocked( locked );
	return bar;
}

/*
================
idDeclPanel::RecentKey

Every project has its own list
================
*/
QString idDeclPanel::RecentKey() const {
	return "recentDecls/" + QString::fromLatin1( QCryptographicHash::hash( projectContent.toUtf8(), QCryptographicHash::Md5 ).toHex() );
}

/*
================
idDeclPanel::AddRecent
================
*/
void idDeclPanel::AddRecent( const asset_t &asset ) {
	const QString	entry = asset.type + ' ' + asset.name;
	QSettings		settings;
	QStringList		recent = settings.value( RecentKey() ).toStringList();

	recent.removeAll( entry );
	recent.prepend( entry );
	settings.setValue( RecentKey(), recent.mid( 0, 12 ) );
}

/*
================
idDeclPanel::UpdateToolBar
================
*/
void idDeclPanel::UpdateToolBar() {
	const idDeclEditor *editor = Current();

	saveButton->setEnabled( editor && editor->document.IsModified() );
	saveAllButton->setEnabled( IsModified() );
	showButton->setEnabled( editor != NULL );
	undoButton->setEnabled( editor && editor->document.undo.canUndo() );
	redoButton->setEnabled( editor && editor->document.undo.canRedo() );
}

/*
================
idDeclPanel::Changed
================
*/
void idDeclPanel::Changed() {
	UpdateToolBar();
	if ( onChanged ) {
		onChanged();
	}
}

/*
================
idDeclPanel::SetLocked
================
*/
void idDeclPanel::SetLocked( bool lock ) {
	locked = lock;
	lockButton->setIcon( idEditorStyle::Icon( locked ? ICON_LOCKED : ICON_UNLOCKED ) );
	lockButton->setToolTip( locked ? "Locked: every decl opens in a new tab" : "Unlocked: the next decl takes the place of the one in front" );
	lockButton->setAccessibleName( lockButton->toolTip() );
}

/*
================
idDeclPanel::OpenWithList
================
*/
void idDeclPanel::OpenWithList() {
	QList<QStringList> rows;

	if ( popup ) {
		return;
	}
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].kind == ASSET_DECL ) {
			rows.append( { assets[ i ].name, assets[ i ].type, assets[ i ].file } );
		}
	}
	std::sort( rows.begin(), rows.end(), []( const QStringList &a, const QStringList &b ) { return a[0].compare( b[0], Qt::CaseInsensitive ) < 0; } );
	popup = new idListPopup( "Search decls", { "Name", "Type", "File" }, { 170, 90 }, rows, this );
	popup->onPick = [this]( const QStringList &columns ) {
		for ( int i = 0; i < assets.Num(); i++ ) {
			if ( assets[ i ].kind == ASSET_DECL && assets[ i ].name == columns[0] && assets[ i ].type == columns[1] && assets[ i ].file == columns[2] ) {
				Open( asset_t( assets[ i ] ) );
				return;
			}
		}
	};
	popup->ShowAt( openButton );
}

/*
================
idDeclPanel::Editor
================
*/
idDeclEditor *idDeclPanel::Editor( int index ) const {
	return static_cast<idDeclEditor *>( tabs->widget( index ) );
}

/*
================
idDeclPanel::NumOpen
================
*/
int idDeclPanel::NumOpen() const {
	return tabs->count();
}

/*
================
idDeclPanel::Current
================
*/
idDeclEditor *idDeclPanel::Current() const {
	return static_cast<idDeclEditor *>( tabs->currentWidget() );
}

/*
================
idDeclPanel::Open
================
*/
bool idDeclPanel::Open( const asset_t &asset ) {
	for ( int i = 0; i < NumOpen(); i++ ) {
		const asset_t &open = Editor( i )->document.Asset();
		if ( open.type == asset.type && open.name == asset.name ) {
			tabs->setCurrentIndex( i );
			return true;
		}
	}
	idDeclEditor *editor = new idDeclEditor( asset, picker );
	if ( !editor->Load() ) {
		delete editor;
		return false;
	}
	idDeclEditor *before = locked ? NULL : Current();
	if ( before && !Close( before ) ) {
		// the user wants to keep it
		delete editor;
		return true;
	}
	editor->onChanged = [this, editor]() { UpdateTab( editor ); };
	editor->form->onOptions = [this]() {
		for ( int i = 0; i < NumOpen(); i++ ) {
			Editor( i )->form->Rebuild();
		}
	};
	tabs->setCurrentIndex( tabs->addTab( editor, QString() ) );
	AddRecent( editor->document.Asset() );
	pages->setCurrentIndex( 1 );
	UpdateTab( editor );
	return true;
}

/*
================
idDeclPanel::UpdateTab
================
*/
void idDeclPanel::UpdateTab( idDeclEditor *editor ) {
	const int		index = tabs->indexOf( editor );
	const asset_t &	asset = editor->document.Asset();

	if ( index < 0 ) {
		return;
	}
	QString label = asset.name.section( '/', -1 ) + ( editor->document.IsModified() ? "*" : "" );
	tabs->setTabText( index, label.replace( '&', "&&" ) );
	tabs->setTabToolTip( index, asset.type + ' ' + asset.name );
	Changed();
}

/*
================
idDeclPanel::Save
================
*/
bool idDeclPanel::Save( idDeclEditor *editor ) {
	QString error;

	editor->FinishTyping();
	const QString name = editor->document.Asset().name;
	saveResult_t result = editor->document.Save( projectContent, false, error );
	if ( result == SAVE_CONFLICT ) {
		if ( ask( QString( "%1 was changed or removed by another program since it was opened here. Do you want to save your version anyway?" ).arg( name ),
					QMessageBox::Save | QMessageBox::Cancel ) != QMessageBox::Save ) {
			return false;
		}
		result = editor->document.Save( projectContent, true, error );
	}
	if ( result != SAVE_OK ) {
		tabs->setCurrentWidget( editor );
		ask( QString( "%1 can't be saved.\n\n%2" ).arg( name, error ), QMessageBox::Ok );
		return false;
	}
	UpdateTab( editor );
	if ( onSaved ) {
		onSaved();
	}
	return true;
}

/*
================
idDeclPanel::SaveAll
================
*/
bool idDeclPanel::SaveAll() {
	for ( int i = 0; i < NumOpen(); i++ ) {
		Editor( i )->FinishTyping();
		if ( Editor( i )->document.IsModified() && !Save( Editor( i ) ) ) {
			return false;
		}
	}
	return true;
}

/*
================
idDeclPanel::SaveBeforeChanges
================
*/
bool idDeclPanel::SaveBeforeChanges() {
	for ( int i = 0; i < NumOpen(); i++ ) {
		Editor( i )->FinishTyping();
	}
	return !IsModified() || ( ask( "Some open decls have to be saved first. Do you want to save them?", QMessageBox::Save | QMessageBox::Cancel ) == QMessageBox::Save && SaveAll() );
}

/*
================
idDeclPanel::Forget
================
*/
void idDeclPanel::Forget( const asset_t &asset ) {
	for ( int i = NumOpen() - 1; i >= 0; i-- ) {
		const asset_t open = Editor( i )->document.Asset();
		if ( open.type == asset.type && open.name == asset.name ) {
			Close( Editor( i ) );
		}
	}
}

/*
================
idDeclPanel::Close
================
*/
bool idDeclPanel::Close( idDeclEditor *editor ) {
	editor->FinishTyping();
	if ( editor->document.IsModified() ) {
		const QMessageBox::StandardButton answer = ask( QString( "Do you want to save the changes to %1?" ).arg( editor->document.Asset().name ),
														QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel );
		if ( ( answer != QMessageBox::Save && answer != QMessageBox::Discard ) || ( answer == QMessageBox::Save && !Save( editor ) ) ) {
			return false;
		}
	}
	editor->onChanged = NULL;
	tabs->removeTab( tabs->indexOf( editor ) );
	editor->deleteLater();
	pages->setCurrentIndex( NumOpen() > 0 ? 1 : 0 );
	Changed();
	return true;
}

/*
================
idDeclPanel::IsModified
================
*/
bool idDeclPanel::IsModified() const {
	for ( int i = 0; i < NumOpen(); i++ ) {
		if ( Editor( i )->document.IsModified() ) {
			return true;
		}
	}
	return false;
}

/*
================
idDeclPanel::CanClose
================
*/
bool idDeclPanel::CanClose() {
	QStringList names;

	for ( int i = 0; i < NumOpen(); i++ ) {
		Editor( i )->FinishTyping();
		if ( Editor( i )->document.IsModified() ) {
			names.append( Editor( i )->document.Asset().name );
		}
	}
	if ( names.isEmpty() ) {
		return true;
	}
	const QMessageBox::StandardButton answer = ask( QString( "These decls aren't saved. Do you want to save them?\n\n%1" ).arg( names.join( '\n' ) ),
													QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel );
	return answer == QMessageBox::Discard || ( answer == QMessageBox::Save && SaveAll() );
}

/*
================
idDeclPanel::Refresh
================
*/
void idDeclPanel::Refresh() {
	for ( int i = 0; i < NumOpen(); i++ ) {
		const asset_t	open = Editor( i )->document.Asset();
		const asset_t *	now = NULL;
		for ( int j = 0; j < assets.Num() && !now; j++ ) {
			if ( assets[ j ].kind == ASSET_DECL && assets[ j ].type == open.type && assets[ j ].name == open.name ) {
				now = &assets[ j ];
			}
		}
		Editor( i )->Refresh( now );
	}
}

/*
================
idDeclPanel::FileForDecl

The engine only looks for a type in its own folder, so the open one is only used if it's in there
================
*/
QString idDeclPanel::FileForDecl( const QString &type, const QString &name, const QString &openFolder ) {
	static const QRegularExpression	invalid( "[\\\\:*?\"<>|]" );
	const char *					folder;
	const char *					extension;

	if ( !editorEngine->GetDeclFolder( type.toUtf8(), folder, extension ) ) {
		return QString();
	}
	QString start = QString::fromUtf8( folder ) + '/';
	if ( ( openFolder + '/' ).startsWith( start ) ) {
		// the name can have the folders too
		const QString below = ( openFolder + '/' ).mid( start.size() );
		start += name.startsWith( below ) ? QString() : below;
	}
	return start + QString( name ).replace( invalid, "_" ) + QString::fromUtf8( extension );
}

/*
================
idDeclPanel::Create
================
*/
bool idDeclPanel::Create( const QString &type, const QString &name, const QString &file, const QByteArray &copyOf, QString &error ) {
	static const QRegularExpression	space( "\\s" );
	const char *					folder;
	const char *					extension;
	const QString					path = projectContent + '/' + file;

	if ( name.isEmpty() || name.contains( '"' ) || name.contains( '{' ) || name.contains( '}' ) || name.contains( space ) ) {
		error = "The decl needs a name without spaces, quotes or braces.";
		return false;
	}
	if ( editorEngine->GetDeclText( type.toUtf8(), name.toUtf8() ) ) {
		error = QString( "There already is a %1 with the name %2." ).arg( type, name );
		return false;
	}
	if ( !editorEngine->GetDeclFolder( type.toUtf8(), folder, extension ) ) {
		error = QString( "New decls of the type %1 aren't possible." ).arg( type );
		return false;
	}
	const QString folderName = QString::fromUtf8( folder ) + '/';
	const QString extensionName = QString::fromUtf8( extension );
	if ( QDir::cleanPath( file ) != file || !file.startsWith( folderName ) || !file.endsWith( extensionName ) || file.size() <= folderName.size() + extensionName.size() ) {
		error = QString( "The engine only finds this type in %1 files in the folder %2." ).arg( extensionName, folderName );
		return false;
	}
	if ( QFile::exists( path ) ) {
		error = QString( "The file %1 already exists." ).arg( file );
		return false;
	}

	const QByteArray	head = type.toUtf8() + ' ' + editorEngine->FormatWord( name.toUtf8(), false ) + ' ';
	QByteArray			content = head + "{\n}\n";
	if ( !copyOf.isEmpty() ) {
		// from the first brace that isn't in a comment
		static const QRegularExpression body( "\\A(?:\\s+|//[^\\n]*|/\\*.*?\\*/|\"[^\"]*\"|[^\\s{/]+|/)*?(\\{.*)", QRegularExpression::DotMatchesEverythingOption );
		const QRegularExpressionMatch match = body.match( QString::fromUtf8( copyOf ) );
		if ( match.hasMatch() ) {
			content = head + match.captured( 1 ).trimmed().toUtf8() + '\n';
		}
	}
	if ( !editorEngine->CheckDeclText( type.toUtf8(), name.toUtf8(), content ) ) {
		error = QString::fromUtf8( editorEngine->GetError() );
		return false;
	}
	QDir().mkpath( QFileInfo( path ).path() );
	QSaveFile target( path );
	if ( !target.open( QIODevice::WriteOnly ) || target.write( content ) != content.size() || !target.commit() ) {
		error = QString( "%1: %2" ).arg( QDir::toNativeSeparators( path ), target.errorString() );
		return false;
	}
	editorEngine->ReloadDeclFile( file.toUtf8() );
	if ( onSaved ) {
		onSaved();
	}
	for ( int i = 0; i < assets.Num(); i++ ) {
		if ( assets[ i ].kind == ASSET_DECL && assets[ i ].type == type && assets[ i ].name.compare( name, Qt::CaseInsensitive ) == 0 ) {
			return Open( asset_t( assets[ i ] ) );
		}
	}
	error = QString( "%1 was written, but the engine doesn't list the decl." ).arg( file );
	return false;
}

/*
================
idDeclPanel::CreateWithDialog
================
*/
void idDeclPanel::CreateWithDialog( const QString &openFolder, const asset_t *copyOf ) {
	QDialog dialog( window() );
	dialog.setWindowTitle( copyOf ? "Duplicate Decl" : "New Decl" );
	dialog.setMinimumWidth( 440 );

	QComboBox *types = new QComboBox;
	for ( int i = 0; i < editorEngine->NumDeclTypes(); i++ ) {
		const QString typeName = QString::fromUtf8( editorEngine->GetDeclTypeName( i ) );
		if ( !FileForDecl( typeName, QString() ).isEmpty() ) {
			types->addItem( typeName );
		}
	}
	types->model()->sort( 0 );
	types->setPlaceholderText( "Choose a type" );
	types->setCurrentIndex( copyOf ? types->findText( copyOf->type ) : -1 );
	types->setEnabled( !copyOf );
	QLineEdit *name = new QLineEdit( copyOf ? copyOf->name + "_copy" : QString() );
	QLineEdit *file = new QLineEdit;
	file->setPlaceholderText( "Depends on the type" );
	QLabel *hint = new QLabel;
	hint->setWordWrap( true );
	hint->setTextFormat( Qt::PlainText );
	QLabel *problem = new QLabel;
	problem->setWordWrap( true );
	problem->setTextFormat( Qt::PlainText );
	QPalette red = problem->palette();
	red.setColor( QPalette::WindowText, idEditorStyle::Color( COLOR_ERROR ) );
	problem->setPalette( red );
	QDialogButtonBox *buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel );
	buttons->button( QDialogButtonBox::Ok )->setText( "Create" );

	QFormLayout *layout = new QFormLayout( &dialog );
	layout->addRow( "Type", types );
	layout->addRow( "Name", name );
	layout->addRow( "File", file );
	layout->addRow( hint );
	layout->addRow( problem );
	layout->addRow( buttons );

	// follows the name until something else is typed there
	const auto suggest = [&]() {
		if ( !file->isModified() ) {
			file->setText( FileForDecl( types->currentText(), name->text().trimmed(), openFolder ) );
		}
		const char *folder;
		const char *extension;
		const bool hasType = types->currentIndex() >= 0 && editorEngine->GetDeclFolder( types->currentText().toUtf8(), folder, extension );
		const bool isElsewhere = hasType && !openFolder.isEmpty() && !( openFolder + '/' ).startsWith( QString::fromUtf8( folder ) + '/' );
		hint->setText( isElsewhere ? QString( "The engine only finds %1 decls in the folder %2, so the file goes there instead of %3." ).arg( types->currentText(), folder, openFolder ) : QString() );
		hint->setVisible( isElsewhere );
		file->setEnabled( hasType );
		buttons->button( QDialogButtonBox::Ok )->setEnabled( hasType && !name->text().trimmed().isEmpty() );
	};
	connect( types, &QComboBox::currentTextChanged, &dialog, suggest );
	connect( name, &QLineEdit::textChanged, &dialog, suggest );
	suggest();
	name->selectAll();
	if ( copyOf ) {
		name->setFocus();
	} else {
		types->setFocus();
	}

	QByteArray source;
	if ( copyOf ) {
		source = editorEngine->GetDeclText( copyOf->type.toUtf8(), copyOf->name.toUtf8() );
	}
	connect( buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject );
	connect( buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
		QString error;
		if ( Create( types->currentText(), name->text().trimmed(), file->text().trimmed(), source, error ) ) {
			dialog.accept();
		} else {
			problem->setText( error );
		}
	} );
	dialog.exec();
}
