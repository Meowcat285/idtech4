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
#include <QtWidgets/QApplication>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/DeclForm.h"
#include "tools/style/EditorStyle.h"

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
================
idDeclForm::idDeclForm
================
*/
idDeclForm::idDeclForm( idDeclDocument &declDocument, idAssetPicker *assetPicker ) : document( declDocument ), picker( assetPicker ), form( NULL ) {
	search = CreateSearchField( "Search properties" );
	changedButton = new QToolButton;
	changedButton->setText( "Set here" );
	changedButton->setToolTip( "Only show the properties that this decl sets itself" );
	changedButton->setCheckable( true );
	QHBoxLayout *bar = new QHBoxLayout;
	bar->addWidget( search, 1 );
	bar->addWidget( changedButton );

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
	connect( changedButton, &QToolButton::toggled, this, [this]() { Filter(); } );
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
	return QString( "%1 %2 %3 %4 %5" ).arg( row.kind ).arg( row.field.type ).arg( row.key, row.field.source, row.field.options.join( ';' ) );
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
		newGroups.append( { name, NULL } );
		return (int)newGroups.size() - 1;
	};
	const auto add = [&]( rowKind_t kind, const fieldInfo_t &field, const QString &key, int index, const QString &groupName ) {
		if ( index >= 0 ) {
			used[ index ] = true;
		}
		newRows.append( { kind, field, key, index, NULL, NULL, NULL, NULL, group( groupName ) } );
	};

	if ( isEntityDef ) {
		// what everything else depends on
		fieldInfo_t inherit = idFieldCollector::TextField( "inherit", QString() );
		inherit.type = EDITFIELD_DECL;
		inherit.options.append( "entityDef" );
		inherit.description = "entityDef that this one gets all values from that it doesn't set itself";
		add( ROW_VALUE, inherit, "inherit", block->Find( "inherit" ), "Entity" );
		fieldInfo_t spawnclass = idFieldCollector::TextField( "spawnclass", QString() );
		spawnclass.type = EDITFIELD_CLASS;
		spawnclass.description = "C++ or script class of the entity, which decides what properties it has";
		for ( int i = 0; i < collector.inherited.size(); i++ ) {
			if ( collector.inherited[ i ].first.compare( "spawnclass", Qt::CaseInsensitive ) == 0 ) {
				spawnclass.defaultValue = collector.inherited[ i ].second;
				collector.inherited.removeAt( i-- );
			}
		}
		add( ROW_VALUE, spawnclass, "spawnclass", block->Find( "spawnclass" ), "Entity" );
	}

	for ( const fieldInfo_t &field : collector.fields ) {
		const QString	source = field.source.isEmpty() && isEntityDef ? QString( "Entity" ) : field.source;
		const bool		wildcard = field.name.endsWith( '*' );
		const QString	prefix = wildcard ? field.name.chopped( 1 ) : field.name;

		if ( !wildcard && !field.isList ) {
			add( ROW_VALUE, field, field.name, block->Find( field.name ), source );
			continue;
		}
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
				add( ROW_LIST, field, key, i, source );
			}
		}
		if ( wildcard ) {
			for ( int i = 0; i < collector.inherited.size(); i++ ) {
				if ( collector.inherited[ i ].first.startsWith( prefix, Qt::CaseInsensitive ) && block->Find( collector.inherited[ i ].first ) < 0 ) {
					fieldInfo_t single = field;
					single.defaultValue = collector.inherited[ i ].second;
					add( ROW_VALUE, single, collector.inherited[ i ].first, -1, source );
					collector.inherited.removeAt( i-- );
				}
			}
		}
		add( ROW_ADD, field, field.name, -1, source );
	}

	for ( int i = 0; i < block->values.size(); i++ ) {
		if ( !used[ i ] ) {
			const QString &key = block->values[ i ].key;
			// it's there twice, or no field describes it
			add( block->Find( key ) == i ? ROW_VALUE : ROW_LIST, idFieldCollector::TextField( key, QString() ), key, i, "Other keys" );
		}
	}
	for ( const QPair<QString, QString> &value : collector.inherited ) {
		if ( block->Find( value.first ) < 0 ) {
			add( ROW_VALUE, idFieldCollector::TextField( value.first, value.second ), value.first, -1, "Other keys" );
		}
	}
	if ( isEntityDef ) {
		group( "Other keys" );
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

	bool same = form != NULL && newRows.size() == rows.size() && newGroups.size() == groups.size();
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
	QWidget *page = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( page );
	form = new idPropertyForm;
	form->setFieldGrowthPolicy( QFormLayout::AllNonFixedFieldsGrow );
	layout->setContentsMargins( 0, 4, 6, 4 );
	layout->addLayout( form );
	layout->addStretch( 1 );

	for ( int g = 0; g < groups.size(); g++ ) {
		if ( groups.size() > 1 || !groups[ g ].name.isEmpty() ) {
			QLabel *title = new QLabel( groups[ g ].name );
			QFont font = title->font();
			font.setBold( true );
			title->setFont( font );
			title->setContentsMargins( 0, g > 0 ? 10 : 0, 0, 2 );
			form->addRow( title );
			groups[ g ].title = title;
		}
		for ( int i = 0; i < rows.size(); i++ ) {
			if ( rows[ i ].group == g ) {
				CreateRow( i );
			}
		}
		if ( groups[ g ].name == "Other keys" ) {
			QLineEdit *key = new QLineEdit;
			key->setPlaceholderText( "Name of a new key" );
			key->setAccessibleName( "Name of a new key" );
			connect( key, &QLineEdit::returnPressed, this, [this, key]() { AddKey( key->text().trimmed() ); } );
			form->addRow( key );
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
	row_t &		row = rows[ index ];
	QString		tip = row.key;

	row.line = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( row.line );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 3 );
	row.button = new QToolButton;
	row.button->setAutoRaise( true );
	row.button->setFocusPolicy( Qt::NoFocus );
	connect( row.button, &QToolButton::clicked, this, [this, index]() { ButtonClicked( index ); } );

	if ( row.kind == ROW_ADD ) {
		row.button->setIcon( idEditorStyle::Icon( ICON_ADD ) );
		row.button->setText( "Add" );
		row.button->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
		layout->addWidget( row.button );
		layout->addStretch( 1 );
	} else {
		row.edit = new idValueEdit( row.field, picker );
		row.edit->onEdited = [this, index]( const QString &value ) { Edited( index, value ); };
		row.button->setIcon( idEditorStyle::Icon( row.kind == ROW_LIST ? ICON_REMOVE : ICON_UNDO ) );
		row.button->setToolTip( row.kind == ROW_LIST ? "Remove" : "Reset, which removes the key" );
		QSizePolicy policy = row.button->sizePolicy();
		policy.setRetainSizeWhenHidden( true );
		row.button->setSizePolicy( policy );
		layout->addWidget( row.edit, 1 );
		layout->addWidget( row.button );
	}
	row.button->setAccessibleName( row.button->toolTip().isEmpty() ? "Add " + row.key : row.button->toolTip() );

	if ( !row.field.description.isEmpty() ) {
		tip += "\n" + row.field.description;
	}
	if ( !row.field.defaultValue.isEmpty() ) {
		tip += "\nDefault: " + row.field.defaultValue;
	}
	if ( row.field.valueMin < row.field.valueMax ) {
		tip += QString( "\nFrom %1 to %2" ).arg( row.field.valueMin ).arg( row.field.valueMax );
	}
	row.label = form->AddProperty( row.key, row.line );
	row.label->setTextFormat( Qt::PlainText );
	row.label->setToolTip( tip );
}

/*
================
idDeclForm::UpdateValues
================
*/
void idDeclForm::UpdateValues() {
	const docBlock_t *block = document.Block( path );

	for ( row_t &row : rows ) {
		if ( !row.edit || !block ) {
			continue;
		}
		const bool set = row.index >= 0;
		QString value = set ? block->values[ row.index ].value : row.field.defaultValue;
		if ( set && value.isEmpty() && row.field.type == EDITFIELD_BOOL ) {
			value = "1";
		}
		row.edit->SetValue( value );
		row.label->SetModified( set );
		row.button->setVisible( set );
	}
}

/*
================
idDeclForm::Filter
================
*/
void idDeclForm::Filter() {
	const QStringList	words = search->text().split( ' ', Qt::SkipEmptyParts );
	QList<bool>			used( groups.size(), false );

	if ( !form ) {
		return;
	}
	for ( const row_t &row : rows ) {
		bool visible = !changedButton->isChecked() || row.index >= 0;
		for ( const QString &word : words ) {
			visible &= row.key.contains( word, Qt::CaseInsensitive ) || row.field.description.contains( word, Qt::CaseInsensitive );
		}
		form->setRowVisible( row.line, visible );
		used[ row.group ] |= visible;
	}
	for ( int i = 0; i < groups.size(); i++ ) {
		if ( groups[ i ].title ) {
			form->setRowVisible( groups[ i ].title, used[ i ] || ( words.isEmpty() && !changedButton->isChecked() ) );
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
	const bool reset = value.isEmpty() && row.field.defaultValue.isEmpty() && row.kind == ROW_VALUE && groups[ row.group ].name != "Other keys";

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
		if ( row.key.compare( key, Qt::CaseInsensitive ) == 0 && row.index >= 0 ) {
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
		count += row.edit && form->isRowVisible( row.line );
	}
	return count;
}

/*
================
idDeclForm::Reset

The same as the button beside a value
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
