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
#include "framework/Common.h"
#include "framework/DeclManager.h"
#include "renderer/Material.h"

#include "tools/editor/LevelEngine_local.h"

/*
===============================================================================

	The engine's side of an open level: materials on the faces of meshes, and how
	their textures lie on them.

	A face has two texture axes, or texture coordinates for each corner. Everything
	here is done with axes. For a face with coordinates that's a plane through them,
	and what has changed in it is then done to the coordinates.

===============================================================================
*/

static const double	TEXTURE_SMALL		= 1e-9;
static const double	DEFAULT_SIZE		= 128.0;	// units that a texture covers on a new face
static const double	DEGREES				= 180.0 / 3.14159265358979323846;
static const float	SAME_CORNER			= 0.1f;		// for faces of different meshes that share an edge

/*
================
Dot
================
*/
static double Dot( const double a[3], const double b[3] ) {
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/*
================
Cross
================
*/
static void Cross( const double a[3], const double b[3], double result[3] ) {
	result[0] = a[1] * b[2] - a[2] * b[1];
	result[1] = a[2] * b[0] - a[0] * b[2];
	result[2] = a[0] * b[1] - a[1] * b[0];
}

/*
================
OnPlane

The part of a vector that is along a plane
================
*/
static void OnPlane( const double v[3], const double normal[3], double result[3] ) {
	const double distance = Dot( v, normal );

	for ( int i = 0; i < 3; i++ ) {
		result[i] = v[i] - normal[i] * distance;
	}
}

/*
================
Normalize
================
*/
static double Normalize( double v[3] ) {
	const double length = sqrt( Dot( v, v ) );

	for ( int i = 0; i < 3 && length > 0.0; i++ ) {
		v[i] /= length;
	}
	return length;
}

/*
================
Turn

Around an axis with the length 1. It gets the sine and cosine, so that quarter turns are exact
================
*/
static void Turn( double v[3], const double axis[3], double s, double c ) {
	double			side[3];
	const double	along = Dot( v, axis ) * ( 1.0 - c );

	Cross( axis, v, side );
	for ( int i = 0; i < 3; i++ ) {
		v[i] = v[i] * c + side[i] * s + axis[i] * along;
	}
}

/*
================
TextureAt
================
*/
static double TextureAt( const faceTexture_t &texture, int i, const double point[3] ) {
	return Dot( texture.axis[i], point ) + texture.offset[i];
}

/*
================
TurnTexture

Around a point, which keeps its place in the texture
================
*/
static void TurnTexture( faceTexture_t &texture, const double point[3], const double axis[3], double s, double c ) {
	for ( int i = 0; i < 2; i++ ) {
		const double old = TextureAt( texture, i, point );
		Turn( texture.axis[i], axis, s, c );
		texture.offset[i] = old - Dot( texture.axis[i], point );
	}
}

/*
================
GetFaceBase

The directions that are right and up on a face when somebody stands in front of it
================
*/
static void GetFaceBase( const double normal[3], double right[3], double up[3] ) {
	const double	vertical[3] = { 0.0, 0.0, 1.0 };
	const double	north[3] = { 0.0, 1.0, 0.0 };

	OnPlane( fabs( normal[2] ) > 0.999 ? north : vertical, normal, up );
	Normalize( up );
	Cross( up, normal, right );
}

/*
================
GetWorldBase

The direction that a texture aligned to the world has on a face, and the one a quarter turn from it, counter-clockwise from the front
================
*/
static void GetWorldBase( const double normal[3], double right[3], double up[3] ) {
	const double	x = fabs( normal[0] );
	const double	y = fabs( normal[1] );
	const double	z = fabs( normal[2] );
	double			axis[3] = { 0.0, 0.0, 0.0 };

	// like idMapMesh::AlignFace
	axis[ ( ( z >= x && z >= y ) || y >= x ) ? 0 : 1 ] = 1.0;
	OnPlane( axis, normal, right );
	Normalize( right );
	Cross( normal, right, up );
}

/*
================
IsUsable

If the texture covers an area of the face
================
*/
static bool IsUsable( const faceTexture_t &texture ) {
	double	across[3];

	Cross( texture.axis[0], texture.axis[1], across );
	return fabs( Dot( across, texture.normal ) ) > TEXTURE_SMALL * TEXTURE_SMALL;
}

/*
================
GetFaceTexture

Relative to the mesh. Returns false if the face has no area, or if its texture doesn't cover one
================
*/
static bool GetFaceTexture( const idMapMesh &mesh, int faceNum, faceTexture_t &texture ) {
	const mapMeshFace_t &	face = mesh.GetFace( faceNum );
	double					right[3], up[3];
	double					middle[2] = { 0.0, 0.0 };
	double					xx = 0.0, xy = 0.0, yy = 0.0;
	double					sums[2][2] = { { 0.0, 0.0 }, { 0.0, 0.0 } };
	const int				num = face.verts.Num();

	for ( int i = 0; i < 3; i++ ) {
		texture.normal[i] = texture.point[i] = 0.0;
	}
	for ( int i = 0; i < num; i++ ) {
		const idVec3 &	a = mesh.GetLocalVertex( face.verts[i] );
		const idVec3 &	b = mesh.GetLocalVertex( face.verts[ ( i + 1 ) % num ] );
		const idVec3 &	c = mesh.GetLocalVertex( face.verts[0] );
		const double	d1[3] = { (double)a.x - c.x, (double)a.y - c.y, (double)a.z - c.z };
		const double	d2[3] = { (double)b.x - c.x, (double)b.y - c.y, (double)b.z - c.z };
		double			area[3];

		Cross( d1, d2, area );
		for ( int j = 0; j < 3; j++ ) {
			texture.normal[j] += area[j];
			texture.point[j] += (double)a[j] / num;
		}
	}
	if ( Normalize( texture.normal ) < TEXTURE_SMALL ) {
		return false;
	}
	if ( !face.unwrapped ) {
		for ( int i = 0; i < 2; i++ ) {
			for ( int j = 0; j < 3; j++ ) {
				texture.axis[i][j] = face.texVec[i][j];
			}
			texture.offset[i] = face.texVec[i][3];
		}
		return IsUsable( texture );
	}

	// the plane through the coordinates with the smallest squared distance to them
	GetFaceBase( texture.normal, right, up );
	for ( int i = 0; i < num; i++ ) {
		middle[0] += (double)face.st[i].x / num;
		middle[1] += (double)face.st[i].y / num;
	}
	for ( int i = 0; i < num; i++ ) {
		const idVec3 &	vertex = mesh.GetLocalVertex( face.verts[i] );
		const double	d[3] = { vertex.x - texture.point[0], vertex.y - texture.point[1], vertex.z - texture.point[2] };
		const double	x = Dot( d, right );
		const double	y = Dot( d, up );

		xx += x * x;
		xy += x * y;
		yy += y * y;
		for ( int j = 0; j < 2; j++ ) {
			sums[j][0] += x * ( face.st[i][j] - middle[j] );
			sums[j][1] += y * ( face.st[i][j] - middle[j] );
		}
	}
	const double det = xx * yy - xy * xy;
	if ( fabs( det ) < TEXTURE_SMALL ) {
		return false;
	}
	for ( int i = 0; i < 2; i++ ) {
		const double x = ( sums[i][0] * yy - sums[i][1] * xy ) / det;
		const double y = ( sums[i][1] * xx - sums[i][0] * xy ) / det;
		for ( int j = 0; j < 3; j++ ) {
			texture.axis[i][j] = right[j] * x + up[j] * y;
		}
		texture.offset[i] = middle[i] - Dot( texture.axis[i], texture.point );
	}
	return IsUsable( texture );
}

/*
================
SetFaceTexture

With another texture in old, a face with coordinates keeps them and only gets what is different
================
*/
static void SetFaceTexture( idMapMesh &mesh, int faceNum, const faceTexture_t &texture, const faceTexture_t *old ) {
	mapMeshFace_t &face = mesh.EditFace( faceNum );

	if ( face.unwrapped && old ) {
		double	a[3], b[3], matrix[2][2], move[2];

		// the new axes as a sum of the old ones, along the face
		OnPlane( old->axis[0], old->normal, a );
		OnPlane( old->axis[1], old->normal, b );
		const double aa = Dot( a, a ), ab = Dot( a, b ), bb = Dot( b, b );
		const double det = aa * bb - ab * ab;
		for ( int i = 0; i < 2; i++ ) {
			const double ta = Dot( texture.axis[i], a );
			const double tb = Dot( texture.axis[i], b );
			matrix[i][0] = ( ta * bb - tb * ab ) / det;
			matrix[i][1] = ( tb * aa - ta * ab ) / det;
			move[i] = TextureAt( texture, i, old->point ) - matrix[i][0] * TextureAt( *old, 0, old->point ) - matrix[i][1] * TextureAt( *old, 1, old->point );
		}
		for ( int i = 0; i < face.st.Num(); i++ ) {
			const double s = face.st[i].x;
			const double t = face.st[i].y;
			for ( int j = 0; j < 2; j++ ) {
				face.st[i][j] = (float)( matrix[j][0] * s + matrix[j][1] * t + move[j] );
			}
		}
		return;
	}
	face.unwrapped = false;
	face.st.Clear();
	for ( int i = 0; i < 2; i++ ) {
		const double length = sqrt( Dot( texture.axis[i], texture.axis[i] ) );
		for ( int j = 0; j < 3; j++ ) {
			// what is left over from turning
			face.texVec[i][j] = fabs( texture.axis[i][j] ) < length * 1e-7 ? 0.0f : (float)texture.axis[i][j];
		}
		face.texVec[i][3] = fabs( texture.offset[i] ) < 1e-7 ? 0.0f : (float)texture.offset[i];
	}
}

/*
================
WholeOffsets

Textures repeat, so this looks the same and stays small
================
*/
static void WholeOffsets( faceTexture_t &texture ) {
	for ( int i = 0; i < 2; i++ ) {
		texture.offset[i] -= floor( texture.offset[i] + 1e-6 );
	}
}

/*
================
GetValues
================
*/
static void GetValues( const faceTexture_t &texture, double values[NUM_TEXTUREVALUES] ) {
	double	right[3], up[3], along[3];

	for ( int i = 0; i < 2; i++ ) {
		OnPlane( texture.axis[i], texture.normal, along );
		const double size = 1.0 / Max( sqrt( Dot( along, along ) ), TEXTURE_SMALL );
		// moving it to the right makes the coordinates smaller
		const double offset = -texture.offset[i];
		values[ TEXTURE_WIDTH + i ] = size;
		values[ TEXTURE_OFFSET_X + i ] = ( offset - floor( offset + 1e-5 ) ) * size;
	}
	GetWorldBase( texture.normal, right, up );
	values[ TEXTURE_ROTATION ] = atan2( Dot( texture.axis[0], up ), Dot( texture.axis[0], right ) ) * DEGREES;
}

/*
================
SetRotation

In degrees, counter-clockwise around a point
================
*/
static void SetRotation( faceTexture_t &texture, const double point[3], double degrees ) {
	double			values[NUM_TEXTUREVALUES];
	double			s, c;

	GetValues( texture, values );
	const double	turn = degrees - values[ TEXTURE_ROTATION ];
	const double	quarters = turn / 90.0;
	const double	whole = floor( quarters + 0.5 );

	if ( fabs( quarters - whole ) < 1e-6 ) {
		static const double sines[4] = { 0.0, 1.0, 0.0, -1.0 };
		const int quarter = (int)( whole - floor( whole / 4.0 ) * 4.0 );
		s = sines[ quarter & 3 ];
		c = sines[ ( quarter + 1 ) & 3 ];
	} else {
		s = sin( turn / DEGREES );
		c = cos( turn / DEGREES );
	}
	TurnTexture( texture, point, texture.normal, s, c );
}

/*
================
ContinueTexture

Folds a texture over to a face with another normal. The hinge is the edge between them, two points, or NULL if they have none.
Then it's the line where the planes of the faces meet
================
*/
static void ContinueTexture( faceTexture_t &texture, const double normal[3], const double point[3], const double (*hinge)[3] ) {
	double			axis[3], onLine[3];
	const double	c = Dot( texture.normal, normal );

	Cross( texture.normal, normal, axis );
	const double	s = Normalize( axis );
	if ( hinge ) {
		for ( int i = 0; i < 3; i++ ) {
			onLine[i] = hinge[0][i];
		}
	} else if ( s > 0.0001 ) {
		const double d1 = Dot( texture.normal, texture.point );
		const double d2 = Dot( normal, point );
		for ( int i = 0; i < 3; i++ ) {
			onLine[i] = ( texture.normal[i] * ( d1 - d2 * c ) + normal[i] * ( d2 - d1 * c ) ) / ( s * s );
		}
	}
	if ( s > 0.0001 ) {
		TurnTexture( texture, onLine, axis, s, c );
	} else if ( c < 0.0 ) {
		// to the other side
		if ( hinge ) {
			for ( int i = 0; i < 3; i++ ) {
				axis[i] = hinge[1][i] - hinge[0][i];
			}
			Normalize( axis );
		} else {
			double right[3];
			GetFaceBase( normal, right, axis );
			for ( int i = 0; i < 3; i++ ) {
				onLine[i] = point[i];
			}
		}
		TurnTexture( texture, onLine, axis, 0.0, -1.0 );
	}
	for ( int i = 0; i < 3; i++ ) {
		texture.normal[i] = normal[i];
		texture.point[i] = point[i];
	}
}

/*
================
idEngineLevelLocal::AlignToWorld

Like idMapMesh does it for new faces, but where the mesh is in the open file. So this also fits for the meshes of an entity
================
*/
void idEngineLevelLocal::AlignToWorld( const idLevelObject &object, idMapMesh &mesh, int faceNum ) const {
	const levelItem_t *	item = FindItem( &object );
	const idMat3		axis = item ? mesh.GetAxis() * item->axis * instances[ openInstance ].axis.Transpose() : mesh.GetAxis();
	const idVec3		origin = item ? ToFile( mesh.GetOrigin() * item->axis + item->origin ) : mesh.GetOrigin();
	mapMeshFace_t &		face = mesh.EditFace( faceNum );
	idPlane				plane;

	mesh.GetFacePlane( faceNum, plane );
	// that is in the entity, so go back to the mesh first
	const idVec3		normal = plane.Normal() * mesh.GetAxis().Transpose() * axis;
	const float			x = idMath::Fabs( normal.x );
	const float			y = idMath::Fabs( normal.y );
	const float			z = idMath::Fabs( normal.z );
	const bool			isFloor = ( z >= x && z >= y );
	faceTexture_t		texture;

	memset( &texture, 0, sizeof( texture ) );
	idVec3				axes[2] = { vec3_origin, vec3_origin };
	axes[0][ ( isFloor || y >= x ) ? 0 : 1 ] = 1.0f / DEFAULT_SIZE;
	axes[1][ isFloor ? 1 : 2 ] = -1.0f / DEFAULT_SIZE;
	for ( int i = 0; i < 2; i++ ) {
		texture.offset[i] = axes[i] * origin;
		axes[i] *= axis.Transpose();
		for ( int j = 0; j < 3; j++ ) {
			texture.axis[i][j] = axes[i][j];
		}
	}
	WholeOffsets( texture );
	face.unwrapped = false;
	SetFaceTexture( mesh, faceNum, texture, NULL );
}

/*
================
idEngineLevelLocal::GetTexture
================
*/
bool idEngineLevelLocal::GetTexture( levelTexture_t &texture ) {
	faceTexture_t	face;
	double			values[NUM_TEXTUREVALUES] = { DEFAULT_SIZE, DEFAULT_SIZE, 0.0, 0.0, 0.0 };

	if ( selection.Num() == 0 || selection[0].kind != SELECT_FACES ) {
		return false;
	}
	const idMapMesh &mesh = *selection[0].object->mesh;
	texture.material = mesh.GetMaterial( mesh.GetFace( selection[0].a ).material );
	if ( GetFaceTexture( mesh, selection[0].a, face ) ) {
		GetValues( face, values );
	}
	for ( int i = 0; i < NUM_TEXTUREVALUES; i++ ) {
		texture.values[i] = (float)values[i];
	}
	return true;
}

/*
================
idEngineLevelLocal::HasMaterial

Drawing a face with a missing material makes one, which is implicit
================
*/
bool idEngineLevelLocal::HasMaterial( const char *material ) {
	const idDecl *decl = declManager->FindType( idMaterial::DeclType(), material, false );
	return decl && !decl->IsImplicit();
}

/*
================
idEngineLevelLocal::CheckMaterial
================
*/
bool idEngineLevelLocal::CheckMaterial( const char *material ) {
	if ( !material[0] ) {
		error = "Choose a material first.";
		return false;
	}
	if ( !HasMaterial( material ) ) {
		error = va( "The project has no material with the name %s.", material );
		return false;
	}
	return true;
}

/*
================
SetWholeMaterial

A mesh that had only one material still fits to its shape
================
*/
static void SetWholeMaterial( idMapMesh &mesh, const char *material ) {
	const int index = mesh.GetFace( 0 ).material;

	for ( int i = 0; i < mesh.GetNumFaces(); i++ ) {
		if ( mesh.GetFace( i ).material != index ) {
			mesh.EditFace( i ).material = index;
			mesh.SetShape( "" );
		}
	}
	mesh.SetMaterial( index, material );
	mesh.RemoveUnusedMaterials();
}

/*
================
idEngineLevelLocal::SetMaterial
================
*/
bool idEngineLevelLocal::SetMaterial( const char *material, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	const idStr				name = material;
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	bool					found = false;
	bool					changed = false;

	CancelMove();
	error = "";
	if ( !CheckMaterial( name ) ) {
		return false;
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < file.objects.Num(); i++ ) {
		idLevelObject &	object = *file.objects[i];
		idList<int>		faces;
		bool			isWhole = false;

		if ( object.type != LEVELOBJECT_MESH || !object.mesh ) {
			continue;
		}
		for ( int j = 0; j < selection.Num(); j++ ) {
			if ( selection[j].kind == SELECT_FACES && selection[j].object == &object ) {
				faces.Append( selection[j].a );
			} else if ( selection[j].kind >= SELECT_MESHES && ( selection[j].object == &object || selection[j].object == object.parent ) ) {
				isWhole = true;
			}
		}
		if ( !isWhole && faces.Num() == 0 ) {
			continue;
		}
		found = true;
		idMapMesh mesh( *object.mesh );
		if ( isWhole || faces.Num() == mesh.GetNumFaces() ) {
			SetWholeMaterial( mesh, name );
		} else {
			const int index = mesh.FindMaterial( name );
			bool isNew = false;
			for ( int j = 0; j < faces.Num(); j++ ) {
				isNew |= ( mesh.GetFace( faces[j] ).material != index );
				mesh.EditFace( faces[j] ).material = index;
			}
			if ( !isNew ) {
				continue;
			}
			mesh.RemoveUnusedMaterials();
			mesh.SetShape( "" );
		}
		changed |= AddMeshEdit( edits, file, object, mesh );
	}
	if ( !found ) {
		error = "Select faces or meshes to put the material on.";
	}
	return changed && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
idEngineLevelLocal::SetTextureValue
================
*/
bool idEngineLevelLocal::SetTextureValue( int which, float value, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idList<int>				faces;
	bool					changed = false;

	CancelMove();
	error = "";
	if ( mode != SELECT_FACES || selection.Num() == 0 ) {
		error = "Select faces first.";
		return false;
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < selection.Num(); i++ ) {
		idLevelObject *	object;
		idBounds		bounds;

		if ( !GetSelectedParts( i, object, faces ) ) {
			continue;
		}
		idMapMesh mesh( *object->mesh );
		// faces beside each other are turned together
		bounds.Clear();
		for ( int j = 0; j < faces.Num(); j++ ) {
			const mapMeshFace_t &face = mesh.GetFace( faces[j] );
			for ( int k = 0; k < face.verts.Num(); k++ ) {
				bounds.AddPoint( mesh.GetLocalVertex( face.verts[k] ) );
			}
		}
		const idVec3	center = bounds.GetCenter();
		const double	middle[3] = { center.x, center.y, center.z };

		for ( int j = 0; j < faces.Num(); j++ ) {
			faceTexture_t	old;
			double			values[NUM_TEXTUREVALUES], offset[3], point[3];

			if ( !GetFaceTexture( mesh, faces[j], old ) ) {
				AlignToWorld( *object, mesh, faces[j] );
				if ( !GetFaceTexture( mesh, faces[j], old ) ) {
					continue;
				}
			}
			faceTexture_t texture = old;
			GetValues( old, values );
			if ( which == TEXTURE_WIDTH || which == TEXTURE_HEIGHT ) {
				const int		side = which - TEXTURE_WIDTH;
				const double	scale = values[ which ] / Max( value, 0.001f );
				for ( int k = 0; k < 3; k++ ) {
					texture.axis[ side ][k] *= scale;
				}
				// the offset has the same distance then
				texture.offset[ side ] = -values[ TEXTURE_OFFSET_X + side ] / Max( value, 0.001f );
			} else if ( which == TEXTURE_ROTATION ) {
				for ( int k = 0; k < 3; k++ ) {
					offset[k] = middle[k] - old.point[k];
				}
				OnPlane( offset, old.normal, point );
				for ( int k = 0; k < 3; k++ ) {
					point[k] += old.point[k];
				}
				SetRotation( texture, point, value );
			} else {
				const int side = which - TEXTURE_OFFSET_X;
				texture.offset[ side ] = -value / values[ TEXTURE_WIDTH + side ];
			}
			WholeOffsets( texture );
			SetFaceTexture( mesh, faces[j], texture, &old );
		}
		mesh.SetShape( "" );
		changed |= AddMeshEdit( edits, file, *object, mesh );
	}
	return changed && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
================
FindSharedEdge

Two corners that follow each other in one face, and the other way around in the other
================
*/
static bool FindSharedEdge( const idMapMesh &mesh, int face1, int face2, double hinge[2][3] ) {
	const idList<int> &	a = mesh.GetFace( face1 ).verts;
	const idList<int> &	b = mesh.GetFace( face2 ).verts;

	for ( int i = 0; i < a.Num(); i++ ) {
		const int next = a[ ( i + 1 ) % a.Num() ];
		for ( int j = 0; j < b.Num(); j++ ) {
			if ( b[j] == next && b[ ( j + 1 ) % b.Num() ] == a[i] ) {
				for ( int k = 0; k < 3; k++ ) {
					hinge[0][k] = mesh.GetLocalVertex( a[i] )[k];
					hinge[1][k] = mesh.GetLocalVertex( next )[k];
				}
				return true;
			}
		}
	}
	return false;
}

/*
================
idEngineLevelLocal::UseTextureTool
================
*/
bool idEngineLevelLocal::UseTextureTool( levelTextureTool_t tool, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	idList<int>				faces;
	bool					changed = false;
	bool					anyContinued = false;

	CancelMove();
	error = "";
	if ( mode != SELECT_FACES || selection.Num() == 0 ) {
		error = "Select faces first.";
		return false;
	}
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	for ( int i = 0; i < selection.Num(); i++ ) {
		idLevelObject *	object;

		if ( !GetSelectedParts( i, object, faces ) ) {
			continue;
		}
		idMapMesh mesh( *object->mesh );
		for ( int j = 0; j < faces.Num() && tool != TEXTURETOOL_CONTINUE; j++ ) {
			const mapMeshFace_t &	face = mesh.GetFace( faces[j] );
			faceTexture_t			old;
			double					values[NUM_TEXTUREVALUES] = { DEFAULT_SIZE, DEFAULT_SIZE, 0.0, 0.0, 0.0 };
			double					lowest[2] = { 0.0, 0.0 }, highest[2] = { 0.0, 0.0 };

			const bool isUsable = GetFaceTexture( mesh, faces[j], old );
			if ( tool == TEXTURETOOL_WORLD || !isUsable ) {
				AlignToWorld( *object, mesh, faces[j] );
				if ( tool == TEXTURETOOL_WORLD || !GetFaceTexture( mesh, faces[j], old ) ) {
					continue;
				}
			}
			faceTexture_t texture = old;
			if ( tool == TEXTURETOOL_FACE ) {
				// upright in the world, with the same size
				const levelItem_t *	item = FindItem( object );
				const idMat3		axis = item ? mesh.GetAxis() * item->axis * instances[ openInstance ].axis.Transpose() : mesh.GetAxis();
				const idVec3		normal = idVec3( old.normal[0], old.normal[1], old.normal[2] ) * axis;
				const double		worldNormal[3] = { normal.x, normal.y, normal.z };
				double				base[2][3];

				GetValues( old, values );
				GetFaceBase( worldNormal, base[0], base[1] );
				for ( int k = 0; k < 2; k++ ) {
					const idVec3 local = idVec3( base[k][0], base[k][1], base[k][2] ) * axis.Transpose();
					for ( int l = 0; l < 3; l++ ) {
						texture.axis[k][l] = local[l] * ( k ? -1.0 : 1.0 ) / values[ TEXTURE_WIDTH + k ];
					}
					texture.offset[k] = 0.0;
				}
			}
			for ( int k = 0; k < face.verts.Num(); k++ ) {
				const idVec3 &	vertex = mesh.GetLocalVertex( face.verts[k] );
				const double	point[3] = { vertex.x, vertex.y, vertex.z };
				for ( int l = 0; l < 2; l++ ) {
					const double at = tool == TEXTURETOOL_FIT && face.unwrapped ? face.st[k][l] : TextureAt( texture, l, point );
					lowest[l] = k ? Min( lowest[l], at ) : at;
					highest[l] = k ? Max( highest[l], at ) : at;
				}
			}
			for ( int k = 0; k < 2; k++ ) {
				const double size = tool == TEXTURETOOL_FIT ? Max( highest[k] - lowest[k], TEXTURE_SMALL ) : 1.0;
				texture.offset[k] = ( texture.offset[k] - lowest[k] ) / size;
				for ( int l = 0; l < 3; l++ ) {
					texture.axis[k][l] /= size;
				}
			}
			SetFaceTexture( mesh, faces[j], texture, tool == TEXTURETOOL_FIT ? &old : NULL );
		}

		// from one face to those beside it, then from these to the next ones
		idList<int> done;
		done.Append( faces[0] );
		for ( int j = 0; j < done.Num() && tool == TEXTURETOOL_CONTINUE; j++ ) {
			faceTexture_t	from, to;
			double			hinge[2][3];

			if ( !GetFaceTexture( mesh, done[j], from ) ) {
				continue;
			}
			for ( int k = 0; k < faces.Num(); k++ ) {
				if ( done.FindIndex( faces[k] ) != -1 || !FindSharedEdge( mesh, done[j], faces[k], hinge ) ) {
					continue;
				}
				done.Append( faces[k] );
				GetFaceTexture( mesh, faces[k], to );
				if ( Dot( to.normal, to.normal ) < 0.5 ) {
					continue;
				}
				faceTexture_t texture = from;
				ContinueTexture( texture, to.normal, to.point, hinge );
				WholeOffsets( texture );
				SetFaceTexture( mesh, faces[k], texture, NULL );
				anyContinued = true;
			}
		}
		mesh.SetShape( "" );
		changed |= AddMeshEdit( edits, file, *object, mesh );
	}
	if ( tool == TEXTURETOOL_CONTINUE && !anyContinued ) {
		error = "Select a face first, and then others beside it that its texture should go on to.";
		return false;
	}
	return changed && VisitEdits( edits, instances[ openInstance ].file, visitor );
}

/*
===============================================================================

	Painting

===============================================================================
*/

/*
================
idEngineLevelLocal::SetPainting
================
*/
void idEngineLevelLocal::SetPainting( bool enable ) {
	CancelMove();
	painting = enable;
	hover.SetNum( 0, false );
}

/*
================
idEngineLevelLocal::FindFace

The face under the mouse, whatever can be selected right now
================
*/
bool idEngineLevelLocal::FindFace( const levelView_t &view, float x, float y, levelElement_t &element ) {
	const selectMode_t	oldMode = mode;
	idList<levelHit_t>	hits;
	bool				inPrefab;

	mode = SELECT_FACES;
	Pick( view, x, y, hits, inPrefab );
	mode = oldMode;
	if ( hits.Num() == 0 ) {
		error = inPrefab ? "This is in a prefab. Enter that first." : "There is no face here.";
		return false;
	}
	element = hits[0].element;
	return true;
}

/*
================
idEngineLevelLocal::WorldTexture

One that can't be used becomes one that is aligned to the world
================
*/
faceTexture_t idEngineLevelLocal::WorldTexture( const levelElement_t &element ) const {
	const levelItem_t *	item = FindItem( element.object );
	idMapMesh			mesh( *element.object->mesh );
	const idMat3		axis = mesh.GetAxis() * item->axis;
	const idVec3		origin = mesh.GetOrigin() * item->axis + item->origin;
	faceTexture_t		local, world;

	memset( &local, 0, sizeof( local ) );
	if ( !GetFaceTexture( mesh, element.a, local ) ) {
		AlignToWorld( *element.object, mesh, element.a );
		GetFaceTexture( mesh, element.a, local );
	}
	for ( int i = 0; i < 3; i++ ) {
		world.axis[0][i] = world.axis[1][i] = world.normal[i] = 0.0;
		world.point[i] = origin[i];
		for ( int j = 0; j < 3; j++ ) {
			world.axis[0][i] += local.axis[0][j] * axis[j][i];
			world.axis[1][i] += local.axis[1][j] * axis[j][i];
			world.normal[i] += local.normal[j] * axis[j][i];
			world.point[i] += local.point[j] * axis[j][i];
		}
	}
	for ( int i = 0; i < 2; i++ ) {
		world.offset[i] = TextureAt( local, i, local.point ) - Dot( world.axis[i], world.point );
	}
	return world;
}

/*
================
idEngineLevelLocal::SetPaintSource
================
*/
void idEngineLevelLocal::SetPaintSource( const levelElement_t &element, const faceTexture_t &texture ) {
	const levelItem_t *		item = FindItem( element.object );
	const idMapMesh &		mesh = *element.object->mesh;
	const mapMeshFace_t &	face = mesh.GetFace( element.a );

	paintTexture = texture;
	paintVerts.SetNum( 0, false );
	for ( int i = 0; i < face.verts.Num(); i++ ) {
		paintVerts.Append( mesh.GetVertex( face.verts[i] ) * item->axis + item->origin );
	}
}

/*
================
idEngineLevelLocal::PickMaterial
================
*/
const char *idEngineLevelLocal::PickMaterial( const levelView_t &view, float x, float y ) {
	levelElement_t element;

	error = "";
	if ( !FindFace( view, x, y, element ) ) {
		return "";
	}
	const idMapMesh &mesh = *element.object->mesh;
	SetPaintSource( element, WorldTexture( element ) );
	paintMaterial = mesh.GetMaterial( mesh.GetFace( element.a ).material );
	return paintMaterial;
}

/*
================
idEngineLevelLocal::Paint
================
*/
bool idEngineLevelLocal::Paint( const levelView_t &view, float x, float y, levelPaint_t paint, const char *material, idLevelEditVisitor &visitor ) {
	const levelFile_t &		file = *files[ instances[ openInstance ].file ];
	const idStr				name = material;
	idList<levelTextEdit_t>	edits;
	idHashIndex				hash;
	idStrList				ids;
	levelElement_t			element;

	CancelMove();
	error = "";
	if ( !CheckMaterial( name ) || !FindFace( view, x, y, element ) ) {
		return false;
	}
	if ( paint == PAINT_CONTINUE && paintVerts.Num() == 0 ) {
		error = "Paint a face first, or pick one with Ctrl and a click. Then its texture can go on from there.";
		return false;
	}
	idLevelObject &	object = *element.object;
	idMapMesh		mesh( *object.mesh );
	faceTexture_t	texture = WorldTexture( element );

	if ( paint == PAINT_MESH ) {
		SetWholeMaterial( mesh, name );
	} else {
		mesh.EditFace( element.a ).material = mesh.FindMaterial( name );
		mesh.RemoveUnusedMaterials();
		mesh.SetShape( "" );
	}
	if ( paint == PAINT_CONTINUE ) {
		const levelItem_t *		item = FindItem( &object );
		const idMat3			axis = mesh.GetAxis() * item->axis;
		const idVec3			origin = mesh.GetOrigin() * item->axis + item->origin;
		const mapMeshFace_t &	face = mesh.GetFace( element.a );
		double					hinge[2][3];
		bool					hasHinge = false;
		faceTexture_t			local;

		for ( int i = 0; i < face.verts.Num() && !hasHinge; i++ ) {
			const idVec3 a = mesh.GetVertex( face.verts[i] ) * item->axis + item->origin;
			const idVec3 b = mesh.GetVertex( face.verts[ ( i + 1 ) % face.verts.Num() ] ) * item->axis + item->origin;
			for ( int j = 0; j < paintVerts.Num() && !hasHinge; j++ ) {
				hasHinge = ( paintVerts[j].Compare( b, SAME_CORNER ) && paintVerts[ ( j + 1 ) % paintVerts.Num() ].Compare( a, SAME_CORNER ) );
			}
			for ( int j = 0; j < 3 && hasHinge; j++ ) {
				hinge[0][j] = a[j];
				hinge[1][j] = b[j];
			}
		}
		const faceTexture_t target = texture;
		texture = paintTexture;
		ContinueTexture( texture, target.normal, target.point, hasHinge ? hinge : NULL );
		memset( &local, 0, sizeof( local ) );
		for ( int i = 0; i < 2; i++ ) {
			const double from[3] = { origin.x, origin.y, origin.z };
			local.offset[i] = TextureAt( texture, i, from );
			for ( int j = 0; j < 3; j++ ) {
				const double row[3] = { axis[j][0], axis[j][1], axis[j][2] };
				local.axis[i][j] = Dot( texture.axis[i], row );
			}
		}
		WholeOffsets( local );
		SetFaceTexture( mesh, element.a, local, NULL );
	}
	// also if nothing changes, so that a face can be passed on the way
	SetPaintSource( element, texture );
	AddIdEdits( edits, file.text, *file.block, hash, ids );
	return AddMeshEdit( edits, file, object, mesh ) && VisitEdits( edits, instances[ openInstance ].file, visitor );
}
