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

#ifndef __GRAPHICSDEVICE_H__
#define __GRAPHICSDEVICE_H__

/*
	One graphics device that any number of windows share, on top of NVRHI.

	RBDOOM-3-BFG's DeviceManager has exactly one window with one swap chain. An editor needs several,
	so the swap chain is a class of its own here.
*/

#include <nvrhi/nvrhi.h>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

// what the program that owns the window has to provide
struct graphicsWindow_t {
	void *									handle = NULL;				// HWND on Windows, CAMetalLayer * on macOS
	std::function<uint64_t( void * )>		createVulkanSurface;		// for other systems: VkInstance to VkSurfaceKHR
	bool									keepVulkanSurface = false;	// something else destroys that surface, like Qt
};

struct graphicsDeviceParms_t {
	bool									validation = false;
	std::string								simulate;					// a problem to test, see idGraphicsDevice::Simulates
	std::string								vulkanLibrary;				// empty for the system's default
	std::vector<const char *>				vulkanInstanceExtensions;	// for createVulkanSurface
};

class idGraphicsDevice;

/*
===============================================================================

	idGraphicsViewport

	The swap chain of one window. It has to be deleted before the window goes away.

===============================================================================
*/

class idGraphicsViewport {
public:
	virtual									~idGraphicsViewport() {}

											// Returns NULL if there is nothing to draw to at the moment.
											// The size is in pixels. The window system can insist on another size.
	virtual nvrhi::IFramebuffer *			BeginFrame( int width, int height, bool vsync ) = 0;
											// executes the closed command list and shows the result
	virtual void							EndFrame( nvrhi::ICommandList *commandList ) = 0;

protected:
	static const int						FRAMES_IN_FLIGHT = 2;

	nvrhi::DeviceHandle						device;
	uint64_t								frameValues[FRAMES_IN_FLIGHT] = {};
	int										frameNum = 0;

											// Waits until the GPU is less than FRAMES_IN_FLIGHT frames behind.
											// Returns false if that takes too long
	bool									WaitForOldFrame( idGraphicsDevice &owner );
											// executes the command list
	void									FinishFrame( idGraphicsDevice &owner, nvrhi::ICommandList *commandList );
};

/*
===============================================================================

	idGraphicsDevice

===============================================================================
*/

class idGraphicsDevice {
public:
	virtual									~idGraphicsDevice() {}

											// returns NULL and sets the error if it doesn't work
	static idGraphicsDevice *				Create( const graphicsDeviceParms_t &parms, std::string &error );

	virtual idGraphicsViewport *			CreateViewport( const graphicsWindow_t &window, std::string &error ) = 0;

	nvrhi::IDevice *						GetDevice() const { return device; }
	const std::string &						GetName() const { return name; }
											// what the graphics card and its driver can do, one item per line
	const std::string &						GetReport() const { return report; }

	// NVRHI's own functions for waiting have no time limit, so they aren't used anywhere.

											// Returns a value for WaitForValue
	virtual uint64_t						Execute( nvrhi::ICommandList *commandList ) = 0;
											// Both return false, and the device has failed, if the GPU doesn't finish in time
	virtual bool							WaitForValue( uint64_t value ) = 0;
	virtual bool							WaitForIdle() = 0;		// also for the window system's part

											// After that nothing works any more, and nothing can be freed safely
	void									Fail( const std::string &message );
	bool									HasFailed() const { return !failure.empty(); }
	const std::string &						GetFailure() const { return failure; }
											// Vulkan-Hpp and NVRHI throw when the device is lost. Returns false if that happened
	bool									Guard( const std::function<void()> &function );
											// "no-timings", "gpu-hang", "device-lost" or "stuck-call"
	bool									Simulates( const char *problem ) const { return simulate == problem; }

	// How long the parts of a command list take on the GPU. Not every driver can measure that

	struct gpuTime_t {
		const char *						name;
		double								milliseconds;
	};
											// right after the list was opened. Frame is any number, for ReadTimes
	virtual void							StartTimes( nvrhi::ICommandList *commandList, int frame ) = 0;
											// What comes next has this name, which has to exist until ReadTimes. NULL for the
											// end of the list. Forgets the graphics state
	virtual void							MarkTime( nvrhi::ICommandList *commandList, const char *name ) = 0;
											// For the oldest list that wasn't read yet. Never waits, and returns false if the
											// GPU hasn't finished it
	virtual bool							ReadTimes( int &frame, std::vector<gpuTime_t> &times ) = 0;

											// One frame at a time, so that the time for waiting is the time that the GPU needs.
											// For drivers without working timers
	bool									waitAfterSubmit = false;

											// errors from NVRHI, the driver and the validation layers
	static int								GetErrorCount();

protected:
	static const int						MAX_WAIT_SECONDS = 10;

	nvrhi::DeviceHandle						device;			// with the validation layer if that is enabled
	std::string								name;
	std::string								report;
	std::string								failure;
	std::string								simulate;

	void									ReportFormats();
};

idGraphicsDevice *							CreateGraphicsDevice_VK( const graphicsDeviceParms_t &parms, std::string &error );

// Gets the messages of NVRHI, of the driver and of the validation layers, from any thread
class idGraphicsMessages : public nvrhi::IMessageCallback {
public:
	virtual void							message( nvrhi::MessageSeverity severity, const char *messageText ) override;

	int										GetErrorCount();
											// the first few different ones, one per line
	std::string								GetTexts();
											// those that weren't returned by this function before
	std::string								TakeNewTexts();

	bool									printToStderr = true;

private:
	static const int						MAX_TEXTS = 10;

	std::mutex								mutex;
	int										errorCount = 0;
	std::vector<std::string>				texts;
	size_t									numTakenTexts = 0;
};

extern idGraphicsMessages					graphicsMessages;

#endif /* !__GRAPHICSDEVICE_H__ */
