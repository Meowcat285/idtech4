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
#ifndef __UNWRAP_H__
#define __UNWRAP_H__

#include <memory>
#include <vector>

/*
===============================================================================

	Lays out the surfaces of a model on flat sheets, for its lightmaps. The work is done by the library xatlas.

	Finding out where to cut a model takes long, but only has to be done once. Placing the pieces on the sheets is done
	again for each size of the texels.

===============================================================================
*/

class idUnwrap {
public:
	struct vert_t {
		int						source;				// vertex of the mesh that was added. Those at a cut are there several times
		int						sheet;				// from 1 on, or 0 if it isn't on any
		int						chart;				// different for each piece of the model
		float					x, y;				// in texels
	};
	struct mesh_t {
		std::vector<vert_t>		verts;
		std::vector<int>		indexes;
	};
	struct sheet_t {
		int						width, height;		// in texels
	};

								idUnwrap();
								~idUnwrap();

								// stride is the number of bytes from one position to the next one
	void						AddMesh( const float *positions, const float *normals, int stride, int numVerts, const int *indexes, int numIndexes );
	void						FindCharts();
								// The number of vertexes and their order don't change if it's called again. No sheet is larger than maxSize
	void						Pack( float texelSize, int maxSize );

	int							NumMeshes() const { return (int)meshes.size(); }
	int							NumCharts() const { return numCharts; }
	const mesh_t &				GetMesh( int number ) const { return meshes[number]; }
	const std::vector<sheet_t> &	GetSheets() const { return sheets; }

private:
	struct atlas_t;
	std::unique_ptr<atlas_t>	atlas;
	std::vector<mesh_t>			meshes;
	std::vector<sheet_t>		sheets;
	int							numCharts = 0;
};

#endif /* !__UNWRAP_H__ */
