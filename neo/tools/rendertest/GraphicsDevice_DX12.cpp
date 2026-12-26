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

#include <nvrhi/d3d12.h>
#include <nvrhi/validation.h>

#include <dxgi1_6.h>

#include <cstdio>
#include <memory>

using nvrhi::RefCountPtr;

/*
===============================================================================

	idGraphicsViewport_DX12

===============================================================================
*/

class idGraphicsDevice_DX12;

class idGraphicsViewport_DX12 : public idGraphicsViewport {
public:
	explicit							idGraphicsViewport_DX12( idGraphicsDevice_DX12 &owner );
	virtual								~idGraphicsViewport_DX12() override;

	bool								Init( HWND window, std::string &error );
	virtual nvrhi::IFramebuffer *		BeginFrame( int width, int height, bool vsync ) override;
	virtual void						EndFrame( nvrhi::ICommandList *commandList ) override;

private:
	static const int					NUM_IMAGES = 3;

	idGraphicsDevice_DX12 &				dx12;
	RefCountPtr<IDXGISwapChain3>		swapChain;
	nvrhi::FramebufferHandle			framebuffers[NUM_IMAGES];
	int									currentWidth = 0;
	int									currentHeight = 0;
	bool								waitForDisplay = false;

	bool								DestroyImages();
	bool								CreateImages();
};

/*
===============================================================================

	idGraphicsDevice_DX12

===============================================================================
*/

class idGraphicsDevice_DX12 : public idGraphicsDevice {
public:
	virtual								~idGraphicsDevice_DX12() override;

	bool								Init( const graphicsDeviceParms_t &parms, std::string &error );
	virtual idGraphicsViewport *		CreateViewport( const graphicsWindow_t &window, std::string &error ) override;
	virtual uint64_t					Execute( nvrhi::ICommandList *commandList ) override;
	virtual bool						WaitForValue( uint64_t value ) override;
	virtual bool						WaitForIdle() override;

	RefCountPtr<IDXGIFactory6>			factory;
	RefCountPtr<ID3D12Device>			d3dDevice;
	RefCountPtr<ID3D12CommandQueue>		queue;

private:
	RefCountPtr<ID3D12InfoQueue1>		infoQueue;
	RefCountPtr<ID3D12Fence>			fence;
	uint64_t							fenceValue = 0;
	HANDLE								fenceEvent = NULL;
};

/*
================
HResultString
================
*/
static std::string HResultString( HRESULT result ) {
	char text[32];
	snprintf( text, sizeof( text ), "error 0x%08lx", (unsigned long)result );
	return text;
}

/*
================
DebugMessage
================
*/
static void CALLBACK DebugMessage( D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR description, void *context ) {
	if ( severity <= D3D12_MESSAGE_SEVERITY_WARNING ) {
		graphicsMessages.message( severity == D3D12_MESSAGE_SEVERITY_WARNING ? nvrhi::MessageSeverity::Warning : nvrhi::MessageSeverity::Error, description );
	}
}

/*
================
CreateGraphicsDevice_DX12
================
*/
idGraphicsDevice *CreateGraphicsDevice_DX12( const graphicsDeviceParms_t &parms, std::string &error ) {
	std::unique_ptr<idGraphicsDevice_DX12> result( new idGraphicsDevice_DX12 );
	return result->Init( parms, error ) ? result.release() : NULL;
}

/*
================
idGraphicsDevice_DX12::~idGraphicsDevice_DX12
================
*/
idGraphicsDevice_DX12::~idGraphicsDevice_DX12() {
	if ( device ) {
		WaitForIdle();
	}
	device = nullptr;
	if ( fenceEvent ) {
		CloseHandle( fenceEvent );
	}
}

/*
================
idGraphicsDevice_DX12::Init
================
*/
bool idGraphicsDevice_DX12::Init( const graphicsDeviceParms_t &parms, std::string &error ) {
	UINT factoryFlags = 0;
	if ( parms.validation ) {
		// comes with the "Graphics Tools" feature of Windows
		RefCountPtr<ID3D12Debug> debug;
		if ( SUCCEEDED( D3D12GetDebugInterface( IID_PPV_ARGS( &debug ) ) ) ) {
			debug->EnableDebugLayer();
			factoryFlags = DXGI_CREATE_FACTORY_DEBUG;
		} else {
			fprintf( stderr, "The DirectX 12 debug layer isn't installed, only NVRHI's own checks are used\n" );
		}
	}

	HRESULT result = CreateDXGIFactory2( factoryFlags, IID_PPV_ARGS( &factory ) );
	if ( FAILED( result ) ) {
		error = "Can't start DXGI, " + HResultString( result );
		return false;
	}

	RefCountPtr<IDXGIAdapter1> adapter;
	if ( parms.software ) {
		result = factory->EnumWarpAdapter( IID_PPV_ARGS( &adapter ) );
	} else {
		result = factory->EnumAdapterByGpuPreference( 0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS( &adapter ) );
	}
	if ( FAILED( result ) ) {
		error = "No graphics card was found, " + HResultString( result );
		return false;
	}

	result = D3D12CreateDevice( adapter, D3D_FEATURE_LEVEL_11_1, IID_PPV_ARGS( &d3dDevice ) );
	if ( FAILED( result ) ) {
		error = "The graphics card doesn't support DirectX 12, " + HResultString( result );
		return false;
	}
	if ( parms.validation && SUCCEEDED( d3dDevice->QueryInterface( IID_PPV_ARGS( &infoQueue ) ) ) ) {
		DWORD cookie = 0;
		infoQueue->RegisterMessageCallback( DebugMessage, D3D12_MESSAGE_CALLBACK_FLAG_NONE, NULL, &cookie );
	}

	D3D12_COMMAND_QUEUE_DESC queueDesc = {};
	queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	result = d3dDevice->CreateCommandQueue( &queueDesc, IID_PPV_ARGS( &queue ) );
	if ( FAILED( result ) ) {
		error = "Can't create a command queue, " + HResultString( result );
		return false;
	}

	result = d3dDevice->CreateFence( 0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS( &fence ) );
	fenceEvent = CreateEvent( NULL, FALSE, FALSE, NULL );
	if ( FAILED( result ) || fenceEvent == NULL ) {
		error = "Can't create a fence, " + HResultString( result );
		return false;
	}
	simulate = parms.simulate;

	nvrhi::d3d12::DeviceDesc desc;
	desc.errorCB = &graphicsMessages;
	desc.pDevice = d3dDevice;
	desc.pGraphicsCommandQueue = queue;
	device = nvrhi::d3d12::createDevice( desc );
	if ( parms.validation ) {
		device = nvrhi::validation::createValidationLayer( device );
	}

	DXGI_ADAPTER_DESC1 adapterDesc = {};
	adapter->GetDesc1( &adapterDesc );
	char adapterName[256] = "";
	WideCharToMultiByte( CP_UTF8, 0, adapterDesc.Description, -1, adapterName, sizeof( adapterName ) - 1, NULL, NULL );
	name = std::string( adapterName ) + ", DirectX 12";

	LARGE_INTEGER version = {};
	if ( SUCCEEDED( adapter->CheckInterfaceSupport( __uuidof( IDXGIDevice ), &version ) ) ) {
		report += "Driver: " + std::to_string( HIWORD( version.HighPart ) ) + "." + std::to_string( LOWORD( version.HighPart ) ) + "."
				+ std::to_string( HIWORD( version.LowPart ) ) + "." + std::to_string( LOWORD( version.LowPart ) ) + "\n";
	}
	D3D12_FEATURE_DATA_SHADER_MODEL shaderModel = { D3D_SHADER_MODEL_6_6 };
	if ( SUCCEEDED( d3dDevice->CheckFeatureSupport( D3D12_FEATURE_SHADER_MODEL, &shaderModel, sizeof( shaderModel ) ) ) ) {
		report += "Shader model: " + std::to_string( shaderModel.HighestShaderModel >> 4 ) + "." + std::to_string( shaderModel.HighestShaderModel & 15 ) + " (6.6 is the highest checked)\n";
	}
	ReportFormats();
	return true;
}

/*
================
idGraphicsDevice_DX12::CreateViewport
================
*/
idGraphicsViewport *idGraphicsDevice_DX12::CreateViewport( const graphicsWindow_t &window, std::string &error ) {
	std::unique_ptr<idGraphicsViewport_DX12> viewport( new idGraphicsViewport_DX12( *this ) );
	return viewport->Init( (HWND)window.handle, error ) ? viewport.release() : NULL;
}

/*
================
idGraphicsDevice_DX12::Execute
================
*/
uint64_t idGraphicsDevice_DX12::Execute( nvrhi::ICommandList *commandList ) {
	idWatchedStep step( "ExecuteCommandLists" );
	device->executeCommandList( commandList );
	queue->Signal( fence, ++fenceValue );
	return fenceValue;
}

/*
================
idGraphicsDevice_DX12::WaitForValue
================
*/
bool idGraphicsDevice_DX12::WaitForValue( uint64_t value ) {
	idWatchedStep step( "wait for the GPU" );
	const ULONGLONG end = GetTickCount64() + MAX_WAIT_SECONDS * 1000;
	bool finished = !Simulates( "gpu-hang" );
	// the event can also come from an earlier wait
	while ( finished && fence->GetCompletedValue() < value ) {
		const ULONGLONG now = GetTickCount64();
		finished = now < end && SUCCEEDED( fence->SetEventOnCompletion( value, fenceEvent ) )
				&& WaitForSingleObject( fenceEvent, (DWORD)( end - now ) ) == WAIT_OBJECT_0;
	}
	const HRESULT reason = d3dDevice->GetDeviceRemovedReason();
	if ( FAILED( reason ) ) {
		Fail( "The graphics device was lost, " + HResultString( reason ) );
	} else if ( !finished ) {
		Fail( "The GPU didn't finish a frame in " + std::to_string( MAX_WAIT_SECONDS ) + " seconds." );
	}
	return !HasFailed();
}

/*
================
idGraphicsDevice_DX12::WaitForIdle

NVRHI's version doesn't know that Present also uses the queue
================
*/
bool idGraphicsDevice_DX12::WaitForIdle() {
	if ( HasFailed() ) {
		return false;
	}
	queue->Signal( fence, ++fenceValue );
	return WaitForValue( fenceValue );
}

/*
================
idGraphicsViewport_DX12::idGraphicsViewport_DX12
================
*/
idGraphicsViewport_DX12::idGraphicsViewport_DX12( idGraphicsDevice_DX12 &owner ) : dx12( owner ) {
	device = owner.GetDevice();
}

/*
================
idGraphicsViewport_DX12::~idGraphicsViewport_DX12
================
*/
idGraphicsViewport_DX12::~idGraphicsViewport_DX12() {
	DestroyImages();
}

/*
================
idGraphicsViewport_DX12::Init
================
*/
bool idGraphicsViewport_DX12::Init( HWND window, std::string &error ) {
	DXGI_SWAP_CHAIN_DESC1 desc = {};
	// the size is set by the first frame
	desc.Width = 8;
	desc.Height = 8;
	desc.Format = nvrhi::d3d12::convertFormat( nvrhi::Format::BGRA8_UNORM );
	desc.SampleDesc.Count = 1;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.BufferCount = NUM_IMAGES;
	desc.Scaling = DXGI_SCALING_NONE;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

	RefCountPtr<IDXGISwapChain1> newSwapChain;
	HRESULT result = dx12.factory->CreateSwapChainForHwnd( dx12.queue, window, &desc, NULL, NULL, &newSwapChain );
	if ( SUCCEEDED( result ) ) {
		result = newSwapChain->QueryInterface( IID_PPV_ARGS( &swapChain ) );
	}
	if ( FAILED( result ) ) {
		error = "Can't draw to the window, " + HResultString( result );
		return false;
	}
	// otherwise DXGI handles Alt+Enter by itself
	dx12.factory->MakeWindowAssociation( window, DXGI_MWA_NO_ALT_ENTER );
	return true;
}

/*
================
idGraphicsViewport_DX12::DestroyImages
================
*/
bool idGraphicsViewport_DX12::DestroyImages() {
	if ( !dx12.WaitForIdle() ) {
		return false;
	}
	for ( nvrhi::FramebufferHandle &framebuffer : framebuffers ) {
		framebuffer = nullptr;
	}
	device->runGarbageCollection();
	return true;
}

/*
================
idGraphicsViewport_DX12::CreateImages
================
*/
bool idGraphicsViewport_DX12::CreateImages() {
	for ( int i = 0; i < NUM_IMAGES; i++ ) {
		RefCountPtr<ID3D12Resource> resource;
		if ( FAILED( swapChain->GetBuffer( i, IID_PPV_ARGS( &resource ) ) ) ) {
			return false;
		}
		nvrhi::TextureDesc desc;
		desc.width = currentWidth;
		desc.height = currentHeight;
		desc.format = nvrhi::Format::BGRA8_UNORM;
		desc.debugName = "Swap chain image";
		desc.isRenderTarget = true;
		desc.isShaderResource = false;
		desc.initialState = nvrhi::ResourceStates::Present;
		desc.keepInitialState = true;
		const nvrhi::TextureHandle texture = device->createHandleForNativeTexture( nvrhi::ObjectTypes::D3D12_Resource, nvrhi::Object( resource.Get() ), desc );
		framebuffers[i] = device->createFramebuffer( nvrhi::FramebufferDesc().addColorAttachment( texture ) );
	}
	return true;
}

/*
================
idGraphicsViewport_DX12::BeginFrame
================
*/
nvrhi::IFramebuffer *idGraphicsViewport_DX12::BeginFrame( int width, int height, bool vsync ) {
	if ( width <= 0 || height <= 0 ) {
		return NULL;
	}
	waitForDisplay = vsync;
	if ( !WaitForOldFrame( dx12 ) ) {
		return NULL;
	}

	if ( width != currentWidth || height != currentHeight ) {
		if ( !DestroyImages() ) {
			return NULL;
		}
		currentWidth = width;
		currentHeight = height;
		const HRESULT result = swapChain->ResizeBuffers( NUM_IMAGES, width, height, DXGI_FORMAT_UNKNOWN, 0 );
		if ( FAILED( result ) || !CreateImages() ) {
			currentWidth = 0;
			graphicsMessages.message( nvrhi::MessageSeverity::Error, ( "Can't change the size of the swap chain, " + HResultString( result ) ).c_str() );
			return NULL;
		}
	}
	return framebuffers[swapChain->GetCurrentBackBufferIndex()];
}

/*
================
idGraphicsViewport_DX12::EndFrame
================
*/
void idGraphicsViewport_DX12::EndFrame( nvrhi::ICommandList *commandList ) {
	FinishFrame( dx12, commandList );

	idWatchedStep step( "Present" );
	const HRESULT result = swapChain->Present( waitForDisplay ? 1 : 0, 0 );
	if ( FAILED( result ) ) {
		dx12.Fail( "Can't show the image, " + HResultString( result ) );
	}
}
