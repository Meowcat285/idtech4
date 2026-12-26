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

#ifndef __GLTF_H__
#define __GLTF_H__

#include "idlib/math/Matrix.h"
#include "idlib/math/Quat.h"
#include "idlib/bv/Bounds.h"
#include "idlib/containers/List.h"
#include "idlib/containers/StrList.h"
#include "idlib/Str.h"

/*
===============================================================================

	glTF 2.0 reader, for both .gltf and .glb files.

	Everything is converted to engine conventions on loading:

	- glTF is Y up and faces +Z, the engine is Z up and faces +X. Both are
	  right handed, so the axes are only renamed: ( x, y, z ) becomes ( z, x, y ).
	- glTF is in meters, engine units are inches.
	- glTF triangles are counter clockwise, engine triangles are clockwise.

	This is shared by the renderer, which loads the meshes, and the game code,
	which loads the animations.

===============================================================================
*/

#define GLTF_EXT				"gltf"
#define GLTF_BINARY_EXT			"glb"

// separates the file name from the animation name, as in "models/imp/imp.glb:walk"
#define GLTF_ANIM_SEPARATOR		':'

const float GLTF_UNITS_PER_METER	= 39.3700787f;

// translation, rotation and scale of a node, still in glTF conventions
typedef struct gltfTransform_s {
	idVec3						translation;
	idQuat						rotation;
	idVec3						scale;
} gltfTransform_t;

class idGLTFNode {
public:
								idGLTFNode();

	idStr						name;
	int							parent;				// -1 for root nodes
	idList<int>					children;
	int							mesh;				// -1 if the node has no mesh
	int							skin;				// -1 if the mesh is not skinned
	int							camera;				// -1 if the node has no camera
	bool						inScene;			// part of the scene that is loaded
	bool						hasMatrix;			// uses the matrix instead of the transform
	idMat4						matrix;				// in glTF conventions
	gltfTransform_t				transform;
	idList<int>					cuts;				// custom property of cameras, the first frame after each cut
};

class idGLTFPrimitive {
public:
								idGLTFPrimitive();

	int							mode;
	int							material;			// -1 if there is no material
	int							indices;			// this and the following are accessors, -1 if not present
	int							position;
	int							normal;
	int							texCoord;
	int							color;
	int							joints[2];
	int							weights[2];
};

class idGLTFMesh {
public:
	idStr						name;
	idList<idGLTFPrimitive>		primitives;
};

class idGLTFSkin {
public:
	idList<int>					joints;				// nodes
	int							inverseBindMatrices;// accessor or -1
};

typedef enum {
	GLTF_PATH_TRANSLATION,
	GLTF_PATH_ROTATION,
	GLTF_PATH_SCALE,
	GLTF_PATH_FOV						// vertical field of view of a camera
} gltfPath_t;

typedef enum {
	GLTF_LERP_LINEAR,
	GLTF_LERP_STEP,
	GLTF_LERP_CUBICSPLINE
} gltfLerp_t;

class idGLTFChannel {
public:
	int							node;				// or the camera for GLTF_PATH_FOV
	gltfPath_t					path;
	gltfLerp_t					lerp;
	int							input;				// accessor with the key times
	int							output;				// accessor with the key values
	idList<float>				times;				// these are empty until LoadAnimation is called
	idList<float>				values;
};

class idGLTFAnimation {
public:
								idGLTFAnimation() { loaded = false; }

	idStr						name;
	bool						loaded;
	idList<idGLTFChannel>		channels;
};

// the vertexes and triangles of one primitive, in engine conventions but without the node transform
class idGLTFGeometry {
public:
	idList<idVec3>				xyz;
	idList<idVec3>				normals;			// empty if the file has none
	idList<idVec2>				st;					// empty if the file has none
	idList<byte>				colors;				// four for every vertex, empty if the file has none
	int							numInfluences;		// number of joints and weights for every vertex, 0 if not skinned
	idList<int>					joints;				// indexes into the joints of the skin
	idList<float>				weights;
	idList<int>					indexes;
};

class idGLTF {
public:
								idGLTF();
								~idGLTF();

								// returns true for .gltf and .glb file names
	static bool					IsGLTFName( const char *fileName );

								// Returns true if the file has skinned meshes.
								// Doesn't load any external buffers and doesn't print warnings.
	static bool					HasSkeleton( const char *fileName );

								// prints a warning and returns false if the file can't be used
	bool						LoadFile( const char *fileName, bool loadBuffers = true );
	void						Clear( void );

	const char *				Name( void ) const { return name; }
	ID_TIME_T					Timestamp( void ) const { return timeStamp; }

	const idList<idGLTFNode> &	Nodes( void ) const { return nodes; }
	const idList<idGLTFMesh> &	Meshes( void ) const { return meshes; }
	const idList<idGLTFSkin> &	Skins( void ) const { return skins; }

								// Returns the node of the camera that is moved by the animation, or the first
								// camera of the scene if anim is -1 or doesn't move any. Returns -1 if there is none.
	int							FindCamera( int anim ) const;
								// vertical field of view in radians, anim can be -1
	float						GetCameraFov( int node, int anim, float time ) const;
								// Returns true if anything that affects the camera jumps to another
								// value between the two times, instead of moving there.
	bool						IsCameraCut( int node, int anim, float from, float to ) const;

								// returns an empty string if there is no material
	const char *				MaterialName( int material ) const;

								// returns false if the primitive has no usable triangles
	bool						ReadGeometry( const idGLTFPrimitive &primitive, idGLTFGeometry &geometry ) const;
	bool						ReadInverseBindMatrices( const idGLTFSkin &skin, idList<idMat4> &matrices ) const;

								// matrices that transform from each node to the model, in engine conventions
	void						GetNodeMatrices( idList<idMat4> &matrices ) const;
	void						GetNodeMatrices( const idList<gltfTransform_t> &transforms, idList<idMat4> &matrices ) const;

	int							NumAnimations( void ) const { return animations.Num(); }
	const char *				AnimationName( int anim ) const { return animations[ anim ].name; }
								// returns -1 if there is no animation with this name
	int							FindAnimation( const char *animName ) const;
								// has to be called before the animation can be sampled
	bool						LoadAnimation( int anim );
								// first and last key time in seconds
	void						GetAnimationRange( int anim, float &start, float &end ) const;
								// the lowest common frame rate at which every key is on a frame
	int							GetAnimationFrameRate( int anim ) const;
								// joints can't change their size in the engine
	bool						AnimatesScale( int anim ) const;
								// transforms of all nodes at the given time
	void						SampleAnimation( int anim, float time, idList<gltfTransform_t> &transforms ) const;

private:
	typedef enum {
		JSON_NULL,
		JSON_BOOL,
		JSON_NUMBER,
		JSON_STRING,
		JSON_ARRAY,
		JSON_OBJECT
	} jsonType_t;

	typedef struct jsonValue_s {
		jsonType_t				type;
		const char *			key;				// only for members of objects
		const char *			string;
		double					number;				// also used for booleans
		int						firstChild;			// -1 if there is none
		int						next;				// next value in the same array or object, -1 for the last one
		int						numChildren;
	} jsonValue_t;

	typedef struct bufferView_s {
		int						buffer;
		int						byteOffset;
		int						byteLength;
		int						byteStride;
	} bufferView_t;

	typedef struct accessor_s {
		int						bufferView;			// -1 if all values are zero
		int						byteOffset;
		int						componentType;
		int						numComponents;
		int						count;
		bool					normalized;
		int						sparseCount;		// 0 if not sparse
		int						sparseIndicesView;
		int						sparseIndicesOffset;
		int						sparseIndicesType;
		int						sparseValuesView;
		int						sparseValuesOffset;
	} accessor_t;

	typedef struct buffer_s {
		const byte *			data;
		int						length;
		void *					file;				// allocated by the file system
		byte *					decoded;			// allocated for embedded base64 data
	} buffer_t;

	idStr						name;
	ID_TIME_T					timeStamp;
	bool						silent;				// don't print warnings
	void *						fileBuffer;
	idList<jsonValue_t>			json;				// only valid while loading
	idList<buffer_t>			buffers;
	idList<bufferView_t>		bufferViews;
	idList<accessor_t>			accessors;
	idList<idGLTFNode>			nodes;
	idList<idGLTFMesh>			meshes;
	idList<idGLTFSkin>			skins;
	idList<idGLTFAnimation>		animations;
	idList<float>				cameras;			// vertical field of view in radians, 0 if not a perspective camera
	idStrList					materials;

								idGLTF( const idGLTF & );			// not copyable
	void						operator=( const idGLTF & );

	bool						Fail( const char *fmt, ... ) const id_attribute((format(printf,2,3)));

	// JSON
	bool						ParseJSON( char *text );
	int							ParseJSONValue( char *&p, int depth );
	char *						ParseJSONString( char *&p );
	int							AllocJSONValue( jsonType_t type );
	int							FindMember( int object, const char *key ) const;
	int							FirstElement( int object, const char *key ) const;
	int							NumElements( int object, const char *key ) const;
	int							GetInt( int object, const char *key, int defaultValue ) const;
	float						GetFloat( int value ) const;
	const char *				GetString( int object, const char *key, const char *defaultValue ) const;

	// document
	bool						ParseDocument( const byte *binaryChunk, int binaryLength, bool loadBuffers );
	bool						ParseBuffers( const byte *binaryChunk, int binaryLength );
	bool						ParseAccessors( void );
	bool						ParseMeshes( void );
	void						ParseCameras( void );
	bool						ParseNodes( void );
	bool						ParseSkins( void );
	bool						ParseAnimations( void );
	bool						LinkNodes( void );
	bool						AffectsNode( const idGLTFChannel &channel, int node ) const;

	// accessors
	const byte *				GetElements( int view, int byteOffset, int elementSize, int count, int &stride ) const;
	bool						ReadAccessor( int index, idList<double> &values, int &numComponents ) const;
	bool						ReadFloats( int index, int numComponents, idList<float> &values ) const;
	bool						ReadInts( int index, int numComponents, idList<int> &values ) const;
};

/*
===============================================================================

	The joints of a glTF file.

	The engine wants a single root joint that carries the movement of the whole
	model. If the only root joint of the skins is called "origin" or "root" it is
	used for that, otherwise a joint called "origin" that never moves is added.

	Siblings are sorted by name, so files that were exported from the same rig
	have their joints in the same order.

===============================================================================
*/

typedef struct gltfJoint_s {
	idStr						name;
	int							node;				// -1 for an added origin
	int							parent;				// -1 for the root
} gltfJoint_t;

typedef struct gltfWeight_s {
	int							joint;
	float						weight;
	idVec3						offset;				// position of the vertex relative to the joint
} gltfWeight_t;

class idGLTFSkinnedMesh {
public:
	idStr						material;
	idList<idVec2>				st;
	idList<int>					firstWeight;		// for every vertex, with one more at the end
	idList<gltfWeight_t>		weights;
	idList<int>					indexes;
};

class idGLTFSkeleton {
public:
								// returns false if the file has no skins
	bool						Init( const idGLTF &gltf );

	const idList<gltfJoint_t> &	Joints( void ) const { return joints; }

								// position and rotation of the joints relative to the model
	void						GetPose( const idList<idMat4> &nodeMatrices, idList<idMat3> &axis, idList<idVec3> &origin ) const;

								// all meshes of the scene, meshes without a skin follow the joint they are attached to
	bool						BuildMeshes( const idGLTF &gltf, idList<idGLTFSkinnedMesh> &skinnedMeshes ) const;

private:
	idList<gltfJoint_t>			joints;
	idList<int>					nodeJoints;			// joint for every node or -1

	void						AddJoints_r( const idGLTF &gltf, const idList<bool> &isJoint, int node, int parentJoint );
};

#endif /* !__GLTF_H__ */
