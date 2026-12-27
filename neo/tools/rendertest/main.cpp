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
	Prototype for the new renderer: two viewports that draw through NVRHI inside one Qt window,
	with shaders in Slang. See README.md in this directory.
*/

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileSystemWatcher>
#include <QtCore/QProcess>
#include <QtCore/QSysInfo>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QExposeEvent>
#include <QtGui/QFontDatabase>
#include <QtGui/QImage>
#include <QtGui/QMouseEvent>
#include <QtGui/QPlatformSurfaceEvent>
#include <QtGui/QScreen>
#include <QtGui/QWheelEvent>
#include <QtGui/QWindow>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QVBoxLayout>

#include "RenderTestScene.h"
#include "Watchdog.h"

#if !defined( _WIN32 ) && !defined( __APPLE__ )
#define RENDERTEST_QT_VULKAN
#include <QtGui/QVulkanInstance>
#endif

#ifdef _WIN32
#include <windows.h>
#endif

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>

#ifdef __APPLE__
// in MetalLayer.mm. Returns the CAMetalLayer of an NSView
void *		Sys_GetMetalLayer( void *view );
std::string	Sys_DescribeMetalLayer( void *view );
int			Sys_TestMetalLayer( void *view, int width, int height, int count );
#endif

/*
===============================================================================

	idRenderWindow

===============================================================================
*/

class idRenderWindow : public QWindow {
public:
								idRenderWindow( idGraphicsDevice &graphicsDevice, idTestScene &testScene, const testCamera_t &startCamera );
	virtual						~idRenderWindow() override;

								// returns false if there was nothing to draw to
	bool						Render( int numObjects, int time, bool vsync );
								// the swap chain has to go before the device
	void						Shutdown();
	const idTestView &			GetView() const { return *view; }
	int							GetDrawnFrames() const { return drawnFrames; }
	QSize						PixelSize() const { return size() * devicePixelRatio(); }

	std::function<void()>		onExpose;
	std::function<void( const QString & )>	onError;

protected:
	virtual bool				event( QEvent *event ) override;
	virtual void				exposeEvent( QExposeEvent *event ) override;
	virtual void				mousePressEvent( QMouseEvent *event ) override;
	virtual void				mouseMoveEvent( QMouseEvent *event ) override;
	virtual void				wheelEvent( QWheelEvent *event ) override;

private:
	static const int			MAX_MISSED_FRAMES = 10;

	idGraphicsDevice &			device;
	idTestScene &				scene;
	std::unique_ptr<idTestView>	view;
	std::unique_ptr<idGraphicsViewport>	viewport;
	testCamera_t				camera;
	QPointF						lastMouse;
	bool						failed = false;
	int							missedFrames = 0;
	int							drawnFrames = 0;
#ifdef RENDERTEST_QT_VULKAN
	QVulkanInstance				vulkanInstance;
#endif

	bool						CreateViewport();
	void						Stop( const QString &error );
};

/*
================
idRenderWindow::idRenderWindow
================
*/
idRenderWindow::idRenderWindow( idGraphicsDevice &graphicsDevice, idTestScene &testScene, const testCamera_t &startCamera )
	: device( graphicsDevice ), scene( testScene ), view( testScene.CreateView() ), camera( startCamera ) {
#if defined( _WIN32 )
	setSurfaceType( QSurface::Direct3DSurface );
#elif defined( __APPLE__ )
	setSurfaceType( QSurface::MetalSurface );
#else
	setSurfaceType( QSurface::VulkanSurface );
#endif
}

/*
================
idRenderWindow::~idRenderWindow
================
*/
idRenderWindow::~idRenderWindow() {
	Shutdown();
}

/*
================
idRenderWindow::Shutdown
================
*/
void idRenderWindow::Shutdown() {
	device.Guard( [this]() {
		viewport.reset();
		if ( view && device.WaitForIdle() ) {
			view.reset();
		}
	} );
	if ( device.HasFailed() ) {
		// the driver can still be using them
		(void)viewport.release();
		(void)view.release();
	}
}

/*
================
idRenderWindow::Stop

Reports the error, and doesn't try to draw again
================
*/
void idRenderWindow::Stop( const QString &error ) {
	if ( !failed ) {
		failed = true;
		if ( onError ) {
			onError( error );
		}
	}
}

/*
================
idRenderWindow::CreateViewport
================
*/
bool idRenderWindow::CreateViewport() {
	graphicsWindow_t window;
#if defined( _WIN32 )
	window.handle = (void *)winId();
#elif defined( __APPLE__ )
	window.handle = Sys_GetMetalLayer( (void *)winId() );
#else
	window.keepVulkanSurface = true;
	window.createVulkanSurface = [this]( void *instance ) -> uint64_t {
		if ( !vulkanInstance.isValid() ) {
			vulkanInstance.setVkInstance( (VkInstance)instance );
			if ( !vulkanInstance.create() ) {
				return 0;
			}
			setVulkanInstance( &vulkanInstance );
		}
		return (uint64_t)QVulkanInstance::surfaceForWindow( this );
	};
#endif
	std::string error;
	viewport.reset( device.CreateViewport( window, error ) );
	missedFrames = 0;
	if ( !viewport ) {
		Stop( QString::fromStdString( error ) );	// it would fail in every frame
	}
	return viewport != NULL;
}

/*
================
idRenderWindow::Render
================
*/
bool idRenderWindow::Render( int numObjects, int time, bool vsync ) {
	const QSize pixels = PixelSize();
	if ( !isExposed() || pixels.isEmpty() || failed || !view ) {
		return false;
	}
	bool drawn = false;
	const bool ok = device.Guard( [&]() {
		if ( !viewport && !CreateViewport() ) {
			return;
		}
		nvrhi::IFramebuffer *framebuffer = viewport->BeginFrame( pixels.width(), pixels.height(), vsync );
		if ( framebuffer == NULL ) {
			missedFrames++;
			return;
		}
		missedFrames = 0;

		nvrhi::ICommandList *commandList;
		{
			idWatchedStep step( "record the frame" );
			commandList = scene.Draw( *view, camera, numObjects, time, framebuffer );
			if ( drawnFrames == 10 && device.Simulates( "stuck-call" ) ) {
				std::this_thread::sleep_for( std::chrono::hours( 1 ) );
			}
			if ( drawnFrames == 10 && device.Simulates( "device-lost" ) ) {
				throw std::runtime_error( "simulated ErrorDeviceLost" );
			}
		}
		viewport->EndFrame( commandList );
		drawnFrames++;
		drawn = true;
	} );
	if ( !ok ) {
		Stop( QString::fromStdString( device.GetFailure() ) );
	} else if ( missedFrames == MAX_MISSED_FRAMES ) {
		// a few are normal while the window changes, but it can also mean that the driver never has an image
		QString error = QString( "The driver had no image for the window %1 times in a row." ).arg( MAX_MISSED_FRAMES );
#ifdef __APPLE__
		error += "\n" + QString::fromStdString( Sys_DescribeMetalLayer( (void *)winId() ) );
#endif
		Stop( error );
	}
	return drawn;
}

/*
================
idRenderWindow::event
================
*/
bool idRenderWindow::event( QEvent *event ) {
	// docking and undocking can replace the window of the system
	if ( event->type() == QEvent::PlatformSurface
		&& static_cast<QPlatformSurfaceEvent *>( event )->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed ) {
		device.Guard( [this]() { viewport.reset(); } );
	}
	return QWindow::event( event );
}

/*
================
idRenderWindow::exposeEvent
================
*/
void idRenderWindow::exposeEvent( QExposeEvent *event ) {
	// draw right away, so that resizing doesn't show old or empty contents until the next frame
#ifndef __APPLE__
	// On macOS this happens in the middle of a Core Animation transaction, where a driver that waits
	// for an image would stop the whole program. There the timer draws the next frame
	if ( isExposed() && onExpose ) {
		onExpose();
	}
#endif
}

/*
================
idRenderWindow::mousePressEvent
================
*/
void idRenderWindow::mousePressEvent( QMouseEvent *event ) {
	lastMouse = event->position();
}

/*
================
idRenderWindow::mouseMoveEvent
================
*/
void idRenderWindow::mouseMoveEvent( QMouseEvent *event ) {
	if ( event->buttons() == Qt::NoButton ) {
		return;
	}
	const QPointF delta = event->position() - lastMouse;
	lastMouse = event->position();
	camera.yaw -= (float)delta.x() * 0.4f;
	camera.pitch = qBound( 2.0f, camera.pitch + (float)delta.y() * 0.4f, 89.0f );
}

/*
================
idRenderWindow::wheelEvent
================
*/
void idRenderWindow::wheelEvent( QWheelEvent *event ) {
	camera.distance = qBound( 60.0f, camera.distance * (float)std::pow( 0.999, event->angleDelta().y() ), 2000.0f );
}

/*
===============================================================================

	idRenderTestWindow

===============================================================================
*/

static const testCamera_t perspectiveCamera = { { 0.0f, 0.0f, 50.0f }, 520.0f, 24.0f, -60.0f, 60.0f };
static const testCamera_t topCamera = { { 0.0f, 0.0f, 0.0f }, 900.0f, 89.0f, -90.0f, 60.0f };

class idRenderTestWindow : public QMainWindow {
public:
								idRenderTestWindow( idGraphicsDevice &graphicsDevice, idTestScene &testScene, idShaderCompiler &shaderCompiler, const QString &shaderFile );

	void						Frame();
								// draws with different settings for a few seconds, and gives the report to the function
	void						Measure( std::function<void( const QString & )> done );
	void						ReloadModel();
	QString						GetSystemReport() const;

	idRenderWindow *			perspective;
	idRenderWindow *			top;
	QDockWidget *				topDock;
	QString						otherApi;			// for a comparison, empty if there is no other one
	QString						shaderError;
	QString						viewportErrors;
	bool						animate = true;

private:
	struct step_t {
		const char *			name;
		int						numObjects;
		bool					vsync = false;
		testDrawMode_t			drawMode = DRAW_SEPARATE;
		bool					waitAfterSubmit = false;
	};

	idGraphicsDevice &			device;
	idTestScene &				scene;
	idShaderCompiler &			compiler;
	QString						modelFile;
	QFileSystemWatcher			watcher;

	QSlider *					objectSlider;
	QCheckBox *					vsyncBox;
	QLabel *					speedLabel;
	QLabel *					shaderLabel;
	QGroupBox *					fieldBox;
	QPushButton *				measureButton;
	QPlainTextEdit *			reportText;

	QElapsedTimer				clock;
	qint64						lastFrame = 0;
	double						sceneTime = 0.0;
	bool						inFrame = false;

	// since the numbers were shown the last time
	qint64						speedStart = 0;
	int							speedFrames = 0;
	double						speedProcessorTime = 0.0;
	double						cpuTime = 0.0;
	double						gpuTime = 0.0;
	int							gpuTimings = 0;
	int							speedViews = 0;

	std::vector<step_t>			steps;
	size_t						currentStep = 0;
	bool						warmup = false;
	QString						measured;
	std::function<void( const QString & )>	measureDone;

	QWidget *					CreateSettings();
	void						CreateFields();
	void						SpeedTick( qint64 now );
	void						MeasureAndCompare();
	void						ShowReport( const QString &text );
};

/*
================
idRenderTestWindow::idRenderTestWindow
================
*/
idRenderTestWindow::idRenderTestWindow( idGraphicsDevice &graphicsDevice, idTestScene &testScene, idShaderCompiler &shaderCompiler, const QString &shaderFile )
	: device( graphicsDevice ), scene( testScene ), compiler( shaderCompiler ), modelFile( shaderFile ) {
	setWindowTitle( "Renderer test, " + QString::fromStdString( device.GetName() ) );
	resize( 1440, 860 );
	menuBar()->addMenu( "&File" )->addAction( "&Quit", QKeySequence::Quit, this, &QWidget::close );

	perspective = new idRenderWindow( device, scene, perspectiveCamera );
	top = new idRenderWindow( device, scene, topCamera );
	for ( idRenderWindow *window : { perspective, top } ) {
		window->onExpose = [this]() { Frame(); };
		window->onError = [this]( const QString &error ) {
			const QString text = "The viewport doesn't work: " + error + "\n";
			if ( viewportErrors.contains( text ) ) {
				return;		// both viewports usually have the same problem
			}
			viewportErrors += text;
			QTimer::singleShot( 0, this, [this]() {
				ShowReport( GetSystemReport() );
				fprintf( stderr, "\n%s\n", qPrintable( GetSystemReport() ) );
			} );
		};
	}

	QWidget *container = QWidget::createWindowContainer( perspective, this );
	container->setMinimumSize( 320, 240 );
	setCentralWidget( container );
	container = QWidget::createWindowContainer( top );
	container->setMinimumSize( 240, 180 );
	topDock = new QDockWidget( "Top view (drag this title to undock)", this );
	topDock->setWidget( container );
	addDockWidget( Qt::RightDockWidgetArea, topDock );

	QDockWidget *settingsDock = new QDockWidget( "Settings", this );
	settingsDock->setWidget( CreateSettings() );
	addDockWidget( Qt::RightDockWidgetArea, settingsDock );
	resizeDocks( { topDock }, { 460 }, Qt::Horizontal );
	menuBar()->addMenu( "&View" )->addActions( { topDock->toggleViewAction(), settingsDock->toggleViewAction() } );

	// many text editors replace the file instead of changing it, so the directory is watched too
	watcher.addPaths( { modelFile, QFileInfo( modelFile ).path() } );
	auto changed = [this]() {
		if ( !watcher.files().contains( modelFile ) && QFile::exists( modelFile ) ) {
			watcher.addPath( modelFile );
		}
		// the editor might still be writing
		QTimer::singleShot( 50, this, [this]() { ReloadModel(); } );
	};
	connect( &watcher, &QFileSystemWatcher::fileChanged, this, changed );
	connect( &watcher, &QFileSystemWatcher::directoryChanged, this, changed );

	// when the viewports have their size
	QTimer::singleShot( 1000, this, [this]() { ShowReport( GetSystemReport() ); } );
	clock.start();
}

/*
================
idRenderTestWindow::CreateSettings
================
*/
QWidget *idRenderTestWindow::CreateSettings() {
	QWidget *		widget = new QWidget;
	QVBoxLayout *	layout = new QVBoxLayout( widget );
	QFormLayout *	form = new QFormLayout;
	layout->addLayout( form );

	objectSlider = new QSlider( Qt::Horizontal );
	objectSlider->setRange( 0, idTestScene::MAX_OBJECTS );
	objectSlider->setValue( 1000 );
	form->addRow( "Cubes", objectSlider );

	vsyncBox = new QCheckBox( "Wait for the display" );
	vsyncBox->setChecked( true );
	form->addRow( "", vsyncBox );

	speedLabel = new QLabel;
	form->addRow( "Speed", speedLabel );

	shaderLabel = new QLabel;
	shaderLabel->setWordWrap( true );
	shaderLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );
	form->addRow( "Shader", shaderLabel );

	fieldBox = new QGroupBox( "Material fields, read from the shader" );
	layout->addWidget( fieldBox );
	CreateFields();

	measureButton = new QPushButton( "Measure and copy report" );
	connect( measureButton, &QPushButton::clicked, this, [this]() { MeasureAndCompare(); } );
	layout->addWidget( measureButton );

	reportText = new QPlainTextEdit;
	reportText->setReadOnly( true );
	reportText->setLineWrapMode( QPlainTextEdit::NoWrap );
	reportText->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
	layout->addWidget( reportText, 1 );
	return widget;
}

/*
================
idRenderTestWindow::CreateFields

A slider for every number of the project's material model
================
*/
void idRenderTestWindow::CreateFields() {
	delete fieldBox->layout();
	qDeleteAll( fieldBox->findChildren<QWidget *>( QString(), Qt::FindDirectChildrenOnly ) );

	QFormLayout *form = new QFormLayout( fieldBox );
	const materialModel_t &model = scene.GetModel( MODEL_PROJECT );
	for ( const materialField_t &field : model.fields ) {
		for ( int i = 0; i < field.count && field.maximum > field.minimum; i++ ) {
			const float range = field.maximum - field.minimum;
			const int offset = field.offset + i;
			QSlider *slider = new QSlider( Qt::Horizontal );
			slider->setRange( 0, 1000 );
			slider->setValue( (int)( ( model.constants[offset] - field.minimum ) / range * 1000.0f ) );
			connect( slider, &QSlider::valueChanged, this, [this, offset, range, minimum = field.minimum]( int value ) {
				scene.SetField( MODEL_PROJECT, offset, minimum + value * 0.001f * range );
			} );
			QString label = QString::fromStdString( field.label );
			if ( field.count > 1 ) {
				label += QString( " %1" ).arg( "xyzw"[i & 3] );
			}
			form->addRow( label, slider );
		}
	}
	shaderLabel->setText( QString( "%1\ncompiled in %2 ms" ).arg( QDir::toNativeSeparators( modelFile ) ).arg( model.milliseconds, 0, 'f', 0 ) );
}

/*
================
idRenderTestWindow::ReloadModel
================
*/
void idRenderTestWindow::ReloadModel() {
	std::string error;
	bool loaded = false;
	idWatchedStep step( "compile a shader", 60 );
	device.Guard( [&]() { loaded = scene.LoadModel( MODEL_PROJECT, error ); } );
	if ( loaded ) {
		shaderError.clear();
		CreateFields();
	} else {
		shaderError = QString::fromStdString( error );
		shaderLabel->setText( "The old shader is still used.\n" + shaderError );
	}
}

/*
================
idRenderTestWindow::Frame
================
*/
void idRenderTestWindow::Frame() {
	if ( inFrame ) {
		return;		// from an expose event while a viewport waits for the window system
	}
	inFrame = true;
	const qint64 now = clock.nsecsElapsed();
	if ( animate ) {
		sceneTime += qMin( ( now - lastFrame ) * 1e-6, 100.0 );
	}
	lastFrame = now;

	const bool measuring = currentStep < steps.size();
	const int numObjects = measuring ? steps[currentStep].numObjects : objectSlider->value();
	const bool vsync = measuring ? steps[currentStep].vsync : vsyncBox->isChecked();
	scene.SetDrawMode( measuring ? steps[currentStep].drawMode : DRAW_SEPARATE );
	device.waitAfterSubmit = measuring && steps[currentStep].waitAfterSubmit;
	bool drawn = false;
	for ( idRenderWindow *window : { perspective, top } ) {
		if ( window->Render( numObjects, (int)sceneTime, vsync ) ) {
			drawn = true;
			speedViews++;
			cpuTime += window->GetView().GetCpuTime();
			if ( window->GetView().GetGpuTime() > 0.0 ) {
				gpuTime += window->GetView().GetGpuTime();
				gpuTimings++;
			}
		}
	}
	scene.SetDrawMode( DRAW_SEPARATE );
	speedFrames += drawn;
	SpeedTick( clock.nsecsElapsed() );
	inFrame = false;
}

/*
================
GetProcessorTime

Milliseconds that all threads of the program together have run
================
*/
static double GetProcessorTime() {
#ifdef _WIN32
	FILETIME created, ended, kernel, user;
	GetProcessTimes( GetCurrentProcess(), &created, &ended, &kernel, &user );
	auto milliseconds = []( const FILETIME &time ) { return ( ( (uint64_t)time.dwHighDateTime << 32 ) + time.dwLowDateTime ) * 0.0001; };
	return milliseconds( kernel ) + milliseconds( user );
#else
	return std::clock() * 1000.0 / CLOCKS_PER_SEC;
#endif
}

/*
================
idRenderTestWindow::SpeedTick
================
*/
void idRenderTestWindow::SpeedTick( qint64 now ) {
	const bool measuring = currentStep < steps.size();
	const double seconds = ( now - speedStart ) * 1e-9;
	if ( seconds < ( measuring && !warmup ? 2.0 : 0.5 ) ) {
		return;
	}
	const int frames = qMax( speedFrames, 1 );
	// of all viewports together. Some timings can be missing
	const QString gpu = gpuTimings > 0 ? QString( "%1 ms" ).arg( gpuTime / gpuTimings * speedViews / frames, 0, 'f', 2 ) : QString( "time not available" );
	const QString text = QString( "%1 frames per second, CPU %2 ms, GPU %3" ).arg( speedFrames / seconds, 0, 'f', 1 )
								.arg( cpuTime / frames, 0, 'f', 2 ).arg( gpu );
	speedLabel->setText( text );

	// where the main thread was. The processor time also has the threads of the driver
	const double processorTime = GetProcessorTime();
	QString details;
	for ( const char *name : { "record the frame", "submit", "wait for the GPU", "next image", "present" } ) {
		details += QString( "%1 %2, " ).arg( name ).arg( Watchdog_TakeTime( name ) / frames, 0, 'f', 2 );
	}
	details += QString( "processor time of all threads %1" ).arg( ( processorTime - speedProcessorTime ) / frames, 0, 'f', 2 );

	if ( measuring ) {
		if ( warmup ) {
			warmup = false;
		} else {
			const step_t &step = steps[currentStep];
			const int draws = perspective->GetView().GetDrawCalls() + top->GetView().GetDrawCalls();
			measured += QString( "%1 draw calls, %2: %3\n        ms per frame: %4\n" ).arg( draws, 5 ).arg( step.name, text, details );
			warmup = true;
			if ( ++currentStep == steps.size() || device.HasFailed() ) {
				steps.clear();
				currentStep = 0;
				// not from inside of a frame
				QTimer::singleShot( 0, this, [this]() { measureDone( measured ); } );
			}
		}
	}
	speedStart = now;
	speedProcessorTime = processorTime;
	speedFrames = 0;
	cpuTime = 0.0;
	gpuTime = 0.0;
	gpuTimings = 0;
	speedViews = 0;
}

/*
================
idRenderTestWindow::Measure
================
*/
void idRenderTestWindow::Measure( std::function<void( const QString & )> done ) {
	measureDone = done;
	measured.clear();
	steps = {
		{ "with vsync", 500, true },
		{ "without vsync", 500 },
		{ "more cubes", 2000 },
		{ "most cubes", idTestScene::MAX_OBJECTS },
		{ "most cubes, same constants for all", idTestScene::MAX_OBJECTS, false, DRAW_SAME_CONSTANTS },
		{ "most cubes, same state for all", idTestScene::MAX_OBJECTS, false, DRAW_SAME_STATE },
		{ "most cubes, like the engine", idTestScene::MAX_OBJECTS, false, DRAW_LIKE_ENGINE },
		{ "most cubes, instanced", idTestScene::MAX_OBJECTS, false, DRAW_INSTANCED },
		{ "one frame at a time", 500, false, DRAW_SEPARATE, true },
		{ "most cubes, one frame at a time", idTestScene::MAX_OBJECTS, false, DRAW_SEPARATE, true },
	};
	currentStep = 0;
	warmup = true;
	speedStart = clock.nsecsElapsed();
	speedFrames = 0;
}

/*
================
idRenderTestWindow::MeasureAndCompare

On Windows it starts the program again with the other graphics system
================
*/
void idRenderTestWindow::MeasureAndCompare() {
	measureButton->setEnabled( false );
	measureButton->setText( "Measuring..." );
	Measure( [this]( const QString &text ) {
		const QString report = GetSystemReport() + text;
		auto finish = [this]( const QString &complete ) {
			ShowReport( complete );
			QGuiApplication::clipboard()->setText( complete );
			printf( "%s\n", qPrintable( complete ) );
			fflush( stdout );
			measureButton->setEnabled( true );
			measureButton->setText( "Measure and copy report" );
			speedLabel->setText( "The report is in the clipboard" );
		};
		if ( otherApi.isEmpty() ) {
			finish( report );
			return;
		}
		measureButton->setText( "Measuring " + otherApi + " in another window..." );
		// this one would slow it down
		animate = false;
		QProcess *process = new QProcess( this );
		auto ended = [this, process, report, finish]() {
			const QString other = QString::fromUtf8( process->readAllStandardOutput() );
			finish( report + "\n" + ( other.isEmpty() ? otherApi + " didn't work: " + QString::fromUtf8( process->readAllStandardError() ) : other ) );
			process->deleteLater();
			animate = true;
			show();
		};
		connect( process, &QProcess::finished, this, ended );
		connect( process, &QProcess::errorOccurred, this, [ended]( QProcess::ProcessError error ) {
			if ( error == QProcess::FailedToStart ) {
				ended();
			}
		} );
		hide();
		process->start( QCoreApplication::applicationFilePath(), { "--api", otherApi, "--measure" } );
	} );
}

/*
================
idRenderTestWindow::GetSystemReport
================
*/
QString idRenderTestWindow::GetSystemReport() const {
	QString text = QString::fromStdString( device.GetName() ) + "\n";
	text += QSysInfo::prettyProductName() + ", " + QSysInfo::currentCpuArchitecture() + ", Qt " + qVersion() + ", " + QGuiApplication::platformName() + "\n";
	text += QString::fromStdString( device.GetReport() );
	text += QString( "Slang %1: engine modules %2 ms, then %3 ms for a material model\n" ).arg( compiler.GetVersion() )
				.arg( compiler.GetInitTime(), 0, 'f', 0 ).arg( scene.GetModel( MODEL_PROJECT ).milliseconds, 0, 'f', 0 );
	for ( const idRenderWindow *window : { perspective, top } ) {
		text += QString( "Viewport: %1 x %2 pixels at %3 Hz\n" ).arg( window->PixelSize().width() ).arg( window->PixelSize().height() )
					.arg( window->screen()->refreshRate(), 0, 'f', 0 );
	}
	const char *names[] = { "Perspective", "Top" };
	const idRenderWindow *windows[] = { perspective, top };
	for ( int i = 0; i < 2; i++ ) {
		const idTestView &view = windows[i]->GetView();
		text += QString( "%1: %2 frames drawn, GPU timings: %3 read, %4 never had a result, %5 were impossible\n" ).arg( names[i] )
					.arg( windows[i]->GetDrawnFrames() ).arg( view.GetTimersRead() ).arg( view.GetTimersMissing() ).arg( view.GetTimersWrong() );
	}
	text += viewportErrors;
	text += QString( "Graphics errors: %1\n" ).arg( idGraphicsDevice::GetErrorCount() );
	text += QString::fromStdString( graphicsMessages.GetTexts() );
	return text;
}

/*
================
idRenderTestWindow::ShowReport
================
*/
void idRenderTestWindow::ShowReport( const QString &text ) {
	Watchdog_SetReport( text.toStdString() );
	reportText->setPlainText( text );
}

/*
===============================================================================

	Self test

===============================================================================
*/

/*
================
CaptureImage
================
*/
static QImage CaptureImage( idTestScene &scene, const testCamera_t &camera, int time ) {
	const QSize size( 960, 600 );
	std::vector<uint8_t> pixels;
	std::unique_ptr<idTestView> view = scene.CreateView();
	bool ok = false;
	scene.GetGraphics().Guard( [&]() { ok = scene.Capture( *view, camera, 600, time, size.width(), size.height(), pixels ); } );
	if ( !ok ) {
		return QImage();
	}
	return QImage( pixels.data(), size.width(), size.height(), QImage::Format_RGBA8888 ).copy();
}

/*
================
CountColors

A picture where something is missing has few of them
================
*/
static int CountColors( const QImage &image ) {
	QSet<QRgb> colors;
	for ( int y = 0; y < image.height(); y += 2 ) {
		for ( int x = 0; x < image.width(); x += 2 ) {
			colors.insert( image.pixel( x, y ) & 0xFFF8F8F8 );
		}
	}
	return colors.size();
}

/*
================
SelfTest

Returns the number of problems
================
*/
static int SelfTest( idRenderTestWindow &window, idTestScene &scene, const QString &modelFile, const QString &directory ) {
	int problems = 0;
	auto check = [&problems]( bool ok, const QString &what ) {
		printf( "%s %s\n", ok ? "ok    " : "FAILED", qPrintable( what ) );
		problems += !ok;
	};
	auto run = []( int milliseconds ) {
		QElapsedTimer timer;
		timer.start();
		while ( timer.elapsed() < milliseconds ) {
			QCoreApplication::processEvents( QEventLoop::AllEvents, 20 );
		}
	};
	// software renderers can take a second for a frame, so there is no fixed time in which a shader is loaded again
	auto waitFor = [&run]( const std::function<bool()> &condition ) {
		for ( int i = 0; i < 100 && !condition(); i++ ) {
			run( 200 );
		}
		return condition();
	};
	auto write = [&modelFile]( const QByteArray &data ) {
		QFile file( modelFile );
		return file.open( QIODevice::WriteOnly ) && file.write( data ) == data.size();
	};
	QDir().mkpath( directory );

	const QImage images[] = { CaptureImage( scene, perspectiveCamera, 1000 ), CaptureImage( scene, topCamera, 1000 ), CaptureImage( scene, perspectiveCamera, 1700 ) };
	for ( int i = 0; i < 3; i++ ) {
		const int colors = images[i].isNull() ? 0 : CountColors( images[i] );
		check( colors > 500, QString( "picture %1 has %2 colors" ).arg( i ).arg( colors ) );
		images[i].save( directory + QString( "/view%1.png" ).arg( i ) );
	}
	check( images[0] != images[2], "the scene moves" );
	scene.SetDrawMode( DRAW_LIKE_ENGINE );
	check( CaptureImage( scene, perspectiveCamera, 1000 ) == images[0], "drawing like the engine gives the same picture" );
	scene.SetDrawMode( DRAW_SEPARATE );

	run( 1500 );
	check( window.perspective->GetView().GetDrawCalls() > 1000 && window.top->GetView().GetDrawCalls() > 1000, "both viewports draw" );
	window.topDock->setFloating( true );
	window.topDock->resize( 700, 500 );
	run( 1000 );
	window.topDock->setFloating( false );
	window.resize( 1100, 700 );
	run( 1000 );
	check( idGraphicsDevice::GetErrorCount() == 0, "undocking, docking and resizing" );

	QFile file( modelFile );
	(void)file.open( QIODevice::ReadOnly );
	const QByteArray original = file.readAll();
	file.close();
	printf( "\nFields of the project's material model:\n%s\n", scene.GetModel( MODEL_PROJECT ).Describe().c_str() );
	QByteArray changed = original;
	changed.replace( "module stripes;", "module stripes; " ).replace( "float\t\tstripes = 8.0;", "float\t\tstripes = 2.0;" );
	check( changed.contains( "stripes = 2.0" ) && write( changed ), "change the shader file" );
	check( waitFor( [&scene]() { return scene.GetModel( MODEL_PROJECT ).Describe().find( "32: 2" ) != std::string::npos; } ), "the running program uses the changed shader" );
	const QImage different = CaptureImage( scene, perspectiveCamera, 1000 );
	check( !different.isNull() && different != images[0], "the picture is different" );
	different.save( directory + "/changed.png" );
	write( QByteArray( original ).replace( "return surface;", "return surfaces;" ) );
	check( waitFor( [&window]() { return window.shaderError.contains( "stripes.slang" ) && window.shaderError.contains( "surfaces" ); } ), "a mistake in the shader is reported" );
	printf( "%s\n", qPrintable( window.shaderError ) );
	check( CaptureImage( scene, perspectiveCamera, 1000 ) == different, "the last working shader stays in use" );
	write( original );
	check( waitFor( [&window]() { return window.shaderError.isEmpty(); } ), "the corrected shader is loaded" );
	check( CaptureImage( scene, perspectiveCamera, 1000 ) == images[0], "the original shader gives the same picture again" );

	check( idGraphicsDevice::GetErrorCount() == 0, QString( "%1 graphics errors" ).arg( idGraphicsDevice::GetErrorCount() ) );
	fflush( stdout );
	return problems;
}

#ifdef __APPLE__
/*
================
LayerTest

GitHub's Macs have no graphics card that KosmicKrisp works with, but this part can be tested there
================
*/
static int LayerTest() {
	QMainWindow window;
	QWindow *views[2];
	for ( QWindow *&view : views ) {
		view = new QWindow;
		view->setSurfaceType( QSurface::MetalSurface );
	}
	window.setCentralWidget( QWidget::createWindowContainer( views[0] ) );
	QDockWidget *dock = new QDockWidget;
	dock->setWidget( QWidget::createWindowContainer( views[1] ) );
	window.addDockWidget( Qt::RightDockWidgetArea, dock );
	window.resize( 800, 500 );
	window.show();

	QElapsedTimer timer;
	timer.start();
	while ( timer.elapsed() < 1500 ) {
		QCoreApplication::processEvents( QEventLoop::AllEvents, 20 );
	}
	int problems = 0;
	for ( QWindow *view : views ) {
		const QSize pixels = view->size() * view->devicePixelRatio();
		const int images = Sys_TestMetalLayer( (void *)view->winId(), pixels.width(), pixels.height(), 20 );
		printf( "%d of 20 images, %s\n", images, Sys_DescribeMetalLayer( (void *)view->winId() ).c_str() );
		problems += images != 20;
	}
	return problems;
}
#endif

/*
================
main
================
*/
int main( int argc, char **argv ) {
#ifdef __APPLE__
	// Qt can hold back images until its own drawing is done, which a Vulkan driver doesn't know about
	qputenv( "QT_MTL_NO_TRANSACTION", "1" );
#endif
	QApplication app( argc, argv );
	app.setApplicationName( "rendertest" );

	QCommandLineParser parser;
	parser.setApplicationDescription( "Prototype for the new renderer" );
	parser.addHelpOption();
#ifdef _WIN32
	const QString defaultApi = "d3d12";
#else
	const QString defaultApi = "vulkan";
#endif
	const QCommandLineOption apiOption( "api", "Graphics system: vulkan or d3d12.", "name", defaultApi );
	const QCommandLineOption softwareOption( "software", "Use Microsoft's software renderer for d3d12." );
	const QCommandLineOption validationOption( "validation", "Check every graphics call, which is slower." );
	const QCommandLineOption measureOption( "measure", "Measure the speed, print a report and quit." );
	const QCommandLineOption selfTestOption( "selftest", "Test everything, save pictures in this directory and quit.", "directory" );
	const QCommandLineOption simulateOption( "simulate", "Behave like a broken driver: no-timings, gpu-hang, device-lost or stuck-call.", "problem" );
	const QCommandLineOption shadersOption( "shaders", "Directory with the shaders.", "directory" );
	parser.addOptions( { apiOption, softwareOption, validationOption, measureOption, selfTestOption, simulateOption, shadersOption } );
#ifdef __APPLE__
	const QCommandLineOption layerTestOption( "layertest", "Test if Metal can draw to two docked windows, without Vulkan, and quit." );
	parser.addOption( layerTestOption );
#endif
	parser.process( app );

	const QString program = QCoreApplication::applicationDirPath();
	graphicsDeviceParms_t parms;
	parms.d3d12 = parser.value( apiOption ) == "d3d12";
	parms.software = parser.isSet( softwareOption );
	parms.validation = parser.isSet( validationOption );
	parms.simulate = parser.value( simulateOption ).toStdString();

#if defined( __APPLE__ )
	// the same places that an exported game would have them in
	const QString bundled = QDir::cleanPath( program + "/../Frameworks/libvulkan.1.dylib" );
	const QString driver = QDir::cleanPath( program + "/../Resources/vulkan/icd.d/libkosmickrisp_icd.json" );
	if ( QFile::exists( bundled ) && QFile::exists( driver ) ) {
		parms.vulkanLibrary = bundled.toStdString();
		qputenv( "VK_DRIVER_FILES", driver.toUtf8() );
	}
#elif !defined( _WIN32 )
	parms.vulkanInstanceExtensions.push_back( app.platformName() == "wayland" ? "VK_KHR_wayland_surface" : "VK_KHR_xcb_surface" );
#endif

	// use the source files if this is the computer that the program was built on, so that they can be edited
#ifdef __APPLE__
	QString shaders = program + "/../Resources/shaders";
#else
	QString shaders = program + "/shaders";
#endif
	if ( parser.isSet( shadersOption ) ) {
		shaders = parser.value( shadersOption );
	} else if ( QDir( RENDERTEST_SOURCE_DIR "/shaders" ).exists() ) {
		shaders = RENDERTEST_SOURCE_DIR "/shaders";
	}
	shaders = QDir( shaders ).absolutePath();

#ifdef __APPLE__
	if ( parser.isSet( layerTestOption ) ) {
		return LayerTest();
	}
#endif

	// destroyed in the opposite order
	std::string							error;
	std::unique_ptr<idGraphicsDevice>	device;
	idShaderCompiler					compiler;
	idTestScene							scene;
	bool								started = false;
	Watchdog_Start();
	{
		idWatchedStep step( "start the graphics system", 60 );
		device.reset( idGraphicsDevice::Create( parms, error ) );
		if ( device ) {
			const bool working = device->Guard( [&]() {
				idWatchedStep shaderStep( "compile the shaders and load the scene", 60 );
				if ( !compiler.Init( ( shaders + "/engine" ).toStdString(), ( shaders + "/project" ).toStdString(), parms.d3d12, error ) ) {
					return;
				}
				started = scene.Init( *device, compiler, error );
			} );
			if ( !working ) {
				started = false;
				error = device->GetFailure();
			}
		}
	}
	if ( !started ) {
		fprintf( stderr, "%s\n", error.c_str() );
		if ( !parser.isSet( selfTestOption ) && !parser.isSet( measureOption ) ) {
			QMessageBox::critical( NULL, "Renderer test", QString::fromStdString( error ) );
		}
		return 1;
	}

	int result = 0;
	{
		idRenderTestWindow window( *device, scene, compiler, shaders + "/project/stripes.slang" );
#ifdef _WIN32
		window.otherApi = parms.d3d12 ? "vulkan" : "d3d12";
#endif
		window.show();

		QTimer timer;
		QObject::connect( &timer, &QTimer::timeout, &window, [&window]() {
			if ( window.isVisible() ) {
				window.Frame();
			}
		} );
		timer.start( 0 );

		if ( parser.isSet( selfTestOption ) ) {
			result = SelfTest( window, scene, shaders + "/project/stripes.slang", parser.value( selfTestOption ) );
		}
		if ( parser.isSet( measureOption ) || parser.isSet( selfTestOption ) ) {
			window.Measure( [&window, &app]( const QString &text ) {
				printf( "\n%s%s", qPrintable( window.GetSystemReport() ), qPrintable( text ) );
				fflush( stdout );
				app.quit();
			} );
		}
		const int exitCode = app.exec();
		result = result > 0 ? 1 : exitCode;
		timer.stop();
		window.perspective->Shutdown();
		window.top->Shutdown();
	}
	fflush( stdout );
	if ( !device->WaitForIdle() ) {
		// the driver can still be using everything that would be freed here
		fflush( stderr );
		std::_Exit( 1 );
	}
	return result != 0 || idGraphicsDevice::GetErrorCount() > 0;
}
