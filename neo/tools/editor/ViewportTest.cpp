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

/*
	Test of the engine's rendered view inside a Qt window.

	The engine starts one graphics device without any window. Each viewport is a native child window
	(a QWindow inside QWidget::createWindowContainer) with a swap chain of its own.
*/

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtGui/QExposeEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QScreen>
#include <QtGui/QWheelEvent>
#include <QtGui/QWindow>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QColorDialog>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QTreeWidget>

#include <clocale>
#include <cstdio>
#include <functional>

#include "tools/editor/EditorTest.h"
#include "tools/editor/ViewportEngine.h"
#include "tools/style/EditorStyle.h"
#include "tools/style/StyleGallery.h"

#if !defined( Q_OS_WIN ) && !defined( Q_OS_MACOS )
#define VIEWPORT_QT_VULKAN
#include <QtGui/QVulkanInstance>
#endif

#ifdef Q_OS_MACOS
void *		Sys_GetMetalLayer( void *view );		// in renderer/NVRHI/MetalLayer.mm
#endif

/*
===============================================================================

	idViewportWindow

===============================================================================
*/

class idViewportWindow : public QWindow {
public:
							idViewportWindow( const viewportCamera_t &startCamera );
	virtual					~idViewportWindow() override { RemoveWindow(); }

	bool					Render( int time );
	QSize					PixelSize() const { return size() * devicePixelRatio(); }

	std::function<void( const char * )>	onSelect;

protected:
	virtual bool			event( QEvent *event ) override;
	virtual void			exposeEvent( QExposeEvent *event ) override;
	virtual void			mousePressEvent( QMouseEvent *event ) override;
	virtual void			mouseMoveEvent( QMouseEvent *event ) override;
	virtual void			mouseReleaseEvent( QMouseEvent *event ) override;
	virtual void			wheelEvent( QWheelEvent *event ) override;

private:
	viewportCamera_t		camera;
	QPointF					lastMouse;
	bool					dragged;
	int						lastTime;
	int						number;				// for the engine, or -1

	bool					AddWindow();
	void					RemoveWindow();
#ifdef VIEWPORT_QT_VULKAN
	static unsigned long long	CreateVulkanSurface( void *vulkanInstance, void *owner );
#endif
};

/*
================
idViewportWindow::idViewportWindow
================
*/
idViewportWindow::idViewportWindow( const viewportCamera_t &startCamera ) : camera( startCamera ), dragged( false ), lastTime( 1 ), number( -1 ) {
#if defined( Q_OS_WIN )
	setSurfaceType( QSurface::Direct3DSurface );
#elif defined( Q_OS_MACOS )
	setSurfaceType( QSurface::MetalSurface );
#else
	setSurfaceType( QSurface::VulkanSurface );
#endif
}

#ifdef VIEWPORT_QT_VULKAN
/*
================
idViewportWindow::CreateVulkanSurface
================
*/
unsigned long long idViewportWindow::CreateVulkanSurface( void *vulkanInstance, void *owner ) {
	// Qt needs an object for the engine's instance. It outlives the windows, which use it until they are deleted
	static QVulkanInstance	instance;
	idViewportWindow *		window = static_cast<idViewportWindow *>( owner );

	if ( !instance.isValid() ) {
		instance.setVkInstance( (VkInstance)vulkanInstance );
		if ( !instance.create() ) {
			return 0;
		}
	}
	window->setVulkanInstance( &instance );
	return (unsigned long long)QVulkanInstance::surfaceForWindow( window );
}
#endif

/*
================
idViewportWindow::AddWindow
================
*/
bool idViewportWindow::AddWindow() {
	viewportWindow_t window = {};

#if defined( Q_OS_WIN )
	window.handle = (void *)winId();
#elif defined( Q_OS_MACOS )
	window.handle = Sys_GetMetalLayer( (void *)winId() );
#else
	window.createVulkanSurface = CreateVulkanSurface;
	window.owner = this;
#endif
	number = viewportEngine->AddWindow( window );
	return number >= 0;
}

/*
================
idViewportWindow::RemoveWindow
================
*/
void idViewportWindow::RemoveWindow() {
	if ( number >= 0 ) {
		viewportEngine->RemoveWindow( number );
		number = -1;
	}
}

/*
================
idViewportWindow::event
================
*/
bool idViewportWindow::event( QEvent *event ) {
	// docking and undocking can replace the window of the system
	if ( event->type() == QEvent::PlatformSurface
			&& static_cast<QPlatformSurfaceEvent *>( event )->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed ) {
		RemoveWindow();
	}
	return QWindow::event( event );
}

/*
================
idViewportWindow::Render
================
*/
bool idViewportWindow::Render( int time ) {
	// a hidden window has nothing to draw to
	const QSize pixels = PixelSize();
	if ( !isExposed() || pixels.isEmpty() || *viewportEngine->GetError() != '\0' ) {
		return false;
	}
	if ( number < 0 && !AddWindow() ) {
		return false;
	}
	lastTime = time;
	viewportEngine->RenderView( number, camera, pixels.width(), pixels.height(), time );
	return true;
}

/*
================
idViewportWindow::exposeEvent
================
*/
void idViewportWindow::exposeEvent( QExposeEvent *event ) {
#ifndef Q_OS_MACOS
	// Draw right away, so that resizing doesn't show old or empty contents until the next frame.
	// On macOS this happens in the middle of a Core Animation transaction, where a driver that waits
	// for an image would stop the whole program. There the timer draws the next frame
	Render( lastTime );
#endif
}

/*
================
idViewportWindow::mousePressEvent
================
*/
void idViewportWindow::mousePressEvent( QMouseEvent *event ) {
	lastMouse = event->position();
	dragged = false;
}

/*
================
idViewportWindow::mouseMoveEvent
================
*/
void idViewportWindow::mouseMoveEvent( QMouseEvent *event ) {
	if ( event->buttons() == Qt::NoButton ) {
		return;
	}
	const QPointF delta = event->position() - lastMouse;
	if ( !dragged && delta.manhattanLength() < 4.0 ) {
		return;		// still a click
	}
	dragged = true;
	lastMouse = event->position();
	camera.yaw -= delta.x() * 0.4f;
	camera.pitch = qBound( -10.0f, camera.pitch + (float)delta.y() * 0.4f, 89.0f );
}

/*
================
idViewportWindow::mouseReleaseEvent
================
*/
void idViewportWindow::mouseReleaseEvent( QMouseEvent *event ) {
	if ( dragged || event->button() != Qt::LeftButton ) {
		return;
	}
	const QSize pixels = PixelSize();
	const char *name = viewportEngine->Select( camera, pixels.width(), pixels.height(),
										event->position().x() / width(), event->position().y() / height() );
	if ( onSelect ) {
		onSelect( name );
	}
}

/*
================
idViewportWindow::wheelEvent
================
*/
void idViewportWindow::wheelEvent( QWheelEvent *event ) {
	camera.distance = qBound( 60.0f, camera.distance * (float)qPow( 0.999, event->angleDelta().y() ), 2000.0f );
}

/*
===============================================================================

	idViewportMainWindow

===============================================================================
*/

class idViewportMainWindow : public QMainWindow {
public:
							idViewportMainWindow();

	void					Frame();
	void					SetLight( const QColor &color, int radius );

	idViewportWindow *		perspective;
	idViewportWindow *		top;
	QDockWidget *			topDock;
	QString					selected;

private:
	QLabel *				selectedLabel;
	QLabel *				speedLabel;
	QLabel *				sizeLabel;
	QPushButton *			colorButton;
	QSlider *				radiusSlider;
	QColor					lightColor;
	QElapsedTimer			clock;
	qint64					speedStart;
	qint64					renderTime;			// in nanoseconds since speedStart
	int						speedFrames;

	QWidget *				CreateSettings();
	void					Selected( const char *name );
};

/*
================
idViewportMainWindow::idViewportMainWindow
================
*/
idViewportMainWindow::idViewportMainWindow() : lightColor( Qt::white ), speedStart( 0 ), renderTime( 0 ), speedFrames( 0 ) {
	const viewportCamera_t perspectiveCamera = { { 0.0f, 0.0f, 60.0f }, 480.0f, 24.0f, 60.0f, 75.0f };
	const viewportCamera_t topCamera = { { 0.0f, 0.0f, 0.0f }, 700.0f, 89.0f, 90.0f, 60.0f };

	setWindowTitle( "Viewport Test" );
	resize( 1280, 760 );
	menuBar()->addMenu( "&File" )->addAction( "&Quit", QKeySequence::Quit, this, &QWidget::close );

	perspective = new idViewportWindow( perspectiveCamera );
	perspective->onSelect = [this]( const char *name ) { Selected( name ); };
	QWidget *container = QWidget::createWindowContainer( perspective, this );
	container->setMinimumSize( 320, 240 );
	setCentralWidget( container );

	top = new idViewportWindow( topCamera );
	top->onSelect = perspective->onSelect;
	container = QWidget::createWindowContainer( top );
	container->setMinimumSize( 240, 180 );
	topDock = new QDockWidget( "Top view (drag this title to undock)", this );
	topDock->setWidget( container );
	addDockWidget( Qt::RightDockWidgetArea, topDock );

	QDockWidget *settingsDock = new QDockWidget( "Scene", this );
	settingsDock->setWidget( CreateSettings() );
	addDockWidget( Qt::RightDockWidgetArea, settingsDock );
	resizeDocks( { topDock }, { 380 }, Qt::Horizontal );

	QMenu *view = menuBar()->addMenu( "&View" );
	view->addActions( { topDock->toggleViewAction(), settingsDock->toggleViewAction() } );
	view->addSeparator();
	view->addAction( "Style &Gallery", this, [this]() {
		idStyleGallery *gallery = new idStyleGallery( this );
		gallery->setAttribute( Qt::WA_DeleteOnClose );
		gallery->show();
	} );
	statusBar()->addWidget( new QLabel( "Drag to orbit, scroll to zoom, click to select" ) );

	clock.start();
}

/*
================
idViewportMainWindow::CreateSettings
================
*/
QWidget *idViewportMainWindow::CreateSettings() {
	QWidget *			widget = new QWidget;
	idPropertyForm *	form = new idPropertyForm( widget );

	colorButton = new QPushButton( "Choose..." );
	connect( colorButton, &QPushButton::clicked, this, [this]() {
		const QColor color = QColorDialog::getColor( lightColor, this );
		if ( color.isValid() ) {
			SetLight( color, radiusSlider->value() );
		}
	} );
	form->AddProperty( "Light color", colorButton );

	radiusSlider = new QSlider( Qt::Horizontal );
	radiusSlider->setRange( 200, 1200 );
	radiusSlider->setValue( 600 );
	connect( radiusSlider, &QSlider::valueChanged, this, [this]( int value ) { SetLight( lightColor, value ); } );
	form->AddProperty( "Light radius", radiusSlider );

	QCheckBox *shadows = new QCheckBox;
	shadows->setChecked( true );
	connect( shadows, &QCheckBox::toggled, this, []( bool checked ) { viewportEngine->SetShadows( checked ); } );
	form->AddProperty( "Shadows", shadows );

	selectedLabel = new QLabel( "nothing" );
	form->AddProperty( "Selected", selectedLabel );

	speedLabel = new QLabel;
	form->AddProperty( "Speed", speedLabel );
	sizeLabel = new QLabel;
	form->AddProperty( "View size", sizeLabel );

	QLabel *label = new QLabel( QString( "%1\n%2\nQt %3, %4" ).arg( viewportEngine->GetRenderer(), viewportEngine->GetApi(),
										qVersion(), QGuiApplication::platformName() ) );
	label->setWordWrap( true );
	label->setTextInteractionFlags( Qt::TextSelectableByMouse );
	form->AddProperty( "Graphics", label );

	return widget;
}

/*
================
idViewportMainWindow::SetLight
================
*/
void idViewportMainWindow::SetLight( const QColor &color, int radius ) {
	lightColor = color;
	viewportEngine->SetLight( color.redF(), color.greenF(), color.blueF(), radius );
}

/*
================
idViewportMainWindow::Selected
================
*/
void idViewportMainWindow::Selected( const char *name ) {
	selected = name ? name : "";
	selectedLabel->setText( name ? name : "nothing" );
}

/*
================
idViewportMainWindow::Frame
================
*/
void idViewportMainWindow::Frame() {
	const int		time = (int)clock.elapsed() + 1;
	QElapsedTimer	timer;

	if ( *viewportEngine->GetError() != '\0' ) {
		statusBar()->showMessage( viewportEngine->GetError() );
		return;
	}
	timer.start();
	perspective->Render( time );
	top->Render( time );
	renderTime += timer.nsecsElapsed();
	speedFrames++;

	const qint64 elapsed = clock.elapsed() - speedStart;
	if ( elapsed >= 500 ) {
		speedLabel->setText( QString( "%1 fps, %2 ms per frame" ).arg( qRound( speedFrames * 1000.0 / elapsed ) )
										.arg( renderTime / 1e6 / speedFrames, 0, 'f', 1 ) );
		const QSize pixels = perspective->PixelSize();
		sizeLabel->setText( QString( "%1 x %2 pixels, scale %3" ).arg( pixels.width() ).arg( pixels.height() )
										.arg( perspective->devicePixelRatio() ) );
		speedStart = clock.elapsed();
		renderTime = 0;
		speedFrames = 0;
	}
}

/*
===============================================================================

	Self test, so that build machines can check what is on the screen

===============================================================================
*/

class idSelfTest {
public:
							idSelfTest( idViewportMainWindow &mainWindow, const QString &directory );

	bool					Run();

private:
	idViewportMainWindow &	window;
	QDir					dir;
	bool					passed;

	void					Wait( int msec ) const;
	void					Check( const char *what, bool ok );
	void					CheckStyle();
	void					Click( idViewportWindow *view, float x, float y ) const;
	QImage					Capture( idViewportWindow *view, const char *name );
	static bool				HasScene( const QImage &image );
	static bool				HasColor( const QImage &image, const std::function<bool( const QColor & )> &matches );
	static double			RedToBlue( const QImage &image );
};

/*
================
idSelfTest::idSelfTest
================
*/
idSelfTest::idSelfTest( idViewportMainWindow &mainWindow, const QString &directory ) : window( mainWindow ), dir( directory ), passed( true ) {
	dir.mkpath( "." );
}

/*
================
idSelfTest::Wait
================
*/
void idSelfTest::Wait( int msec ) const {
	QEventLoop loop;
	QTimer::singleShot( msec, &loop, &QEventLoop::quit );
	loop.exec();
}

/*
================
idSelfTest::Check
================
*/
void idSelfTest::Check( const char *what, bool ok ) {
	printf( "selftest: %s: %s\n", ok ? "PASS" : "FAIL", what );
	fflush( stdout );
	passed &= ok;
}

/*
================
idSelfTest::CheckStyle

The system can have a style and colors of its own, which mustn't get through
================
*/
void idSelfTest::CheckStyle() {
	idStyleGallery	gallery;
	QLineEdit		field;

	gallery.show();
	Wait( 500 );
	gallery.grab().save( dir.filePath( "gallery.png" ) );
	field.resize( 100, 30 );
	Check( "fields have the editor's color", field.grab().toImage().pixelColor( 50, 5 ) == idEditorStyle::Color( COLOR_FIELD ) );
	const QImage status = gallery.statusBar()->grab().toImage();
	Check( "windows have the editor's color", status.pixelColor( status.width() / 2, status.height() / 2 ) == idEditorStyle::Color( COLOR_WINDOW ) );
	Check( "lists have the editor's color", QTreeWidget().palette().color( QPalette::Base ) == idEditorStyle::Color( COLOR_VIEW ) );
}

/*
================
idSelfTest::Click
================
*/
void idSelfTest::Click( idViewportWindow *view, float x, float y ) const {
	const QPointF local( view->width() * x, view->height() * y );
	const QPointF global = view->mapToGlobal( local );
	QMouseEvent press( QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier );
	QMouseEvent release( QEvent::MouseButtonRelease, local, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier );
	QCoreApplication::sendEvent( view, &press );
	QCoreApplication::sendEvent( view, &release );
}

/*
================
idSelfTest::Capture
================
*/
QImage idSelfTest::Capture( idViewportWindow *view, const char *name ) {
	const QSize pixels = view->PixelSize();
	if ( !view->Render( 1500 ) ) {
		return QImage();
	}
	QImage picture( pixels, QImage::Format_RGBX8888 );
	viewportEngine->ReadPicture( pixels.width(), pixels.height(), picture.bits() );
	// it starts at the bottom
	const QImage image = picture.transformed( QTransform::fromScale( 1.0, -1.0 ) );
	image.convertToFormat( QImage::Format_RGB32 ).save( dir.filePath( QString( name ) + ".png" ) );
	return image;
}

/*
================
idSelfTest::HasScene

True if a good part of the image is lit
================
*/
bool idSelfTest::HasScene( const QImage &image ) {
	int lit = 0;
	int total = 0;

	for ( int y = 0; y < image.height(); y += 4 ) {
		for ( int x = 0; x < image.width(); x += 4 ) {
			const QColor color = image.pixelColor( x, y );
			lit += ( color.value() > 60 );
			total++;
		}
	}
	printf( "selftest: %d x %d, %d of %d samples lit\n", image.width(), image.height(), lit, total );
	return total > 0 && lit > total / 8;
}

/*
================
idSelfTest::HasColor

True if it isn't only a few pixels
================
*/
bool idSelfTest::HasColor( const QImage &image, const std::function<bool( const QColor & )> &matches ) {
	int found = 0;

	for ( int y = 0; y < image.height(); y += 4 ) {
		for ( int x = 0; x < image.width(); x += 4 ) {
			found += matches( image.pixelColor( x, y ) );
		}
	}
	return found > 100;
}

/*
================
idSelfTest::RedToBlue
================
*/
double idSelfTest::RedToBlue( const QImage &image ) {
	double red = 0.0;
	double blue = 1.0;

	for ( int y = 0; y < image.height(); y += 4 ) {
		for ( int x = 0; x < image.width(); x += 4 ) {
			red += image.pixelColor( x, y ).red();
			blue += image.pixelColor( x, y ).blue();
		}
	}
	return red / blue;
}

/*
================
idSelfTest::Run
================
*/
bool idSelfTest::Run() {
	CheckStyle();
	Wait( 1500 );
	const QImage first = Capture( window.perspective, "main" );
	Check( "main view renders", HasScene( first ) );
	Check( "the crates are orange", HasColor( first, []( const QColor &c ) { return c.red() > 60 && c.red() > c.green() * 3 / 2 && c.green() > c.blue(); } ) );
	Check( "the pillars are blue", HasColor( first, []( const QColor &c ) { return c.blue() > 60 && c.blue() > c.red() * 3 / 2 && c.blue() > c.green(); } ) );
	Check( "the ring is green", HasColor( first, []( const QColor &c ) { return c.green() > 60 && c.green() > c.red() * 3 / 2 && c.green() > c.blue() * 3 / 2; } ) );
	Check( "the background has the color from r_clear", first.pixelColor( first.width() / 2, 4 ) == QColor( 33, 36, 41 ) );
	Check( "second view renders with the same device", HasScene( Capture( window.top, "top" ) ) );

	window.screen()->grabWindow( 0 ).save( dir.filePath( "desktop.png" ) );

	const double before = RedToBlue( Capture( window.perspective, "main" ) );
	window.SetLight( QColor( 255, 60, 40 ), 600 );
	const double after = RedToBlue( Capture( window.perspective, "redlight" ) );
	window.SetLight( Qt::white, 600 );
	Check( "a Qt control changes the scene", after > before * 1.5 );

	Click( window.top, 0.5f, 0.5f );
	Check( "clicking selects the object under the mouse", window.selected == "ring" );
	Capture( window.perspective, "selected" );

	window.resize( 1000, 640 );
	Wait( 700 );
	const QImage resized = Capture( window.perspective, "resized" );
	Check( "resizing keeps rendering", HasScene( resized ) && resized.size() == window.perspective->PixelSize() );

	window.topDock->setFloating( true );
	window.topDock->resize( 520, 420 );
	Wait( 1000 );
	Check( "undocked view renders", HasScene( Capture( window.top, "undocked" ) ) );
	Check( "main view renders after undocking", HasScene( Capture( window.perspective, "main_undocked" ) ) );
	window.screen()->grabWindow( 0 ).save( dir.filePath( "desktop_undocked.png" ) );

	window.topDock->setFloating( false );
	Wait( 1000 );
	Check( "view renders after docking again", HasScene( Capture( window.top, "docked_again" ) ) );

	window.topDock->hide();
	Wait( 300 );
	window.topDock->show();
	Wait( 700 );
	Check( "view renders after hiding and showing it", HasScene( Capture( window.top, "shown_again" ) ) );

	window.screen()->grabWindow( 0 ).save( dir.filePath( "desktop_end.png" ) );
	return passed;
}

/*
================
FindBasePath

Returns the directory that contains the base folder of the test
================
*/
static QString FindBasePath() {
	const QString exe = QCoreApplication::applicationDirPath();
	const QStringList paths = { exe, exe + "/../Resources", EDITOR_SOURCE_DIR };

	for ( const QString &path : paths ) {
		if ( QFileInfo::exists( path + "/viewporttest/base/materials/viewport.decl" ) ) {
			return QDir( path + "/viewporttest" ).absolutePath();
		}
	}
	return QString();
}

/*
================
ViewportTest
================
*/
int ViewportTest( int argc, char **argv ) {
#ifdef Q_OS_MACOS
	// Qt can hold back images until its own drawing is done, which a Vulkan driver doesn't know about
	qputenv( "QT_MTL_NO_TRANSACTION", "1" );
#endif
	QApplication app( argc, argv );
	app.setApplicationName( "idtech4-viewport" );
	idEditorStyle::Apply( app );

	// Qt sets the user's locale on Unix, but the engine's parsers need a point in decimal numbers
	setlocale( LC_NUMERIC, "C" );

	QCommandLineParser parser;
	QCommandLineOption selfTestOption( "selftest", "Check the viewports, save pictures to <directory> and quit.", "directory" );
	parser.addHelpOption();
	parser.addOption( selfTestOption );
	QCommandLineOption apiOption( "api", "The graphics system: vulkan, or d3d12 on Windows.", "name", "vulkan" );
	QCommandLineOption softwareOption( "software", "Use Microsoft's software renderer for DirectX 12." );
	QCommandLineOption validationOption( "validation", "Report wrong use of the graphics system. Vulkan needs its validation layers for this." );
	parser.addOption( apiOption );
	parser.addOption( softwareOption );
	parser.addOption( validationOption );
	parser.addOption( QCommandLineOption( "viewport", "Show this test instead of the editor." ) );
	parser.process( app );

	const QByteArray	api = parser.value( apiOption ).toUtf8();
	viewportGraphics_t	graphics = {};
	graphics.api = api;
	graphics.software = parser.isSet( softwareOption );
	graphics.validation = parser.isSet( validationOption );
#if defined( Q_OS_MACOS )
	// macOS has no Vulkan driver, so the app has one
	const QString		contents = QDir::cleanPath( QCoreApplication::applicationDirPath() + "/.." );
	const QByteArray	library = ( contents + "/Frameworks/libvulkan.1.dylib" ).toUtf8();
	const QByteArray	driver = ( contents + "/Resources/vulkan/icd.d/libkosmickrisp_icd.json" ).toUtf8();
	if ( QFileInfo::exists( library ) && QFileInfo::exists( driver ) ) {
		graphics.vulkanLibrary = library;
		qputenv( "VK_DRIVER_FILES", driver );
	}
#elif !defined( Q_OS_WIN )
	graphics.vulkanExtension = QGuiApplication::platformName() == "wayland" ? "VK_KHR_wayland_surface" : "VK_KHR_xcb_surface";
#endif

	const QString savePath = QStandardPaths::writableLocation( QStandardPaths::AppDataLocation );
	QString error;
	if ( FindBasePath().isEmpty() ) {
		error = "Can't find the base folder of the test.";
	} else if ( !viewportEngine->Init( graphics, FindBasePath().toUtf8(), savePath.toUtf8() ) ) {
		error = viewportEngine->GetError();
	}
	if ( !error.isEmpty() ) {
		fprintf( stderr, "%s\n", qPrintable( error ) );
		if ( !parser.isSet( selfTestOption ) ) {
			QMessageBox::critical( NULL, "Viewport Test", error );
		}
		return 1;
	}

	int result = 0;
	{
		idViewportMainWindow	window;
		QTimer					timer;

		window.show();
		timer.setTimerType( Qt::PreciseTimer );
		QObject::connect( &timer, &QTimer::timeout, &window, [&window]() { window.Frame(); } );
		timer.start( 16 );

		if ( parser.isSet( selfTestOption ) ) {
			idSelfTest test( window, parser.value( selfTestOption ) );
			result = test.Run() ? 0 : 1;
		} else {
			result = app.exec();
		}

		// the windows go away before the engine's graphics device does
		timer.stop();
	}

	viewportEngine->Shutdown();
	return result;
}
