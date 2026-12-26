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

#include <QtCore/QDir>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/launcher/NewProjectDialog.h"

/*
================
idNewProjectDialog::idNewProjectDialog
================
*/
idNewProjectDialog::idNewProjectDialog( const QList<projectInfo_t> &projectTemplates, QWidget *parent ) : QDialog( parent ), templates( projectTemplates ) {
	setWindowTitle( "New Project" );

	templateList = new QListWidget;
	for ( const projectInfo_t &info : templates ) {
		templateList->addItem( info.description.isEmpty() ? info.name : info.name + "\n" + info.description );
	}
	templateList->setCurrentRow( 0 );
	templateList->setWordWrap( true );
	templateList->setAccessibleName( "Template" );
	templateList->setSizeAdjustPolicy( QAbstractScrollArea::AdjustToContents );
	templateList->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Maximum );

	nameEdit = new QLineEdit;
	nameEdit->setPlaceholderText( "My Game" );

	const QString documents = QStandardPaths::writableLocation( QStandardPaths::DocumentsLocation );
	locationEdit = new QLineEdit;
	locationEdit->setText( QDir::toNativeSeparators( QSettings().value( "location", documents + "/Projects" ).toString() ) );
	locationEdit->setMinimumWidth( 320 );
	QPushButton *browse = new QPushButton( "Browse..." );
	browse->setAutoDefault( false );
	QHBoxLayout *location = new QHBoxLayout;
	location->addWidget( locationEdit );
	location->addWidget( browse );

	message = new QLabel;
	message->setWordWrap( true );
	message->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
	message->setTextInteractionFlags( Qt::TextSelectableByMouse );
	message->setMinimumHeight( message->fontMetrics().lineSpacing() * 2 );
	message->setAlignment( Qt::AlignTop | Qt::AlignLeft );

	QDialogButtonBox *buttons = new QDialogButtonBox( QDialogButtonBox::Cancel );
	createButton = buttons->addButton( "Create", QDialogButtonBox::AcceptRole );
	createButton->setDefault( true );
	// otherwise it takes over the Enter key while the name is empty
	buttons->button( QDialogButtonBox::Cancel )->setAutoDefault( false );

	QFormLayout *form = new QFormLayout;
	form->setFieldGrowthPolicy( QFormLayout::ExpandingFieldsGrow );
	form->addRow( "Name", nameEdit );
	form->addRow( "Location", location );
	form->addRow( "Template", templateList );
	form->addRow( QString(), message );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addLayout( form );
	layout->addWidget( buttons );

	connect( browse, &QPushButton::clicked, this, [this]() { Browse(); } );
	connect( nameEdit, &QLineEdit::textChanged, this, [this]() { UpdateState(); } );
	connect( locationEdit, &QLineEdit::textChanged, this, [this]() { UpdateState(); } );
	connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

	nameEdit->setFocus();
	UpdateState();
}

/*
================
idNewProjectDialog::Browse
================
*/
void idNewProjectDialog::Browse() {
	const QString folder = QFileDialog::getExistingDirectory( this, "Folder for the new project", locationEdit->text() );
	if ( !folder.isEmpty() ) {
		locationEdit->setText( QDir::toNativeSeparators( folder ) );
	}
}

/*
================
idNewProjectDialog::UpdateState
================
*/
void idNewProjectDialog::UpdateState() {
	const QString location = QDir::fromNativeSeparators( locationEdit->text() );
	const QString error = CheckNewProject( nameEdit->text(), location );

	createButton->setEnabled( error.isEmpty() );
	createButton->setDefault( true );
	if ( error.isEmpty() ) {
		message->setText( QString( "Creates %1" ).arg( QDir::toNativeSeparators( QDir( location ).filePath( ProjectFolderName( nameEdit->text() ) ) ) ) );
	} else {
		message->setText( error );
	}
}

/*
================
idNewProjectDialog::accept
================
*/
void idNewProjectDialog::accept() {
	const QString	location = QDir::cleanPath( QDir::fromNativeSeparators( locationEdit->text() ) );
	const int		row = qMax( 0, templateList->currentRow() );
	QString			error;

	projectFile = CreateProject( templates[ row ], nameEdit->text(), location, error );
	if ( projectFile.isEmpty() ) {
		QMessageBox::warning( this, "New Project", error );
		return;
	}
	QSettings().setValue( "location", location );
	QDialog::accept();
}
