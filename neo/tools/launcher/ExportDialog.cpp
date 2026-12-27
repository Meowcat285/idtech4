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
#include <QtCore/QEventLoop>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QVBoxLayout>

#include "tools/launcher/ExportDialog.h"

/*
================
idExportDialog::idExportDialog
================
*/
idExportDialog::idExportDialog( const QString &name, const QString &file, const QString &program, QWidget *parent ) : QDialog( parent ), projectName( name ), projectFile( file ), engineProgram( program ) {
	setWindowTitle( QString( "Export %1" ).arg( name ) );

	shippingButton = new QRadioButton( "Shipping: for players" );
	testButton = new QRadioButton( "Testing: with debug information and all commands" );
	const bool test = QSettings().value( "exportTest" ).toBool();
	shippingButton->setChecked( !test );
	testButton->setChecked( test );
	QVBoxLayout *types = new QVBoxLayout;
	types->addWidget( shippingButton );
	types->addWidget( testButton );

	const QString documents = QStandardPaths::writableLocation( QStandardPaths::DocumentsLocation );
	locationEdit = new QLineEdit;
	locationEdit->setText( QDir::toNativeSeparators( QSettings().value( "exportLocation", documents + "/Exports" ).toString() ) );
	locationEdit->setMinimumWidth( 320 );
	QPushButton *browse = new QPushButton( "Browse..." );
	browse->setAutoDefault( false );
	QHBoxLayout *location = new QHBoxLayout;
	location->addWidget( locationEdit );
	location->addWidget( browse );

	message = new QLabel;
	message->setWordWrap( true );
	message->setTextFormat( Qt::PlainText );
	message->setTextInteractionFlags( Qt::TextSelectableByMouse );
	message->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
	message->setMinimumHeight( message->fontMetrics().lineSpacing() * 2 );
	message->setAlignment( Qt::AlignTop | Qt::AlignLeft );

	QDialogButtonBox *buttons = new QDialogButtonBox( QDialogButtonBox::Cancel );
	exportButton = buttons->addButton( "Export", QDialogButtonBox::AcceptRole );
	exportButton->setDefault( true );
	buttons->button( QDialogButtonBox::Cancel )->setAutoDefault( false );

	QFormLayout *form = new QFormLayout;
	form->setFieldGrowthPolicy( QFormLayout::ExpandingFieldsGrow );
	form->addRow( "Location", location );
	form->addRow( "Purpose", types );
	form->addRow( QString(), message );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->addLayout( form );
	layout->addWidget( buttons );

	connect( browse, &QPushButton::clicked, this, [this]() { Browse(); } );
	connect( locationEdit, &QLineEdit::textChanged, this, [this]() { UpdateState(); } );
	connect( testButton, &QRadioButton::toggled, this, [this]() { UpdateState(); } );
	connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

	UpdateState();
}

/*
================
idExportDialog::Location
================
*/
QString idExportDialog::Location() const {
	const QString text = QDir::fromNativeSeparators( locationEdit->text().trimmed() );
	return text.isEmpty() ? text : QDir::cleanPath( text );
}

/*
================
idExportDialog::Type
================
*/
exportType_t idExportDialog::Type() const {
	return testButton->isChecked() ? EXPORT_TEST : EXPORT_SHIPPING;
}

/*
================
idExportDialog::Browse
================
*/
void idExportDialog::Browse() {
	const QString folder = QFileDialog::getExistingDirectory( this, "Folder for the export", locationEdit->text() );
	if ( !folder.isEmpty() ) {
		locationEdit->setText( QDir::toNativeSeparators( folder ) );
	}
}

/*
================
idExportDialog::UpdateState
================
*/
void idExportDialog::UpdateState() {
	const bool valid = QDir::isAbsolutePath( Location() );

	exportButton->setEnabled( valid );
	exportButton->setDefault( true );
	if ( !valid ) {
		message->setText( "Choose a folder for the export" );
		return;
	}
	const QString folder = ExportFolder( projectName, Location(), Type() );
	message->setText( QString( IsOldExport( folder ) ? "Replaces the export in %1" : "Creates %1" ).arg( QDir::toNativeSeparators( folder ) ) );
}

/*
================
idExportDialog::RunWithProgress

Copies in another thread, so that the window keeps working
================
*/
bool idExportDialog::RunWithProgress( const exportJob_t &job ) {
	std::atomic<int>	filesDone( 0 );
	std::atomic<bool>	cancel( false );
	bool				ok = false;
	QString				error;
	QProgressDialog		progress( QString( "Building the levels of %1..." ).arg( projectName ), "Cancel", 0, job.files.size() + 1, this );
	QTimer				timer;
	QThread *			thread = QThread::create( [&]() { ok = RunExport( job, filesDone, cancel, error ); } );

	progress.setWindowModality( Qt::WindowModal );
	progress.setAutoClose( false );
	progress.setAutoReset( false );
	// it stays open until the thread has cleaned up
	progress.disconnect( SIGNAL( canceled() ) );
	connect( &progress, &QProgressDialog::canceled, &progress, [&]() {
		cancel = true;
		progress.setLabelText( "Canceling..." );
	} );
	connect( &timer, &QTimer::timeout, &progress, [&]() {
		if ( filesDone > 0 && !cancel ) {
			progress.setLabelText( QString( "Exporting %1..." ).arg( projectName ) );
		}
		progress.setValue( filesDone );
	} );
	QEventLoop loop;
	connect( thread, &QThread::finished, &loop, &QEventLoop::quit );

	thread->start();
	timer.start( 50 );
	loop.exec();
	timer.stop();
	thread->wait();
	delete thread;
	progress.hide();

	if ( !ok && !error.isEmpty() ) {
		QMessageBox::warning( this, windowTitle(), error );
	}
	return ok;
}

/*
================
idExportDialog::ShowResult
================
*/
void idExportDialog::ShowResult( const exportJob_t &job ) {
	QMessageBox box( job.warnings.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, windowTitle(),
					QString( "%1 was exported to %2" ).arg( projectName, QDir::toNativeSeparators( job.target ) ), QMessageBox::Ok, this );
	box.setTextFormat( Qt::PlainText );
	box.setInformativeText( job.warnings.join( "\n\n" ) );
	QPushButton *show = box.addButton( "Show Folder", QMessageBox::ActionRole );
	box.exec();
	if ( box.clickedButton() == show ) {
		QDesktopServices::openUrl( QUrl::fromLocalFile( job.target ) );
	}
}

/*
================
idExportDialog::accept
================
*/
void idExportDialog::accept() {
	exportJob_t	job;
	QString		error;

	if ( !PrepareExport( projectFile, engineProgram, Location(), Type(), job, error ) ) {
		QMessageBox::warning( this, windowTitle(), error );
		return;
	}
	QSettings().setValue( "exportLocation", Location() );
	QSettings().setValue( "exportTest", Type() == EXPORT_TEST );
	if ( RunWithProgress( job ) ) {
		ShowResult( job );
		QDialog::accept();
	}
}
