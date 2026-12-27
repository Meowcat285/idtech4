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

#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/AssetDialogs.h"
#include "tools/style/EditorStyle.h"

/*
================
idAssetDialog::idAssetDialog
================
*/
idAssetDialog::idAssetDialog( idAssetReferences &assetReferences, const asset_t &shownAsset, assetDialogMode_t dialogMode, QWidget *parent ) : QDialog( parent ), name( NULL ),
								okButton( NULL ), references( assetReferences ), asset( shownAsset ), mode( dialogMode ), note( NULL ) {
	const QString		label = asset.kind == ASSET_DECL ? asset.type + ' ' + asset.name : asset.file;
	QVBoxLayout *		layout = new QVBoxLayout( this );
	QDialogButtonBox *	buttons = new QDialogButtonBox( mode == ASSETDIALOG_USES ? QDialogButtonBox::Close : QDialogButtonBox::Cancel );

	uses = references.Find( asset );
	resize( 640, 420 );

	const auto text = [layout]( const QString &words ) {
		QLabel *l = new QLabel( words );
		l->setTextFormat( Qt::PlainText );
		l->setWordWrap( true );
		layout->addWidget( l );
		return l;
	};
	const QString places = uses.size() == 1 ? QString( "1 place has" ) : QString( "%1 places have" ).arg( uses.size() );
	if ( mode == ASSETDIALOG_RENAME ) {
		setWindowTitle( "Rename" );
		text( QString( "New name of %1" ).arg( label ) );
		name = new QLineEdit( idAssetReferences::EditableName( asset ) );
		name->setAccessibleName( "New name" );
		layout->addWidget( name );
		// the folders usually stay
		name->setSelection( name->text().lastIndexOf( '/' ) + 1, name->text().size() );
		connect( name, &QLineEdit::textChanged, this, [this]() { UpdateName(); } );
		note = text( QString() );
		text( uses.isEmpty() ? QString( "Nothing else in the project has this name." ) : places + " this name. The checked ones are changed too. Words inside a longer text aren't checked, because they may mean something else." );
		bool inMap = false;
		for ( const assetUse_t &use : uses ) {
			inMap |= use.asset.kind == ASSET_MAP;
		}
		if ( inMap ) {
			// the compiled files have the names of materials and models
			text( "Maps in the list have to be compiled again afterwards." );
		}
		okButton = buttons->addButton( "Rename", QDialogButtonBox::AcceptRole );
	} else if ( mode == ASSETDIALOG_DELETE ) {
		setWindowTitle( "Delete" );
		text( references.IsAlone( asset ) ? QString( "Do you want to move %1 to the trash?" ).arg( asset.kind == ASSET_DECL ? label + " and its file " + asset.file : label )
						: QString( "Do you want to remove %1 from %2? The other decls in the file stay. This can't be undone." ).arg( label, asset.file ) );
		text( uses.isEmpty() ? QString( "Nothing else in the project has this name." ) : places + " this name and may not work without it:" );
		okButton = buttons->addButton( "Delete", QDialogButtonBox::AcceptRole );
	} else {
		setWindowTitle( "What Uses This" );
		text( uses.isEmpty() ? QString( "Nothing in the project has the name of %1. A script can still put the name together while the game runs." ).arg( label )
						: places + QString( " the name of %1. Double-click one to go there." ).arg( label ) );
	}

	list = new QTreeWidget;
	list->setHeaderLabels( { "Asset", "Line", "Text" } );
	list->setRootIsDecorated( false );
	list->setAccessibleName( "Places with the name" );
	for ( const assetUse_t &use : uses ) {
		const QString where = use.asset.name.isEmpty() ? use.file : use.asset.kind == ASSET_DECL ? use.asset.type + ' ' + use.asset.name : use.asset.file;
		QTreeWidgetItem *item = new QTreeWidgetItem( list, { where, QString::number( use.line ), use.text } );
		item->setToolTip( 0, use.file );
		item->setToolTip( 2, use.text );
		if ( mode == ASSETDIALOG_RENAME ) {
			if ( use.asset.root == ROOT_PROJECT || use.asset.name.isEmpty() ) {
				item->setCheckState( 0, use.isSure ? Qt::Checked : Qt::Unchecked );
			} else {
				item->setDisabled( true );
				item->setToolTip( 0, "Files of the engine can't be changed" );
			}
		}
	}
	list->header()->setStretchLastSection( true );
	list->resizeColumnToContents( 0 );
	list->setColumnWidth( 0, qBound( 160, list->columnWidth( 0 ), 280 ) );
	list->resizeColumnToContents( 1 );
	list->setVisible( !uses.isEmpty() );
	layout->addWidget( list, 1 );
	connect( list, &QTreeWidget::itemDoubleClicked, this, [this]( QTreeWidgetItem *item ) {
		if ( mode == ASSETDIALOG_USES && onShow ) {
			onShow( uses[ list->indexOfTopLevelItem( item ) ] );
		}
	} );

	problem = text( QString() );
	QPalette red = problem->palette();
	red.setColor( QPalette::WindowText, idEditorStyle::Color( COLOR_ERROR ) );
	problem->setPalette( red );
	problem->hide();
	layout->addWidget( buttons );
	if ( uses.isEmpty() ) {
		resize( 480, sizeHint().height() );
	}
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
	connect( buttons, &QDialogButtonBox::accepted, this, [this]() { Apply(); } );
	if ( name ) {
		UpdateName();
		name->setFocus();
	}
}

/*
================
idAssetDialog::NewName
================
*/
QString idAssetDialog::NewName() const {
	return name ? name->text().trimmed() : QString();
}

/*
================
idAssetDialog::UpdateName
================
*/
void idAssetDialog::UpdateName() {
	const QString	file = references.NewFile( asset, NewName() );
	QString			error;
	const bool		valid = references.CheckName( asset, NewName(), error );
	const bool		same = NewName() == idAssetReferences::EditableName( asset );

	note->setText( file == asset.file ? QString( "The file stays %1" ).arg( asset.file ) : QString( "The file becomes %1" ).arg( file ) );
	problem->setText( error );
	// nothing was typed yet
	problem->setVisible( !valid && !same );
	okButton->setEnabled( valid );
}

/*
================
idAssetDialog::Apply
================
*/
void idAssetDialog::Apply() {
	QString	error;
	bool	done;

	if ( mode == ASSETDIALOG_RENAME ) {
		QList<assetUse_t> checked;
		for ( int i = 0; i < uses.size(); i++ ) {
			if ( list->topLevelItem( i )->checkState( 0 ) == Qt::Checked && !list->topLevelItem( i )->isDisabled() ) {
				checked.append( uses[ i ] );
			}
		}
		done = references.Rename( asset, NewName(), checked, error );
	} else {
		done = references.Delete( asset, error );
	}
	if ( done ) {
		accept();
	} else {
		problem->setText( error );
		problem->show();
	}
}
