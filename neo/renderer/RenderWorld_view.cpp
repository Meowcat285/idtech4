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
#include "framework/DemoFile.h"
#include "framework/Session.h"
#include "renderer/RenderWorld_local.h"

#include "renderer/tr_local.h"
#include "renderer/Model_local.h"
#include "renderer/Occlusion.h"
#include "renderer/NVRHI/DebugDraw.h"

/*
===============================================================================

	Finds what is in view.

	Everything that touches the view is found by its bounds, and skipped if it's
	hidden behind something else. The rest gets viewEntitys and viewLights.

===============================================================================
*/

/*
================
R_IsEntitySuppressed
================
*/
static bool R_IsEntitySuppressed( const idRenderEntityLocal *entity ) {
	if ( tr.viewDef->isProbe && ( entity->parms.hModel->IsDynamicModel() != DM_STATIC || entity->parms.suppressSurfaceInViewID ) ) {
		return true;		// it will be somewhere else soon
	}
	if ( r_skipSuppress.GetBool() ) {
		return false;
	}
	if ( entity->parms.suppressSurfaceInViewID
			&& entity->parms.suppressSurfaceInViewID == tr.viewDef->renderView.viewID ) {
		return true;
	}
	return ( entity->parms.allowSurfaceInViewID
			&& entity->parms.allowSurfaceInViewID != tr.viewDef->renderView.viewID );
}

/*
================
R_CanEntityOcclude

Only what is drawn with all of its surfaces and their own materials can hide something
================
*/
static bool R_CanEntityOcclude( const idRenderEntityLocal *entity ) {
	const renderEntity_t &parms = entity->parms;

	return parms.hModel->IsDynamicModel() == DM_STATIC && !parms.callback && !parms.customShader && !parms.customSkin
			&& !parms.weaponDepthHack && parms.modelDepthHack == 0.0f && !parms.xrayIndex && !R_IsEntitySuppressed( entity );
}

/*
===================
idRenderWorldLocal::AddViewEntity
===================
*/
void idRenderWorldLocal::AddViewEntity( idRenderEntityLocal *entity ) {
	// debug tool to allow viewing of only one entity at a time
	if ( r_singleEntity.GetInteger() >= 0 && r_singleEntity.GetInteger() != entity->index ) {
		return;
	}

	// remove decals that are completely faded away
	R_FreeEntityDefFadedDecals( entity, tr.viewDef->renderView.time );

	// check for completely suppressing the model
	if ( R_IsEntitySuppressed( entity ) ) {
		return;
	}

	// try to cull the entire thing using the reference bounds.
	// we do not yet do callbacks or dynamic model creation,
	// because we want to do all touching of the model after
	// we have determined all the lights that may effect it,
	// which optimizes cache usage
	if ( r_useEntityCulling.GetBool() && R_CullLocalBox( entity->referenceBounds, entity->modelMatrix, 5, tr.viewDef->frustum ) ) {
		return;
	}

	R_SetEntityDefViewEntity( entity )->scissorRect.Union( tr.viewDef->scissor );
}

/*
================
R_CullLight

Returns true if the light frustum doesn't intersect the view.
The last plane is not used because lights are not near clipped.
================
*/
static bool R_CullLight( const idRenderLightLocal *light ) {
	const int		numPlanes = 4;
	const idPlane *	planes = tr.viewDef->frustum;

	if ( r_useLightCulling.GetInteger() == 0 ) {
		return false;
	}

	if ( r_useLightCulling.GetInteger() >= 2 ) {
		// exact clip of light faces against all planes
		for ( int i = 0; i < 6; i++ ) {
			// the light frustum planes face out from the light,
			// so the planes that have the view origin on the negative
			// side will be the "back" faces of the light, which must have
			// some fragment inside the view to be visible
			if ( light->frustum[i].Distance( tr.viewDef->renderView.vieworg ) >= 0 ) {
				continue;
			}

			// projected lights may have one of the frustums degenerated
			if ( !light->frustumWindings[i] ) {
				continue;
			}

			idFixedWinding w;
			w = *light->frustumWindings[i];
			for ( int j = 0; j < numPlanes; j++ ) {
				if ( !w.ClipInPlace( -planes[j] ) ) {
					break;
				}
			}
			if ( w.GetNumPoints() ) {
				return false;
			}
		}
		// none of the light surfaces were visible
		return true;
	}

	// simple point check against each plane
	const srfTriangles_t *tri = light->frustumTris;
	for ( int i = 0; i < numPlanes; i++ ) {
		int j;
		for ( j = 0; j < tri->numVerts; j++ ) {
			if ( planes[i].Distance( tri->verts[j].xyz ) < 0.0f ) {
				break;	// point is inside this plane
			}
		}
		if ( j == tri->numVerts ) {
			// all points were outside one of the planes
			tr.pc.c_box_cull_out++;
			return true;
		}
	}
	return false;
}

/*
===================
idRenderWorldLocal::AddViewLight

This is the only point where lights get added to the viewLights list
===================
*/
void idRenderWorldLocal::AddViewLight( idRenderLightLocal *light ) {
	// debug tool to allow viewing of only one light at a time
	if ( r_singleLight.GetInteger() >= 0 && r_singleLight.GetInteger() != light->index ) {
		return;
	}
	if ( R_CullLight( light ) ) {
		return;
	}

	R_SetLightDefViewLight( light )->scissorRect.Union( tr.viewDef->scissor );
}

/*
===================
idRenderWorldLocal::FindViewLightsAndEntities
===================
*/
void idRenderWorldLocal::FindViewLightsAndEntities( void ) {
	static idList<int>	entities, lights;

	// clear the visible lightDef and entityDef lists
	tr.viewDef->viewLights = NULL;
	tr.viewDef->viewEntitys = NULL;

	const uint64_t start = r_showOcclusion.GetBool() ? Sys_Microseconds() : 0;

	// so that viewEntity and viewLight of the last view don't count
	tr.viewCount++;

	entities.SetNum( 0, false );
	lights.SetNum( 0, false );
	entityTree.FindInPlanes( tr.viewDef->frustum, 5, entities );
	lightTree.FindInPlanes( tr.viewDef->frustum, 4, lights );	// lights aren't near clipped

	occlusionBuffer.Begin( tr.viewDef );
	if ( r_useOcclusionCulling.GetBool() && !( R_GetViewModeInfo( tr.viewDef->renderView.viewMode ).flags & VMF_THROUGH_WALLS ) ) {
		for ( int i = 0; i < entities.Num(); i++ ) {
			const idRenderEntityLocal *entity = entityDefs[ entities[i] ];
			if ( !R_CanEntityOcclude( entity ) ) {
				continue;
			}
			const idOccluderMesh *mesh = static_cast<idRenderModelStatic *>( entity->parms.hModel )->Occluders();
			if ( mesh ) {
				occlusionBuffer.AddOccluder( mesh, entity->modelMatrix );
			}
		}
		occlusionBuffer.DrawOccluders( r_occlusionTriangles.GetInteger() );
		tr.pc.c_occluderTriangles += occlusionBuffer.NumDrawnTriangles();
	}

	for ( int i = 0; i < entities.Num(); i++ ) {
		idRenderEntityLocal *entity = entityDefs[ entities[i] ];

		// things that are drawn in front of the walls they are in can't be hidden by them
		if ( !entity->parms.weaponDepthHack && entity->parms.modelDepthHack == 0.0f
				&& occlusionBuffer.IsHidden( entity->referenceBounds, entity->modelMatrix ) ) {
			tr.pc.c_hiddenEntities++;
			continue;
		}
		AddViewEntity( entity );
	}

	for ( int i = 0; i < lights.Num(); i++ ) {
		idRenderLightLocal *light = lightDefs[ lights[i] ];
		const srfTriangles_t *tri = light->frustumTris;
		idVec3 points[MAX_LIGHT_VERTS];

		for ( int j = 0; j < tri->numVerts; j++ ) {
			points[j] = tri->verts[j].xyz;
		}
		if ( occlusionBuffer.IsHidden( points, tri->numVerts ) ) {
			tr.pc.c_hiddenLights++;
			continue;
		}
		AddViewLight( light );
	}

	if ( r_showOcclusion.GetBool() ) {
		tr.pc.c_findVisibleMicroSec += (int)( Sys_Microseconds() - start );
	}
}

/*
==============
idRenderWorldLocal::SetSoundOpeningClosed
==============
*/
void idRenderWorldLocal::SetSoundOpeningClosed( int opening, bool closed ) {
	if ( opening < 1 || opening > soundVolumes.NumOpenings() ) {
		return;
	}
	soundVolumes.SetOpeningClosed( opening, closed );

	if ( session->writeDemo ) {
		session->writeDemo->WriteInt( DS_RENDER );
		session->writeDemo->WriteInt( DC_SET_SOUND_OPENING_CLOSED );
		session->writeDemo->WriteInt( opening );
		session->writeDemo->WriteInt( closed );
	}
}

/*
==============
idRenderWorldLocal::DebugSoundVolumes
==============
*/
void idRenderWorldLocal::DebugSoundVolumes( const idVec3 &point ) {
	const int space = soundVolumes.PointInSpace( point, 0.0f );
	idList<idWinding> faces;

	soundVolumes.GetFaces( space, faces );
	for ( int i = 0; i < faces.Num(); i++ ) {
		DebugWinding( colorRed, faces[i], vec3_origin, mat3_identity );
	}
	for ( int i = 0; i < soundVolumes.NumExits( space ); i++ ) {
		const soundExit_t exit = soundVolumes.GetExit( space, i );
		DebugWinding( exit.closed ? colorOrange : colorGreen, *exit.winding, vec3_origin, mat3_identity );
	}
}
