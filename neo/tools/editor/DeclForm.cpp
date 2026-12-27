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

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMimeData>
#include <QtCore/QPointer>
#include <QtCore/QSettings>
#include <QtGui/QCursor>
#include <QtGui/QAction>
#include <QtGui/QActionGroup>
#include <QtGui/QClipboard>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMessageBox>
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

/*
===============================================================================

	idFormPage

	What the properties are on. It paints behind them.

===============================================================================
*/

class idFormPage : public QWidget {
public:
	std::function<void( QPainter &painter )>	onPaint;

protected:
	virtual void			paintEvent( QPaintEvent * ) override {
								QPainter painter( this );
								onPaint( painter );
							}
};

declFormOptions_t	idDeclForm::options;
QSet<QString>		idDeclForm::lastFolded;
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
	options.expandChanges = settings.value( "declEditor/expandChanges", false ).toBool();
	options.fontSize = qBound( 80, settings.value( "declEditor/fontSize", 100 ).toInt(), 150 );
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
	settings.setValue( "declEditor/expandChanges", options.expandChanges );
	settings.setValue( "declEditor/fontSize", options.fontSize );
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
							header( headerLayout ), headerVisible( true ), rebuild( false ), filtering( false ), folded( lastFolded ), selected( -1 ), dropPlace( -1 ), dropLine( 0 ), hoverLine( -1 ) {
	ask = [this]( const QString &question ) { return QMessageBox::question( window(), "Decl Editor", question ) == QMessageBox::Yes; };
	tell = [this]( const QString &message ) { QMessageBox::information( window(), "Decl Editor", message ); };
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
	declarationAction = option( "Sort by Declaration", "The order in the code", NULL );
	sortAction = option( "Sort by Name", QString(), &declFormOptions_t::sortByName );
	QActionGroup *order = new QActionGroup( this );
	order->addAction( declarationAction );
	order->addAction( sortAction );
	declarationAction->setChecked( !options.sortByName );
	connect( declarationAction, &QAction::triggered, this, [this]() {
		options.sortByName = false;
		ChangeOptions();
	} );
	menu->addSeparator();
	expandAction = option( "Automatically Expand to Show Changes", "Unfolds what a decl sets itself when it's opened", &declFormOptions_t::expandChanges );
	connect( expandAction, &QAction::triggered, this, [this]( bool checked ) {
		if ( checked ) {
			OpenBlocks( blockPath_t() );
			Update();
			ExpandChanges();
			Filter();
		}
	} );
	menu->addSeparator();
	setupAction = option( "Show Entity Setup Parameters", "Keys for the editor, like the box that stands for an entity in a map", &declFormOptions_t::showSetup );
	keysAction = option( "Programmer-Friendly Names", "light_radius instead of Light Radius", &declFormOptions_t::showKeys );
	favoritesAction = option( "Show Only Favorites", QString(), NULL );
	changedAction = option( "Show Only Changes", "Hides everything that is inherited or has its default", NULL );
	menu->addSeparator();
	QMenu *sizes = menu->addMenu( "Font Size" );
	QActionGroup *sizeGroup = new QActionGroup( this );
	for ( const int percent : { 80, 90, 100, 110, 125, 150 } ) {
		QAction *action = sizes->addAction( QString( "%1%" ).arg( percent ), this, [this, percent]() {
			options.fontSize = percent;
			ChangeOptions();
		} );
		action->setCheckable( true );
		action->setData( percent );
		sizeGroup->addAction( action );
	}
	connect( sizes, &QMenu::aboutToShow, sizeGroup, [sizeGroup]() {
		for ( QAction *action : sizeGroup->actions() ) {
			action->setChecked( action->data().toInt() == options.fontSize );
		}
	} );
	menu->addSeparator();
	menu->addAction( "Expand All", this, [this]() { FoldAll( false ); } );
	menu->addAction( "Collapse All", this, [this]() { FoldAll( true ); } );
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
	for ( QAction *action : { changedAction, favoritesAction } ) {
		connect( action, &QAction::toggled, this, [this]() {
			// so that nobody wonders where the rest is
			const bool favorites = favoritesAction->isChecked();
			const bool changes = changedAction->isChecked();
			search->setPlaceholderText( favorites && changes ? "Decl Properties (only changed favorites)" : favorites ? "Decl Properties (only favorites)" : changes ? "Decl Properties (only changes)" : "Decl Properties" );
			Filter();
		} );
	}
}

/*
================
idDeclForm::RowId
================
*/
QString idDeclForm::RowId( const row_t &row ) const {
	return QString( "%1 %2 %3 %4 %5 %6 %7" ).arg( row.kind ).arg( row.field.type ).arg( row.group ).arg( row.parent ).arg( row.path, row.field.source, row.field.options.join( ';' ) );
}

/*
================
idDeclForm::FoldName
================
*/
QString idDeclForm::FoldName( const row_t &row ) const {
	const QString types = document.TypePath( row.block );
	return types.isEmpty() ? row.key : types + '/' + row.key;
}

/*
================
idDeclForm::IsOpen
================
*/
bool idDeclForm::IsOpen( const row_t &row ) const {
	return filtering || ( row.kind == ROW_BLOCK ? opened.contains( row.block ) : !row.IsHead() || !folded.contains( FoldName( row ) ) );
}

/*
================
idDeclForm::FindRows
================
*/
void idDeclForm::FindRows( QList<row_t> &newRows, QList<group_t> &newGroups ) {
	std::vector<rowTree_t> found;

	FindBlockRows( blockPath_t(), QString(), found, newGroups );
	ArrangeRows( found, newGroups );
	AppendRows( found, -1, 0, -1, newRows );
}

/*
================
idDeclForm::FindBlockRows

The prefix is the path of the block. Only the properties of the decl itself have groups
================
*/
void idDeclForm::FindBlockRows( const blockPath_t &path, const QString &prefix, std::vector<rowTree_t> &found, QList<group_t> &newGroups ) {
	idFieldCollector	collector;
	const docBlock_t *	block = document.Block( path );
	const bool			isRoot = path.isEmpty();
	const bool			isEntityDef = isRoot && document.Asset().type.compare( "entityDef", Qt::CaseInsensitive ) == 0;

	if ( !block ) {
		return;
	}
	editorEngine->GetDeclFields( document.Asset().type.toUtf8(), document.Asset().name.toUtf8(), document.Text(), document.TypePath( path ).toUtf8(), collector );

	QList<bool> used( block->values.size(), false );
	const auto group = [&newGroups, isRoot]( const QString &name ) {
		for ( int i = 0; isRoot && i < newGroups.size(); i++ ) {
			if ( newGroups[ i ].name == name ) {
				return i;
			}
		}
		if ( isRoot ) {
			newGroups.append( { name, NULL, NULL } );
		}
		return isRoot ? (int)newGroups.size() - 1 : 0;
	};
	const auto add = [&]( std::vector<rowTree_t> &to, rowKind_t kind, const fieldInfo_t &field, const QString &key, int index, const QString &groupName ) -> row_t & {
		if ( index >= 0 ) {
			used[ index ] = true;
		}
		rowTree_t row;
		row.row.kind = kind;
		row.row.field = field;
		row.row.key = key;
		row.row.path = prefix + key;
		row.row.block = path;
		row.row.index = index;
		row.row.group = group( groupName );
		row.row.known = groupName != OTHER_GROUP && groupName != SETUP_GROUP;
		to.push_back( row );
		return to.back().row;
	};

	if ( isEntityDef ) {
		// what everything else depends on
		fieldInfo_t inherit = idFieldCollector::TextField( "inherit", QString() );
		inherit.type = EDITFIELD_DECL;
		inherit.options.append( "entityDef" );
		inherit.description = "entityDef that this one gets all values from that it doesn't set itself";
		add( found, ROW_VALUE, inherit, "inherit", block->Find( "inherit" ), HEADER_GROUP );
		fieldInfo_t spawnclass = idFieldCollector::TextField( "spawnclass", QString() );
		spawnclass.type = EDITFIELD_CLASS;
		spawnclass.description = "C++ or script class of the entity, which decides what properties it has";
		for ( int i = 0; i < collector.inherited.size(); i++ ) {
			if ( collector.inherited[ i ].first.compare( "spawnclass", Qt::CaseInsensitive ) == 0 ) {
				spawnclass.defaultValue = collector.inherited[ i ].second;
				collector.inherited.removeAt( i-- );
			}
		}
		add( found, ROW_VALUE, spawnclass, "spawnclass", block->Find( "spawnclass" ), HEADER_GROUP );
	}

	for ( const fieldInfo_t &field : collector.fields ) {
		const QString	source = field.source.isEmpty() && isEntityDef ? QString( "Entity" ) : field.source;
		const bool		wildcard = field.name.endsWith( '*' );
		const QString	start = wildcard ? field.name.chopped( 1 ) : field.name;

		if ( !wildcard && !field.isList ) {
			add( found, ROW_VALUE, field, field.name, block->Find( field.name ), source );
			continue;
		}
		add( found, ROW_ADD, field, field.name, -1, source );
		std::vector<rowTree_t> items;
		for ( int i = 0; i < block->values.size(); i++ ) {
			const QString &key = block->values[ i ].key;
			if ( used[ i ] || !( wildcard ? key.startsWith( start, Qt::CaseInsensitive ) : key.compare( start, Qt::CaseInsensitive ) == 0 ) ) {
				continue;
			}
			// another field can have exactly this name
			bool other = false;
			for ( const fieldInfo_t &f : collector.fields ) {
				other |= f.name.compare( key, Qt::CaseInsensitive ) == 0 && f.name != field.name;
			}
			if ( !other ) {
				const int	number = items.size();
				row_t &		item = add( items, ROW_LIST, field, key, i, source );
				if ( !wildcard ) {
					// they only differ in their place
					item.name = QString( "%1." ).arg( number );
					item.path += QString( "[%1]" ).arg( number );
				}
			}
		}
		if ( wildcard ) {
			for ( int i = 0; i < collector.inherited.size(); i++ ) {
				if ( collector.inherited[ i ].first.startsWith( start, Qt::CaseInsensitive ) && block->Find( collector.inherited[ i ].first ) < 0 ) {
					fieldInfo_t single = field;
					single.defaultValue = collector.inherited[ i ].second;
					add( items, ROW_VALUE, single, collector.inherited[ i ].first, -1, source );
					collector.inherited.removeAt( i-- );
				}
			}
		}
		found.back().children = std::move( items );
	}

	// the blocks in it, also of types that aren't known
	QStringList types = collector.blockTypes;
	for ( const docBlock_t &child : block->blocks ) {
		if ( !types.contains( child.type, Qt::CaseInsensitive ) ) {
			types.append( child.type );
		}
	}
	for ( const QString &type : types ) {
		const fieldInfo_t name = idFieldCollector::TextField( type, QString() );

		add( found, ROW_BLOCKS, name, type, -1, QString() );
		std::vector<rowTree_t> items;
		for ( int i = 0; i < (int)block->blocks.size(); i++ ) {
			if ( block->blocks[ i ].type.compare( type, Qt::CaseInsensitive ) != 0 ) {
				continue;
			}
			const int	number = items.size();
			row_t &		item = add( items, ROW_BLOCK, name, type, -1, QString() );
			item.block.append( i );
			item.name = QString( "%1." ).arg( number );
			item.path += QString( "[%1]" ).arg( number );
			if ( IsOpen( item ) ) {
				const row_t copy = item;
				FindBlockRows( copy.block, copy.path + '.', items.back().children, newGroups );
			}
		}
		found.back().children = std::move( items );
	}

	const auto otherGroup = [isEntityDef]( const QString &key ) { return isEntityDef && key.startsWith( "editor_", Qt::CaseInsensitive ) ? SETUP_GROUP : OTHER_GROUP; };
	for ( int i = 0; i < block->values.size(); i++ ) {
		if ( !used[ i ] ) {
			const QString &	key = block->values[ i ].key;
			// it's there twice, or no field describes it
			const bool		first = block->Find( key ) == i;
			row_t &			row = add( found, first ? ROW_VALUE : ROW_LIST, idFieldCollector::TextField( key, QString() ), key, i, otherGroup( key ) );
			if ( !first ) {
				row.path += QString( " (%1)" ).arg( i );
			}
		}
	}
	for ( const QPair<QString, QString> &value : collector.inherited ) {
		if ( block->Find( value.first ) < 0 ) {
			add( found, ROW_VALUE, idFieldCollector::TextField( value.first, value.second ), value.first, -1, otherGroup( value.first ) );
		}
	}
	if ( isEntityDef ) {
		group( OTHER_GROUP );
	}
	if ( options.sortByName ) {
		const auto isHeader = [&newGroups, isRoot]( const rowTree_t &row ) { return isRoot && newGroups[ row.row.group ].name == HEADER_GROUP; };
		std::stable_sort( found.begin(), found.end(), [&isHeader]( const rowTree_t &a, const rowTree_t &b ) {
			if ( isHeader( a ) || isHeader( b ) ) {
				return isHeader( a ) && !isHeader( b );
			}
			return DisplayName( a.row.key ).compare( DisplayName( b.row.key ), Qt::CaseInsensitive ) < 0;
		} );
	}
}

/*
================
idDeclForm::ArrangeRows

Puts the favorites into a group of their own, which comes first
================
*/
void idDeclForm::ArrangeRows( std::vector<rowTree_t> &found, QList<group_t> &newGroups ) const {
	QList<rowTree_t *> favorites;

	for ( rowTree_t &row : found ) {
		if ( newGroups[ row.row.group ].name != HEADER_GROUP && options.favorites.contains( FavoriteId( row.row ), Qt::CaseInsensitive ) ) {
			favorites.append( &row );
		}
	}
	if ( favorites.isEmpty() ) {
		return;
	}
	newGroups.prepend( { FAVORITES_GROUP, NULL, NULL } );
	for ( rowTree_t &row : found ) {
		row.row.group = favorites.contains( &row ) ? 0 : row.row.group + 1;
	}
}

/*
================
idDeclForm::AppendRows
================
*/
void idDeclForm::AppendRows( const std::vector<rowTree_t> &found, int parent, int depth, int group, QList<row_t> &newRows ) const {
	for ( const rowTree_t &tree : found ) {
		row_t row = tree.row;
		row.parent = parent;
		row.depth = depth;
		row.group = parent >= 0 ? group : row.group;
		const int index = newRows.size();
		newRows.append( row );
		AppendRows( tree.children, index, depth + 1, row.group, newRows );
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
	expandAction->setChecked( options.expandChanges );
	( options.sortByName ? sortAction : declarationAction )->setChecked( true );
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

	filtering = IsFiltering();
	if ( form == NULL && options.expandChanges ) {
		OpenBlocks( blockPath_t() );
	}
	FindRows( newRows, newGroups );

	bool same = form != NULL && !rebuild && newRows.size() == rows.size() && newGroups.size() == groups.size();
	for ( int i = 0; same && i < rows.size(); i++ ) {
		same = RowId( rows[ i ] ) == RowId( newRows[ i ] );
	}
	if ( same ) {
		for ( int i = 0; i < rows.size(); i++ ) {
			rows[ i ].index = newRows[ i ].index;
			rows[ i ].block = newRows[ i ].block;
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
			focus = row.path;
		}
	}
	const bool		first = form == NULL;
	const QString	selectedPath = selected >= 0 ? rows[ selected ].path : QString();
	QSet<QString>	selectionPaths;
	for ( const int row : selection ) {
		selectionPaths.insert( rows[ row ].path );
	}
	rebuild = false;
	selected = -1;
	selection.clear();
	dropPlace = -1;
	rows = newRows;
	groups = newGroups;
	if ( first && options.expandChanges ) {
		ExpandChanges();
	}
	CreateControls();
	UpdateValues();
	Filter();
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( rows[ i ].path == selectedPath ) {
			selected = i;
		}
		if ( selectionPaths.contains( rows[ i ].path ) ) {
			selection.insert( i );
		}
	}
	UpdateMarker();
	scroll->widget()->layout()->activate();
	scroll->widget()->adjustSize();
	scroll->verticalScrollBar()->setValue( position );
	for ( const row_t &row : rows ) {
		if ( !focus.isEmpty() && row.path == focus && row.edit ) {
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

	idFormPage *formPage = new idFormPage;
	formPage->onPaint = [this]( QPainter &painter ) { PaintPage( painter ); };
	page = formPage;
	page->setAttribute( Qt::WA_Hover );
	removeButton = CreateRemoveButton();
	hoverButton = CreateRemoveButton();
	// so that the keyboard works for what is selected
	page->setFocusPolicy( Qt::ClickFocus );
	page->installEventFilter( this );
	if ( options.fontSize != 100 ) {
		QFont font = QApplication::font();
		font.setPointSizeF( font.pointSizeF() * options.fontSize / 100.0 );
		page->setFont( font );
	}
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
	const bool		plainKey = options.showKeys || !row.known;
	const QString	name = !row.name.isEmpty() ? row.name : row.key == "spawnclass" && inHeader ? QString( "Class" ) : plainKey && !inHeader ? row.key : DisplayName( row.key );
	const int		indent = inHeader ? 0 : NAME_INDENT + row.depth * LIST_INDENT;

	row.line = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( row.line );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 3 );

	if ( row.IsHead() ) {
		row.count = new QToolButton;
		row.count->setFocusPolicy( Qt::NoFocus );
		row.count->setMinimumWidth( 40 );
		row.count->setToolTip( "Shows or hides the list. Ctrl and a click change the number of items" );
		row.count->setAccessibleName( "Number of items in " + row.key );
		connect( row.count, &QToolButton::clicked, this, [this, index]() {
			if ( QApplication::keyboardModifiers() & Qt::ControlModifier ) {
				AskCount( index );
			} else {
				Toggle( index );
			}
		} );
		layout->addWidget( row.count );
	} else {
		row.edit = new idValueEdit( row.field, picker );
		row.edit->onEdited = [this, index]( const QString &value ) { Edited( index, value ); };
		row.edit->onMenu = [this, index]( QMenu &menu ) { FillMenu( index, menu ); };
		row.edit->onFocus = [this, index]() { SelectRow( index ); };
	}
	if ( row.IsHead() ) {
		row.button = new QToolButton;
		row.button->setFocusPolicy( Qt::NoFocus );
		row.button->setIcon( idEditorStyle::Icon( ICON_ADD ) );
		row.button->setToolTip( "Add new element" );
		row.button->setAccessibleName( "Add " + row.key );
		connect( row.button, &QToolButton::clicked, this, [this, index]() { ButtonClicked( index ); } );
	}

	QString tip = row.field.description.isEmpty() ? QString( "<i>No description</i>" ) : "<b>Description:</b><br>" + row.field.description.toHtmlEscaped();
	tip += QString( "<br><br><b>Property:</b> %1 <b>Type:</b> %2" ).arg( row.key.toHtmlEscaped(), row.kind == ROW_BLOCKS ? QString( "list of blocks" ) : row.kind == ROW_BLOCK ? QString( "block" ) : ( row.kind == ROW_ADD ? "list of " : "" ) + idValueEdit::TypeName( row.field ).toHtmlEscaped() );
	if ( !row.field.defaultValue.isEmpty() ) {
		tip += QString( "<br><b>Default:</b> %1" ).arg( row.field.defaultValue.toHtmlEscaped() );
	}
	if ( row.field.valueMin < row.field.valueMax ) {
		tip += QString( "<br><b>Range:</b> %1 to %2" ).arg( row.field.valueMin ).arg( row.field.valueMax );
	}

	if ( !row.IsHead() && row.field.type == EDITFIELD_BOOL ) {
		// the box is before the name
		row.mark = new idPropertyLabel( QString() );
		row.mark->SetIndent( indent );
		row.mark->SetDotted( false );
		// so that the box starts where the other names do, in a row that is as high as the others
		row.mark->setFixedWidth( indent - layout->spacing() );
		row.line->setMinimumHeight( search->sizeHint().height() );
		row.label = new idPropertyLabel( name );
		row.label->SetDotted( false );
		row.label->onClick = [this, index]() {
			SelectRow( index );
			rows[ index ].edit->Toggle();
		};
		layout->addWidget( row.mark );
		layout->addWidget( row.edit );
		layout->addWidget( row.label );
		layout->addStretch( 1 );
		form->addRow( row.line );
	} else {
		if ( row.edit ) {
			layout->addWidget( row.edit, 1 );
		}
		if ( row.button ) {
			layout->addWidget( row.button );
		}
		if ( row.IsHead() ) {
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
	if ( row.IsHead() || row.kind == ROW_BLOCK ) {
		row.label->onClick = [this, index]() {
			const bool several = QApplication::keyboardModifiers() & ( Qt::ControlModifier | Qt::ShiftModifier );
			SelectRow( index );
			page->setFocus();
			if ( !several ) {
				Toggle( index );
			}
		};
	} else if ( !row.label->onClick ) {
		row.label->onClick = [this, index]() {
			SelectRow( index );
			page->setFocus();
		};
	}
	if ( row.IsItem() && row.parent >= 0 && CanReorder( row.parent ) ) {
		row.label->onDrag = [this, index]( const QPoint &position ) { Drag( index, position ); };
		row.label->onDrop = [this, index]( const QPoint &position ) { Drop( index, position ); };
	}
	row.label->setToolTip( tip );
	row.mark->SetFavorite( groups[ row.group ].name == FAVORITES_GROUP && row.parent < 0 );

	QList<QWidget *> parts = { row.line };
	if ( !row.line->isAncestorOf( row.label ) ) {
		parts.append( row.label );
	}
	for ( QWidget *part : parts ) {
		part->setContextMenuPolicy( Qt::CustomContextMenu );
		connect( part, &QWidget::customContextMenuRequested, this, [this, index, part]( const QPoint &position ) {
			if ( !selection.contains( index ) ) {
				SelectRow( index );
			}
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

	if ( row.IsHead() ) {
		const int count = ItemRows( rowIndex ).size();
		menu.addAction( "Add New Element", this, [this, rowIndex]() { AddItem( rowIndex ); } );
		menu.addAction( "Set Count...", this, [this, rowIndex]() { AskCount( rowIndex ); } );
		menu.addAction( "Remove All...", this, [this, rowIndex]() { ChangeCount( rowIndex, 0 ); } )->setEnabled( count > 0 );
	} else if ( row.IsItem() && row.parent >= 0 ) {
		const QList<int>	items = ItemsFor( rowIndex );
		const int			head = row.parent;
		const int			count = ItemRows( head ).size();
		const bool			canMove = CanReorder( head );
		menu.addAction( "Insert Above", this, [this, head, items]() { InsertItem( head, items.first() ); } )->setEnabled( canMove );
		menu.addAction( "Duplicate", this, [this, head, items]() { DuplicateItems( head, items ); } );
		menu.addAction( "Move Up", this, [this, head, items]() { MoveItems( head, items, items.first() - 1 ); } )->setEnabled( canMove && items.first() > 0 );
		menu.addAction( "Move Down", this, [this, head, items]() { MoveItems( head, items, items.last() + 2 ); } )->setEnabled( canMove && items.last() < count - 1 );
		menu.addAction( "Remove", this, [this, head, items]() { RemoveItems( head, items ); } );
	} else {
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
	if ( !IsHeader( row ) ) {
		const QList<int> copied = RowsFor( rowIndex );
		menu.addAction( copied.size() > 1 ? QString( "Copy %1 Properties" ).arg( copied.size() ) : QString( "Copy Property" ), this, [this, copied]() { CopyRows( copied ); } );
		menu.addAction( "Paste Properties", this, [this, rowIndex]() { PasteAt( rowIndex ); } )->setEnabled( CanPaste() );
	}
	menu.addAction( "Copy Key", this, [row]() { QApplication::clipboard()->setText( row.key ); } );
	menu.addAction( "Copy Full Path", this, [row]() { QApplication::clipboard()->setText( row.path ); } );
	if ( row.parent < 0 && !IsHeader( row ) ) {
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
	lastFolded = folded;
	Filter();
}

/*
================
idDeclForm::FoldAll
================
*/
void idDeclForm::FoldAll( bool fold ) {
	folded.clear();
	opened.clear();
	if ( !fold ) {
		OpenBlocks( blockPath_t() );
	}
	for ( int i = 0; fold && i < groups.size(); i++ ) {
		if ( groups[ i ].title ) {
			folded.insert( groups[ i ].name );
		}
	}
	for ( int i = 0; fold && i < rows.size(); i++ ) {
		if ( rows[ i ].IsHead() ) {
			folded.insert( FoldName( rows[ i ] ) );
		}
	}
	lastFolded = folded;
	Update();
}

/*
================
idDeclForm::OpenBlocks

All blocks in this one, and what is in them
================
*/
void idDeclForm::OpenBlocks( const blockPath_t &path ) {
	const docBlock_t *block = document.Block( path );

	for ( int i = 0; block && i < (int)block->blocks.size(); i++ ) {
		blockPath_t child = path;
		child.append( i );
		opened.insert( child );
		OpenBlocks( child );
	}
}

/*
================
idDeclForm::Toggle
================
*/
void idDeclForm::Toggle( int rowIndex ) {
	const row_t row = rows[ rowIndex ];

	if ( row.kind != ROW_BLOCK ) {
		Fold( FoldName( row ) );
		return;
	}
	if ( !opened.remove( row.block ) ) {
		opened.insert( row.block );
	}
	Update();
}

/*
================
idDeclForm::ExpandChanges
================
*/
void idDeclForm::ExpandChanges() {
	for ( const row_t &row : rows ) {
		if ( row.index < 0 && row.kind != ROW_BLOCK ) {
			continue;
		}
		folded.remove( groups[ row.group ].name );
		for ( int parent = row.parent; parent >= 0; parent = rows[ parent ].parent ) {
			folded.remove( FoldName( rows[ parent ] ) );
		}
	}
}

/*
================
idDeclForm::Select
================
*/
void idDeclForm::Select( const QString &key ) {
	const int row = FindRow( key );
	if ( row >= 0 ) {
		SelectRow( row );
	}
}

/*
================
idDeclForm::SelectRow

Ctrl and Shift select several. After an item of a list, Shift stays in that list
================
*/
void idDeclForm::SelectRow( int rowIndex ) {
	const Qt::KeyboardModifiers	modifiers = QApplication::keyboardModifiers();
	const bool					several = selected >= 0 && !IsHeader( rows[ rowIndex ] ) && !IsHeader( rows[ selected ] );
	const bool					sameList = selected >= 0 && rows[ rowIndex ].IsItem() && rows[ rowIndex ].parent >= 0 && rows[ rowIndex ].parent == rows[ selected ].parent && rows[ selected ].IsItem();

	if ( sameList && ( modifiers & Qt::ShiftModifier ) ) {
		selection.clear();
		for ( const int item : ItemRows( rows[ rowIndex ].parent ) ) {
			if ( item >= qMin( selected, rowIndex ) && item <= qMax( selected, rowIndex ) ) {
				selection.insert( item );
			}
		}
		// the first one stays, so that another click changes the range
	} else if ( several && ( modifiers & Qt::ShiftModifier ) ) {
		selection.clear();
		for ( int i = 0; i < rows.size(); i++ ) {
			const bool isBetween = i >= qMin( selected, rowIndex ) && i <= qMax( selected, rowIndex );
			if ( isBetween && !IsHeader( rows[ i ] ) && form->isRowVisible( rows[ i ].line ) ) {
				selection.insert( i );
			}
		}
	} else if ( several && ( modifiers & Qt::ControlModifier ) ) {
		if ( selection.size() > 1 && selection.contains( rowIndex ) ) {
			selection.remove( rowIndex );
			selected = *selection.constBegin();
		} else {
			selection.insert( rowIndex );
			selected = rowIndex;
		}
	} else {
		selection = { rowIndex };
		selected = rowIndex;
	}
	UpdateMarker();
	if ( onSelect ) {
		onSelect( rows[ selected ].key, rows[ selected ].path );
	}
}

/*
================
idDeclForm::RowArea

The place of the name and the value on the page
================
*/
QRect idDeclForm::RowArea( int rowIndex ) const {
	const row_t &	row = rows[ rowIndex ];
	const int		start = NAME_INDENT - 4 + row.depth * LIST_INDENT;
	QRect			area = row.line->geometry();

	if ( row.line->isAncestorOf( row.label ) ) {
		area.setLeft( area.left() + start );
	} else {
		area |= row.label->geometry().adjusted( start, 0, 0, 0 );
	}
	return area.adjusted( 0, -1, 2, 1 );
}

/*
================
idDeclForm::CreateRemoveButton
================
*/
QToolButton *idDeclForm::CreateRemoveButton() {
	QToolButton *button = new QToolButton( page );

	button->setIcon( idEditorStyle::Icon( ICON_CLOSE ) );
	button->setToolTip( "Remove" );
	button->setAccessibleName( "Remove" );
	button->setFocusPolicy( Qt::NoFocus );
	button->hide();
	connect( button, &QToolButton::clicked, this, [this, button]() {
		const int row = button->property( "row" ).toInt();
		if ( row < rows.size() && rows[ row ].IsItem() ) {
			RemoveItems( rows[ row ].parent, ItemsFor( row ) );
		}
	} );
	return button;
}

/*
================
idDeclForm::PlaceRemoveButton

Hides it if the row isn't an item of a list
================
*/
bool idDeclForm::PlaceRemoveButton( QToolButton *button, int rowIndex ) {
	const bool removable = rowIndex >= 0 && dropPlace < 0 && rows[ rowIndex ].IsItem() && rows[ rowIndex ].parent >= 0 && form->isRowVisible( rows[ rowIndex ].line );

	button->setVisible( removable );
	if ( removable ) {
		const QRect area = RowArea( rowIndex );
		button->setProperty( "row", rowIndex );
		// the arrow of a block stays free
		const int arrow = rows[ rowIndex ].kind == ROW_BLOCK ? 12 : 0;
		button->setGeometry( area.left() - area.height() - 1 - arrow, area.top(), area.height(), area.height() );
		button->raise();
	}
	return removable;
}

/*
================
idDeclForm::UpdateHover

The button is beside the row, so only the height of the mouse counts
================
*/
void idDeclForm::UpdateHover() {
	int hovered = -1;

	for ( int i = 0; hoverLine >= 0 && hovered < 0 && i < rows.size(); i++ ) {
		if ( !IsHeader( rows[ i ] ) && rows[ i ].IsItem() && form->isRowVisible( rows[ i ].line ) ) {
			const QRect area = RowArea( i );
			if ( hoverLine >= area.top() && hoverLine <= area.bottom() ) {
				hovered = i;
			}
		}
	}
	// the selected row has one already
	PlaceRemoveButton( hoverButton, hovered == selected ? -1 : hovered );
}

/*
================
idDeclForm::UpdateMarker
================
*/
void idDeclForm::UpdateMarker() {
	if ( !page ) {
		return;
	}
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( !IsHeader( rows[ i ] ) ) {
			rows[ i ].label->SetSelected( selection.contains( i ) );
		}
	}
	PlaceRemoveButton( removeButton, selected );
	UpdateHover();
	page->update();
}

/*
================
idDeclForm::PaintPage

The color behind the selected rows, and the line where a dragged item goes
================
*/
void idDeclForm::PaintPage( QPainter &painter ) {
	painter.setRenderHint( QPainter::Antialiasing );
	painter.setPen( Qt::NoPen );
	painter.setBrush( idEditorStyle::Color( COLOR_ACCENT ) );
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( selection.contains( i ) && !IsHeader( rows[ i ] ) && form->isRowVisible( rows[ i ].line ) ) {
			painter.drawRoundedRect( RowArea( i ), 3, 3 );
		}
	}
	if ( dropPlace >= 0 ) {
		painter.setRenderHint( QPainter::Antialiasing, false );
		painter.fillRect( QRect( NAME_INDENT, dropLine - 1, page->width() - NAME_INDENT, 3 ), idEditorStyle::Color( COLOR_ACCENT_BRIGHT ) );
	}
}

/*
================
idDeclForm::eventFilter
================
*/
bool idDeclForm::eventFilter( QObject *object, QEvent *event ) {
	if ( object == page && ( event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress ) && selected >= 0 && selected < rows.size() && !IsHeader( rows[ selected ] ) ) {
		const QKeyEvent *	key = static_cast<QKeyEvent *>( event );
		const bool			copy = key->matches( QKeySequence::Copy );
		const bool			paste = key->matches( QKeySequence::Paste );
		const bool			remove = key->matches( QKeySequence::Delete );
		if ( copy || paste || remove ) {
			event->accept();
			if ( event->type() == QEvent::KeyPress ) {
				if ( copy ) {
					CopyRows( RowsFor( selected ) );
				} else if ( paste ) {
					PasteAt( selected );
				} else if ( rows[ selected ].IsItem() && rows[ selected ].parent >= 0 ) {
					RemoveItems( rows[ selected ].parent, ItemsFor( selected ) );
				} else if ( rows[ selected ].index >= 0 ) {
					ButtonClicked( selected );
				}
			}
			return true;
		}
	}
	if ( object == page && ( event->type() == QEvent::HoverEnter || event->type() == QEvent::HoverMove || event->type() == QEvent::HoverLeave ) ) {
		hoverLine = event->type() == QEvent::HoverLeave ? -1 : page->mapFromGlobal( QCursor::pos() ).y();
		UpdateHover();
	}
	if ( object == scroll->widget() && ( event->type() == QEvent::LayoutRequest || event->type() == QEvent::Resize ) ) {
		// after the rows have their new places
		QMetaObject::invokeMethod( this, [this]() { UpdateMarker(); }, Qt::QueuedConnection );
	}
	return QWidget::eventFilter( object, event );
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
	QList<bool>	groupSet( groups.size(), false );
	QList<bool>	rowSet( rows.size(), false );
	QList<int>	counts( rows.size(), 0 );

	// what is in a row comes after it, so everything is known when it's reached from the end
	for ( int i = rows.size() - 1; i >= 0; i-- ) {
		row_t &				row = rows[ i ];
		const docBlock_t *	block = document.Block( row.block );
		const bool			set = rowSet[ i ] || row.index >= 0 || row.kind == ROW_BLOCK;

		if ( !block ) {
			return;
		}
		if ( row.IsHead() ) {
			row.count->setText( QString::number( counts[ i ] ) );
		} else {
			QString value = row.kind == ROW_BLOCK ? block->name : row.index >= 0 ? block->values[ row.index ].value : row.field.defaultValue;
			if ( row.index >= 0 && value.isEmpty() && row.field.type == EDITFIELD_BOOL ) {
				value = "1";
			}
			row.edit->SetValue( value );
		}
		if ( !IsHeader( row ) ) {
			row.label->SetModified( set );
			if ( row.edit ) {
				row.edit->SetModified( set );
			}
		}
		groupSet[ row.group ] = groupSet[ row.group ] || set;
		if ( row.parent >= 0 ) {
			rowSet[ row.parent ] = rowSet[ row.parent ] || set;
			counts[ row.parent ]++;
		}
	}
	for ( int i = 0; i < groups.size(); i++ ) {
		if ( groups[ i ].title ) {
			groups[ i ].title->SetModified( groupSet[ i ] );
		}
	}
}

/*
================
idDeclForm::IsFiltering
================
*/
bool idDeclForm::IsFiltering() const {
	return !search->text().trimmed().isEmpty() || changedAction->isChecked() || favoritesAction->isChecked();
}

/*
================
idDeclForm::Filter
================
*/
void idDeclForm::Filter() {
	const QStringList	words = search->text().split( ' ', Qt::SkipEmptyParts );
	const bool			onlySet = changedAction->isChecked();
	const bool			onlyFavorites = favoritesAction->isChecked();
	const bool			everything = !IsFiltering();
	QList<bool>			used( groups.size(), false );
	QList<bool>			matches( rows.size(), false );
	QList<bool>			open( rows.size(), true );

	if ( !form ) {
		return;
	}
	if ( everything == filtering ) {
		// closed blocks have to be searched too
		Update();
		return;
	}
	for ( int i = rows.size() - 1; i >= 0; i-- ) {
		const row_t &	row = rows[ i ];
		const QString	names = row.key + ' ' + DisplayName( row.key ) + ' ' + row.field.description + ' ' + ( row.kind == ROW_BLOCK ? row.edit->Value() : QString() );
		const bool		set = row.index >= 0 || row.kind == ROW_BLOCK;
		bool			match = !onlySet || set;
		for ( const QString &word : words ) {
			match &= names.contains( word, Qt::CaseInsensitive );
		}
		// what the decl sets itself is never hidden without being asked for
		match &= options.showSetup || set || groups[ row.group ].name != SETUP_GROUP;
		match &= !onlyFavorites || groups[ row.group ].name == FAVORITES_GROUP;
		// the list and the block stay with what is found in them
		matches[ i ] = matches[ i ] || match;
		if ( row.parent >= 0 && matches[ i ] ) {
			matches[ row.parent ] = true;
		}
	}
	for ( int i = 0; i < rows.size(); i++ ) {
		const row_t &row = rows[ i ];
		if ( IsHeader( row ) ) {
			continue;
		}
		const bool hasItems = i + 1 < rows.size() && rows[ i + 1 ].parent == i;
		if ( row.IsHead() ) {
			row.label->SetArrow( hasItems, IsOpen( row ) );
			row.count->setEnabled( hasItems );
		} else if ( row.kind == ROW_BLOCK ) {
			row.label->SetArrow( true, IsOpen( row ) );
		}
		used[ row.group ] = used[ row.group ] || matches[ i ];
		open[ i ] = row.parent >= 0 ? open[ row.parent ] && IsOpen( rows[ row.parent ] ) : !everything || !folded.contains( groups[ row.group ].name );
		row.label->SetFound( words );
		form->setRowVisible( row.line, matches[ i ] && open[ i ] );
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

	if ( IsHeader( row ) && row.key == "inherit" ) {
		ChangeParent( row, value );
	} else if ( row.kind == ROW_BLOCK ) {
		document.RenameBlock( row.block, value.trimmed() );
	} else if ( reset ) {
		document.RemoveValue( row.block, row.index );
	} else if ( row.index >= 0 ) {
		document.SetValue( row.block, row.index, value );
	} else {
		document.AddValue( row.block, row.key, value );
	}
}

/*
================
idDeclForm::ChangeParent

An entityDef can't inherit from itself, also not through others
================
*/
void idDeclForm::ChangeParent( const row_t &row, const QString &value ) {
	class idParentVisitor : public idDeclVisitor {
	public:
		QString				parent;
		int					depth = 0;

		virtual void		BeginBlock( const char *, const char *, int, int, int ) override { depth++; }
		virtual void		EndBlock() override { depth--; }
		virtual void		Value( const char *key, const char *parentName, int, int, int ) override {
								if ( depth == 1 && parent.isEmpty() && QString::fromUtf8( key ).compare( "inherit", Qt::CaseInsensitive ) == 0 ) {
									parent = QString::fromUtf8( parentName );
								}
							}
	};
	const QString	type = document.Asset().type;
	const QString	self = document.Asset().name;
	QStringList		above;

	for ( QString name = value; !name.isEmpty() && !above.contains( name, Qt::CaseInsensitive ); ) {
		if ( name.compare( self, Qt::CaseInsensitive ) == 0 ) {
			UpdateValues();
			tell( above.isEmpty() ? QString( "%1 can't inherit from itself." ).arg( self ) : QString( "%1 can't inherit from %2, because %2 already inherits from %1." ).arg( self, value ) );
			return;
		}
		above.append( name );
		idParentVisitor		visitor;
		const QByteArray	text = editorEngine->GetDeclText( type.toUtf8(), name.toUtf8() );
		if ( text.isEmpty() || !editorEngine->ParseDecl( type.toUtf8(), text, visitor ) ) {
			break;
		}
		name = visitor.parent;
	}

	QList<int> own;
	for ( int i = 0; i < document.Root().values.size(); i++ ) {
		if ( document.Root().values[ i ].key.compare( "inherit", Qt::CaseInsensitive ) != 0 ) {
			own.append( i );
		}
	}
	const bool takeAll = !value.isEmpty() && !own.isEmpty() && ask( QString( "Take all properties from %1? This removes everything that %2 sets itself." ).arg( value, self ) );
	document.undo.beginMacro( "Change the parent" );
	for ( int i = own.size() - 1; takeAll && i >= 0; i-- ) {
		document.RemoveValue( blockPath_t(), own[ i ] );
	}
	const int index = document.Root().Find( "inherit" );
	if ( value.isEmpty() ) {
		document.RemoveValue( row.block, index );
	} else if ( index >= 0 ) {
		document.SetValue( row.block, index, value );
	} else {
		document.AddValue( row.block, "inherit", value );
	}
	document.undo.endMacro();
}

/*
================
idDeclForm::FreeKey

For a list like target*: target, target1 or target2, the first one that isn't there
================
*/
QString idDeclForm::FreeKey( const blockPath_t &path, const QString &listKey ) const {
	const docBlock_t *	block = document.Block( path );
	const QString		start = listKey.endsWith( '*' ) ? listKey.chopped( 1 ) : listKey;
	QString				key = start;

	for ( int i = 1; listKey.endsWith( '*' ) && block && block->Find( key ) >= 0; i++ ) {
		key = start + QString::number( i );
	}
	return key;
}

/*
================
idDeclForm::RowsFor
================
*/
QList<int> idDeclForm::RowsFor( int rowIndex ) const {
	QList<int> found = { rowIndex };

	if ( selection.contains( rowIndex ) ) {
		found = selection.values();
		std::sort( found.begin(), found.end() );
	}
	return found;
}

static const char *PROPERTIES_MIME_TYPE = "application/x-idtech4-properties";

/*
================
idDeclForm::CopyRows

As text for other programs too. A list stands for all of its items
================
*/
void idDeclForm::CopyRows( const QList<int> &copied ) {
	QList<int>	all;
	QJsonArray	list;
	QStringList	lines;

	for ( const int row : copied ) {
		// what is in a copied block is already part of it
		bool isInside = false;
		for ( int parent = rows[ row ].parent; parent >= 0; parent = rows[ parent ].parent ) {
			isInside |= copied.contains( parent );
		}
		if ( !isInside ) {
			all.append( rows[ row ].IsHead() ? ItemRows( row ) : QList<int>( { row } ) );
		}
	}
	for ( const int i : all ) {
		const row_t &	row = rows[ i ];
		QJsonObject		entry;
		if ( row.kind == ROW_BLOCK ) {
			const QByteArray text = document.BlockText( row.block );
			entry[ "types" ] = document.TypePath( row.block.mid( 0, row.block.size() - 1 ) );
			entry[ "block" ] = QString::fromUtf8( text );
			lines.append( QString::fromUtf8( text ) );
		} else {
			const QString value = row.edit->Value();
			entry[ "types" ] = document.TypePath( row.block );
			entry[ "key" ] = row.key;
			entry[ "value" ] = value;
			if ( row.parent >= 0 && rows[ row.parent ].kind == ROW_ADD ) {
				entry[ "list" ] = rows[ row.parent ].key;
			}
			lines.append( QString::fromUtf8( editorEngine->FormatWord( row.key.toUtf8(), false ) ) + '\t' + QString::fromUtf8( editorEngine->FormatWord( value.toUtf8(), true ) ) );
		}
		list.append( entry );
	}
	if ( list.isEmpty() ) {
		return;
	}
	QJsonObject content;
	content[ "type" ] = document.Asset().type;
	content[ "properties" ] = list;
	QMimeData *data = new QMimeData;
	data->setData( PROPERTIES_MIME_TYPE, QJsonDocument( content ).toJson( QJsonDocument::Compact ) );
	data->setText( lines.join( '\n' ) + '\n' );
	QApplication::clipboard()->setMimeData( data );
}

/*
================
idDeclForm::CanPaste
================
*/
bool idDeclForm::CanPaste() {
	const QMimeData *data = QApplication::clipboard()->mimeData();
	return data && data->hasFormat( PROPERTIES_MIME_TYPE );
}

/*
================
idDeclForm::PasteAt

Properties go to the closest block around the row that has the type that they were copied from
================
*/
void idDeclForm::PasteAt( int rowIndex ) {
	if ( !CanPaste() ) {
		return;
	}
	const QJsonObject	content = QJsonDocument::fromJson( QApplication::clipboard()->mimeData()->data( PROPERTIES_MIME_TYPE ) ).object();
	const QJsonArray	list = content[ "properties" ].toArray();
	const QString		type = content[ "type" ].toString();
	const blockPath_t	here = rows[ rowIndex ].block;
	const bool			sameType = type.compare( document.Asset().type, Qt::CaseInsensitive ) == 0;
	QList<blockPath_t>	places;
	bool				fits = sameType;

	for ( const QJsonValue &entry : list ) {
		const QString	types = entry.toObject()[ "types" ].toString();
		blockPath_t		place = here;
		while ( !place.isEmpty() && document.TypePath( place ).compare( types, Qt::CaseInsensitive ) != 0 ) {
			place.removeLast();
		}
		if ( document.TypePath( place ).compare( types, Qt::CaseInsensitive ) != 0 ) {
			fits = false;
			place = here;
		}
		places.append( place );
	}
	if ( list.isEmpty() || ( !fits && !ask( sameType ? QString( "The properties come from another kind of block. Paste them here anyway?" )
			: QString( "The properties come from the type %1, and this is a %2. Paste them anyway?" ).arg( type, document.Asset().type ) ) ) ) {
		return;
	}
	document.undo.beginMacro( "Paste" );
	for ( int i = 0; i < list.size(); i++ ) {
		const QJsonObject	entry = list[ i ].toObject();
		const docBlock_t *	block = document.Block( places[ i ] );
		if ( !block ) {
			break;
		}
		if ( entry.contains( "block" ) ) {
			document.PasteBlock( places[ i ], entry[ "block" ].toString().toUtf8() );
			continue;
		}
		const QString	key = entry[ "key" ].toString();
		const QString	value = entry[ "value" ].toString();
		const QString	listKey = entry[ "list" ].toString();
		const int		index = block->Find( key );
		if ( index >= 0 && !listKey.isEmpty() ) {
			// one more in the list
			document.AddValue( places[ i ], FreeKey( places[ i ], listKey ), value );
		} else if ( index >= 0 ) {
			document.SetValue( places[ i ], index, value );
		} else {
			document.AddValue( places[ i ], key, value );
		}
	}
	document.undo.endMacro();
}

/*
================
idDeclForm::Copy
================
*/
void idDeclForm::Copy( const QStringList &keys ) {
	QList<int> copied;
	for ( const QString &key : keys ) {
		const int row = FindRow( key );
		if ( row >= 0 ) {
			copied.append( row );
		}
	}
	CopyRows( copied );
}

/*
================
idDeclForm::Paste
================
*/
void idDeclForm::Paste( const QString &key ) {
	const int row = FindRow( key );
	if ( row >= 0 ) {
		PasteAt( row );
	}
}

/*
================
idDeclForm::ButtonClicked
================
*/
void idDeclForm::ButtonClicked( int rowIndex ) {
	const row_t row = rows[ rowIndex ];

	if ( row.IsHead() ) {
		AddItem( rowIndex );
	} else if ( row.IsItem() && row.parent >= 0 ) {
		RemoveItems( row.parent, { (int)ItemRows( row.parent ).indexOf( rowIndex ) } );
	} else {
		document.RemoveValue( row.block, row.index );
	}
}

/*
================
idDeclForm::FindRow

By the path, or else the first one with this key
================
*/
int idDeclForm::FindRow( const QString &key ) const {
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( rows[ i ].path.compare( key, Qt::CaseInsensitive ) == 0 ) {
			return i;
		}
	}
	for ( int i = 0; i < rows.size(); i++ ) {
		if ( rows[ i ].key.compare( key, Qt::CaseInsensitive ) == 0 ) {
			return i;
		}
	}
	return -1;
}

/*
================
idDeclForm::ItemRows
================
*/
QList<int> idDeclForm::ItemRows( int head ) const {
	QList<int> items;

	for ( int i = head + 1; i < rows.size() && rows[ i ].depth > rows[ head ].depth; i++ ) {
		if ( rows[ i ].parent == head ) {
			items.append( i );
		}
	}
	return items;
}

/*
================
idDeclForm::ItemsFor

All that are selected if this one is, otherwise only this one
================
*/
QList<int> idDeclForm::ItemsFor( int rowIndex ) const {
	const QList<int>	all = ItemRows( rows[ rowIndex ].parent );
	QList<int>			items;

	for ( int i = 0; i < all.size(); i++ ) {
		if ( all[ i ] == rowIndex || ( selection.contains( rowIndex ) && selection.contains( all[ i ] ) ) ) {
			items.append( i );
		}
	}
	return items;
}

/*
================
idDeclForm::CanReorder

Keys like target, target1 and target2 are only numbered, but others with the same start have a meaning
================
*/
bool idDeclForm::CanReorder( int head ) const {
	const row_t &	list = rows[ head ];
	const QString	start = list.key.endsWith( '*' ) ? list.key.chopped( 1 ) : list.key;

	for ( const int item : ItemRows( head ) ) {
		const QString number = rows[ item ].key.mid( start.size() );
		if ( !rows[ item ].IsItem() || std::any_of( number.begin(), number.end(), []( QChar c ) { return !c.isDigit(); } ) ) {
			return false;
		}
	}
	return true;
}

/*
================
idDeclForm::ChangeOpened
================
*/
void idDeclForm::ChangeOpened( const blockPath_t &parent, const std::function<int( int )> &newPlace ) {
	QSet<blockPath_t> changed;

	for ( blockPath_t path : opened ) {
		if ( path.size() > parent.size() && path.mid( 0, parent.size() ) == parent ) {
			path[ parent.size() ] = newPlace( path[ parent.size() ] );
			if ( path[ parent.size() ] < 0 ) {
				continue;
			}
		}
		changed.insert( path );
	}
	opened = changed;
}

/*
================
idDeclForm::AddItem
================
*/
void idDeclForm::AddItem( int head ) {
	const row_t			row = rows[ head ];
	const docBlock_t *	block = document.Block( row.block );

	folded.remove( FoldName( row ) );
	lastFolded = folded;
	if ( row.kind == ROW_BLOCKS ) {
		blockPath_t added = row.block;
		added.append( block->blocks.size() );
		opened.insert( added );
		document.AddBlock( row.block, row.key, QString() );
	} else {
		document.AddValue( row.block, FreeKey( row.block, row.key ), row.field.defaultValue );
	}

	// the new one is where the user goes on
	const int			now = FindRow( row.path );
	const QList<int>	items = now >= 0 ? ItemRows( now ) : QList<int>();
	for ( int i = items.size() - 1; i >= 0; i-- ) {
		if ( rows[ items[ i ] ].IsItem() ) {
			rows[ items[ i ] ].edit->setFocus();
			break;
		}
	}
}

/*
================
idDeclForm::InsertItem
================
*/
void idDeclForm::InsertItem( int head, int before ) {
	const QString path = rows[ head ].path;

	document.undo.beginMacro( "Insert " + rows[ head ].key );
	AddItem( head );
	const int now = FindRow( path );
	MoveItems( now, { (int)ItemRows( now ).size() - 1 }, before );
	document.undo.endMacro();
}

/*
================
idDeclForm::DuplicateItems

Each copy comes after what it was made from
================
*/
void idDeclForm::DuplicateItems( int head, const QList<int> &items ) {
	const row_t row = rows[ head ];

	document.undo.beginMacro( "Duplicate " + row.key );
	for ( int i = items.size() - 1; i >= 0; i-- ) {
		const int	now = FindRow( row.path );
		const row_t	item = rows[ ItemRows( now )[ items[ i ] ] ];
		if ( row.kind == ROW_BLOCKS ) {
			const int place = item.block.last();
			ChangeOpened( row.block, [place]( int other ) { return other > place ? other + 1 : other; } );
			document.DuplicateBlock( item.block );
			continue;
		}
		const bool	canMove = CanReorder( now );
		const QString value = item.edit->Value();
		AddItem( now );
		const int	added = FindRow( row.path );
		const int	last = ItemRows( added ).size() - 1;
		if ( canMove ) {
			const row_t copy = rows[ ItemRows( added )[ last ] ];
			document.SetValue( copy.block, copy.index, value );
			MoveItems( FindRow( row.path ), { last }, items[ i ] + 1 );
		} else if ( const docBlock_t *block = document.Block( row.block ) ) {
			// it can be anywhere in the list, but it's the last one of these keys in the text
			for ( int j = block->values.size() - 1; j >= 0; j-- ) {
				if ( block->values[ j ].value == row.field.defaultValue && block->values[ j ].key.startsWith( row.key.chopped( 1 ), Qt::CaseInsensitive ) ) {
					document.SetValue( row.block, j, value );
					break;
				}
			}
		}
	}
	document.undo.endMacro();
}

/*
================
idDeclForm::RemoveItems
================
*/
void idDeclForm::RemoveItems( int head, const QList<int> &items ) {
	const QList<int>	all = ItemRows( head );
	QList<row_t>		removed;

	for ( const int item : items ) {
		if ( rows[ all[ item ] ].IsItem() ) {
			removed.append( rows[ all[ item ] ] );
		}
	}
	if ( removed.isEmpty() ) {
		return;
	}
	selection.clear();
	selected = -1;
	document.undo.beginMacro( "Remove " + rows[ head ].key );
	// from the end, so that the places of the others stay the same
	for ( int i = removed.size() - 1; i >= 0; i-- ) {
		const row_t &item = removed[ i ];
		if ( item.kind == ROW_BLOCK ) {
			const int place = item.block.last();
			ChangeOpened( item.block.mid( 0, item.block.size() - 1 ), [place]( int other ) { return other == place ? -1 : other > place ? other - 1 : other; } );
			document.RemoveBlock( item.block );
		} else {
			document.RemoveValue( item.block, item.index );
		}
	}
	document.undo.endMacro();
	UpdateMarker();
}

/*
================
idDeclForm::MoveItems

The place is one of the list as it is now, with the items still in it
================
*/
void idDeclForm::MoveItems( int head, const QList<int> &items, int before ) {
	const row_t			row = rows[ head ];
	const QList<int>	all = ItemRows( head );
	QList<int>			places;
	QList<int>			order;
	QList<int>			moved;

	for ( int i = 0; i <= all.size(); i++ ) {
		if ( i == qBound( 0, before, (int)all.size() ) ) {
			for ( const int item : items ) {
				moved.append( order.size() );
				order.append( item );
			}
		}
		if ( i < all.size() ) {
			places.append( row.kind == ROW_BLOCKS ? rows[ all[ i ] ].block.last() : rows[ all[ i ] ].index );
			if ( !items.contains( i ) ) {
				order.append( i );
			}
		}
	}
	if ( std::is_sorted( order.begin(), order.end() ) || !CanReorder( head ) ) {
		return;
	}
	if ( row.kind == ROW_BLOCKS ) {
		ChangeOpened( row.block, [&]( int place ) {
			const int number = places.indexOf( place );
			return number < 0 ? place : places[ order.indexOf( number ) ];
		} );
		document.ReorderBlocks( row.block, places, order );
	} else {
		document.ReorderValues( row.block, places, order );
	}
	SelectItems( row.path, moved );
}

/*
================
idDeclForm::MoveItems
================
*/
void idDeclForm::MoveItems( const QString &list, const QList<int> &items, int before ) {
	const int head = FindRow( list );
	if ( head >= 0 && rows[ head ].IsHead() ) {
		MoveItems( head, items, before );
	}
}

/*
================
idDeclForm::SelectItems
================
*/
void idDeclForm::SelectItems( const QString &list, const QList<int> &items ) {
	const int head = FindRow( list );
	if ( head < 0 ) {
		return;
	}
	const QList<int> all = ItemRows( head );
	selection.clear();
	for ( const int item : items ) {
		if ( item < all.size() ) {
			selection.insert( all[ item ] );
			selected = all[ item ];
		}
	}
	UpdateMarker();
	if ( onSelect && !selection.isEmpty() ) {
		onSelect( rows[ selected ].key, rows[ selected ].path );
	}
}

/*
================
idDeclForm::ChangeCount
================
*/
void idDeclForm::ChangeCount( int head, int count ) {
	const row_t			row = rows[ head ];
	const QList<int>	all = ItemRows( head );
	QList<int>			own;

	for ( int i = 0; i < all.size(); i++ ) {
		// inherited ones can't be removed here
		if ( rows[ all[ i ] ].IsItem() ) {
			own.append( i );
		}
	}
	const int fewer = qMin( all.size() - count, own.size() );
	if ( fewer > 0 ) {
		if ( count > 0 || ask( QString( "Remove all items of %1?" ).arg( DisplayName( row.key ) ) ) ) {
			RemoveItems( head, own.mid( own.size() - fewer ) );
		}
		return;
	}
	if ( count > all.size() ) {
		document.undo.beginMacro( "Add " + row.key );
		for ( int i = all.size(); i < count; i++ ) {
			AddItem( FindRow( row.path ) );
		}
		document.undo.endMacro();
	}
}

/*
================
idDeclForm::SetCount
================
*/
void idDeclForm::SetCount( const QString &list, int count ) {
	const int head = FindRow( list );
	if ( head >= 0 && rows[ head ].IsHead() ) {
		ChangeCount( head, count );
	}
}

/*
================
idDeclForm::AskCount
================
*/
void idDeclForm::AskCount( int head ) {
	const QString	path = rows[ head ].path;
	bool			accepted = false;
	const int		count = QInputDialog::getInt( window(), "Decl Editor", QString( "Number of items in %1" ).arg( DisplayName( rows[ head ].key ) ), ItemRows( head ).size(), 0, 256, 1, &accepted );

	if ( accepted ) {
		SetCount( path, count );
	}
}

/*
================
idDeclForm::Drag

Finds the place between two items that is the closest to the mouse
================
*/
void idDeclForm::Drag( int rowIndex, const QPoint &position ) {
	const QList<int>	all = ItemRows( rows[ rowIndex ].parent );
	const int			y = page->mapFromGlobal( position ).y();
	int					bottom = 0;

	if ( !selection.contains( rowIndex ) ) {
		selection = { rowIndex };
		selected = rowIndex;
	}
	dropPlace = -1;
	for ( int i = 0; i <= all.size(); i++ ) {
		if ( i == all.size() ) {
			// after everything in the last one
			for ( int j = all.last(); j < rows.size() && ( j == all.last() || rows[ j ].depth > rows[ all.last() ].depth ); j++ ) {
				if ( form->isRowVisible( rows[ j ].line ) ) {
					bottom = RowArea( j ).bottom() + 2;
				}
			}
		} else if ( !form->isRowVisible( rows[ all[ i ] ].line ) ) {
			continue;
		}
		const int line = i < all.size() ? RowArea( all[ i ] ).top() - 2 : bottom;
		if ( dropPlace < 0 || qAbs( line - y ) < qAbs( dropLine - y ) ) {
			dropPlace = i;
			dropLine = line;
		}
	}
	scroll->ensureVisible( scroll->horizontalScrollBar()->value(), y, 0, 24 );
	UpdateMarker();
}

/*
================
idDeclForm::Drop
================
*/
void idDeclForm::Drop( int rowIndex, const QPoint &position ) {
	const int	place = dropPlace;
	const QRect	view( scroll->viewport()->mapToGlobal( QPoint( 0, 0 ) ), scroll->viewport()->size() );

	dropPlace = -1;
	// far away from the list means that it was a mistake
	if ( place >= 0 && view.adjusted( 0, -40, 0, 40 ).contains( position ) ) {
		MoveItems( rows[ rowIndex ].parent, ItemsFor( rowIndex ), place );
	}
	UpdateMarker();
}

/*
================
idDeclForm::AddKey
================
*/
void idDeclForm::AddKey( const QString &key ) {
	const docBlock_t *block = document.Block( blockPath_t() );

	if ( key.isEmpty() || !block || key.contains( '"' ) || key.contains( '{' ) || key.contains( '}' ) ) {
		return;
	}
	if ( block->Find( key ) < 0 ) {
		document.AddValue( blockPath_t(), key, QString() );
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
	const int found = FindRow( key );
	if ( found >= 0 && rows[ found ].edit && rows[ found ].path.compare( key, Qt::CaseInsensitive ) == 0 && number == 0 ) {
		return rows[ found ].edit;
	}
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
		count += row.edit && row.kind != ROW_BLOCK && !IsHeader( row ) && form->isRowVisible( row.line );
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
		if ( rows[ i ].key.compare( key, Qt::CaseInsensitive ) == 0 && ( rows[ i ].index >= 0 || rows[ i ].IsHead() ) ) {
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
	const int i = FindRow( key );
	if ( i >= 0 ) {
		QMenu menu;
		FillMenu( i, menu );
		for ( QAction *action : menu.actions() ) {
			if ( action->text() == entry && action->isEnabled() ) {
				action->trigger();
				return true;
			}
		}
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
				keys.append( row.path );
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
	const int row = FindRow( name );
	if ( row >= 0 && rows[ row ].kind == ROW_BLOCK && rows[ row ].path.compare( name, Qt::CaseInsensitive ) == 0 ) {
		Toggle( row );
		return;
	}
	SetFolded( name, !folded.contains( name ) );
}

/*
================
idDeclForm::Hover
================
*/
QToolButton *idDeclForm::Hover( const QString &key ) {
	const int row = FindRow( key );

	hoverLine = row >= 0 ? RowArea( row ).center().y() : -1;
	UpdateHover();
	return hoverButton->isHidden() ? NULL : hoverButton.data();
}

/*
================
idDeclForm::FindLabel
================
*/
idPropertyLabel *idDeclForm::FindLabel( const QString &key ) const {
	const int row = FindRow( key );
	return row >= 0 ? rows[ row ].label : NULL;
}
