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
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/AssetPicker.h"

/*
================
idAssetPickDialog::idAssetPickDialog
================
*/
idAssetPickDialog::idAssetPickDialog( const QString &title, const idAssetList &all, const std::function<bool( const asset_t &asset )> &fits, const QString &projectName, const QString &currentKey, QWidget *parent ) : QDialog( parent ) {
	setWindowTitle( title );
	resize( 860, 560 );
	assets.Filter( all, fits );

	browser = new idAssetBrowser( assets, projectName );
	QLabel *name = new QLabel;
	name->setTextFormat( Qt::PlainText );
	buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel );
	QHBoxLayout *bottom = new QHBoxLayout;
	bottom->addWidget( name, 1 );
	bottom->addWidget( buttons );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addWidget( browser, 1 );
	layout->addLayout( bottom );

	const auto update = [this, name]() {
		const asset_t *asset = Selected();
		name->setText( asset ? asset->type + ": " + asset->name : assets.Num() > 0 ? QString() : QString( "The project has no asset that fits here" ) );
		buttons->button( QDialogButtonBox::Ok )->setEnabled( asset != NULL );
	};
	connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
	browser->onSelect = update;
	browser->onOpen = [this]( const asset_t & ) { accept(); };

	// where the current one is, or everything without the need to look through folders
	const QStringList types = assets.Types();
	if ( ( currentKey.isEmpty() || !browser->ShowAsset( currentKey ) ) && !types.isEmpty() ) {
		browser->ShowType( types.first(), QString() );
	}
	update();
	browser->search->setFocus();
}
