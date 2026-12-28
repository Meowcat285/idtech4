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


#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QPlatformSurfaceEvent>

#include "tools/editor/EngineWindow.h"

#if !defined( Q_OS_WIN ) && !defined( Q_OS_MACOS )
#define ENGINEWINDOW_QT_VULKAN
#include <QtGui/QVulkanInstance>
#endif

#ifdef Q_OS_MACOS
void *		Sys_GetMetalLayer( void *view );		// in renderer/NVRHI/MetalLayer.mm
#endif

/*
================
idEngineWindow::idEngineWindow
================
*/
idEngineWindow::idEngineWindow() : number( -1 ), waiting( false ) {
#if defined( Q_OS_WIN )
	setSurfaceType( QSurface::Direct3DSurface );
#elif defined( Q_OS_MACOS )
	setSurfaceType( QSurface::MetalSurface );
#else
	setSurfaceType( QSurface::VulkanSurface );
#endif
}

/*
================
idEngineWindow::PrepareApplication
================
*/
void idEngineWindow::PrepareApplication() {
#ifdef Q_OS_MACOS
	// Qt can hold back images until its own drawing is done, which a Vulkan driver doesn't know about
	qputenv( "QT_MTL_NO_TRANSACTION", "1" );
#endif
}

/*
================
idEngineWindow::Graphics
================
*/
viewportGraphics_t idEngineWindow::Graphics( bool validation ) {
	viewportGraphics_t graphics = {};

	graphics.validation = validation;
#if defined( Q_OS_MACOS )
	// macOS has no Vulkan driver, so the app has one
	const QString			contents = QDir::cleanPath( QCoreApplication::applicationDirPath() + "/.." );
	static const QByteArray	library = ( contents + "/Frameworks/libvulkan.1.dylib" ).toUtf8();
	const QByteArray		driver = ( contents + "/Resources/vulkan/icd.d/libkosmickrisp_icd.json" ).toUtf8();
	if ( QFileInfo::exists( library ) && QFileInfo::exists( driver ) ) {
		graphics.vulkanLibrary = library;
		qputenv( "VK_DRIVER_FILES", driver );
	}
#elif !defined( Q_OS_WIN )
	graphics.vulkanExtension = QGuiApplication::platformName() == "wayland" ? "VK_KHR_wayland_surface" : "VK_KHR_xcb_surface";
#endif
	return graphics;
}

/*
================
idEngineWindow::CreateVulkanSurface
================
*/
unsigned long long idEngineWindow::CreateVulkanSurface( void *vulkanInstance, void *owner ) {
#ifdef ENGINEWINDOW_QT_VULKAN
	// Qt needs an object for the engine's instance. It outlives the windows, which use it until they are deleted
	static QVulkanInstance	instance;
	idEngineWindow *		window = static_cast<idEngineWindow *>( owner );

	if ( !instance.isValid() ) {
		instance.setVkInstance( (VkInstance)vulkanInstance );
		if ( !instance.create() ) {
			return 0;
		}
	}
	window->setVulkanInstance( &instance );
	return (unsigned long long)QVulkanInstance::surfaceForWindow( window );
#else
	return 0;
#endif
}

/*
================
idEngineWindow::AddWindow
================
*/
bool idEngineWindow::AddWindow() {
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
idEngineWindow::RemoveWindow
================
*/
void idEngineWindow::RemoveWindow() {
	if ( number >= 0 ) {
		viewportEngine->RemoveWindow( number );
		number = -1;
	}
}

/*
================
idEngineWindow::event
================
*/
bool idEngineWindow::event( QEvent *event ) {
	// docking and undocking can replace the window of the system
	if ( event->type() == QEvent::PlatformSurface
			&& static_cast<QPlatformSurfaceEvent *>( event )->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed ) {
		RemoveWindow();
	}
	return QWindow::event( event );
}

/*
================
idEngineWindow::DrawNow
================
*/
bool idEngineWindow::DrawNow() {
	// a hidden window has nothing to draw to
	if ( !isExposed() || PixelSize().isEmpty() || *viewportEngine->GetError() != '\0' ) {
		return false;
	}
	if ( number < 0 && !AddWindow() ) {
		return false;
	}
	Draw( number );
	return true;
}

/*
================
idEngineWindow::DrawSoon
================
*/
void idEngineWindow::DrawSoon() {
	if ( !waiting ) {
		waiting = true;
		QTimer::singleShot( 0, this, [this]() {
			waiting = false;
			DrawNow();
		} );
	}
}

/*
================
idEngineWindow::DrawAllSoon
================
*/
void idEngineWindow::DrawAllSoon() {
	for ( QWindow *window : QGuiApplication::allWindows() ) {
		idEngineWindow *engineWindow = dynamic_cast<idEngineWindow *>( window );
		if ( engineWindow ) {
			engineWindow->DrawSoon();
		}
	}
}

/*
================
idEngineWindow::exposeEvent
================
*/
void idEngineWindow::exposeEvent( QExposeEvent * ) {
#ifdef Q_OS_MACOS
	// This is in the middle of a Core Animation transaction, where a driver that waits for an image would stop the
	// whole program
	DrawSoon();
#else
	// draw right away, so that resizing doesn't show old or empty contents until the next frame
	DrawNow();
#endif
}
