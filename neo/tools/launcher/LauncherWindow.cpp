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
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QMimeData>
#include <QtCore/QSettings>
#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QPainter>
#include <QtGui/QShortcut>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyledItemDelegate>
#include <QtWidgets/QVBoxLayout>

#include "tools/launcher/ExportDialog.h"
#include "tools/launcher/LauncherWindow.h"
#include "tools/launcher/NewProjectDialog.h"
#include "tools/style/EditorStyle.h"

/*
===============================================================================

	idProjectDelegate

	Draws a row of the list: a tile with the first letter, the name, the folder
	and when the project was last opened.

===============================================================================
*/

class idProjectDelegate : public QStyledItemDelegate {
public:
	using					QStyledItemDelegate::QStyledItemDelegate;

	virtual void			paint( QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index ) const override;
	virtual QSize			sizeHint( const QStyleOptionViewItem &option, const QModelIndex &index ) const override;

private:
	static QString			LastOpened( const QDateTime &time );
};

/*
================
idProjectDelegate::LastOpened
================
*/
QString idProjectDelegate::LastOpened( const QDateTime &time ) {
	if ( !time.isValid() ) {
		return "Never opened";
	}
	const qint64 days = time.date().daysTo( QDate::currentDate() );
	if ( days == 0 ) {
		return "Today, " + QLocale().toString( time.time(), QLocale::ShortFormat );
	}
	if ( days == 1 ) {
		return "Yesterday";
	}
	return QLocale().toString( time.date(), QLocale::ShortFormat );
}

/*
================
idProjectDelegate::sizeHint
================
*/
QSize idProjectDelegate::sizeHint( const QStyleOptionViewItem &option, const QModelIndex &index ) const {
	return QSize( 200, option.fontMetrics.lineSpacing() * 2 + 26 );
}

/*
================
idProjectDelegate::paint
================
*/
void idProjectDelegate::paint( QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index ) const {
	QStyleOptionViewItem	item = option;
	const QString			name = index.data().toString();
	const QString			error = index.data( idProjectList::ROLE_ERROR ).toString();
	const QString			folder = QDir::toNativeSeparators( QFileInfo( index.data( idProjectList::ROLE_FILE ).toString() ).path() );
	const bool				selected = option.state & QStyle::State_Selected;

	// the style draws the background, so that selected rows look like everywhere else
	option.widget->style()->drawPrimitive( QStyle::PE_PanelItemViewItem, &item, painter, option.widget );

	painter->save();
	painter->setRenderHint( QPainter::Antialiasing );

	const QPalette::ColorGroup group = ( option.state & QStyle::State_Active ) ? QPalette::Active : QPalette::Inactive;
	const QColor text = option.palette.color( group, selected ? QPalette::HighlightedText : QPalette::Text );
	QColor faint = text;
	faint.setAlphaF( selected ? 0.9f : 0.7f );

	const QRect		inner = option.rect.adjusted( 12, 8, -12, -8 );
	const QRect		tile( inner.left(), inner.top(), inner.height(), inner.height() );
	int				hue = 200;
	for ( const QChar &c : name ) {
		hue = ( hue * 31 + c.unicode() ) % 360;
	}
	painter->setPen( Qt::NoPen );
	painter->setBrush( error.isEmpty() ? QColor::fromHsl( hue, 110, 95 ) : QColor( 128, 128, 128 ) );
	painter->drawRoundedRect( tile, 3, 3 );
	QFont font = option.font;
	font.setBold( true );
	font.setPixelSize( tile.height() / 2 );
	painter->setFont( font );
	painter->setPen( Qt::white );
	painter->drawText( tile, Qt::AlignCenter, name.left( 1 ).toUpper() );

	// when it was opened, on the right
	const QString	opened = LastOpened( index.data( idProjectList::ROLE_LASTOPENED ).toDateTime() );
	const int		openedWidth = option.fontMetrics.horizontalAdvance( opened );
	QRect			lines = inner.adjusted( tile.width() + 12, 0, 0, 0 );
	painter->setFont( option.font );
	painter->setPen( faint );
	painter->drawText( lines, Qt::AlignRight | Qt::AlignVCenter, opened );
	lines.setRight( lines.right() - openedWidth - 16 );

	font = option.font;
	font.setBold( true );
	painter->setFont( font );
	painter->setPen( text );
	painter->drawText( QRect( lines.left(), lines.top(), lines.width(), lines.height() / 2 ), Qt::AlignLeft | Qt::AlignVCenter,
						QFontMetrics( font ).elidedText( name, Qt::ElideRight, lines.width() ) );
	painter->setFont( option.font );
	painter->setPen( faint );
	painter->drawText( QRect( lines.left(), lines.top() + lines.height() / 2, lines.width(), lines.height() / 2 ), Qt::AlignLeft | Qt::AlignVCenter,
						option.fontMetrics.elidedText( error.isEmpty() ? folder : error, Qt::ElideMiddle, lines.width() ) );

	painter->restore();
}

/*
===============================================================================

	idLauncherWindow

===============================================================================
*/

/*
================
idLauncherWindow::idLauncherWindow
================
*/
idLauncherWindow::idLauncherWindow() {
	resize( 760, 520 );
	setAcceptDrops( true );

	search = CreateSearchField( "Search projects" );
	QPushButton *addButton = new QPushButton( idEditorStyle::Icon( ICON_ADD ), "Add Existing..." );
	QPushButton *newButton = new QPushButton( idEditorStyle::Icon( ICON_NEW ), "New Project..." );
	QHBoxLayout *top = new QHBoxLayout;
	top->addWidget( search, 1 );
	top->addWidget( addButton );
	top->addWidget( newButton );

	filter = new QSortFilterProxyModel( this );
	filter->setSourceModel( &projects );
	filter->setFilterRole( idProjectList::ROLE_SEARCH );
	filter->setFilterCaseSensitivity( Qt::CaseInsensitive );

	list = new QListView;
	list->setModel( filter );
	list->setItemDelegate( new idProjectDelegate( list ) );
	list->setAccessibleName( "Projects" );
	list->setVerticalScrollMode( QAbstractItemView::ScrollPerPixel );
	list->setContextMenuPolicy( Qt::CustomContextMenu );

	pages = new QStackedWidget;
	pages->addWidget( list );
	pages->addWidget( CreateEmptyPage() );

	status = new QLabel;
	status->setTextFormat( Qt::PlainText );
	removeButton = new QPushButton( idEditorStyle::Icon( ICON_REMOVE ), "Remove from List" );
	folderButton = new QPushButton( idEditorStyle::Icon( ICON_FOLDER ), "Show Folder" );
	exportButton = new QPushButton( idEditorStyle::Icon( ICON_EXPORT ), "Export..." );
	playButton = new QPushButton( idEditorStyle::Icon( ICON_PLAY ), "Play" );
	openButton = new QPushButton( idEditorStyle::Icon( ICON_OPEN ), "Open" );
	openButton->setDefault( true );
	QHBoxLayout *bottom = new QHBoxLayout;
	bottom->addWidget( status, 1 );
	bottom->addWidget( removeButton );
	bottom->addWidget( folderButton );
	bottom->addWidget( exportButton );
	bottom->addWidget( playButton );
	bottom->addWidget( openButton );

	QWidget *central = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( central );
	layout->addLayout( top );
	layout->addWidget( pages, 1 );
	layout->addLayout( bottom );
	setCentralWidget( central );
	CreateMenus();

	connect( newButton, &QPushButton::clicked, this, [this]() { NewProject(); } );
	connect( addButton, &QPushButton::clicked, this, [this]() { AddProject(); } );
	connect( openButton, &QPushButton::clicked, this, [this]() { OpenProject(); } );
	connect( playButton, &QPushButton::clicked, this, [this]() { PlayProject(); } );
	connect( exportButton, &QPushButton::clicked, this, [this]() { ExportProject(); } );
	connect( folderButton, &QPushButton::clicked, this, [this]() { ShowFolder(); } );
	connect( removeButton, &QPushButton::clicked, this, [this]() { RemoveProject(); } );
	connect( search, &QLineEdit::textChanged, this, [this]( const QString &text ) {
		filter->setFilterFixedString( text );
		if ( !list->currentIndex().isValid() ) {
			list->setCurrentIndex( filter->index( 0, 0 ) );
		}
		UpdateState();
	} );
	connect( search, &QLineEdit::returnPressed, this, [this]() { OpenProject(); } );
	connect( list, &QListView::doubleClicked, this, [this]() { OpenProject(); } );
	for ( const int key : { Qt::Key_Return, Qt::Key_Enter } ) {
		QShortcut *shortcut = new QShortcut( QKeySequence( key ), list, NULL, NULL, Qt::WidgetShortcut );
		connect( shortcut, &QShortcut::activated, this, [this]() { OpenProject(); } );
	}
	connect( list, &QListView::customContextMenuRequested, this, [this]( const QPoint &position ) { ShowMenu( position ); } );
	connect( list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this]() { UpdateState(); } );

	connect( &projects, &QAbstractItemModel::dataChanged, this, [this]() { UpdateState(); } );

	runner.onFinished = [this]( const QString &projectFile, const QString &error ) {
		UpdateState();
		if ( !error.isEmpty() ) {
			const int row = projects.Find( projectFile );
			const QString name = row >= 0 ? projects.Get( row ).name : QFileInfo( projectFile ).completeBaseName();
			// not exec(), because other projects can end while this is open
			QMessageBox *box = new QMessageBox( QMessageBox::Warning, name, QString( "%1 stopped with an error." ).arg( name ), QMessageBox::Ok, this );
			box->setTextFormat( Qt::PlainText );
			box->setInformativeText( error );
			box->setAttribute( Qt::WA_DeleteOnClose );
			box->open();
		}
	};

	Select( 0 );
	list->setFocus();
	UpdateState();
}

/*
================
idLauncherWindow::CreateMenus
================
*/
void idLauncherWindow::CreateMenus() {
	QMenu *file = menuBar()->addMenu( "&File" );
	file->addAction( "&New Project...", QKeySequence::New, this, [this]() { NewProject(); } );
	file->addAction( "&Add Existing Project...", QKeySequence::Open, this, [this]() { AddProject(); } );
	file->addAction( "&Rename Game...", this, [this]() { RenameProject(); } );
	file->addSeparator();
	file->addAction( "&Quit", QKeySequence::Quit, this, [this]() { close(); } );

	QMenu *settings = menuBar()->addMenu( "&Settings" );
	settings->addAction( "&Choose Engine...", this, [this]() { ChooseEngine(); } );
	settings->addAction( "&Find Engine Automatically", this, [this]() {
		runner.SetGame( QString() );
		UpdateState();
	} );
}

/*
================
idLauncherWindow::CreateEmptyPage
================
*/
QWidget *idLauncherWindow::CreateEmptyPage() {
	QLabel *title = new QLabel( "No projects yet" );
	QFont font = title->font();
	font.setPointSizeF( font.pointSizeF() * 1.5 );
	font.setBold( true );
	title->setFont( font );
	QLabel *text = new QLabel( "Create a new project, or add one that you already have.\nYou can also drop a project folder here." );
	text->setAlignment( Qt::AlignCenter );

	QWidget *page = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( page );
	layout->addStretch();
	layout->addWidget( title, 0, Qt::AlignCenter );
	layout->addWidget( text, 0, Qt::AlignCenter );
	layout->addStretch();
	return page;
}

/*
================
idLauncherWindow::SelectedRow

Returns the row in projects, or -1
================
*/
int idLauncherWindow::SelectedRow() const {
	return filter->mapToSource( list->currentIndex() ).row();
}

/*
================
idLauncherWindow::Select
================
*/
void idLauncherWindow::Select( int row ) {
	list->setCurrentIndex( filter->mapFromSource( projects.index( row ) ) );
}

/*
================
idLauncherWindow::UpdateState
================
*/
void idLauncherWindow::UpdateState() {
	const int	row = SelectedRow();
	const bool	valid = row >= 0;
	const bool	editing = valid && runner.IsRunning( PROGRAM_EDITOR, projects.Get( row ).file );
	const bool	playing = valid && runner.IsRunning( PROGRAM_GAME, projects.Get( row ).file );

	pages->setCurrentIndex( projects.rowCount() > 0 ? 0 : 1 );
	openButton->setEnabled( valid && projects.Get( row ).error.isEmpty() && !editing );
	playButton->setEnabled( valid && projects.Get( row ).error.isEmpty() && !playing );
	exportButton->setEnabled( valid && projects.Get( row ).error.isEmpty() );
	folderButton->setEnabled( valid && QFileInfo::exists( QFileInfo( projects.Get( row ).file ).path() ) );
	removeButton->setEnabled( valid );

	if ( playing ) {
		status->setText( projects.Get( row ).name + " is running" );
	} else if ( editing ) {
		status->setText( projects.Get( row ).name + " is open in the editor" );
	} else if ( runner.FindProgram( PROGRAM_GAME ).isEmpty() ) {
		status->setText( "The engine wasn't found, see Settings" );
	} else if ( runner.FindProgram( PROGRAM_EDITOR ).isEmpty() ) {
		status->setText( "The editor wasn't found" );
	} else {
		status->clear();
	}
}

/*
================
idLauncherWindow::NewProject
================
*/
void idLauncherWindow::NewProject() {
	const QList<projectInfo_t> templates = FindTemplates();
	if ( templates.isEmpty() ) {
		QMessageBox::warning( this, "New Project", "The templates for new projects are missing. They belong in the folder \"templates\" of the engine, beside \"base\"." );
		return;
	}
	idNewProjectDialog dialog( templates, this );
	if ( dialog.exec() == QDialog::Accepted ) {
		AddProjectFile( dialog.GetProjectFile() );
	}
}

/*
================
idLauncherWindow::AddProject
================
*/
void idLauncherWindow::AddProject() {
	const QString file = QFileDialog::getOpenFileName( this, "Add Existing Project", QSettings().value( "location" ).toString(), "Projects (*.idproject)" );
	if ( !file.isEmpty() ) {
		AddProjectFile( file );
	}
}

/*
================
idLauncherWindow::AddProjectFile
================
*/
bool idLauncherWindow::AddProjectFile( const QString &path ) {
	const projectInfo_t info = LoadProjectInfo( path );
	if ( !info.error.isEmpty() ) {
		QMessageBox::warning( this, "Add Project", info.error );
		return false;
	}
	// the project should be visible afterwards
	search->clear();
	Select( projects.Add( info ) );
	UpdateState();
	return true;
}

/*
================
idLauncherWindow::OpenProject
================
*/
void idLauncherWindow::OpenProject() {
	if ( openButton->isEnabled() ) {
		RunProject( PROGRAM_EDITOR );
	}
}

/*
================
idLauncherWindow::PlayProject
================
*/
void idLauncherWindow::PlayProject() {
	if ( playButton->isEnabled() ) {
		RunProject( PROGRAM_GAME );
	}
}

/*
================
idLauncherWindow::RunProject
================
*/
void idLauncherWindow::RunProject( projectProgram_t program ) {
	const int row = SelectedRow();
	if ( row < 0 ) {
		return;
	}
	const QString	file = projects.Get( row ).file;
	QString			error;
	if ( !runner.Run( program, file, QStringList(), error ) ) {
		QMessageBox::warning( this, program == PROGRAM_EDITOR ? "Open Project" : "Play Project", error );
		return;
	}
	projects.SetOpened( file );
	Select( 0 );
	list->scrollToTop();
	UpdateState();
}

/*
================
idLauncherWindow::ExportProject
================
*/
void idLauncherWindow::ExportProject() {
	const int row = SelectedRow();
	if ( row >= 0 ) {
		idExportDialog dialog( projects.Get( row ).name, projects.Get( row ).file, runner.FindProgram( PROGRAM_GAME ), this );
		dialog.exec();
	}
}

/*
================
idLauncherWindow::RenameProject
================
*/
void idLauncherWindow::RenameProject() {
	const int row = SelectedRow();
	if ( row < 0 ) {
		return;
	}
	const QString	file = projects.Get( row ).file;
	QString			name = projects.Get( row ).name;
	QString			error;
	bool			accepted = false;

	do {
		name = QInputDialog::getText( this, "Rename Game", "Name of the game, as players see it.\nThe project's files and the folder for savegames keep their names.",
										QLineEdit::Normal, name, &accepted );
		if ( !accepted ) {
			return;
		}
		if ( !::RenameProject( file, name, error ) ) {
			QMessageBox::warning( this, "Rename Game", error );
		}
	} while ( !error.isEmpty() );
	projects.Refresh();
}

/*
================
idLauncherWindow::RemoveProject

Only forgets the project, which is why it doesn't ask
================
*/
void idLauncherWindow::RemoveProject() {
	const int row = SelectedRow();
	if ( row >= 0 ) {
		projects.Remove( row );
		UpdateState();
	}
}

/*
================
idLauncherWindow::ShowFolder
================
*/
void idLauncherWindow::ShowFolder() {
	const int row = SelectedRow();
	if ( row >= 0 ) {
		QDesktopServices::openUrl( QUrl::fromLocalFile( QFileInfo( projects.Get( row ).file ).path() ) );
	}
}

/*
================
idLauncherWindow::ChooseEngine
================
*/
void idLauncherWindow::ChooseEngine() {
#ifdef Q_OS_WIN
	const QString types = "Programs (*.exe)";
#else
	const QString types;
#endif
	const QString program = QFileDialog::getOpenFileName( this, "Choose Engine", runner.FindProgram( PROGRAM_GAME ), types );
	if ( !program.isEmpty() ) {
		runner.SetGame( program );
		UpdateState();
	}
}

/*
================
idLauncherWindow::ShowMenu
================
*/
void idLauncherWindow::ShowMenu( const QPoint &position ) {
	if ( !list->indexAt( position ).isValid() ) {
		return;
	}
	QMenu menu;
	menu.addAction( "Open", this, [this]() { OpenProject(); } )->setEnabled( openButton->isEnabled() );
	menu.addAction( "Play", this, [this]() { PlayProject(); } )->setEnabled( playButton->isEnabled() );
	menu.addAction( "Export...", this, [this]() { ExportProject(); } )->setEnabled( exportButton->isEnabled() );
	menu.addAction( "Rename Game...", this, [this]() { RenameProject(); } )->setEnabled( exportButton->isEnabled() );
	menu.addAction( "Show Folder", this, [this]() { ShowFolder(); } )->setEnabled( folderButton->isEnabled() );
	menu.addSeparator();
	menu.addAction( "Remove from List", this, [this]() { RemoveProject(); } );
	menu.exec( list->viewport()->mapToGlobal( position ) );
}

/*
================
idLauncherWindow::changeEvent
================
*/
void idLauncherWindow::changeEvent( QEvent *event ) {
	QMainWindow::changeEvent( event );
	// projects can change on disk while another program is in front
	if ( event->type() == QEvent::ActivationChange && isActiveWindow() ) {
		projects.Refresh();
	}
}

/*
================
idLauncherWindow::dragEnterEvent
================
*/
void idLauncherWindow::dragEnterEvent( QDragEnterEvent *event ) {
	if ( event->mimeData()->hasUrls() ) {
		event->acceptProposedAction();
	}
}

/*
================
idLauncherWindow::dropEvent
================
*/
void idLauncherWindow::dropEvent( QDropEvent *event ) {
	const QList<QUrl> urls = event->mimeData()->urls();
	event->acceptProposedAction();
	for ( const QUrl &url : urls ) {
		if ( !url.isLocalFile() || !AddProjectFile( url.toLocalFile() ) ) {
			break;
		}
	}
}
