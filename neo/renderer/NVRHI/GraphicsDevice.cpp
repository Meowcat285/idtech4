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

#include "GraphicsDevice.h"

#include "Watchdog.h"

#include <algorithm>
#include <cstdio>

idGraphicsMessages graphicsMessages;

/*
================
idGraphicsMessages::message
================
*/
void idGraphicsMessages::message( nvrhi::MessageSeverity severity, const char *messageText ) {
	if ( severity == nvrhi::MessageSeverity::Info ) {
		return;
	}
	const bool isError = severity != nvrhi::MessageSeverity::Warning;
	const std::string text = std::string( isError ? "ERROR: " : "WARNING: " ) + messageText;

	std::lock_guard<std::mutex> lock( mutex );
	errorCount += isError;
	// the same mistake is usually made in every frame
	if ( texts.size() < MAX_TEXTS && std::find( texts.begin(), texts.end(), text ) == texts.end() ) {
		texts.push_back( text );
		if ( printToStderr ) {
			fprintf( stderr, "%s\n", text.c_str() );
		}
	}
}

/*
================
idGraphicsMessages::GetErrorCount
================
*/
int idGraphicsMessages::GetErrorCount() {
	std::lock_guard<std::mutex> lock( mutex );
	return errorCount;
}

/*
================
idGraphicsMessages::GetTexts
================
*/
std::string idGraphicsMessages::GetTexts() {
	std::lock_guard<std::mutex> lock( mutex );
	std::string result;
	for ( const std::string &text : texts ) {
		result += text + "\n";
	}
	return result;
}

/*
================
idGraphicsMessages::TakeNewTexts
================
*/
std::string idGraphicsMessages::TakeNewTexts() {
	std::lock_guard<std::mutex> lock( mutex );
	std::string result;
	for ( ; numTakenTexts < texts.size(); numTakenTexts++ ) {
		result += texts[numTakenTexts] + "\n";
	}
	return result;
}

/*
================
idGraphicsViewport::WaitForOldFrame
================
*/
bool idGraphicsViewport::WaitForOldFrame( idGraphicsDevice &owner ) {
	const uint64_t value = frameValues[frameNum % FRAMES_IN_FLIGHT];
	if ( value != 0 && !owner.WaitForValue( value ) ) {
		return false;
	}
	idWatchedStep step( "free what the GPU has finished with" );
	device->runGarbageCollection();
	return true;
}

/*
================
idGraphicsViewport::FinishFrame
================
*/
void idGraphicsViewport::FinishFrame( idGraphicsDevice &owner, nvrhi::ICommandList *commandList ) {
	const uint64_t value = owner.Execute( commandList );
	if ( owner.waitAfterSubmit ) {
		owner.WaitForValue( value );
	}
	frameValues[frameNum % FRAMES_IN_FLIGHT] = value;
	frameNum++;
}

/*
================
idGraphicsDevice::Fail
================
*/
void idGraphicsDevice::Fail( const std::string &message ) {
	if ( failure.empty() ) {
		failure = message;
		graphicsMessages.message( nvrhi::MessageSeverity::Error, message.c_str() );
	}
}

/*
================
idGraphicsDevice::Guard
================
*/
bool idGraphicsDevice::Guard( const std::function<void()> &function ) {
	try {
		function();
	} catch ( const std::exception &e ) {
		Fail( std::string( "The graphics system stopped working: " ) + e.what() );
	}
	return !HasFailed();
}

/*
================
idGraphicsDevice::Create
================
*/
idGraphicsDevice *idGraphicsDevice::Create( const graphicsDeviceParms_t &parms, std::string &error ) {
	if ( !parms.d3d12 ) {
		return CreateGraphicsDevice_VK( parms, error );
	}
#ifdef _WIN32
	return CreateGraphicsDevice_DX12( parms, error );
#else
	error = "DirectX 12 only exists on Windows.";
	return NULL;
#endif
}

/*
================
idGraphicsDevice::GetErrorCount
================
*/
int idGraphicsDevice::GetErrorCount() {
	return graphicsMessages.GetErrorCount();
}

/*
================
idGraphicsDevice::ReportFormats

Checks the texture formats that RBDOOM-3-BFG's renderer uses
================
*/
void idGraphicsDevice::ReportFormats() {
	const nvrhi::FormatSupport sample = nvrhi::FormatSupport::Texture | nvrhi::FormatSupport::ShaderSample;
	const nvrhi::FormatSupport target = sample | nvrhi::FormatSupport::RenderTarget;
	const nvrhi::FormatSupport storage = nvrhi::FormatSupport::Texture | nvrhi::FormatSupport::ShaderUavStore;
	const nvrhi::FormatSupport depth = nvrhi::FormatSupport::Texture | nvrhi::FormatSupport::DepthStencil;

	const struct {
		nvrhi::Format			format;
		nvrhi::FormatSupport	needed;
	} formats[] = {
		{ nvrhi::Format::BC1_UNORM, sample },
		{ nvrhi::Format::BC3_UNORM, sample },
		{ nvrhi::Format::BC5_UNORM, sample },
		{ nvrhi::Format::BC6H_UFLOAT, sample },
		{ nvrhi::Format::BC7_UNORM, sample },
		{ nvrhi::Format::B5G6R5_UNORM, sample },
		{ nvrhi::Format::R8_UNORM, target },
		{ nvrhi::Format::RG8_UNORM, sample },
		{ nvrhi::Format::RGBA8_UNORM, target | storage },
		{ nvrhi::Format::SRGBA8_UNORM, target },
		{ nvrhi::Format::R11G11B10_FLOAT, target },
		{ nvrhi::Format::RG16_FLOAT, target },
		{ nvrhi::Format::RGBA16_SNORM, target | storage },
		{ nvrhi::Format::RGBA16_FLOAT, target | storage },
		{ nvrhi::Format::R32_FLOAT, target | storage },
		{ nvrhi::Format::RGBA32_FLOAT, target },
		{ nvrhi::Format::D24S8, depth },
		{ nvrhi::Format::D32S8, depth },
		{ nvrhi::Format::D32, depth },
	};

	std::string missing;
	for ( const auto &check : formats ) {
		if ( ( device->queryFormatSupport( check.format ) & check.needed ) != check.needed ) {
			missing += missing.empty() ? "" : ", ";
			missing += nvrhi::getFormatInfo( check.format ).name;
		}
	}
	report += "Missing texture formats: " + ( missing.empty() ? std::string( "none" ) : missing ) + "\n";
}
