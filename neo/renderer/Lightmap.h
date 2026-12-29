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
#ifndef __LIGHTMAP_H__
#define __LIGHTMAP_H__

#include <vector>

#include "renderer/RenderWorld_local.h"

/*
===============================================================================

	Baked lighting, a prototype

	The faces of a level get their light from lightmaps, and everything else gets it from a grid of light probes. This
	part finds out what is static, lays out the lightmaps and makes the tree for tracing rays. The rest happens on the
	graphics card, see Lightmap_NVRHI.cpp.

	A level can have any number of lightmaps, which are the pages of one texture array. The parts that the world is split
	into are packed one after the other, so what is on the same page is close together in the level.

	Large static models are in the lightmaps, too. They are cut open and laid out on sheets once, see Unwrap.h, and each of
	them in the level has its own rectangle for each sheet. Their vertexes have the place on the sheet, and bakedPlace_t
	says where the sheet is.

	The way the charts are laid out and traced without ray tracing hardware follows the lightmaps of s&box, see README.md.

===============================================================================
*/

// for idDrawVert::lightmap
static const int LIGHTMAP_COORD_SCALE = 16;
static const int LIGHTMAP_NOT_STATIC = 0xFFFF;		// instead of a page. Page 0 is none, too

// the next ones are the same as in lightmapbake.slang

struct bakeTriangle_t {
	idVec3						corner;
	unsigned int				page;				// 0 if it has no lightmap
	idVec3						edge1;
	unsigned int				isTwoSided;
	idVec3						edge2;
	unsigned int				unused1;
	idVec2						coord;				// in the lightmap, in texels
	idVec2						coordEdge1;
	idVec2						coordEdge2;
	idVec2						unused2;
	idVec3						color;				// how much light it reflects
	unsigned int				unused3;
};

// They are in the order in which a ray visits them
struct bakeNode_t {
	idVec3						mins;
	unsigned int				first;				// triangle
	idVec3						maxs;
	unsigned int				next;				// the node after everything that is in this one, and the number of triangles in the upper 8 bits
};

// a texel that is used
struct bakeTexel_t {
	idVec3						position;			// its middle, which can be outside of the faces
	unsigned int				coord;				// X, and Y in the upper 16 bits
	idVec3						inside;				// the closest place on a face
	unsigned int				page;				// from 1 on
	idVec3						normal;
	unsigned int				chart;
};

// Where a sheet of a model in the level is, the same as in bakedlight.slang. An entity has one for each sheet, one after
// the other. The first of all isn't used
struct bakedPlace_t {
	unsigned int				x, y;				// in texels
	unsigned int				page;
	unsigned int				unused;
};

struct unwrappedModel_t;

class idLightmapScene {
public:
	idRenderWorldLocal *		world;
	float						texelSize;			// in the world
	int							pageSize;
	int							numPages;
	std::vector<bakeTriangle_t>	triangles;
	std::vector<bakeNode_t>		nodes;
	std::vector<bakeTexel_t>	texels;
	std::vector<idRenderLightLocal *>	lights;		// static and stationary ones
	std::vector<lightMobility_t>	mobilities;		// how they are baked
	std::vector<bakedPlace_t>	places;				// of models
	idVec3						sky;				// light from where nothing is
	double						unwrapMsec;			// for models that weren't unwrapped before
	std::vector<idBounds>		notStatic;			// parts of the world that aren't, so their shadows aren't baked
	idBounds					bounds;				// of everything that is static

								// Also gives the world's models their coordinates in the lightmaps
								// With another mobility than NUM_LIGHT_MOBILITIES, all baked lights get that one
	void						Build( idRenderWorldLocal *world, float texelSize, int pageSize, lightMobility_t mobility );

private:
	struct chart_t {
		int						model;				// a part of the world, or an entity. Those stay together
		int						place;				// if it's a sheet of a model, and otherwise 0. Those only have a size
		int						axis;				// it's laid out along the other two
		idPlane					plane;
		float					texelSize;			// larger than the others if it doesn't fit
		std::vector<std::pair<srfTriangles_t *, int>>	corners;	// three for each triangle
		int						x, y, width, height;	// in texels, first in the world and then on the page
		int						pageX, pageY, page;
	};
	std::vector<chart_t>		charts;
	int							numCharts;			// also those of models

	void						FindCharts( srfTriangles_t *tri, int model );
	void						MergeCharts( size_t first );
	static void					SetChartSize( chart_t &chart );
	bool						PackPage( const std::vector<int> &list, int page );
	void						PackCharts();
	void						AddTexels( const chart_t &chart, int number );
	void						AddModelSheets( const idRenderEntityLocal *def );
	void						AddModelTexels( const idRenderEntityLocal *def, const unwrappedModel_t &model );
	void						AddTriangles( const srfTriangles_t *tri, const idMaterial *material, const idRenderEntityLocal *def );
	void						AddNode( int first, int num );
	void						FindShadowChannels();
};

extern idCVar r_bakedLighting;

								// How much of the light is baked now. A light that isn't in the baked light is movable
lightMobility_t					R_BakedMobility( const idRenderLightLocal *light );
void							R_InitLightmaps();
								// brightness and color, without an image
idVec3							R_FindLampColor( const idRenderLightLocal *light );

#endif /* !__LIGHTMAP_H__ */
