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

#include "sys/platform.h"
#include "framework/Session.h"
#include "renderer/RenderWorld_local.h"

#include "renderer/tr_local.h"

/*
===============================================================================

	Probes capture what is around them in all directions. Materials with a model get their ambient light
	and their reflections from there.

	That happens while the game runs, in the first frames of a level, so levels don't need any files for it.
	Each probe is captured twice. The second time, the light from the first time is on the walls too.

===============================================================================
*/

static const int MAX_PROBES = 256;				// in all worlds together
static const int NUM_PROBE_CAPTURES = 2;
static const int CAPTURES_PER_FRAME = 4;		// so that a level with many of them doesn't stop the game for long
static const int PROBE_VIEW_SIZE = 256;			// twice as large as what is kept, which makes the edges smooth

// probes of all worlds share the same images
static bool		probeSlotUsed[MAX_PROBES];
int				probeCapacity = 1;
int				probeGeneration = 0;

/*
================
R_CaptureProbes_f
================
*/
void R_CaptureProbes_f( const idCmdArgs &args ) {
	probeGeneration++;
}

/*
================
idRenderWorldLocal::AddProbeDef
================
*/
qhandle_t idRenderWorldLocal::AddProbeDef( const renderProbe_t *rprobe ) {
	int slot;

	for ( slot = 0; slot < MAX_PROBES && probeSlotUsed[slot]; slot++ ) {
	}
	if ( slot == MAX_PROBES ) {
		common->Warning( "There are more than %i probes", MAX_PROBES );
		return -1;
	}
	probeSlotUsed[slot] = true;
	if ( slot >= probeCapacity ) {
		// the new images are empty
		while ( slot >= probeCapacity ) {
			probeCapacity *= 2;
		}
		probeGeneration++;
	}

	renderProbeLocal_t *probe = new renderProbeLocal_t;
	probe->parms = *rprobe;
	probe->slot = slot;
	probe->numCaptures = 0;
	probe->generation = probeGeneration;

	int probeHandle = probeDefs.FindNull();
	if ( probeHandle == -1 ) {
		probeHandle = probeDefs.Append( NULL );
	}
	probeDefs[probeHandle] = probe;
	return probeHandle;
}

/*
================
idRenderWorldLocal::UpdateProbeDef
================
*/
void idRenderWorldLocal::UpdateProbeDef( qhandle_t probeHandle, const renderProbe_t *rprobe ) {
	if ( probeHandle < 0 || probeHandle >= probeDefs.Num() || probeDefs[probeHandle] == NULL ) {
		common->Printf( "idRenderWorld::UpdateProbeDef: invalid handle %i\n", probeHandle );
		return;
	}
	renderProbeLocal_t *probe = probeDefs[probeHandle];
	const idVec3 oldPosition = probe->parms.origin + probe->parms.center * probe->parms.axis;

	if ( rprobe->captureNum != probe->parms.captureNum || rprobe->origin + rprobe->center * rprobe->axis != oldPosition ) {
		probe->numCaptures = 0;
	}
	probe->parms = *rprobe;
}

/*
================
idRenderWorldLocal::FreeProbeDef
================
*/
void idRenderWorldLocal::FreeProbeDef( qhandle_t probeHandle ) {
	if ( probeHandle < 0 || probeHandle >= probeDefs.Num() || probeDefs[probeHandle] == NULL ) {
		common->Printf( "idRenderWorld::FreeProbeDef: invalid handle %i\n", probeHandle );
		return;
	}
	probeSlotUsed[probeDefs[probeHandle]->slot] = false;
	delete probeDefs[probeHandle];
	probeDefs[probeHandle] = NULL;
}

/*
================
R_CompareProbes
================
*/
static int R_CompareProbes( const void *a, const void *b ) {
	const idVec3 &radiusA = ( (const viewProbe_t *)a )->radius;
	const idVec3 &radiusB = ( (const viewProbe_t *)b )->radius;
	const float volumeA = radiusA.x * radiusA.y * radiusA.z;
	const float volumeB = radiusB.x * radiusB.y * radiusB.z;

	if ( volumeA == volumeB ) {
		return ( (const viewProbe_t *)a )->slot - ( (const viewProbe_t *)b )->slot;
	}
	if ( volumeA == 0.0f || volumeB == 0.0f ) {
		return volumeA == 0.0f ? 1 : -1;		// those for every place are the last ones
	}
	return volumeA < volumeB ? -1 : 1;
}

/*
================
idRenderWorldLocal::AddViewProbes
================
*/
void idRenderWorldLocal::AddViewProbes( viewDef_t *viewDef ) {
	viewDef->probes = NULL;
	viewDef->numProbes = 0;
	if ( !r_useProbes.GetBool() || probeDefs.Num() == 0 ) {
		return;
	}

	viewProbe_t *probes = (viewProbe_t *)R_FrameAlloc( probeDefs.Num() * sizeof( *probes ) );
	int numProbes = 0;
	for ( int i = 0; i < probeDefs.Num(); i++ ) {
		const renderProbeLocal_t *def = probeDefs[i];
		if ( def == NULL || def->numCaptures == 0 || def->generation != probeGeneration ) {
			continue;
		}
		const renderProbe_t &parms = def->parms;
		viewProbe_t &probe = probes[numProbes++];

		probe.radius = parms.radius;
		probe.origin = parms.origin + parms.center * parms.axis;
		probe.fadeDistance = Max( parms.fadeDistance, 0.0f );
		probe.strength = parms.strength;
		probe.slot = def->slot;
		if ( parms.radius == vec3_origin ) {
			memset( probe.toBox, 0, sizeof( probe.toBox ) );
			probe.bounds.Clear();
			continue;
		}
		for ( int j = 0; j < 3; j++ ) {
			probe.radius[j] = Max( idMath::Fabs( parms.radius[j] ), 1.0f );
			const idVec3 row = parms.axis[j] / probe.radius[j];
			probe.toBox[j][0] = row.x;
			probe.toBox[j][1] = row.y;
			probe.toBox[j][2] = row.z;
			probe.toBox[j][3] = -( row * parms.origin );
		}
		probe.bounds.FromTransformedBounds( idBounds( -probe.radius, probe.radius ).Expand( probe.fadeDistance ), parms.origin, parms.axis );
	}
	qsort( probes, numProbes, sizeof( *probes ), R_CompareProbes );
	viewDef->probes = probes;
	viewDef->numProbes = numProbes;
}

/*
================
idRenderWorldLocal::CaptureProbes

Draws what is around the probes that need it, before the view of the player
================
*/
void idRenderWorldLocal::CaptureProbes( const renderView_t &renderView ) {
	// The sides of cube maps are mirrored: their right hand is where a view has its left one
	static const idMat3 sideAxis[6] = {
		idMat3( idVec3( 1, 0, 0 ), idVec3( 0, 0, -1 ), idVec3( 0, 1, 0 ) ),
		idMat3( idVec3( -1, 0, 0 ), idVec3( 0, 0, 1 ), idVec3( 0, 1, 0 ) ),
		idMat3( idVec3( 0, 1, 0 ), idVec3( 1, 0, 0 ), idVec3( 0, 0, -1 ) ),
		idMat3( idVec3( 0, -1, 0 ), idVec3( 1, 0, 0 ), idVec3( 0, 0, 1 ) ),
		idMat3( idVec3( 0, 0, 1 ), idVec3( 1, 0, 0 ), idVec3( 0, 1, 0 ) ),
		idMat3( idVec3( 0, 0, -1 ), idVec3( -1, 0, 0 ), idVec3( 0, 1, 0 ) ),
	};

	if ( !r_useProbes.GetBool() || r_lockSurfaces.GetBool() ) {
		return;
	}
	const int size = Min( PROBE_VIEW_SIZE, Min( glConfig.vidWidth, glConfig.vidHeight ) );
	int numLeft = CAPTURES_PER_FRAME;

	// all of them once, before the first one gets its second time
	for ( int pass = 0; pass < NUM_PROBE_CAPTURES; pass++ ) {
		for ( int i = 0; i < probeDefs.Num(); i++ ) {
			renderProbeLocal_t *probe = probeDefs[i];
			if ( probe == NULL ) {
				continue;
			}
			if ( probe->generation != probeGeneration ) {
				probe->generation = probeGeneration;
				probe->numCaptures = 0;
			}
			if ( probe->numCaptures != pass ) {
				continue;
			}
			if ( numLeft-- == 0 ) {
				return;
			}

			for ( int side = 0; side < 6; side++ ) {
				viewDef_t *parms = (viewDef_t *)R_ClearedFrameAlloc( sizeof( *parms ) );
				parms->renderView = renderView;
				parms->renderView.viewID = 0;
				parms->renderView.x = parms->renderView.y = 0;
				parms->renderView.width = parms->renderView.height = size;
				parms->renderView.fov_x = parms->renderView.fov_y = 90.0f;
				parms->renderView.vieworg = probe->parms.origin + probe->parms.center * probe->parms.axis;
				parms->renderView.viewaxis = sideAxis[side];
				parms->renderView.cramZNear = false;
				parms->viewport.x1 = parms->viewport.y1 = 0;
				parms->viewport.x2 = parms->viewport.y2 = size - 1;
				parms->scissor = parms->viewport;
				parms->isSubview = true;
				parms->isProbe = true;
				parms->initialViewAreaOrigin = parms->renderView.vieworg;
				parms->floatTime = renderView.time * 0.001f;
				parms->renderWorld = this;
				AddViewProbes( parms );
				R_RenderView( parms );

				captureProbeCommand_t *cmd = (captureProbeCommand_t *)R_GetCommandBuffer( sizeof( *cmd ) );
				cmd->commandId = RC_CAPTURE_PROBE;
				cmd->slot = probe->slot;
				cmd->side = side;
				cmd->size = size;
			}
			probe->numCaptures++;
		}
	}
}

/*
================
idRenderWorldLocal::ShowProbes
================
*/
void idRenderWorldLocal::ShowProbes() {
	if ( !r_showProbes.GetBool() ) {
		return;
	}
	for ( int i = 0; i < probeDefs.Num(); i++ ) {
		if ( probeDefs[i] != NULL ) {
			const renderProbe_t &parms = probeDefs[i]->parms;
			DebugBox( colorCyan, idBox( parms.origin, parms.radius, parms.axis ) );
			DebugBox( colorYellow, idBox( parms.origin + parms.center * parms.axis, idVec3( 4.0f, 4.0f, 4.0f ), parms.axis ) );
		}
	}
}
