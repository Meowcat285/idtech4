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

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <string>

/*
================
FindMetalLayer

Qt puts the Metal layer of a window into another layer, so the layer of the view isn't the right one
================
*/
static CAMetalLayer *FindMetalLayer( CALayer *layer ) {
	if ( [layer isKindOfClass:[CAMetalLayer class]] ) {
		return (CAMetalLayer *)layer;
	}
	for ( CALayer *child in layer.sublayers ) {
		CAMetalLayer *found = FindMetalLayer( child );
		if ( found != nil ) {
			return found;
		}
	}
	return nil;
}

/*
================
Sys_GetMetalLayer
================
*/
void *Sys_GetMetalLayer( void *view ) {
	CAMetalLayer *layer = FindMetalLayer( [(NSView *)view layer] );
	if ( layer != nil && layer.device == nil ) {
		// without one the layer never has anything to draw to
		layer.device = [MTLCreateSystemDefaultDevice() autorelease];
	}
	return layer;
}

/*
================
Sys_DescribeMetalLayer

For error messages
================
*/
std::string Sys_DescribeMetalLayer( void *view ) {
	@autoreleasepool {
		CALayer *viewLayer = [(NSView *)view layer];
		CAMetalLayer *layer = FindMetalLayer( viewLayer );
		NSString *text = [NSString stringWithFormat:@"layer of the view: %@", [viewLayer class]];
		if ( layer != nil ) {
			text = [text stringByAppendingFormat:@", Metal layer: %@, device %@, size %g x %g, scale %g, drawable size %g x %g, pixel format %lu, %@",
						[layer class], layer.device.name, layer.bounds.size.width, layer.bounds.size.height, layer.contentsScale,
						layer.drawableSize.width, layer.drawableSize.height, (unsigned long)layer.pixelFormat,
						layer.presentsWithTransaction ? @"presents with transaction" : @"presents by itself"];
		}
		return text.UTF8String;
	}
}

/*
================
Sys_TestMetalLayer

Gets images from the layer the way KosmicKrisp does, but without Vulkan. Returns how many were there
================
*/
int Sys_TestMetalLayer( void *view, int width, int height, int count ) {
	CAMetalLayer *layer = (CAMetalLayer *)Sys_GetMetalLayer( view );
	if ( layer == nil ) {
		return 0;
	}
	layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
	layer.drawableSize = CGSizeMake( width, height );
	layer.maximumDrawableCount = 3;
	layer.allowsNextDrawableTimeout = YES;
	int found = 0;
	for ( int i = 0; i < count; i++ ) {
		@autoreleasepool {
			id<CAMetalDrawable> drawable = [layer nextDrawable];
			if ( drawable == nil ) {
				break;
			}
			[drawable present];
			found++;
		}
	}
	return found;
}
