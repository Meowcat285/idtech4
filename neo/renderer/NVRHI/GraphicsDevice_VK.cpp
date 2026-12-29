/*
* Copyright (c) 2014-2021, NVIDIA CORPORATION. All rights reserved.
* Copyright (C) 2022 Stephen Pridham (id Tech 4x integration)
* Copyright (C) 2023 Stephen Saunders (id Tech 4x integration)
* Copyright (C) 2023 Robert Beckebans (id Tech 4x integration)
*
* Permission is hereby granted, free of charge, to any person obtaining a
* copy of this software and associated documentation files (the "Software"),
* to deal in the Software without restriction, including without limitation
* the rights to use, copy, modify, merge, publish, distribute, sublicense,
* and/or sell copies of the Software, and to permit persons to whom the
* Software is furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
* THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
* DEALINGS IN THE SOFTWARE.
*/

/*
	Based on DeviceManager_XX.cpp of RBDOOM-3-BFG (https://github.com/RobertBeckebans/RBDOOM-3-BFG).
	Changed for this engine: the device doesn't own a window, and any number of viewports can share it.
*/

#include "GraphicsDevice.h"
#include "Watchdog.h"

#include <nvrhi/vulkan.h>
#include <nvrhi/validation.h>

#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

// in exactly one file of the program
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

class idGraphicsDevice_VK;

/*
===============================================================================

	idGraphicsViewport_VK

===============================================================================
*/

class idGraphicsViewport_VK : public idGraphicsViewport {
public:
										idGraphicsViewport_VK( idGraphicsDevice_VK &owner, vk::SurfaceKHR windowSurface, bool keepSurface );
	virtual								~idGraphicsViewport_VK() override;

	bool								ChooseFormat( std::string &error );
	virtual nvrhi::IFramebuffer *		BeginFrame( int width, int height, bool vsync ) override;
	virtual void						EndFrame( nvrhi::ICommandList *commandList ) override;

private:
	struct image_t {
		nvrhi::FramebufferHandle		framebuffer;
		vk::Semaphore					rendered;
	};

	idGraphicsDevice_VK &				vulkan;
	vk::SurfaceKHR						surface;
	bool								keepSurface;
	vk::SurfaceFormatKHR				surfaceFormat;
	nvrhi::Format						format = nvrhi::Format::UNKNOWN;
	vk::SwapchainKHR					swapChain;
	std::vector<image_t>				images;
										// one more than there can be frames that still wait for theirs
	vk::Semaphore						acquired[FRAMES_IN_FLIGHT + 1];
	uint32_t							imageIndex = 0;
	int									requestedWidth = 0;
	int									requestedHeight = 0;
	bool								requestedVsync = false;
	bool								outdated = true;

	bool								CreateSwapChain();
	bool								DestroyImages();
};

/*
===============================================================================

	idGraphicsDevice_VK

===============================================================================
*/

class idGraphicsDevice_VK : public idGraphicsDevice {
public:
	virtual								~idGraphicsDevice_VK() override;

	bool								Init( const graphicsDeviceParms_t &parms, std::string &error );
	virtual idGraphicsViewport *		CreateViewport( const graphicsWindow_t &window, std::string &error ) override;
	virtual uint64_t					Execute( nvrhi::ICommandList *commandList ) override;
	virtual bool						WaitForValue( uint64_t value ) override;
	virtual bool						WaitForIdle() override;
	virtual void						StartTimes( nvrhi::ICommandList *commandList, int frame ) override;
	virtual void						MarkTime( nvrhi::ICommandList *commandList, const char *name ) override;
	virtual bool						ReadTimes( int &frame, std::vector<gpuTime_t> &times ) override;

	vk::Instance						instance;
	vk::PhysicalDevice					physicalDevice;
	vk::Device							vulkanDevice;
	vk::Queue							queue;
	uint32_t							queueFamily = 0;
	nvrhi::vulkan::DeviceHandle			nvrhiDevice;

private:
	std::unique_ptr<vk::detail::DynamicLoader>	loader;
	vk::DebugUtilsMessengerEXT			messenger;

	// more than there can be frames that the GPU hasn't finished
	static const int					NUM_TIME_LISTS = 4;
	static const int					MAX_TIMES = 128;

	struct timeList_t {
		int								frame = 0;
		bool							isUsed = false;		// and not read yet
		std::vector<const char *>		names;				// by query. The last one is NULL
	};
	timeList_t							timeLists[NUM_TIME_LISTS];
	int									currentTimeList = 0;
	vk::QueryPool						timePool;			// created when it's used first
	bool								canMeasureTime = false;
	double								timePeriod = 0.0;	// nanoseconds
	uint64_t							timeMask = 0;

	bool								CreateInstance( const graphicsDeviceParms_t &parms, std::string &error );
	bool								ChooseDevice( std::string &error );
	bool								CreateDevice( std::string &error );
};

/*
================
DebugMessage
================
*/
static VKAPI_ATTR vk::Bool32 VKAPI_CALL DebugMessage( vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
														const vk::DebugUtilsMessengerCallbackDataEXT *data, void *user ) {
	graphicsMessages.message( severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError ? nvrhi::MessageSeverity::Error : nvrhi::MessageSeverity::Warning, data->pMessage );
	return VK_FALSE;
}

/*
================
VersionString
================
*/
static std::string VersionString( uint32_t version ) {
	return std::to_string( VK_API_VERSION_MAJOR( version ) ) + "." + std::to_string( VK_API_VERSION_MINOR( version ) ) + "." + std::to_string( VK_API_VERSION_PATCH( version ) );
}

/*
================
HasExtension
================
*/
static bool HasExtension( const std::vector<vk::ExtensionProperties> &extensions, const char *name ) {
	return std::any_of( extensions.begin(), extensions.end(), [name]( const vk::ExtensionProperties &extension ) {
		return strcmp( extension.extensionName, name ) == 0;
	} );
}

/*
================
CreateGraphicsDevice_VK
================
*/
idGraphicsDevice *CreateGraphicsDevice_VK( const graphicsDeviceParms_t &parms, std::string &error ) {
	std::unique_ptr<idGraphicsDevice_VK> result( new idGraphicsDevice_VK );
	try {
		if ( result->Init( parms, error ) ) {
			return result.release();
		}
	} catch ( const std::exception &e ) {
		// Vulkan-Hpp's functions that return lists throw
		error = std::string( "Vulkan: " ) + e.what();
	}
	return NULL;
}

/*
================
idGraphicsDevice_VK::~idGraphicsDevice_VK
================
*/
idGraphicsDevice_VK::~idGraphicsDevice_VK() {
	if ( vulkanDevice ) {
		WaitForIdle();
	}
	idWatchedStep step( "destroy the Vulkan device" );
	device = nullptr;
	nvrhiDevice = nullptr;
	if ( vulkanDevice ) {
		if ( timePool ) {
			vulkanDevice.destroyQueryPool( timePool );
		}
		vulkanDevice.destroy();
	}
	if ( messenger ) {
		instance.destroyDebugUtilsMessengerEXT( messenger );
	}
	if ( instance ) {
		instance.destroy();
	}
}

/*
================
idGraphicsDevice_VK::Init
================
*/
bool idGraphicsDevice_VK::Init( const graphicsDeviceParms_t &parms, std::string &error ) {
	if ( !CreateInstance( parms, error ) || !ChooseDevice( error ) || !CreateDevice( error ) ) {
		return false;
	}
	simulate = parms.simulate;
	device = nvrhiDevice;
	if ( parms.validation ) {
		device = nvrhi::validation::createValidationLayer( nvrhiDevice );
	}
	ReportFormats();
	return true;
}

/*
================
idGraphicsDevice_VK::CreateInstance
================
*/
bool idGraphicsDevice_VK::CreateInstance( const graphicsDeviceParms_t &parms, std::string &error ) {
	try {
		loader.reset( new vk::detail::DynamicLoader( parms.vulkanLibrary ) );
	} catch ( const std::exception & ) {
		error = "Vulkan isn't installed on this computer. It usually comes with the driver of the graphics card, so a newer driver can help.";
		return false;
	}
	VULKAN_HPP_DEFAULT_DISPATCHER.init( loader->getProcAddress<PFN_vkGetInstanceProcAddr>( "vkGetInstanceProcAddr" ) );

	const std::vector<vk::ExtensionProperties> available = vk::enumerateInstanceExtensionProperties();
	std::vector<const char *> extensions = parms.vulkanInstanceExtensions;
	std::vector<const char *> layers;

	extensions.push_back( VK_KHR_SURFACE_EXTENSION_NAME );
#if defined( _WIN32 )
	extensions.push_back( VK_KHR_WIN32_SURFACE_EXTENSION_NAME );
#elif defined( __APPLE__ )
	// KosmicKrisp isn't a "portability" driver, so VK_KHR_portability_enumeration isn't needed.
	// Without it the loader hides MoltenVK
	extensions.push_back( VK_EXT_METAL_SURFACE_EXTENSION_NAME );
#endif
	if ( parms.validation ) {
		for ( const vk::LayerProperties &layer : vk::enumerateInstanceLayerProperties() ) {
			if ( strcmp( layer.layerName, "VK_LAYER_KHRONOS_validation" ) == 0 ) {
				layers.push_back( "VK_LAYER_KHRONOS_validation" );
			}
		}
		if ( layers.empty() ) {
			fprintf( stderr, "The Vulkan validation layer isn't installed, only NVRHI's own checks are used\n" );
		}
	}
	// drivers also use it, for example to say why the device was lost
	const bool hasMessages = !layers.empty() || HasExtension( available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME );
	if ( hasMessages ) {
		extensions.push_back( VK_EXT_DEBUG_UTILS_EXTENSION_NAME );
	}
	for ( const char *extension : extensions ) {
		if ( layers.empty() && !HasExtension( available, extension ) ) {
			error = std::string( "The Vulkan driver doesn't support " ) + extension;
			return false;
		}
	}

	const vk::ApplicationInfo application( "meowTech4", 1, "meowTech4", 1, VK_API_VERSION_1_3 );
	const vk::InstanceCreateInfo info( {}, &application, layers, extensions );
	const vk::Result result = vk::createInstance( &info, NULL, &instance );
	if ( result != vk::Result::eSuccess ) {
		error = "Can't create a Vulkan instance: " + vk::to_string( result );
		return false;
	}
	VULKAN_HPP_DEFAULT_DISPATCHER.init( instance );

	if ( hasMessages ) {
		using severity = vk::DebugUtilsMessageSeverityFlagBitsEXT;
		using type = vk::DebugUtilsMessageTypeFlagBitsEXT;
		const vk::DebugUtilsMessengerCreateInfoEXT messengerInfo( {}, severity::eError | severity::eWarning, type::eGeneral | type::eValidation, DebugMessage );
		messenger = instance.createDebugUtilsMessengerEXT( messengerInfo );
	}
	return true;
}

/*
================
idGraphicsDevice_VK::ChooseDevice
================
*/
bool idGraphicsDevice_VK::ChooseDevice( std::string &error ) {
	int bestScore = 0;

	error = "This needs a graphics card and a driver with Vulkan 1.3. A newer driver can help.";
	for ( const vk::PhysicalDevice &candidate : instance.enumeratePhysicalDevices() ) {
		const vk::PhysicalDeviceProperties properties = candidate.getProperties();
		if ( properties.apiVersion < VK_API_VERSION_1_3 ) {
			error += std::string( "\n" ) + properties.deviceName.data() + " only has Vulkan " + VersionString( properties.apiVersion );
			continue;
		}
		if ( !HasExtension( candidate.enumerateDeviceExtensionProperties(), VK_KHR_SWAPCHAIN_EXTENSION_NAME ) ) {
			error += std::string( "\n" ) + properties.deviceName.data() + " can't draw to windows";
			continue;
		}

		int score = 1;
		if ( properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu ) {
			score = 3;
		} else if ( properties.deviceType == vk::PhysicalDeviceType::eIntegratedGpu ) {
			score = 2;
		}
		const std::vector<vk::QueueFamilyProperties> families = candidate.getQueueFamilyProperties();
		for ( uint32_t i = 0; i < families.size() && score > bestScore; i++ ) {
			if ( ( families[i].queueFlags & vk::QueueFlagBits::eGraphics ) && ( families[i].queueFlags & vk::QueueFlagBits::eCompute ) ) {
				bestScore = score;
				physicalDevice = candidate;
				queueFamily = i;
			}
		}
	}
	return bestScore > 0;
}

/*
================
idGraphicsDevice_VK::CreateDevice
================
*/
bool idGraphicsDevice_VK::CreateDevice( std::string &error ) {
	vk::PhysicalDeviceVulkan13Features	has13;
	vk::PhysicalDeviceVulkan12Features	has12( {}, {} );
	vk::PhysicalDeviceVulkan11Features	has11;
	vk::PhysicalDeviceFeatures2			has;
	has.pNext = &has11;
	has11.pNext = &has12;
	has12.pNext = &has13;
	physicalDevice.getFeatures2( &has );

	vk::PhysicalDeviceVulkan13Features	use13;
	vk::PhysicalDeviceVulkan12Features	use12;
	vk::PhysicalDeviceVulkan11Features	use11;
	vk::PhysicalDeviceFeatures2			use;
	use.pNext = &use11;
	use11.pNext = &use12;
	use12.pNext = &use13;

	enum { REQUIRED, RENDERER, LATER };

	// what NVRHI needs, what RBDOOM-3-BFG's renderer turns on, and what might be useful later
	const struct {
		const char *					name;
		vk::Bool32						has;
		vk::Bool32 *					use;
		int								neededBy;
	} features[] = {
		{ "synchronization2", has13.synchronization2, &use13.synchronization2, REQUIRED },
		{ "dynamicRendering", has13.dynamicRendering, &use13.dynamicRendering, REQUIRED },
		{ "timelineSemaphore", has12.timelineSemaphore, &use12.timelineSemaphore, REQUIRED },
		// for SV_VertexID in Slang
		{ "shaderDrawParameters", has11.shaderDrawParameters, &use11.shaderDrawParameters, RENDERER },
		{ "samplerAnisotropy", has.features.samplerAnisotropy, &use.features.samplerAnisotropy, RENDERER },
		{ "textureCompressionBC", has.features.textureCompressionBC, &use.features.textureCompressionBC, RENDERER },
		{ "imageCubeArray", has.features.imageCubeArray, &use.features.imageCubeArray, RENDERER },
		{ "dualSrcBlend", has.features.dualSrcBlend, &use.features.dualSrcBlend, RENDERER },
		{ "shaderImageGatherExtended", has.features.shaderImageGatherExtended, &use.features.shaderImageGatherExtended, RENDERER },
		{ "descriptorIndexing", has12.descriptorIndexing, &use12.descriptorIndexing, RENDERER },
		{ "runtimeDescriptorArray", has12.runtimeDescriptorArray, &use12.runtimeDescriptorArray, RENDERER },
		{ "descriptorBindingPartiallyBound", has12.descriptorBindingPartiallyBound, &use12.descriptorBindingPartiallyBound, RENDERER },
		{ "descriptorBindingVariableDescriptorCount", has12.descriptorBindingVariableDescriptorCount, &use12.descriptorBindingVariableDescriptorCount, RENDERER },
		{ "shaderSampledImageArrayNonUniformIndexing", has12.shaderSampledImageArrayNonUniformIndexing, &use12.shaderSampledImageArrayNonUniformIndexing, RENDERER },
		{ "fillModeNonSolid", has.features.fillModeNonSolid, &use.features.fillModeNonSolid, RENDERER },
		{ "shaderStorageImageReadWithoutFormat", has.features.shaderStorageImageReadWithoutFormat, &use.features.shaderStorageImageReadWithoutFormat, RENDERER },
		{ "shaderStorageImageWriteWithoutFormat", has.features.shaderStorageImageWriteWithoutFormat, &use.features.shaderStorageImageWriteWithoutFormat, RENDERER },
		{ "depthClamp", has.features.depthClamp, &use.features.depthClamp, RENDERER },
		{ "depthBounds", has.features.depthBounds, &use.features.depthBounds, LATER },
		{ "geometryShader", has.features.geometryShader, &use.features.geometryShader, LATER },
		{ "tessellationShader", has.features.tessellationShader, &use.features.tessellationShader, LATER },
		{ "wideLines", has.features.wideLines, &use.features.wideLines, LATER },
		{ "multiDrawIndirect", has.features.multiDrawIndirect, &use.features.multiDrawIndirect, LATER },
		// for StartTimes
		{ "hostQueryReset", has12.hostQueryReset, &use12.hostQueryReset, LATER },
	};

	std::string missing[3];
	for ( const auto &feature : features ) {
		*feature.use = feature.has;
		if ( !feature.has ) {
			missing[feature.neededBy] += missing[feature.neededBy].empty() ? "" : ", ";
			missing[feature.neededBy] += feature.name;
		}
	}
	const std::string deviceName = physicalDevice.getProperties().deviceName.data();
	if ( !missing[0].empty() ) {
		error = "The driver of " + deviceName + " doesn't have " + missing[0];
		return false;
	}

	const float priority = 1.0f;
	const vk::DeviceQueueCreateInfo queueInfo( {}, queueFamily, 1, &priority );
	std::vector<const char *> extensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
	vk::DeviceCreateInfo info( {}, queueInfo, {}, extensions );
	info.pNext = &use;
	const vk::Result result = physicalDevice.createDevice( &info, NULL, &vulkanDevice );
	if ( result != vk::Result::eSuccess ) {
		error = "Can't use " + deviceName + ": " + vk::to_string( result );
		return false;
	}
	VULKAN_HPP_DEFAULT_DISPATCHER.init( vulkanDevice );
	queue = vulkanDevice.getQueue( queueFamily, 0 );

	nvrhi::vulkan::DeviceDesc desc;
	desc.errorCB = &graphicsMessages;
	desc.instance = instance;
	desc.physicalDevice = physicalDevice;
	desc.device = vulkanDevice;
	desc.graphicsQueue = queue;
	desc.graphicsQueueIndex = queueFamily;
	desc.deviceExtensions = extensions.data();
	desc.numDeviceExtensions = extensions.size();
	nvrhiDevice = nvrhi::vulkan::createDevice( desc );

	vk::PhysicalDeviceDriverProperties driver;
	vk::PhysicalDeviceProperties2 properties;
	properties.pNext = &driver;
	physicalDevice.getProperties2( &properties );
	const vk::PhysicalDeviceLimits &limits = properties.properties.limits;
	const uint32_t timeBits = physicalDevice.getQueueFamilyProperties()[queueFamily].timestampValidBits;
	canMeasureTime = has12.hostQueryReset && timeBits > 0 && limits.timestampPeriod > 0.0f;
	timePeriod = limits.timestampPeriod;
	timeMask = timeBits >= 64 ? ~0ull : ( 1ull << timeBits ) - 1;
	name = deviceName + ", Vulkan " + VersionString( properties.properties.apiVersion );
	report = "Driver: " + std::string( driver.driverName.data() ) + ", " + driver.driverInfo.data() + "\n";
	report += "Missing features that RBDOOM-3-BFG uses: " + ( missing[1].empty() ? std::string( "none" ) : missing[1] ) + "\n";
	report += "Missing features that could be useful: " + ( missing[2].empty() ? std::string( "none" ) : missing[2] ) + "\n";
	report += "Push constants: " + std::to_string( limits.maxPushConstantsSize ) + " bytes, sampled textures per stage: " + std::to_string( limits.maxPerStageDescriptorSampledImages ) + "\n";
	return true;
}

/*
================
idGraphicsDevice_VK::CreateViewport
================
*/
idGraphicsViewport *idGraphicsDevice_VK::CreateViewport( const graphicsWindow_t &window, std::string &error ) {
	vk::SurfaceKHR surface;
	vk::Result result = vk::Result::eErrorInitializationFailed;

#if defined( _WIN32 )
	const vk::Win32SurfaceCreateInfoKHR info( {}, GetModuleHandle( NULL ), (HWND)window.handle );
	result = instance.createWin32SurfaceKHR( &info, NULL, &surface );
#elif defined( __APPLE__ )
	const vk::MetalSurfaceCreateInfoEXT info( {}, (const CAMetalLayer *)window.handle );
	if ( window.handle == NULL ) {
		error = "The window has no Metal layer.";
		return NULL;
	}
	result = instance.createMetalSurfaceEXT( &info, NULL, &surface );
#else
	surface = vk::SurfaceKHR( (VkSurfaceKHR)window.createVulkanSurface( (VkInstance)instance ) );
	if ( surface ) {
		result = vk::Result::eSuccess;
	}
#endif
	if ( result != vk::Result::eSuccess ) {
		error = "Can't draw to the window: " + vk::to_string( result );
		return NULL;
	}

	std::unique_ptr<idGraphicsViewport_VK> viewport( new idGraphicsViewport_VK( *this, surface, window.keepVulkanSurface ) );
	return viewport->ChooseFormat( error ) ? viewport.release() : NULL;
}

/*
================
idGraphicsDevice_VK::Execute
================
*/
uint64_t idGraphicsDevice_VK::Execute( nvrhi::ICommandList *commandList ) {
	idWatchedStep step( "submit" );
	return device->executeCommandList( commandList );
}

/*
================
idGraphicsDevice_VK::WaitForValue
================
*/
bool idGraphicsDevice_VK::WaitForValue( uint64_t value ) {
	idWatchedStep step( "wait for the GPU" );
	const vk::Semaphore semaphore = nvrhiDevice->getQueueSemaphore( nvrhi::CommandQueue::Graphics );
	const vk::SemaphoreWaitInfo info( {}, semaphore, value );
	const vk::Result result = Simulates( "gpu-hang" ) ? vk::Result::eTimeout : vulkanDevice.waitSemaphores( &info, MAX_WAIT_SECONDS * 1000000000ull );
	if ( result == vk::Result::eTimeout ) {
		Fail( "The GPU didn't finish a frame in " + std::to_string( MAX_WAIT_SECONDS ) + " seconds." );
	} else if ( result != vk::Result::eSuccess ) {
		Fail( "Waiting for a frame failed: " + vk::to_string( result ) );
	}
	return !HasFailed();
}

/*
================
idGraphicsDevice_VK::WaitForIdle

Like vkQueueWaitIdle, but with a time limit
================
*/
bool idGraphicsDevice_VK::WaitForIdle() {
	if ( HasFailed() ) {
		return false;
	}
	idWatchedStep step( "wait until the GPU has nothing to do" );
	vk::Fence fence;
	const vk::FenceCreateInfo info;
	vk::Result result = vulkanDevice.createFence( &info, NULL, &fence );
	if ( result == vk::Result::eSuccess ) {
		result = queue.submit( 0, nullptr, fence );
	}
	if ( result == vk::Result::eSuccess ) {
		result = vulkanDevice.waitForFences( 1, &fence, VK_TRUE, MAX_WAIT_SECONDS * 1000000000ull );
	}
	if ( result != vk::Result::eSuccess ) {
		// the fence can still be in use
		Fail( "Waiting for the GPU failed: " + vk::to_string( result ) );
		return false;
	}
	vulkanDevice.destroyFence( fence );
	return true;
}

/*
================
idGraphicsDevice_VK::StartTimes
================
*/
void idGraphicsDevice_VK::StartTimes( nvrhi::ICommandList *commandList, int frame ) {
	if ( !canMeasureTime ) {
		return;
	}
	if ( !timePool ) {
		const vk::QueryPoolCreateInfo info( {}, vk::QueryType::eTimestamp, NUM_TIME_LISTS * MAX_TIMES );
		if ( vulkanDevice.createQueryPool( &info, NULL, &timePool ) != vk::Result::eSuccess ) {
			timePool = nullptr;
			canMeasureTime = false;
			return;
		}
	}
	currentTimeList = ( currentTimeList + 1 ) % NUM_TIME_LISTS;
	timeList_t &list = timeLists[currentTimeList];
	// if it's still used, the driver never had a result
	list.frame = frame;
	list.isUsed = true;
	list.names.clear();
	vulkanDevice.resetQueryPool( timePool, currentTimeList * MAX_TIMES, MAX_TIMES );
}

/*
================
idGraphicsDevice_VK::MarkTime

Writes the time at which everything before it was finished. NVRHI's own timers aren't used, because reading them
waits without a time limit
================
*/
void idGraphicsDevice_VK::MarkTime( nvrhi::ICommandList *commandList, const char *name ) {
	timeList_t &list = timeLists[currentTimeList];
	// the last one is for the end
	if ( !canMeasureTime || !list.isUsed || (int)list.names.size() >= ( name != NULL ? MAX_TIMES - 1 : MAX_TIMES ) ) {
		return;
	}
	// Ends the render pass. Some drivers can only write the time between two of them
	commandList->clearState();
	const vk::CommandBuffer commandBuffer( (VkCommandBuffer)commandList->getNativeObject( nvrhi::ObjectTypes::VK_CommandBuffer ) );
	// Parts can overlap without these. KosmicKrisp doesn't wait for copies before it writes the time, and Mesa's software
	// renderer writes it while it already draws the next part
	const vk::MemoryBarrier2 barrier( vk::PipelineStageFlagBits2::eAllCommands, vk::AccessFlagBits2::eMemoryWrite,
										vk::PipelineStageFlagBits2::eAllCommands, vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite );
	commandBuffer.pipelineBarrier2( vk::DependencyInfo( {}, barrier ) );
	commandBuffer.writeTimestamp2( vk::PipelineStageFlagBits2::eAllCommands, timePool, (uint32_t)( currentTimeList * MAX_TIMES + list.names.size() ) );
	commandBuffer.pipelineBarrier2( vk::DependencyInfo( {}, barrier ) );
	list.names.push_back( name );
}

/*
================
idGraphicsDevice_VK::ReadTimes
================
*/
bool idGraphicsDevice_VK::ReadTimes( int &frame, std::vector<gpuTime_t> &times ) {
	times.clear();
	for ( int i = 1; i <= NUM_TIME_LISTS; i++ ) {
		const int number = ( currentTimeList + i ) % NUM_TIME_LISTS;
		timeList_t &list = timeLists[number];
		if ( !list.isUsed || list.names.size() < 2 ) {
			continue;
		}
		struct result_t {
			uint64_t						time;
			uint64_t						isAvailable;
		};
		std::vector<result_t> results( list.names.size() );
		const vk::Result result = Simulates( "no-timings" ) ? vk::Result::eNotReady
			: vulkanDevice.getQueryPoolResults( timePool, number * MAX_TIMES, (uint32_t)results.size(), results.size() * sizeof( result_t ), results.data(),
												sizeof( result_t ), vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWithAvailability );
		if ( result != vk::Result::eSuccess || std::any_of( results.begin(), results.end(), []( const result_t &r ) { return r.isAvailable == 0; } ) ) {
			return false;
		}
		list.isUsed = false;
		for ( size_t j = 0; j + 1 < results.size(); j++ ) {
			const double milliseconds = ( ( results[j + 1].time - results[j].time ) & timeMask ) * timePeriod * 0.000001;
			// some drivers have nonsense there now and then, like 0 for the start or the end
			if ( results[j].time == 0 || results[j + 1].time == 0 || milliseconds > MAX_WAIT_SECONDS * 1000.0 ) {
				times.clear();
				break;
			}
			times.push_back( { list.names[j], milliseconds } );
		}
		frame = list.frame;
		return true;
	}
	return false;
}

/*
================
idGraphicsViewport_VK::idGraphicsViewport_VK
================
*/
idGraphicsViewport_VK::idGraphicsViewport_VK( idGraphicsDevice_VK &owner, vk::SurfaceKHR windowSurface, bool keepSurface ) : vulkan( owner ), surface( windowSurface ), keepSurface( keepSurface ) {
	device = owner.GetDevice();
	for ( vk::Semaphore &semaphore : acquired ) {
		semaphore = vulkan.vulkanDevice.createSemaphore( vk::SemaphoreCreateInfo() );
	}
}

/*
================
idGraphicsViewport_VK::~idGraphicsViewport_VK
================
*/
idGraphicsViewport_VK::~idGraphicsViewport_VK() {
	if ( !DestroyImages() ) {
		return;
	}
	idWatchedStep step( "destroy the swap chain" );
	if ( swapChain ) {
		vulkan.vulkanDevice.destroySwapchainKHR( swapChain );
	}
	for ( vk::Semaphore &semaphore : acquired ) {
		vulkan.vulkanDevice.destroySemaphore( semaphore );
	}
	if ( !keepSurface ) {
		vulkan.instance.destroySurfaceKHR( surface );
	}
}

/*
================
idGraphicsViewport_VK::ChooseFormat
================
*/
bool idGraphicsViewport_VK::ChooseFormat( std::string &error ) {
	if ( !vulkan.physicalDevice.getSurfaceSupportKHR( vulkan.queueFamily, surface ) ) {
		error = "The graphics card can't draw to this window.";
		return false;
	}
	// macOS has no RGBA8 for windows, which is the only format that RBDOOM-3-BFG tries
	const nvrhi::Format wanted[] = { nvrhi::Format::BGRA8_UNORM, nvrhi::Format::RGBA8_UNORM };
	const std::vector<vk::SurfaceFormatKHR> available = vulkan.physicalDevice.getSurfaceFormatsKHR( surface );
	for ( const nvrhi::Format candidate : wanted ) {
		for ( const vk::SurfaceFormatKHR &surfaceCandidate : available ) {
			if ( surfaceCandidate.format == vk::Format( nvrhi::vulkan::convertFormat( candidate ) ) && surfaceCandidate.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear ) {
				format = candidate;
				surfaceFormat = surfaceCandidate;
				return true;
			}
		}
	}
	error = "The window has none of the expected color formats.";
	return false;
}

/*
================
idGraphicsViewport_VK::DestroyImages
================
*/
bool idGraphicsViewport_VK::DestroyImages() {
	// the GPU, and the part of the driver that shows the images, can still be using them
	if ( !vulkan.WaitForIdle() ) {
		return false;
	}
	for ( image_t &image : images ) {
		image.framebuffer = nullptr;
		vulkan.vulkanDevice.destroySemaphore( image.rendered );
	}
	images.clear();
	device->runGarbageCollection();
	return true;
}

/*
================
idGraphicsViewport_VK::CreateSwapChain
================
*/
bool idGraphicsViewport_VK::CreateSwapChain() {
	const vk::SurfaceCapabilitiesKHR caps = vulkan.physicalDevice.getSurfaceCapabilitiesKHR( surface );
	vk::Extent2D extent = caps.currentExtent;
#ifdef __APPLE__
	// KosmicKrisp takes this from the layer of the window, which only gets its new size after the event that changed it.
	// Images of the old size would stay, because it doesn't call them outdated. It allows any size
	const bool anySize = true;
#else
	const bool anySize = ( extent.width == 0xFFFFFFFF );
#endif
	if ( anySize ) {
		extent.width = std::clamp( (uint32_t)requestedWidth, caps.minImageExtent.width, caps.maxImageExtent.width );
		extent.height = std::clamp( (uint32_t)requestedHeight, caps.minImageExtent.height, caps.maxImageExtent.height );
	}
	if ( extent.width == 0 || extent.height == 0 ) {
		return false;
	}

	if ( !DestroyImages() ) {
		return false;
	}
	idWatchedStep step( "create the swap chain" );

	// eFifo waits for the display and is always supported
	vk::PresentModeKHR mode = vk::PresentModeKHR::eFifo;
	if ( !requestedVsync ) {
		const std::vector<vk::PresentModeKHR> modes = vulkan.physicalDevice.getSurfacePresentModesKHR( surface );
		for ( const vk::PresentModeKHR candidate : { vk::PresentModeKHR::eImmediate, vk::PresentModeKHR::eMailbox } ) {
			if ( std::find( modes.begin(), modes.end(), candidate ) != modes.end() ) {
				mode = candidate;
			}
		}
	}

	uint32_t count = std::max( 3u, caps.minImageCount );
	if ( caps.maxImageCount > 0 ) {
		count = std::min( count, caps.maxImageCount );
	}
	const vk::ImageUsageFlags usage = vk::ImageUsageFlagBits::eColorAttachment | ( caps.supportedUsageFlags & vk::ImageUsageFlagBits::eTransferSrc );
	const vk::SwapchainKHR oldSwapChain = swapChain;
	const vk::SwapchainCreateInfoKHR info( {}, surface, count, surfaceFormat.format, surfaceFormat.colorSpace, extent, 1, usage,
											vk::SharingMode::eExclusive, {}, caps.currentTransform, vk::CompositeAlphaFlagBitsKHR::eOpaque, mode, VK_TRUE, oldSwapChain );
	const vk::Result result = vulkan.vulkanDevice.createSwapchainKHR( &info, NULL, &swapChain );
	if ( oldSwapChain ) {
		vulkan.vulkanDevice.destroySwapchainKHR( oldSwapChain );
	}
	if ( result != vk::Result::eSuccess ) {
		swapChain = nullptr;
		graphicsMessages.message( nvrhi::MessageSeverity::Error, ( "Can't create a swap chain: " + vk::to_string( result ) ).c_str() );
		return false;
	}

	for ( const vk::Image &vulkanImage : vulkan.vulkanDevice.getSwapchainImagesKHR( swapChain ) ) {
		nvrhi::TextureDesc desc;
		desc.width = extent.width;
		desc.height = extent.height;
		desc.format = format;
		desc.debugName = "Swap chain image";
		desc.isRenderTarget = true;
		desc.isShaderResource = false;
		desc.initialState = nvrhi::ResourceStates::Present;
		desc.keepInitialState = true;

		image_t image;
		const nvrhi::TextureHandle texture = device->createHandleForNativeTexture( nvrhi::ObjectTypes::VK_Image, nvrhi::Object( (VkImage)vulkanImage ), desc );
		image.framebuffer = device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( texture ) );
		image.rendered = vulkan.vulkanDevice.createSemaphore( vk::SemaphoreCreateInfo() );
		images.push_back( image );
	}
	outdated = false;
	return true;
}

/*
================
idGraphicsViewport_VK::BeginFrame
================
*/
nvrhi::IFramebuffer *idGraphicsViewport_VK::BeginFrame( int width, int height, bool vsync ) {
	if ( width != requestedWidth || height != requestedHeight || vsync != requestedVsync ) {
		requestedWidth = width;
		requestedHeight = height;
		requestedVsync = vsync;
		outdated = true;
	}

	if ( !WaitForOldFrame( vulkan ) ) {
		return NULL;
	}

#ifdef __APPLE__
	// KosmicKrisp already waits up to a second before it looks at this. With more, it never returns if
	// the layer of the window can't have images
	const uint64_t timeout = 0;
#else
	const uint64_t timeout = 1000000000;
#endif

	// the window can change its size at any time, also between these calls
	for ( int attempt = 0; attempt < 2; attempt++ ) {
		if ( outdated && !CreateSwapChain() ) {
			return NULL;
		}
		const vk::Semaphore semaphore = acquired[frameNum % ( FRAMES_IN_FLIGHT + 1 )];
		idWatchedStep step( "next image" );
		const vk::Result result = vulkan.vulkanDevice.acquireNextImageKHR( swapChain, timeout, semaphore, nullptr, &imageIndex );
		if ( result == vk::Result::eSuccess || result == vk::Result::eSuboptimalKHR ) {
			vulkan.nvrhiDevice->queueWaitForSemaphore( nvrhi::CommandQueue::Graphics, semaphore, 0 );
			return images[imageIndex].framebuffer;
		}
		if ( result == vk::Result::eNotReady || result == vk::Result::eTimeout ) {
			fprintf( stderr, "vkAcquireNextImageKHR: %s\n", vk::to_string( result ).c_str() );
			return NULL;
		}
		if ( result != vk::Result::eErrorOutOfDateKHR ) {
			vulkan.Fail( "Can't get the next image of the window: " + vk::to_string( result ) );
			return NULL;
		}
		outdated = true;
	}
	return NULL;
}

/*
================
idGraphicsViewport_VK::EndFrame
================
*/
void idGraphicsViewport_VK::EndFrame( nvrhi::ICommandList *commandList ) {
	const vk::Semaphore rendered = images[imageIndex].rendered;

	vulkan.nvrhiDevice->queueSignalSemaphore( nvrhi::CommandQueue::Graphics, rendered, 0 );
	FinishFrame( vulkan, commandList );

	const vk::PresentInfoKHR info( rendered, swapChain, imageIndex );
	idWatchedStep step( "present" );
	const vk::Result result = vulkan.queue.presentKHR( &info );
	if ( result == vk::Result::eErrorOutOfDateKHR ) {
		outdated = true;
	} else if ( result != vk::Result::eSuccess && result != vk::Result::eSuboptimalKHR ) {
		vulkan.Fail( "Can't show the image: " + vk::to_string( result ) );
	}
}
