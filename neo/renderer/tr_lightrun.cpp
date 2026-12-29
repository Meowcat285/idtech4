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
#include "renderer/ModelManager.h"
#include "renderer/RenderWorld_local.h"
#include "ui/UserInterface.h"

#include "renderer/tr_local.h"

/*
=================================================================================

LIGHT TESTING

=================================================================================
*/


/*
====================
R_ModulateLights_f

Modifies the shaderParms on all the lights so the level
designers can easily test different color schemes
====================
*/
void R_ModulateLights_f( const idCmdArgs &args ) {
	if ( !tr.primaryWorld ) {
		return;
	}
	if ( args.Argc() != 4 ) {
		common->Printf( "usage: modulateLights <redFloat> <greenFloat> <blueFloat>\n" );
		return;
	}

	float	modulate[3];
	int i;
	for ( i = 0 ; i < 3 ; i++ ) {
		modulate[i] = atof( args.Argv( i+1 ) );
	}

	int count = 0;
	for ( i = 0 ; i < tr.primaryWorld->lightDefs.Num() ; i++ ) {
		idRenderLightLocal	*light;

		light = tr.primaryWorld->lightDefs[i];
		if ( light ) {
			count++;
			for ( int j = 0 ; j < 3 ; j++ ) {
				light->parms.shaderParms[j] *= modulate[j];
			}
		}
	}
	common->Printf( "modulated %i lights\n", count );
}



//======================================================================================


/*
===============
R_CreateEntityRefs

Creates all needed model references in portal areas,
chaining them to both the area and the entityDef.

Bumps tr.viewCount.
===============
*/
void R_CreateEntityRefs( idRenderEntityLocal *def ) {
	int			i;
	idVec3		transformed[8];
	idVec3		v;

	if ( !def->parms.hModel ) {
		def->parms.hModel = renderModelManager->DefaultModel();
	}

	// if the entity hasn't been fully specified due to expensive animation calcs
	// for md5 and particles, use the provided conservative bounds.
	if ( def->parms.callback ) {
		def->referenceBounds = def->parms.bounds;
	} else {
		def->referenceBounds = def->parms.hModel->Bounds( &def->parms );
	}

	// some models, like empty particles, may not need to be added at all
	if ( def->referenceBounds.IsCleared() ) {
		return;
	}

	if ( r_showUpdates.GetBool() &&
		( def->referenceBounds[1][0] - def->referenceBounds[0][0] > 1024 ||
		def->referenceBounds[1][1] - def->referenceBounds[0][1] > 1024 )  ) {
		common->Printf( "big entityRef: %f,%f\n", def->referenceBounds[1][0] - def->referenceBounds[0][0],
						def->referenceBounds[1][1] - def->referenceBounds[0][1] );
	}

	for (i = 0 ; i < 8 ; i++) {
		v[0] = def->referenceBounds[i&1][0];
		v[1] = def->referenceBounds[(i>>1)&1][1];
		v[2] = def->referenceBounds[(i>>2)&1][2];

		R_LocalPointToGlobal( def->modelMatrix, v, transformed[i] );
	}

	idBounds bounds;
	bounds.FromPoints( transformed, 8 );
	def->treeHandle = def->world->entityTree.Add( bounds, def->index );
}


/*
=================================================================================

CREATE LIGHT REFS

=================================================================================
*/

/*
=====================
R_SetLightProject

All values are reletive to the origin
Assumes that right and up are not normalized
=====================
*/
void R_SetLightProject( idPlane lightProject[4], const idVec3 origin, const idVec3 target,
					   const idVec3 rightVector, const idVec3 upVector, const idVec3 start, const idVec3 stop ) {
	float		dist;
	float		scale;
	float		rLen, uLen;
	idVec3		normal;
	float		ofs;
	idVec3		right, up;
	idVec3		startGlobal;
	idVec4		targetGlobal;

	right = rightVector;
	rLen = right.Normalize();
	up = upVector;
	uLen = up.Normalize();
	normal = up.Cross( right );
//normal = right.Cross( up );
	normal.Normalize();

	dist = target * normal; //  - ( origin * normal );
	if ( dist < 0 ) {
		dist = -dist;
		normal = -normal;
	}

	scale = ( 0.5f * dist ) / rLen;
	right *= scale;
	scale = -( 0.5f * dist ) / uLen;
	up *= scale;

	lightProject[2] = normal;
	lightProject[2][3] = -( origin * lightProject[2].Normal() );

	lightProject[0] = right;
	lightProject[0][3] = -( origin * lightProject[0].Normal() );

	lightProject[1] = up;
	lightProject[1][3] = -( origin * lightProject[1].Normal() );

	// now offset to center
	targetGlobal.ToVec3() = target + origin;
	targetGlobal[3] = 1;
	ofs = 0.5f - ( targetGlobal * lightProject[0].ToVec4() ) / ( targetGlobal * lightProject[2].ToVec4() );
	lightProject[0].ToVec4() += ofs * lightProject[2].ToVec4();
	ofs = 0.5f - ( targetGlobal * lightProject[1].ToVec4() ) / ( targetGlobal * lightProject[2].ToVec4() );
	lightProject[1].ToVec4() += ofs * lightProject[2].ToVec4();

	// set the falloff vector
	normal = stop - start;
	dist = normal.Normalize();
	if ( dist <= 0 ) {
		dist = 1;
	}
	lightProject[3] = normal * ( 1.0f / dist );
	startGlobal = start + origin;
	lightProject[3][3] = -( startGlobal * lightProject[3].Normal() );
}

/*
===================
R_SetLightFrustum

Creates plane equations from the light projection, positive sides
face out of the light
===================
*/
void R_SetLightFrustum( const idPlane lightProject[4], idPlane frustum[6] ) {
	int		i;

	// we want the planes of s=0, s=q, t=0, and t=q
	frustum[0] = lightProject[0];
	frustum[1] = lightProject[1];
	frustum[2] = lightProject[2] - lightProject[0];
	frustum[3] = lightProject[2] - lightProject[1];

	// we want the planes of s=0 and s=1 for front and rear clipping planes
	frustum[4] = lightProject[3];

	frustum[5] = lightProject[3];
	frustum[5][3] -= 1.0f;
	frustum[5] = -frustum[5];

	for ( i = 0 ; i < 6 ; i++ ) {
		float	l;

		frustum[i] = -frustum[i];
		l = frustum[i].Normalize();
		frustum[i][3] /= l;
	}
}

/*
====================
R_FreeLightDefFrustum
====================
*/
void R_FreeLightDefFrustum( idRenderLightLocal *ldef ) {
	int i;

	// free the frustum tris
	if ( ldef->frustumTris ) {
		R_FreeStaticTriSurf( ldef->frustumTris );
		ldef->frustumTris = NULL;
	}
	// free frustum windings
	for ( i = 0; i < 6; i++ ) {
		if ( ldef->frustumWindings[i] ) {
			delete ldef->frustumWindings[i];
			ldef->frustumWindings[i] = NULL;
		}
	}
}

/*
=================
R_TemperatureToRGB

The linear color of something that glows at this temperature. The curve is from "Design of Advanced Color Temperature
Control System for HDTV Applications" by Kim et al.
=================
*/
static idVec3 R_TemperatureToRGB( float temperature ) {
	const float t = idMath::ClampFloat( 1700.0f, 25000.0f, temperature ) * 0.001f;
	const float t2 = t * t;
	const float t3 = t2 * t;

	const float x = t < 4.0f ? -0.2661239f / t3 - 0.2343589f / t2 + 0.8776956f / t + 0.179910f
							: -3.0258469f / t3 + 2.1070379f / t2 + 0.2226347f / t + 0.240390f;
	const float y = t < 2.222f ? ( ( -1.1063814f * x - 1.34811020f ) * x + 2.18555832f ) * x - 0.20219683f
					: t < 4.0f ? ( ( -0.9549476f * x - 1.37418593f ) * x + 2.09137015f ) * x - 0.16748867f
							: ( ( 3.0817580f * x - 5.87338670f ) * x + 3.75112997f ) * x - 0.37001483f;

	const float bigX = x / y;
	const float bigZ = ( 1.0f - x - y ) / y;
	return idVec3( Max( 3.2404542f * bigX - 1.5371385f - 0.4985314f * bigZ, 0.0f ),
					Max( -0.9692660f * bigX + 1.8760108f + 0.0415560f * bigZ, 0.0f ),
					Max( 0.0556434f * bigX - 0.2040259f + 1.0572252f * bigZ, 0.0f ) );
}

/*
=================
R_TemperatureColor

Relative to the neutral temperature, so that one is white, and with a luminance of 1
=================
*/
static idVec3 R_TemperatureColor( float temperature ) {
	if ( temperature == NEUTRAL_LIGHT_TEMPERATURE ) {
		return idVec3( 1.0f, 1.0f, 1.0f );
	}
	const idVec3 neutral = R_TemperatureToRGB( NEUTRAL_LIGHT_TEMPERATURE );
	idVec3 color = R_TemperatureToRGB( temperature );
	for ( int i = 0; i < 3; i++ ) {
		color[i] /= neutral[i];
	}
	return color / ( color * idVec3( 0.2126f, 0.7152f, 0.0722f ) );
}

/*
=================
R_SetLightColor

How bright a white surface is that faces the light, at a distance of one unit if the light has a place. The value 1 is
the brightest that the screen shows with an exposure of 0, and stands for 100 lux.

A spot light has the same brightness in its middle for every angle, like a lamp with a cover that only
blocks the light. Rects and capsules have the brightness that they have from the side where they look the largest
=================
*/
void R_SetLightColor( idRenderLightLocal *light ) {
	const float WHITE_LUX = 100.0f;
	const float UNITS_TO_METERS = 0.0254f;

	float scale = light->parms.brightness / WHITE_LUX;
	if ( R_IsLightInLumens( light->parms.type ) ) {
		float solidAngle = 4.0f * idMath::PI;
		if ( light->parms.type == LIGHT_SPOT || light->parms.type == LIGHT_RECT ) {
			solidAngle = idMath::PI;
		} else if ( light->parms.type == LIGHT_CAPSULE ) {
			// the whole surface shines, compared to what is seen of it
			const float radius = light->parms.sourceRadius;
			const float length = light->parms.size.x;
			solidAngle = idMath::PI * ( idMath::TWO_PI * length + 4.0f * idMath::PI * radius ) / ( 2.0f * length + idMath::PI * radius );
		}
		scale /= solidAngle * Square( UNITS_TO_METERS );
	}
	light->color = R_TemperatureColor( light->parms.temperature ) * scale;
}

/*
=================
R_DeriveLightData

Fills everything in based on light->parms
=================
*/
void R_DeriveLightData( idRenderLightLocal *light ) {
	int i;
	const renderLight_t &parms = light->parms;

	// decide which light shader we are going to use
	light->lightShader = parms.shader ? parms.shader : declManager->FindMaterial( "lights/default" );

	// get the falloff image, only volumes use it
	light->falloffImage = light->lightShader->LightFalloffImage();
	if ( !light->falloffImage ) {
		light->falloffImage = globalImages->whiteImage;
	}

	idMat3 axis = parms.axis;
	idVec3 origin = parms.origin;

	// set the projection
	if ( parms.type == LIGHT_SPOT ) {
		// a pyramid around the cone
		const float width = tan( DEG2RAD( idMath::ClampFloat( 1.0f, 85.0f, parms.outerAngle ) ) ) * parms.radius;
		const idVec3 target( parms.radius, 0.0f, 0.0f );
		R_SetLightProject( light->lightProject, vec3_origin, target, idVec3( 0.0f, -width, 0.0f ), idVec3( 0.0f, 0.0f, width ), vec3_origin, target );
		light->boxRadius.Zero();
	} else {
		// a box
		if ( parms.type == LIGHT_POINT ) {
			// it shines the same in all directions
			axis.Identity();
			light->boxRadius.Set( parms.radius, parms.radius, parms.radius );
		} else if ( parms.type == LIGHT_VOLUME ) {
			// a bit larger, so floors and walls right at its sides belong to it
			light->boxRadius = parms.size * 0.5f + idVec3( 0.5f, 0.5f, 0.5f );
		} else if ( parms.type == LIGHT_RECT ) {
			// nothing behind it gets light
			light->boxRadius.Set( ( parms.radius + 0.5f ) * 0.5f, parms.size.y * 0.5f + parms.radius, parms.size.z * 0.5f + parms.radius );
			origin += axis[0] * ( ( parms.radius - 0.5f ) * 0.5f );
		} else if ( parms.type == LIGHT_CAPSULE ) {
			light->boxRadius.Set( parms.size.x * 0.5f + parms.radius, parms.radius, parms.radius );
		} else {
			axis.Identity();
			origin.Zero();
			light->boxRadius.Set( MAX_WORLD_COORD, MAX_WORLD_COORD, MAX_WORLD_COORD );
		}
		memset( (void *)light->lightProject, 0, sizeof( light->lightProject ) );
		light->lightProject[0][0] = 0.5f / light->boxRadius[0];
		light->lightProject[1][1] = 0.5f / light->boxRadius[1];
		light->lightProject[3][2] = 0.5f / light->boxRadius[2];
		light->lightProject[0][3] = 0.5f;
		light->lightProject[1][3] = 0.5f;
		light->lightProject[2][3] = 1.0f;
		light->lightProject[3][3] = 0.5f;
	}
	light->box = idBox( origin, light->boxRadius, axis );

	// set the frustum planes
	R_SetLightFrustum( light->lightProject, light->frustum );

	// rotate the light planes and projections by the axis
	R_AxisToModelMatrix( axis, origin, light->modelMatrix );

	for ( i = 0 ; i < 6 ; i++ ) {
		idPlane		temp;
		temp = light->frustum[i];
		R_LocalPlaneToGlobal( light->modelMatrix, temp, light->frustum[i] );
	}
	for ( i = 0 ; i < 4 ; i++ ) {
		idPlane		temp;
		temp = light->lightProject[i];
		R_LocalPlaneToGlobal( light->modelMatrix, temp, light->lightProject[i] );
	}

	// what only needs a place to come from, like the culling of triangles, gets one that is very far away
	light->globalLightOrigin = parms.type == LIGHT_DIRECTIONAL ? parms.axis[0] * ( -4.0f * MAX_WORLD_COORD ) : parms.origin;

	light->halfWidth.Zero();
	light->halfHeight.Zero();
	if ( parms.type == LIGHT_CAPSULE ) {
		light->halfWidth = parms.axis[0] * ( parms.size.x * 0.5f );
	} else if ( parms.type == LIGHT_RECT ) {
		light->halfWidth = parms.axis[1] * ( parms.size.y * 0.5f );
		light->halfHeight = parms.axis[2] * ( parms.size.z * 0.5f );

		// its image is on the rect itself. Seen from the front, the Y axis points to the right
		const idVec3 s = parms.axis[1] / parms.size.y;
		const idVec3 t = -parms.axis[2] / parms.size.z;
		light->lightProject[0].Normal() = s;
		light->lightProject[0][3] = 0.5f - s * parms.origin;
		light->lightProject[1].Normal() = t;
		light->lightProject[1][3] = 0.5f - t * parms.origin;
	}

	R_FreeLightDefFrustum( light );

	light->frustumTris = R_PolytopeSurface( 6, light->frustum, light->frustumWindings );
	if ( parms.type == LIGHT_SPOT ) {
		light->box = idBox( light->frustumTris->bounds );
	}
}

/*
=================
R_CreateLightRefs
=================
*/
void R_CreateLightRefs( idRenderLightLocal *light ) {
	idVec3	points[MAX_LIGHT_VERTS];
	int		i;
	srfTriangles_t	*tri;

	tri = light->frustumTris;

	// because a light frustum is made of only six intersecting planes,
	// we should never be able to get a stupid number of points...
	if ( tri->numVerts > MAX_LIGHT_VERTS ) {
		common->Error( "R_CreateLightRefs: %i points in frustumTris!", tri->numVerts );
	}
	for ( i = 0 ; i < tri->numVerts ; i++ ) {
		points[i] = tri->verts[i].xyz;
	}

	if (  r_showUpdates.GetBool() && ( tri->bounds[1][0] - tri->bounds[0][0] > 1024 ||
		tri->bounds[1][1] - tri->bounds[0][1] > 1024 ) ) {
		common->Printf( "big lightRef: %f,%f\n", tri->bounds[1][0] - tri->bounds[0][0]
			,tri->bounds[1][1] - tri->bounds[0][1] );
	}

	idBounds bounds;
	bounds.FromPoints( points, tri->numVerts );
	light->treeHandle = light->world->lightTree.Add( bounds, light->index );
}

//=================================================================================

/*
====================
R_FreeLightDefDerivedData

Frees all references and lit surfaces from the light
====================
*/
void R_FreeLightDefDerivedData( idRenderLightLocal *ldef ) {
	// free all the interactions
	while ( ldef->firstInteraction != NULL ) {
		ldef->firstInteraction->UnlinkAndFree();
	}

	shadowCache.FreeLight( ldef );

	if ( ldef->treeHandle != -1 ) {
		ldef->world->lightTree.Remove( ldef->treeHandle );
		ldef->treeHandle = -1;
	}

	R_FreeLightDefFrustum( ldef );
}

/*
===================
R_FreeEntityDefDerivedData

Used by both RE_FreeEntityDef and RE_UpdateEntityDef
Does not actually free the entityDef.
===================
*/
void R_FreeEntityDefDerivedData( idRenderEntityLocal *def, bool keepDecals, bool keepCachedDynamicModel ) {
	int i;

	// demo playback needs to free the joints, while normal play
	// leaves them in the control of the game
	if ( session->readDemo ) {
		if ( def->parms.joints ) {
			Mem_Free16( def->parms.joints );
			def->parms.joints = NULL;
		}
		if ( def->parms.callbackData ) {
			Mem_Free( def->parms.callbackData );
			def->parms.callbackData = NULL;
		}
		for ( i = 0; i < MAX_RENDERENTITY_GUI; i++ ) {
			if ( def->parms.gui[ i ] ) {
				delete def->parms.gui[ i ];
				def->parms.gui[ i ] = NULL;
			}
		}
	}

	// free all the interactions
	while ( def->firstInteraction != NULL ) {
		def->firstInteraction->UnlinkAndFree();
	}

	// clear the dynamic model if present
	if ( def->dynamicModel ) {
		def->dynamicModel = NULL;
	}

	if ( !keepDecals ) {
		R_FreeEntityDefDecals( def );
		R_FreeEntityDefOverlay( def );
	}

	if ( !keepCachedDynamicModel ) {
		delete def->cachedDynamicModel;
		def->cachedDynamicModel = NULL;
	}

	if ( def->treeHandle != -1 ) {
		def->world->entityTree.Remove( def->treeHandle );
		def->treeHandle = -1;
	}
}

/*
==================
R_ClearEntityDefDynamicModel

If we know the reference bounds stays the same, we
only need to do this on entity update, not the full
R_FreeEntityDefDerivedData
==================
*/
void R_ClearEntityDefDynamicModel( idRenderEntityLocal *def ) {
	// free all the interaction surfaces
	for( idInteraction *inter = def->firstInteraction; inter != NULL && !inter->IsEmpty(); inter = inter->entityNext ) {
		inter->FreeSurfaces();
	}

	// clear the dynamic model if present
	if ( def->dynamicModel ) {
		def->dynamicModel = NULL;
	}
}

/*
===================
R_FreeEntityDefDecals
===================
*/
void R_FreeEntityDefDecals( idRenderEntityLocal *def ) {
	while( def->decals ) {
		idRenderModelDecal *next = def->decals->Next();
		idRenderModelDecal::Free( def->decals );
		def->decals = next;
	}
}

/*
===================
R_FreeEntityDefFadedDecals
===================
*/
void R_FreeEntityDefFadedDecals( idRenderEntityLocal *def, int time ) {
	def->decals = idRenderModelDecal::RemoveFadedDecals( def->decals, time );
}

/*
===================
R_FreeEntityDefOverlay
===================
*/
void R_FreeEntityDefOverlay( idRenderEntityLocal *def ) {
	if ( def->overlay ) {
		idRenderModelOverlay::Free( def->overlay );
		def->overlay = NULL;
	}
}

/*
===================
R_FreeDerivedData

ReloadModels and RegenerateWorld call this
// FIXME: need to do this for all worlds
===================
*/
void R_FreeDerivedData( void ) {
	int i, j;
	idRenderWorldLocal *rw;
	idRenderEntityLocal *def;
	idRenderLightLocal *light;

	for ( j = 0; j < tr.worlds.Num(); j++ ) {
		rw = tr.worlds[j];

		for ( i = 0; i < rw->entityDefs.Num(); i++ ) {
			def = rw->entityDefs[i];
			if ( !def ) {
				continue;
			}
			R_FreeEntityDefDerivedData( def, false, false );
		}

		for ( i = 0; i < rw->lightDefs.Num(); i++ ) {
			light = rw->lightDefs[i];
			if ( !light ) {
				continue;
			}
			R_FreeLightDefDerivedData( light );
		}
	}
}

/*
===================
R_CheckForEntityDefsUsingModel
===================
*/
void R_CheckForEntityDefsUsingModel( idRenderModel *model ) {
	int i, j;
	idRenderWorldLocal *rw;
	idRenderEntityLocal	*def;

	for ( j = 0; j < tr.worlds.Num(); j++ ) {
		rw = tr.worlds[j];

		for ( i = 0 ; i < rw->entityDefs.Num(); i++ ) {
			def = rw->entityDefs[i];
			if ( !def ) {
				continue;
			}
			if ( def->parms.hModel == model ) {
				//assert( 0 );
				// this should never happen but Radiant messes it up all the time so just free the derived data
				R_FreeEntityDefDerivedData( def, false, false );
			}
		}
	}
}

/*
===================
R_ReCreateWorldReferences

ReloadModels and RegenerateWorld call this
// FIXME: need to do this for all worlds
===================
*/
void R_ReCreateWorldReferences( void ) {
	int i, j;
	idRenderWorldLocal *rw;
	idRenderEntityLocal *def;
	idRenderLightLocal *light;

	// let the interaction generation code know this shouldn't be optimized for
	// a particular view
	tr.viewDef = NULL;

	for ( j = 0; j < tr.worlds.Num(); j++ ) {
		rw = tr.worlds[j];

		for ( i = 0 ; i < rw->entityDefs.Num() ; i++ ) {
			def = rw->entityDefs[i];
			if ( !def ) {
				continue;
			}
			R_CreateEntityRefs( def );
		}

		for ( i = 0 ; i < rw->lightDefs.Num() ; i++ ) {
			light = rw->lightDefs[i];
			if ( !light ) {
				continue;
			}
			renderLight_t parms = light->parms;
			const lightMobility_t bakedAs = light->bakedAs;
			const int bakedShadowChannel = light->bakedShadowChannel;

			light->world->FreeLightDef( i );
			rw->UpdateLightDef( i, &parms );
			rw->lightDefs[i]->bakedAs = bakedAs;
			rw->lightDefs[i]->bakedShadowChannel = bakedShadowChannel;
		}
	}
}

/*
===================
R_RegenerateWorld_f

Frees and regenerates all references and interactions, which
must be done when switching between display list mode and immediate mode
===================
*/
void R_RegenerateWorld_f( const idCmdArgs &args ) {
	R_FreeDerivedData();

	// watch how much memory we allocate
	tr.staticAllocCount = 0;

	R_ReCreateWorldReferences();

	common->Printf( "Regenerated world, staticAllocCount = %i.\n", tr.staticAllocCount );
}
