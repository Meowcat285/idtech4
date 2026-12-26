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
	Prototype of the engine's rendered view inside a Qt window.

	One OpenGL context is shared by every viewport. Each viewport is a native child window
	(a QWindow inside QWidget::createWindowContainer), so the renderer keeps drawing to
	GL_BACK of a real window, as it does in the game.
*/

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtGui/QExposeEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QOffscreenSurface>
#include <QtGui/QOpenGLContext>
#include <QtGui/QOpenGLFunctions>
#include <QtGui/QScreen>
#include <QtGui/QWheelEvent>
#include <QtGui/QWindow>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QColorDialog>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QStatusBar>

#include <cmath>
#ifdef __APPLE__
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#endif
#include <clocale>
#include <cstdio>
#include <functional>

#include "tools/viewport/ViewportEngine.h"

/*
===============================================================================

	idQtViewportHost

===============================================================================
*/

class idQtViewportHost : public idViewportHost {
public:
							idQtViewportHost() : surface( NULL ), wantCapture( false ) {}

	bool					Create( QSurface *firstSurface );
							// the size is in real pixels, QSurface::size() isn't on scaled desktops
	bool					SetSurface( QSurface *newSurface, const QSize &pixels );
							// the next frame is copied before it's shown
	void					RequestCapture() { capture = QImage(); wantCapture = true; }
	const QImage &			GetCapture() const { return capture; }

	bool					finish = false;		// TEMP
	virtual void *			GetProcAddress( const char *name ) override;
	virtual void			ActivateContext() override { context.makeCurrent( surface ); }
	virtual void			DeactivateContext() override { context.doneCurrent(); }
	virtual void			SwapBuffers() override;
	virtual void			GetFormat( viewportFormat_t &format ) const override;

private:
	QOpenGLContext			context;
	QSurface *				surface;
	QSize					surfaceSize;
	QImage					capture;
	bool					wantCapture;
};

/*
================
idQtViewportHost::Create
================
*/
bool idQtViewportHost::Create( QSurface *firstSurface ) {
	context.setFormat( QSurfaceFormat::defaultFormat() );
	return context.create() && SetSurface( firstSurface, firstSurface->size() );
}

/*
================
idQtViewportHost::SetSurface
================
*/
bool idQtViewportHost::SetSurface( QSurface *newSurface, const QSize &pixels ) {
	surface = newSurface;
	surfaceSize = pixels;
	return context.makeCurrent( surface );
}

/*
================
idQtViewportHost::GetProcAddress
================
*/
void *idQtViewportHost::GetProcAddress( const char *name ) {
	return reinterpret_cast<void *>( context.getProcAddress( name ) );
}

/*
================
idQtViewportHost::SwapBuffers
================
*/
void idQtViewportHost::SwapBuffers() {
	if ( finish ) {
		context.functions()->glFinish();
	}
	if ( wantCapture ) {
		QImage image( surfaceSize, QImage::Format_RGBA8888 );
		context.functions()->glReadPixels( 0, 0, surfaceSize.width(), surfaceSize.height(), GL_RGBA, GL_UNSIGNED_BYTE, image.bits() );
		// OpenGL starts at the bottom
		capture = image.transformed( QTransform::fromScale( 1.0, -1.0 ) );
		wantCapture = false;
	}
	context.swapBuffers( surface );
}

/*
================
idQtViewportHost::GetFormat
================
*/
void idQtViewportHost::GetFormat( viewportFormat_t &format ) const {
	const QSurfaceFormat f = context.format();

	format.width = surfaceSize.width();
	format.height = surfaceSize.height();
	format.colorBits = f.redBufferSize() + f.greenBufferSize() + f.blueBufferSize();
	format.alphaBits = f.alphaBufferSize();
	format.depthBits = f.depthBufferSize();
	format.stencilBits = f.stencilBufferSize();
	format.multiSamples = f.samples() > 0 ? f.samples() : 0;
	format.displayHz = QGuiApplication::primaryScreen()->refreshRate();
}

/*
===============================================================================

	idViewportWindow

===============================================================================
*/

class idViewportWindow : public QWindow {
public:
							idViewportWindow( idQtViewportHost &viewportHost, const viewportCamera_t &startCamera );

	bool					Render( int time );
	QSize					PixelSize() const { return size() * devicePixelRatio(); }

	std::function<void( const char * )>	onSelect;

protected:
	virtual void			exposeEvent( QExposeEvent *event ) override;
	virtual void			mousePressEvent( QMouseEvent *event ) override;
	virtual void			mouseMoveEvent( QMouseEvent *event ) override;
	virtual void			mouseReleaseEvent( QMouseEvent *event ) override;
	virtual void			wheelEvent( QWheelEvent *event ) override;

private:
	idQtViewportHost &		host;
	viewportCamera_t		camera;
	QPointF					lastMouse;
	bool					dragged;
	int						lastTime;
};

/*
================
idViewportWindow::idViewportWindow
================
*/
idViewportWindow::idViewportWindow( idQtViewportHost &viewportHost, const viewportCamera_t &startCamera ) : host( viewportHost ), camera( startCamera ), dragged( false ), lastTime( 1 ) {
	setSurfaceType( QSurface::OpenGLSurface );
	setFormat( QSurfaceFormat::defaultFormat() );
}

/*
================
idViewportWindow::Render
================
*/
bool idViewportWindow::Render( int time ) {
	// a hidden window has nothing to draw to
	if ( !isExposed() ) {
		return false;
	}
	const QSize pixels = PixelSize();
	if ( !host.SetSurface( this, pixels ) ) {
		return false;
	}
	lastTime = time;
	viewportEngine->RenderView( camera, pixels.width(), pixels.height(), time );
	return true;
}

/*
================
idViewportWindow::exposeEvent
================
*/
void idViewportWindow::exposeEvent( QExposeEvent *event ) {
	// draw right away, so that resizing doesn't show old or empty contents until the next frame
	Render( lastTime );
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
							idViewportMainWindow( idQtViewportHost &viewportHost );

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
idViewportMainWindow::idViewportMainWindow( idQtViewportHost &viewportHost ) : lightColor( Qt::white ), speedStart( 0 ), renderTime( 0 ), speedFrames( 0 ) {
	const viewportCamera_t perspectiveCamera = { { 0.0f, 0.0f, 60.0f }, 480.0f, 24.0f, 60.0f, 75.0f };
	const viewportCamera_t topCamera = { { 0.0f, 0.0f, 0.0f }, 700.0f, 89.0f, 90.0f, 60.0f };

	setWindowTitle( "Engine viewport prototype" );
	resize( 1280, 760 );
	menuBar()->addMenu( "&File" )->addAction( "&Quit", QKeySequence::Quit, this, &QWidget::close );

	perspective = new idViewportWindow( viewportHost, perspectiveCamera );
	perspective->onSelect = [this]( const char *name ) { Selected( name ); };
	QWidget *container = QWidget::createWindowContainer( perspective, this );
	container->setMinimumSize( 320, 240 );
	setCentralWidget( container );

	top = new idViewportWindow( viewportHost, topCamera );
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

	menuBar()->addMenu( "&View" )->addActions( { topDock->toggleViewAction(), settingsDock->toggleViewAction() } );
	statusBar()->addWidget( new QLabel( "Drag to orbit, scroll to zoom, click to select" ) );

	clock.start();
}

/*
================
idViewportMainWindow::CreateSettings
================
*/
QWidget *idViewportMainWindow::CreateSettings() {
	QWidget *		widget = new QWidget;
	QFormLayout *	form = new QFormLayout( widget );

	colorButton = new QPushButton( "Choose..." );
	connect( colorButton, &QPushButton::clicked, this, [this]() {
		const QColor color = QColorDialog::getColor( lightColor, this );
		if ( color.isValid() ) {
			SetLight( color, radiusSlider->value() );
		}
	} );
	form->addRow( "Light color", colorButton );

	radiusSlider = new QSlider( Qt::Horizontal );
	radiusSlider->setRange( 200, 1200 );
	radiusSlider->setValue( 600 );
	connect( radiusSlider, &QSlider::valueChanged, this, [this]( int value ) { SetLight( lightColor, value ); } );
	form->addRow( "Light radius", radiusSlider );

	QCheckBox *shadows = new QCheckBox;
	shadows->setChecked( true );
	connect( shadows, &QCheckBox::toggled, this, []( bool checked ) { viewportEngine->SetShadows( checked ); } );
	form->addRow( "Shadows", shadows );

	selectedLabel = new QLabel( "nothing" );
	form->addRow( "Selected", selectedLabel );

	speedLabel = new QLabel;
	form->addRow( "Speed", speedLabel );
	sizeLabel = new QLabel;
	form->addRow( "View size", sizeLabel );

	QLabel *label = new QLabel( QString( "%1\n%2\nQt %3, %4" ).arg( viewportEngine->GetRenderer(), viewportEngine->GetVersion(),
										qVersion(), QGuiApplication::platformName() ) );
	label->setWordWrap( true );
	label->setTextInteractionFlags( Qt::TextSelectableByMouse );
	form->addRow( "Graphics", label );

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
							idSelfTest( idQtViewportHost &viewportHost, idViewportMainWindow &mainWindow, const QString &directory );

	bool					Run();

private:
	idQtViewportHost &		host;
	idViewportMainWindow &	window;
	QDir					dir;
	bool					passed;

	void					Wait( int msec ) const;
	void					Check( const char *what, bool ok );
	void					Click( idViewportWindow *view, float x, float y ) const;
	QImage					Capture( idViewportWindow *view, const char *name );
	int						PlainFloor( int tiles, bool depth );	// TEMP
	static bool				HasScene( const QImage &image );
	static double			RedToBlue( const QImage &image );
};

/*
================
idSelfTest::idSelfTest
================
*/
idSelfTest::idSelfTest( idQtViewportHost &viewportHost, idViewportMainWindow &mainWindow, const QString &directory ) : host( viewportHost ), window( mainWindow ), dir( directory ), passed( true ) {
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
	host.RequestCapture();
	if ( !view->Render( 1500 ) ) {
		return QImage();
	}
	const QImage image = host.GetCapture();
	image.convertToFormat( QImage::Format_RGB32 ).save( dir.filePath( QString( name ) + ".png" ) );
	return image;
}

/*
================
idSelfTest::HasScene

True if a good part of the image is lit and it's opaque everywhere
================
*/
bool idSelfTest::HasScene( const QImage &image ) {
	int lit = 0;
	int transparent = 0;
	int total = 0;

	for ( int y = 0; y < image.height(); y += 4 ) {
		for ( int x = 0; x < image.width(); x += 4 ) {
			const QColor color = image.pixelColor( x, y );
			lit += ( color.value() > 60 );
			transparent += ( color.alpha() != 255 );
			total++;
		}
	}
	printf( "selftest: %d x %d, %d of %d samples lit, %d not opaque\n", image.width(), image.height(), lit, total, transparent );
	return total > 0 && lit > total / 8 && transparent == 0;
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

// TEMP diagnosis: samples that don't have the clear color
static int CountFloor( const QImage &image ) {
	int count = 0;
	for ( int y = 0; y < image.height(); y += 2 ) {
		for ( int x = 0; x < image.width(); x += 2 ) {
			const QColor color = image.pixelColor( x, y );
			count += !( color.red() == 33 && qAbs( color.green() - 36 ) <= 1 && qAbs( color.blue() - 41 ) <= 1 );
		}
	}
	return count;
}

// TEMP diagnosis: the floor without the engine
int idSelfTest::PlainFloor( int tiles, bool depth ) {
#ifdef __APPLE__
	const QSize size = window.perspective->PixelSize();
	host.SetSurface( window.perspective, size );
	glPushAttrib( GL_ALL_ATTRIB_BITS );
	glDisable( GL_VERTEX_PROGRAM_ARB );
	glDisable( GL_FRAGMENT_PROGRAM_ARB );
	glDisable( GL_TEXTURE_2D );
	glDisable( GL_BLEND );
	glDisable( GL_ALPHA_TEST );
	glDisable( GL_STENCIL_TEST );
	glDisable( GL_SCISSOR_TEST );
	glDisable( GL_CULL_FACE );
	glColorMask( 1, 1, 1, 1 );
	glDepthMask( 1 );
	glDepthFunc( GL_LEQUAL );
	if ( depth ) { glEnable( GL_DEPTH_TEST ); } else { glDisable( GL_DEPTH_TEST ); }
	glViewport( 0, 0, size.width(), size.height() );
	glClearColor( 0, 0, 0, 1 );
	glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
	glMatrixMode( GL_PROJECTION ); glPushMatrix(); glLoadIdentity();
	const double w = 3.0 * tan( 75.0 * M_PI / 360.0 );
	const double h = w * size.height() / size.width();
	glFrustum( -w, w, -h, h, 3.0, 10000.0 );
	glMatrixMode( GL_MODELVIEW ); glPushMatrix(); glLoadIdentity();
	glRotatef( -90, 1, 0, 0 ); glRotatef( 90, 0, 0, 1 );
	glRotatef( -24, 0, 1, 0 ); glRotatef( -60, 0, 0, 1 );
	const double p = 24.0 * M_PI / 180.0, y = 60.0 * M_PI / 180.0;
	glTranslated( 480 * cos( p ) * cos( y ), 480 * cos( p ) * sin( y ), -60 - 480 * sin( p ) );
	glColor4f( 1, 1, 1, 1 );
	glBegin( GL_TRIANGLES );
	const float step = 1024.0f / tiles;
	for ( int i = 0; i < tiles; i++ ) {
		for ( int j = 0; j < tiles; j++ ) {
			const float x0 = -512 + i * step, y0 = -512 + j * step;
			glVertex3f( x0, y0, 0 ); glVertex3f( x0 + step, y0, 0 ); glVertex3f( x0 + step, y0 + step, 0 );
			glVertex3f( x0, y0, 0 ); glVertex3f( x0 + step, y0 + step, 0 ); glVertex3f( x0, y0 + step, 0 );
		}
	}
	glEnd();
	QImage image( size, QImage::Format_RGBA8888 );
	glReadPixels( 0, 0, size.width(), size.height(), GL_RGBA, GL_UNSIGNED_BYTE, image.bits() );
	glPopMatrix(); glMatrixMode( GL_PROJECTION ); glPopMatrix(); glMatrixMode( GL_MODELVIEW );
	glPopAttrib();
	int count = 0;
	for ( int v = 0; v < size.height(); v += 2 ) {
		for ( int u = 0; u < size.width(); u += 2 ) {
			count += image.pixelColor( u, v ).red() > 128;
		}
	}
	return count;
#else
	return 0;
#endif
}

/*
================
idSelfTest::Run
================
*/
bool idSelfTest::Run() {
	Wait( 1500 );
	Check( "main view renders", HasScene( Capture( window.perspective, "main" ) ) );
	// TEMP diagnosis
	for ( int round = 0; round < 12; round++ ) {
		window.Frame();
		printf( "diag round %d engine %d", round, CountFloor( Capture( window.perspective, "diag" ) ) );
		host.finish = true;
		window.Frame();
		printf( " finish %d", CountFloor( Capture( window.perspective, "diag" ) ) );
		host.finish = false;
		for ( int depth = 0; depth < 2; depth++ ) {
			for ( int tiles = 1; tiles <= 16; tiles *= 16 ) {
				printf( " plain%s%d %d", depth ? "depth" : "", tiles, PlainFloor( tiles, depth != 0 ) );
			}
		}
		printf( "\n" );
		Wait( 100 );
	}
	Check( "second view renders with the same context", HasScene( Capture( window.top, "top" ) ) );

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

Returns the directory that contains the prototype's base folder
================
*/
static QString FindBasePath() {
	const QString exe = QCoreApplication::applicationDirPath();
	const QStringList paths = { exe, exe + "/../Resources", VIEWPORT_SOURCE_DIR };

	for ( const QString &path : paths ) {
		if ( QFileInfo::exists( path + "/base/materials/viewport.mtr" ) ) {
			return QDir( path ).absolutePath();
		}
	}
	return QString();
}

/*
================
main
================
*/
int main( int argc, char **argv ) {
	// show the engine's output right away, also when it goes to a file or a build log
	setvbuf( stdout, NULL, _IONBF, 0 );

	// The renderer uses fixed function OpenGL and ARB assembly programs. Only a context without
	// a core profile has those, and on macOS that means exactly version 2.1.
	QSurfaceFormat format;
	format.setRenderableType( QSurfaceFormat::OpenGL );
	format.setProfile( QSurfaceFormat::NoProfile );
	format.setVersion( 2, 1 );
	format.setRedBufferSize( 8 );
	format.setGreenBufferSize( 8 );
	format.setBlueBufferSize( 8 );
	format.setAlphaBufferSize( 8 );
	format.setDepthBufferSize( 24 );
	format.setStencilBufferSize( 8 );
	// waiting for vsync in every viewport would divide the frame rate by their number
	format.setSwapInterval( 0 );
	QSurfaceFormat::setDefaultFormat( format );

	QApplication app( argc, argv );
	app.setApplicationName( "engine-viewport" );

	// Qt sets the user's locale on Unix, but the engine's parsers need a point in decimal numbers
	setlocale( LC_NUMERIC, "C" );

	QCommandLineParser parser;
	QCommandLineOption selfTestOption( "selftest", "Check the viewports, save pictures to <directory> and quit.", "directory" );
	parser.addHelpOption();
	parser.addOption( selfTestOption );
	parser.process( app );

	idQtViewportHost	host;
	QOffscreenSurface	startSurface;

	// the engine starts before any viewport exists
	startSurface.setFormat( format );
	startSurface.create();

	const QString savePath = QStandardPaths::writableLocation( QStandardPaths::AppDataLocation );
	QString error;
	if ( FindBasePath().isEmpty() ) {
		error = "Can't find the prototype's base folder.";
	} else if ( !host.Create( &startSurface ) ) {
		error = "Can't create an OpenGL 2.1 context.";
	} else if ( !viewportEngine->Init( &host, FindBasePath().toUtf8(), savePath.toUtf8() ) ) {
		error = "The engine couldn't start its renderer. The terminal output says why.";
	}
	if ( !error.isEmpty() ) {
		fprintf( stderr, "%s\n", qPrintable( error ) );
		if ( !parser.isSet( selfTestOption ) ) {
			QMessageBox::critical( NULL, "Engine viewport prototype", error );
		}
		return 1;
	}

	int result = 0;
	{
		idViewportMainWindow	window( host );
		QTimer					timer;

		window.show();
		timer.setTimerType( Qt::PreciseTimer );
		QObject::connect( &timer, &QTimer::timeout, &window, [&window]() { window.Frame(); } );
		timer.start( 16 );

		if ( parser.isSet( selfTestOption ) ) {
			idSelfTest test( host, window, parser.value( selfTestOption ) );
			result = test.Run() ? 0 : 1;
		} else {
			result = app.exec();
		}

		// the windows go away before the context does
		timer.stop();
		host.SetSurface( &startSurface, startSurface.size() );
	}

	viewportEngine->Shutdown();
	return result;
}
