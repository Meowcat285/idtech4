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

#include <QtCore/QPointer>
#include <QtCore/QSettings>
#include <QtGui/QAction>
#include <QtGui/QClipboard>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/DeclForm.h"
#include "tools/style/EditorStyle.h"

#include <algorithm>

/*
===============================================================================

	idFieldCollector

===============================================================================
*/

class idFieldCollector : public idFieldVisitor {
public:
	QList<fieldInfo_t>		fields;
	QStringList				blockTypes;
	QList<QPair<QString, QString>>	inherited;

	virtual void			Field( const editorField_t &field ) override {
								fields.append( { QString::fromUtf8( field.name ), field.type, QString::fromUtf8( field.defaultValue ), QString::fromUtf8( field.description ),
										QString::fromUtf8( field.options ).split( ';', Qt::SkipEmptyParts ), field.valueMin, field.valueMax, field.isList, QString::fromUtf8( field.source ) } );
							}
	virtual void			BlockType( const char *type ) override { blockTypes.append( QString::fromUtf8( type ) ); }
	virtual void			Inherited( const char *key, const char *value ) override { inherited.append( { QString::fromUtf8( key ), QString::fromUtf8( value ) } ); }

							// for the keys that the type has no field for
	static fieldInfo_t		TextField( const QString &name, const QString &value ) {
								return { name, EDITFIELD_STRING, value, QString(), QStringList(), 0.0f, 0.0f, false, QString() };
							}
};

declFormOptions_t	idDeclForm::options;
const char *		idDeclForm::HEADER_GROUP = "Header";
const char *		idDeclForm::FAVORITES_GROUP = "Favorites";
const char *		idDeclForm::OTHER_GROUP = "Other keys";
const char *		idDeclForm::SETUP_GROUP = "Entity setup";

// space before a name for its heart and arrow
static const int	NAME_INDENT = 30;
static const int	LIST_INDENT = 14;

/*
================
idDeclForm::LoadOptions
================
*/
void idDeclForm::LoadOptions() {
	const QSettings settings;

	options.sortByName = settings.value( "declEditor/sortByName", false ).toBool();
	options.showKeys = settings.value( "declEditor/showKeys", false ).toBool();
	options.showSetup = settings.value( "declEditor/showSetup", false ).toBool();
	options.favorites = settings.value( "declEditor/favorites" ).toStringList();
}

/*
================
idDeclForm::SaveOptions
================
*/
void idDeclForm::SaveOptions() {
	QSettings settings;

	settings.setValue( "declEditor/sortByName", options.sortByName );
	settings.setValue( "declEditor/showKeys", options.showKeys );
	settings.setValue( "declEditor/showSetup", options.showSetup );
	settings.setValue( "declEditor/favorites", options.favorites );
}

/*
================
idDeclForm::DisplayName
================
*/
QString idDeclForm::DisplayName( const QString &key ) {
	QString	name;
	bool	start = true;

	for ( int i = 0; i < key.size(); i++ ) {
		const QChar c = key[ i ];
		if ( c == '_' || c == '*' || c == ' ' ) {
			start = true;
			continue;
		}
		// lightRadius, but not in FXName or AFs
		const bool word = c.isUpper() && i > 0 && ( key[ i - 1 ].isLower() || key[ i - 1 ].isDigit() || ( key[ i - 1 ].isUpper() && i + 2 < key.size() && key[ i + 1 ].isLower() && key[ i + 2 ].isLower() ) );
		if ( ( start || word ) && !name.isEmpty() ) {
			name += ' ';
		}
		name += start ? c.toUpper() : c;
		start = false;
	}
	return name.isEmpty() ? key : name;
}

/*
================
idDeclForm::idDeclForm
================
*/
idDeclForm::idDeclForm( idDeclDocument &declDocument, idAssetPicker *assetPicker, QFormLayout *headerLayout ) : document( declDocument ), picker( assetPicker ), form( NULL ),
							header( headerLayout ), headerVisible( true ), rebuild( false ) {
	search = CreateSearchField( "Decl Properties" );
	search->setAccessibleName( "Search properties" );

	menuButton = new QToolButton;
	menuButton->setIcon( idEditorStyle::Icon( ICON_MENU ) );
	menuButton->setToolTip( "What the list shows" );
	menuButton->setAccessibleName( menuButton->toolTip() );
	menuButton->setPopupMode( QToolButton::InstantPopup );
	QMenu *menu = new QMenu( menuButton );
	const auto option = [this, menu]( const QString &name, const QString &tip, bool declFormOptions_t::*value ) {
		QAction *action = menu->addAction( name );
		action->setCheckable( true );
		action->setToolTip( tip );
		if ( value ) {
			action->setChecked( options.*value );
			connect( action, &QAction::triggered, this, [this, value]( bool checked ) {
				options.*value = checked;
				ChangeOptions();
			} );
		}
		return action;
	};
	changedAction = option( "Only What Is Set Here", "Hides everything that is inherited or has its default", NULL );
	setupAction = option( "Entity Setup Parameters", "Keys for the editor, like the box that stands for an entity in a map", &declFormOptions_t::showSetup );
	menu->addSeparator();
	sortAction = option( "Sort by Name", "Instead of the order in the code", &declFormOptions_t::sortByName );
	keysAction = option( "Names as in the Text", "light_radius instead of Light Radius", &declFormOptions_t::showKeys );
	setupAction->setVisible( document.Asset().type.compare( "entityDef", Qt::CaseInsensitive ) == 0 );
	menu->setToolTipsVisible( true );
	menuButton->setMenu( menu );

	QHBoxLayout *bar = new QHBoxLayout;
	bar->addWidget( search, 1 );
	bar->addWidget( menuButton );

	scroll = new QScrollArea;
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setWidgetResizable( true );
	scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	scroll->viewport()->setAutoFillBackground( false );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->addLayout( bar );
	layout->addWidget( scroll, 1 );

	connect( search, &QLineEdit::textChanged, this, [this]() { Filter(); } );
	connect( changedAction, &QAction::toggled, this, [this]( bool checked ) {
		// so that nobody wonders where the rest is
		search->setPlaceholderText( checked ? "Decl Properties that are set here" : "Decl Properties" );
		Filter();
	} );
}

/*
================
idDeclForm::SetBlock
================
*/
void idDeclForm::SetBlock( const blockPath_t &newPath ) {
	path = newPath;
	Update();
}

/*
================
idDeclForm::RowId
================
*/
QString idDeclForm::RowId( const row_t &row ) const {
	return QString( "%1 %2 %3 %4 %5 %6 %7" ).arg( row.kind ).arg( row.field.type ).arg( row.group ).arg( (int)row.inList ).arg( row.key, row.field.source, row.field.options.join( ';' ) );
}

/*
================
idDeclForm::FindRows
================
*/
void idDeclForm::FindRows( QList<row_t> &newRows, QList<group_t> &newGroups ) {
	idFieldCollector	collector;
	const docBlock_t *	block = document.Block( path );
	const bool			isEntityDef = document.Asset().type.compare( "entityDef", Qt::CaseInsensitive ) == 0;

	blockTypes.clear();
	if ( !block ) {
		return;
	}
	editorEngine->GetDeclFields( document.Asset().type.toUtf8(), document.Asset().name.toUtf8(), document.Text(), document.TypePath( path ).toUtf8(), collector );
	blockTypes = collector.blockTypes;

	QList<bool> used( block->values.size(), false );
	const auto group = [&newGroups]( const QString &name ) {
		for ( int i = 0; i < newGroups.size(); i++ ) {
			if ( newGroups[ i ].name == name ) {
				return i;
			}
		}
		newGroups.append( { name, NULL, NULL } );
		return (int)newGroups.size() - 1;
	};
	const auto add = [&]( rowKind_t kind, const fieldInfo_t &field, const QString &key, int index, const QString &groupName, bool inList = false ) {
		if ( index >= 0 ) {
			used[ index ] = true;
		}
		newRows.append( { kind, field, key, index, NULL, NULL, NULL, NULL, group( groupName ), inList, true, NULL, NULL } );
	};

	if ( isEntityDef ) {
		// what everything else depends on
		fieldInfo_t inherit = idFieldCollector::TextField( "inherit", QString() );
		inherit.type = EDITFIELD_DECL;
		inherit.options.append( "entityDef" );
		inherit.description = "entityDef that this one gets all values from that it doesn't set itself";
		add( ROW_VALUE, inherit, "inherit", block->Find( "inherit" ), HEADER_GROUP );
		fieldInfo_t spawnclass = idFieldCollector::TextField( "spawnclass", QString() );
		spawnclass.type = EDITFIELD_CLASS;
		spawnclass.description = "C++ or script class of the entity, which decides what properties it has";
		for ( int i = 0; i < collector.inherited.size(); i++ ) {
			if ( collector.inherited[ i ].first.compare( "spawnclass", Qt::CaseInsensitive ) == 0 ) {
				spawnclass.defaultValue = collector.inherited[ i ].second;
				collector.inherited.removeAt( i-- );
			}
		}
		add( ROW_VALUE, spawnclass, "spawnclass", block->Find( "spawnclass" ), HEADER_GROUP );
	}

	for ( const fieldInfo_t &field : collector.fields ) {
		const QString	source = field.source.isEmpty() && isEntityDef ? QString( "Entity" ) : field.source;
		const bool		wildcard = field.name.endsWith( '*' );
		const QString	prefix = wildcard ? field.name.chopped( 1 ) : field.name;

		if ( !wildcard && !field.isList ) {
			add( ROW_VALUE, field, field.name, block->Find( field.name ), source );
			continue;
		}
		add( ROW_ADD, field, field.name, -1, source );
		for ( int i = 0; i < block->values.size(); i++ ) {
			const QString &key = block->values[ i ].key;
			if ( used[ i ] || !( wildcard ? key.startsWith( prefix, Qt::CaseInsensitive ) : key.compare( prefix, Qt::CaseInsensitive ) == 0 ) ) {
				continue;
			}
			// another field can have exactly this name
			bool other = false;
			for ( const fieldInfo_t &f : collector.fields ) {
				other |= f.name.compare( key, Qt::CaseInsensitive ) == 0 && f.name != field.name;
			}
			if ( !other ) {
				add( ROW_LIST, field, key, i, source, true );
			}
		}
		if ( wildcard ) {
			for ( int i = 0; i < collector.inherited.size(); i++ ) {
				if ( collector.inherited[ i ].first.startsWith( prefix, Qt::CaseInsensitive ) && block->Find( collector.inherited[ i ].first ) < 0 ) {
					fieldInfo_t single = field;
					single.defaultValue = collector.inherited[ i ].second;
					add( ROW_VALUE, single, collector.inherited[ i ].first, -1, source, true );
					collector.inherited.removeAt( i-- );
				}
			}
		}
	}

	const auto otherGroup = [isEntityDef]( const QString &key ) { return isEntityDef && key.startsWith( "editor_", Qt::CaseInsensitive ) ? SETUP_GROUP : OTHER_GROUP; };
	for ( int i = 0; i < block->values.size(); i++ ) {
		if ( !used[ i ] ) {
			const QString &key = block->values[ i ].key;
			// it's there twice, or no field describes it
			add( block->Find( key ) == i ? ROW_VALUE : ROW_LIST, idFieldCollector::TextField( key, QString() ), key, i, otherGroup( key ) );
		}
	}
	for ( const QPair<QString, QString> &value : collector.inherited ) {
		if ( block->Find( value.first ) < 0 ) {
			add( ROW_VALUE, idFieldCollector::TextField( value.first, value.second ), value.first, -1, otherGroup( value.first ) );
		}
	}
	if ( isEntityDef ) {
		group( OTHER_GROUP );
	}
	ArrangeRows( newRows, newGroups );
}

/*
================
idDeclForm::ArrangeRows

Puts the favorites first and sorts the rest. A list stays together
================
*/
void idDeclForm::ArrangeRows( QList<row_t> &newRows, QList<group_t> &newGroups ) const {
	QList<QList<row_t>>	parts;
	bool				favorites = false;

	const auto isHeader = [&newGroups]( const QList<row_t> &part ) { return newGroups[ part.first().group ].name == HEADER_GROUP; };

	for ( row_t &row : newRows ) {
		row.known = newGroups[ row.group ].name != OTHER_GROUP && newGroups[ row.group ].name != SETUP_GROUP;
		if ( !row.inList ) {
			parts.append( QList<row_t>() );
			favorites |= newGroups[ row.group ].name != HEADER_GROUP && options.favorites.contains( FavoriteId( row ), Qt::CaseInsensitive );
		}
		parts.last().append( row );
	}
	if ( options.sortByName ) {
		std::stable_sort( parts.begin(), parts.end(), [&isHeader]( const QList<row_t> &a, const QList<row_t> &b ) {
			if ( isHeader( a ) || isHeader( b ) ) {
				return isHeader( a ) && !isHeader( b );
			}
			return DisplayName( a.first().key ).compare( DisplayName( b.first().key ), Qt::CaseInsensitive ) < 0;
		} );
	}
	if ( favorites ) {
		newGroups.prepend( { FAVORITES_GROUP, NULL, NULL } );
	}
	newRows.clear();
	for ( QList<row_t> &part : parts ) {
		for ( row_t &row : part ) {
			row.group += favorites;
		}
		const bool favorite = favorites && newGroups[ part.first().group ].name != HEADER_GROUP && options.favorites.contains( FavoriteId( part.first() ), Qt::CaseInsensitive );
		for ( row_t &row : part ) {
			row.group = favorite ? 0 : row.group;
			newRows.append( row );
		}
	}
}

/*
================
idDeclForm::Rebuild
================
*/
void idDeclForm::Rebuild() {
	rebuild = true;
	setupAction->setChecked( options.showSetup );
	sortAction->setChecked( options.sortByName );
	keysAction->setChecked( options.showKeys );
	Update();
}

/*
================
idDeclForm::ChangeOptions
================
*/
void idDeclForm::ChangeOptions() {
	SaveOptions();
	if ( onOptions ) {
		onOptions();
	} else {
		Rebuild();
	}
}

/*
================
idDeclForm::Update
================
*/
void idDeclForm::Update() {
	QList<row_t>	newRows;
	QList<group_t>	newGroups;

	FindRows( newRows, newGroups );

	bool same = form != NULL && !rebuild && newRows.size() == rows.size() && newGroups.size() == groups.size();
	for ( int i = 0; same && i < rows.size(); i++ ) {
		same = RowId( rows[ i ] ) == RowId( newRows[ i ] );
	}
	if ( same ) {
		for ( int i = 0; i < rows.size(); i++ ) {
			rows[ i ].index = newRows[ i ].index;
			rows[ i ].field = newRows[ i ].field;
		}
		UpdateValues();
		Filter();
		return;
	}

	// the same place and the same field after everything is made again
	QString			focus;
	const int		position = scroll->verticalScrollBar()->value();
	const QWidget *	focused = QApplication::focusWidget();
	for ( const row_t &row : rows ) {
		if ( focused && row.line && row.line->isAncestorOf( focused ) ) {
			focus = row.key;
		}
	}
	rebuild = false;
	rows = newRows;
	groups = newGroups;
	CreateControls();
	UpdateValues();
	Filter();
	scroll->widget()->layout()->activate();
	scroll->widget()->adjustSize();
	scroll->verticalScrollBar()->setValue( position );
	for ( const row_t &row : rows ) {
		if ( !focus.isEmpty() && row.key == focus && row.edit ) {
			row.edit->setFocus();
			break;
		}
	}
}

/*
================
idDeclForm::CreateControls
================
*/
void idDeclForm::CreateControls() {
	// one of the old controls can be what called this
	if ( QWidget *old = scroll->takeWidget() ) {
		old->hide();
		old->deleteLater();
	}
	for ( int i = header->rowCount() - 1; i >= 0; i-- ) {
		QLayoutItem *field = header->itemAt( i, QFormLayout::FieldRole );
		if ( field && field->widget() && field->widget()->property( "declFormRow" ).toBool() ) {
			const QFormLayout::TakeRowResult row = header->takeRow( i );
			for ( QLayoutItem *item : { row.labelItem, row.fieldItem } ) {
				item->widget()->hide();
				item->widget()->deleteLater();
				delete item;
			}
		}
	}

	QWidget *page = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( page );
	form = new idPropertyForm;
	form->setFieldGrowthPolicy( QFormLayout::AllNonFixedFieldsGrow );
	layout->setContentsMargins( 0, 4, 6, 4 );
	layout->addLayout( form );
	layout->addStretch( 1 );

	for ( int g = 0; g < groups.size(); g++ ) {
		const QString name = groups[ g ].name;
		if ( !name.isEmpty() && name != HEADER_GROUP && name != FAVORITES_GROUP ) {
			idPropertyLabel *title = new idPropertyLabel( name );
			QFont font = title->font();
			font.setBold( true );
			title->setFont( font );
			title->SetDotted( false );
			title->SetIndent( NAME_INDENT );
			title->onClick = [this, name]() { Fold( name ); };
			title->setMinimumHeight( title->sizeHint().height() + 8 );
			form->addRow( title );
			groups[ g ].title = title;
		}
		for ( int i = 0; i < rows.size(); i++ ) {
			if ( rows[ i ].group == g ) {
				CreateRow( i );
			}
		}
		if ( name == OTHER_GROUP ) {
			QLineEdit *key = new QLineEdit;
			key->setPlaceholderText( "Name of a new key" );
			key->setAccessibleName( "Name of a new key" );
			connect( key, &QLineEdit::returnPressed, this, [this, key]() { AddKey( key->text().trimmed() ); } );
			groups[ g ].space = key;
			form->addRow( key );
		} else if ( name == FAVORITES_GROUP ) {
			// keeps them apart from the rest
			groups[ g ].space = new QWidget;
			groups[ g ].space->setFixedHeight( 8 );
			form->addRow( groups[ g ].space );
		}
	}

	page->setAutoFillBackground( false );
	scroll->setWidget( page );
	page->setAutoFillBackground( false );
}

/*
================
idDeclForm::CreateRow
================
*/
void idDeclForm::CreateRow( int index ) {
	row_t &			row = rows[ index ];
	const bool		inHeader = IsHeader( row );
	const bool		plainKey = options.showKeys || groups[ row.group ].name == OTHER_GROUP || groups[ row.group ].name == SETUP_GROUP;
	const QString	name = row.key == "spawnclass" && inHeader ? QString( "Class" ) : plainKey && !inHeader ? row.key : DisplayName( row.key );
	const int		indent = inHeader ? 0 : NAME_INDENT + ( row.inList ? LIST_INDENT : 0 );
	QString			tip = row.key;

	row.line = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( row.line );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 3 );

	if ( row.kind == ROW_ADD ) {
		row.count = new QToolButton;
		row.count->setFocusPolicy( Qt::NoFocus );
		row.count->setMinimumWidth( 40 );
		row.count->setToolTip( "Show or hide the list" );
		connect( row.count, &QToolButton::clicked, this, [this, index]() { Fold( QString( rows[ index ].key ) ); } );
		layout->addWidget( row.count );
	} else {
		row.edit = new idValueEdit( row.field, picker );
		row.edit->onEdited = [this, index]( const QString &value ) { Edited( index, value ); };
		row.edit->onMenu = [this, index]( QMenu &menu ) { FillMenu( index, menu ); };
	}
	if ( row.kind != ROW_VALUE ) {
		row.button = new QToolButton;
		row.button->setFocusPolicy( Qt::NoFocus );
		row.button->setAutoRaise( row.kind == ROW_LIST );
		row.button->setIcon( idEditorStyle::Icon( row.kind == ROW_LIST ? ICON_REMOVE : ICON_ADD ) );
		row.button->setToolTip( ( row.kind == ROW_LIST ? "Remove " : "Add " ) + row.key );
		row.button->setAccessibleName( row.button->toolTip() );
		connect( row.button, &QToolButton::clicked, this, [this, index]() { ButtonClicked( index ); } );
	}

	if ( !row.field.description.isEmpty() ) {
		tip += "\n" + row.field.description;
	}
	if ( !row.field.defaultValue.isEmpty() ) {
		tip += "\nDefault: " + row.field.defaultValue;
	}
	if ( row.field.valueMin < row.field.valueMax ) {
		tip += QString( "\nFrom %1 to %2" ).arg( row.field.valueMin ).arg( row.field.valueMax );
	}

	if ( row.kind != ROW_ADD && row.field.type == EDITFIELD_BOOL ) {
		// the box is before the name
		row.mark = new idPropertyLabel( QString() );
		row.mark->SetIndent( indent );
		row.mark->SetDotted( false );
		// so that the box starts where the other names do, in a row that is as high as the others
		row.mark->setFixedWidth( indent - layout->spacing() );
		row.line->setMinimumHeight( search->sizeHint().height() );
		row.label = new idPropertyLabel( name );
		row.label->SetDotted( false );
		row.label->onClick = [edit = row.edit]() { edit->Toggle(); };
		layout->addWidget( row.mark );
		layout->addWidget( row.edit );
		layout->addWidget( row.label );
		layout->addStretch( 1 );
		if ( row.button ) {
			layout->addWidget( row.button );
		}
		form->addRow( row.line );
	} else {
		if ( row.edit ) {
			layout->addWidget( row.edit, 1 );
		}
		if ( row.button ) {
			layout->addWidget( row.button );
		}
		if ( row.kind == ROW_ADD ) {
			layout->addStretch( 1 );
		}
		if ( inHeader ) {
			row.label = new idPropertyLabel( name );
			row.label->SetDotted( false );
			row.line->setProperty( "declFormRow", true );
			header->insertRow( header->rowCount() - 1, row.label, row.line );
			header->setRowVisible( row.line, headerVisible );
		} else {
			row.label = form->AddProperty( name, row.line );
			row.label->SetIndent( indent );
		}
		row.mark = row.label;
	}
	if ( row.kind == ROW_ADD ) {
		row.label->onClick = [this, index]() { Fold( QString( rows[ index ].key ) ); };
	}
	row.label->setToolTip( tip );
	row.mark->SetFavorite( groups[ row.group ].name == FAVORITES_GROUP && !row.inList );

	QList<QWidget *> parts = { row.line };
	if ( !row.line->isAncestorOf( row.label ) ) {
		parts.append( row.label );
	}
	for ( QWidget *part : parts ) {
		part->setContextMenuPolicy( Qt::CustomContextMenu );
		connect( part, &QWidget::customContextMenuRequested, this, [this, index, part]( const QPoint &position ) {
			QMenu menu;
			FillMenu( index, menu );
			// an entry can delete the part
			menu.exec( part->mapToGlobal( position ) );
		} );
	}
}

/*
================
idDeclForm::FillMenu
================
*/
void idDeclForm::FillMenu( int rowIndex, QMenu &menu ) {
	const row_t		row = rows[ rowIndex ];
	const QString	id = FavoriteId( row );
	const QString	value = row.edit ? row.edit->Value() : QString();
	const bool		favorite = options.favorites.contains( id, Qt::CaseInsensitive );

	if ( row.kind != ROW_ADD ) {
		menu.addAction( row.kind == ROW_LIST ? "Remove" : "Revert to Default", this, [this, rowIndex]() { ButtonClicked( rowIndex ); } )->setEnabled( row.index >= 0 );
	}
	if ( row.edit && row.edit->IsAsset() ) {
		menu.addAction( "Apply from Asset Browser", this, [row]() { row.edit->ApplyFromBrowser(); } );
		menu.addAction( "Show in Asset Browser", this, [this, row, value]() { picker->ShowAsset( row.field, value ); } )->setEnabled( !value.isEmpty() );
		menu.addAction( "Show in File Manager", this, [this, row, value]() { picker->ShowAssetFile( row.field, value ); } )->setEnabled( !value.isEmpty() );
	}
	menu.addSeparator();
	if ( row.edit ) {
		menu.addAction( "Copy Value", this, [value]() { QApplication::clipboard()->setText( value ); } );
	}
	menu.addAction( "Copy Key", this, [row]() { QApplication::clipboard()->setText( row.key ); } );
	if ( !row.inList && !IsHeader( row ) ) {
		menu.addSeparator();
		menu.addAction( favorite ? "Remove from Favorites" : "Add to Favorites", this, [this, id, favorite]() {
			if ( favorite ) {
				options.favorites.removeIf( [&id]( const QString &other ) { return other.compare( id, Qt::CaseInsensitive ) == 0; } );
			} else {
				options.favorites.append( id );
			}
			ChangeOptions();
		} );
	}
}

/*
================
idDeclForm::SetFolded
================
*/
void idDeclForm::SetFolded( const QString &name, bool fold ) {
	if ( fold ) {
		folded.insert( name );
	} else {
		folded.remove( name );
	}
	Filter();
}

/*
================
idDeclForm::ShowHeader
================
*/
void idDeclForm::ShowHeader( bool show ) {
	headerVisible = show;
	for ( const row_t &row : rows ) {
		if ( IsHeader( row ) ) {
			header->setRowVisible( row.line, show );
		}
	}
}

/*
================
idDeclForm::UpdateValues
================
*/
void idDeclForm::UpdateValues() {
	const docBlock_t *	block = document.Block( path );
	QList<bool>			groupSet( groups.size(), false );
	row_t *				list = NULL;
	int					count = 0;
	bool				listSet = false;

	if ( !block ) {
		return;
	}
	const auto endList = [&]() {
		if ( list ) {
			list->count->setText( QString::number( count ) );
			list->label->SetModified( listSet );
			list = NULL;
		}
	};
	for ( row_t &row : rows ) {
		if ( !row.inList ) {
			endList();
		}
		if ( row.kind == ROW_ADD ) {
			list = &row;
			count = 0;
			listSet = false;
			continue;
		}
		const bool set = row.index >= 0;
		QString value = set ? block->values[ row.index ].value : row.field.defaultValue;
		if ( set && value.isEmpty() && row.field.type == EDITFIELD_BOOL ) {
			value = "1";
		}
		row.edit->SetValue( value );
		if ( !IsHeader( row ) ) {
			row.edit->SetModified( set );
			row.label->SetModified( set );
		}
		count++;
		listSet |= set;
		groupSet[ row.group ] = groupSet[ row.group ] || set;
	}
	endList();
	for ( int i = 0; i < groups.size(); i++ ) {
		if ( groups[ i ].title ) {
			groups[ i ].title->SetModified( groupSet[ i ] );
		}
	}
}

/*
================
idDeclForm::Filter
================
*/
void idDeclForm::Filter() {
	const QStringList	words = search->text().split( ' ', Qt::SkipEmptyParts );
	const bool			onlySet = changedAction->isChecked();
	const bool			everything = words.isEmpty() && !onlySet;
	QList<bool>			used( groups.size(), false );
	QList<bool>			matches;

	if ( !form ) {
		return;
	}
	for ( const row_t &row : rows ) {
		const QString	names = row.key + ' ' + DisplayName( row.key ) + ' ' + row.field.description;
		bool			match = !onlySet || row.index >= 0;
		for ( const QString &word : words ) {
			match &= names.contains( word, Qt::CaseInsensitive );
		}
		// what the decl sets itself is never hidden without being asked for
		match &= options.showSetup || row.index >= 0 || groups[ row.group ].name != SETUP_GROUP;
		matches.append( match );
	}
	for ( int i = 0; i < rows.size(); i++ ) {
		const row_t &row = rows[ i ];
		if ( IsHeader( row ) ) {
			continue;
		}
		const QString &	group = groups[ row.group ].name;
		bool			visible = matches[ i ];
		if ( row.kind == ROW_ADD ) {
			// the name of a list stays with what is found in it
			int children = 0;
			for ( int j = i + 1; j < rows.size() && rows[ j ].inList; j++ ) {
				visible |= matches[ j ];
				children++;
			}
			row.label->SetArrow( children > 0, !folded.contains( row.key ) || !everything );
			row.count->setEnabled( children > 0 );
		}
		used[ row.group ] = used[ row.group ] || visible;
		if ( everything ) {
			visible &= !folded.contains( group );
			for ( int j = i; j >= 0 && row.inList; j-- ) {
				if ( rows[ j ].kind == ROW_ADD ) {
					visible &= !folded.contains( rows[ j ].key );
					break;
				}
			}
		}
		form->setRowVisible( row.line, visible );
	}
	for ( int i = 0; i < groups.size(); i++ ) {
		const bool open = !everything || !folded.contains( groups[ i ].name );
		if ( groups[ i ].title ) {
			groups[ i ].title->SetArrow( true, open );
			form->setRowVisible( groups[ i ].title, used[ i ] || ( everything && groups[ i ].name != SETUP_GROUP ) );
		}
		if ( groups[ i ].space ) {
			form->setRowVisible( groups[ i ].space, groups[ i ].name == OTHER_GROUP ? everything && open : used[ i ] );
		}
	}
}

/*
================
idDeclForm::Edited
================
*/
void idDeclForm::Edited( int rowIndex, const QString &value ) {
	const row_t row = rows[ rowIndex ];

	// nothing is what it already is without the key
	const bool reset = value.isEmpty() && row.field.defaultValue.isEmpty() && row.kind == ROW_VALUE && row.known;

	if ( reset ) {
		document.RemoveValue( path, row.index );
	} else if ( row.index >= 0 ) {
		document.SetValue( path, row.index, value );
	} else {
		document.AddValue( path, row.key, value );
	}
}

/*
================
idDeclForm::ButtonClicked
================
*/
void idDeclForm::ButtonClicked( int rowIndex ) {
	const row_t			row = rows[ rowIndex ];
	const docBlock_t *	block = document.Block( path );

	if ( row.kind != ROW_ADD ) {
		document.RemoveValue( path, row.index );
		return;
	}
	QString key = row.key;
	if ( key.endsWith( '*' ) ) {
		// target, target1, target2: the first one that is free
		key.chop( 1 );
		const QString prefix = key;
		for ( int i = 1; block->Find( key ) >= 0; i++ ) {
			key = prefix + QString::number( i );
		}
	}
	folded.remove( row.key );
	document.AddValue( path, key, row.field.defaultValue );

	// the new one is where the user goes on
	for ( int i = rows.size() - 1; i >= 0; i-- ) {
		if ( rows[ i ].key == key && rows[ i ].edit ) {
			rows[ i ].edit->setFocus();
			break;
		}
	}
}

/*
================
idDeclForm::AddKey
================
*/
void idDeclForm::AddKey( const QString &key ) {
	const docBlock_t *block = document.Block( path );

	if ( key.isEmpty() || !block || key.contains( '"' ) || key.contains( '{' ) || key.contains( '}' ) ) {
		return;
	}
	if ( block->Find( key ) < 0 ) {
		document.AddValue( path, key, QString() );
	}
	if ( idValueEdit *edit = FindEdit( key ) ) {
		edit->setFocus();
	}
}

/*
================
idDeclForm::FindEdit
================
*/
idValueEdit *idDeclForm::FindEdit( const QString &key, int number ) const {
	for ( const row_t &row : rows ) {
		if ( row.edit && row.key.compare( key, Qt::CaseInsensitive ) == 0 && number-- == 0 ) {
			return row.edit;
		}
	}
	return NULL;
}

/*
================
idDeclForm::IsSet
================
*/
bool idDeclForm::IsSet( const QString &key ) const {
	for ( const row_t &row : rows ) {
		if ( row.index >= 0 && row.key.compare( key, Qt::CaseInsensitive ) == 0 ) {
			return true;
		}
	}
	return false;
}

/*
================
idDeclForm::NumVisible
================
*/
int idDeclForm::NumVisible() const {
	int count = 0;

	for ( const row_t &row : rows ) {
		count += row.edit && !IsHeader( row ) && form->isRowVisible( row.line );
	}
	return count;
}

/*
================
idDeclForm::Reset

The same as the button beside a value in a list, or as reverting it
================
*/
void idDeclForm::Reset( const QString &key ) {
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( rows[ i ].key.compare( key, Qt::CaseInsensitive ) == 0 && ( rows[ i ].index >= 0 || rows[ i ].kind == ROW_ADD ) ) {
			ButtonClicked( i );
			return;
		}
	}
}

/*
================
idDeclForm::ClickMenu
================
*/
bool idDeclForm::ClickMenu( const QString &key, const QString &entry ) {
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( rows[ i ].key.compare( key, Qt::CaseInsensitive ) != 0 ) {
			continue;
		}
		QMenu menu;
		FillMenu( i, menu );
		for ( QAction *action : menu.actions() ) {
			if ( action->text() == entry && action->isEnabled() ) {
				action->trigger();
				return true;
			}
		}
		return false;
	}
	return false;
}

/*
================
idDeclForm::VisibleKeys
================
*/
QStringList idDeclForm::VisibleKeys() const {
	QStringList keys;

	for ( int i = 0; i < groups.size(); i++ ) {
		for ( const row_t &row : rows ) {
			if ( row.group == i && !IsHeader( row ) && form->isRowVisible( row.line ) ) {
				keys.append( row.key );
			}
		}
	}
	return keys;
}

/*
================
idDeclForm::Fold
================
*/
void idDeclForm::Fold( const QString &name ) {
	SetFolded( name, !folded.contains( name ) );
}
