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
#include "renderer/Unwrap.h"

#include <algorithm>

#include <xatlas.h>

struct idUnwrap::atlas_t {
	xatlas::Atlas *				atlas = xatlas::Create();

	~atlas_t() { xatlas::Destroy( atlas ); }
};

/*
================
idUnwrap::idUnwrap
================
*/
idUnwrap::idUnwrap() : atlas( new atlas_t ) {
}

/*
================
idUnwrap::~idUnwrap
================
*/
idUnwrap::~idUnwrap() {
}

/*
================
idUnwrap::AddMesh
================
*/
void idUnwrap::AddMesh( const float *positions, const float *normals, int stride, int numVerts, const int *indexes, int numIndexes ) {
	xatlas::MeshDecl mesh;
	mesh.vertexPositionData = positions;
	mesh.vertexPositionStride = stride;
	mesh.vertexNormalData = normals;
	mesh.vertexNormalStride = stride;
	mesh.vertexCount = numVerts;
	mesh.indexData = indexes;
	mesh.indexCount = numIndexes;
	mesh.indexFormat = xatlas::IndexFormat::UInt32;
	mesh.epsilon = 0.001f;
	if ( xatlas::AddMesh( atlas->atlas, mesh ) != xatlas::AddMeshError::Success ) {
		// so that the numbers of the others stay right
		static const float nothing[9] = {};
		mesh = xatlas::MeshDecl();
		mesh.vertexPositionData = nothing;
		mesh.vertexPositionStride = sizeof( float ) * 3;
		mesh.vertexCount = 3;
		xatlas::AddMesh( atlas->atlas, mesh );
	}
}

/*
================
idUnwrap::FindCharts
================
*/
void idUnwrap::FindCharts() {
	xatlas::ComputeCharts( atlas->atlas );
}

/*
================
idUnwrap::Pack
================
*/
void idUnwrap::Pack( float texelSize, int maxSize ) {
	xatlas::PackOptions options;
	options.texelsPerUnit = 1.0f / texelSize;
	options.padding = 2;						// each piece also uses the texels next to it
	options.maxChartSize = maxSize - 8;
	xatlas::PackCharts( atlas->atlas, options );
	if ( (int)atlas->atlas->width > maxSize - 2 || (int)atlas->atlas->height > maxSize - 2 ) {
		options.resolution = maxSize - 2;
		xatlas::PackCharts( atlas->atlas, options );
	}

	const xatlas::Atlas &from = *atlas->atlas;
	int firstChart = 0;
	sheets.clear();
	meshes.clear();
	meshes.resize( from.meshCount );
	for ( unsigned int i = 0; i < from.meshCount; i++ ) {
		const xatlas::Mesh &mesh = from.meshes[i];
		meshes[i].indexes.assign( mesh.indexArray, mesh.indexArray + mesh.indexCount );
		meshes[i].verts.resize( mesh.vertexCount );
		for ( unsigned int j = 0; j < mesh.vertexCount; j++ ) {
			const xatlas::Vertex &vert = mesh.vertexArray[j];
			vert_t &to = meshes[i].verts[j];
			to.source = vert.xref;
			to.sheet = vert.atlasIndex >= 0 && vert.chartIndex >= 0 ? vert.atlasIndex + 1 : 0;
			to.chart = firstChart + std::max( vert.chartIndex, 0 );
			to.x = vert.uv[0] + 1.0f;			// for the texels next to it
			to.y = vert.uv[1] + 1.0f;
			if ( to.sheet > (int)sheets.size() ) {
				sheets.resize( to.sheet, { 0, 0 } );
			}
			if ( to.sheet > 0 ) {
				sheet_t &sheet = sheets[to.sheet - 1];
				sheet.width = std::max( sheet.width, std::min( (int)to.x + 2, maxSize ) );
				sheet.height = std::max( sheet.height, std::min( (int)to.y + 2, maxSize ) );
			}
		}
		firstChart += mesh.chartCount;
	}
	numCharts = firstChart;
}
