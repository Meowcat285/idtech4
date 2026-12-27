#!/usr/bin/env python3
"""
Makes the model of the ragdoll in the physics test, a figure of boxes. The result is checked in, so this is only needed
to change it:

	python3 samples/physics/source/make_ragdoll.py

The bodies and joints for the physics are in content/def/physics_ragdoll.def.
"""

import base64
import json
import os
import struct

MODEL = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "content", "models", "ragdoll.gltf" )

ORANGE	= "textures/dev/orange"
GREEN	= "textures/dev/green"

# in the engine's units, x is forward, y is left and z is up
# name: ( parent, position of the joint, corners of the box, material )
JOINTS = {
	"origin":		( None,			( 0, 0, 0 ),	None, None ),
	"pelvis":		( "origin",		( 0, 0, 36 ),	( ( -4, -6, 33 ), ( 4, 6, 41 ) ), GREEN ),
	"chest":		( "pelvis",		( 0, 0, 42 ),	( ( -4.5, -7, 42 ), ( 4.5, 7, 58 ) ), ORANGE ),
	"head":			( "chest",		( 0, 0, 60 ),	( ( -4, -3.5, 61 ), ( 5, 3.5, 71 ) ), GREEN ),
	"upperarm_l":	( "chest",		( 0, 8, 56 ),	( ( -2, 9, 54 ), ( 2, 19, 58 ) ), GREEN ),
	"lowerarm_l":	( "upperarm_l",	( 0, 20, 56 ),	( ( -1.5, 21, 54.5 ), ( 1.5, 34, 57.5 ) ), ORANGE ),
	"upperarm_r":	( "chest",		( 0, -8, 56 ),	( ( -2, -19, 54 ), ( 2, -9, 58 ) ), GREEN ),
	"lowerarm_r":	( "upperarm_r",	( 0, -20, 56 ),	( ( -1.5, -34, 54.5 ), ( 1.5, -21, 57.5 ) ), ORANGE ),
	"upperleg_l":	( "pelvis",		( 0, 3.5, 33 ),	( ( -2.5, 1, 19 ), ( 2.5, 6, 32 ) ), ORANGE ),
	"lowerleg_l":	( "upperleg_l",	( 0, 3.5, 18 ),	( ( -2, 1.5, 0 ), ( 2, 5.5, 17 ) ), GREEN ),
	"upperleg_r":	( "pelvis",		( 0, -3.5, 33 ), ( ( -2.5, -6, 19 ), ( 2.5, -1, 32 ) ), ORANGE ),
	"lowerleg_r":	( "upperleg_r",	( 0, -3.5, 18 ), ( ( -2, -5.5, 0 ), ( 2, -1.5, 17 ) ), GREEN ),
}


def ToGltf( v ):
	"""up is y and forward is z there, in meters"""
	return [ v[ 1 ] * 0.0254, v[ 2 ] * 0.0254, v[ 0 ] * 0.0254 ]


class Buffer:
	def __init__( self ):
		self.data = b""
		self.views = []
		self.accessors = []

	def Add( self, values, code, component, kind, **more ):
		start = len( self.data )
		for value in values:
			self.data += struct.pack( "<%d%s" % ( len( value ), code ), *value )
		self.views.append( { "buffer": 0, "byteOffset": start, "byteLength": len( self.data ) - start } )
		self.data += b"\0" * ( -len( self.data ) % 4 )
		self.accessors.append( { "bufferView": len( self.views ) - 1, "componentType": component, "count": len( values ), "type": kind, **more } )
		return len( self.accessors ) - 1


def MakeModel():
	names = list( JOINTS )
	buffer = Buffer()
	primitives = []

	for i, material in enumerate( ( ORANGE, GREEN ) ):
		positions, normals, coords, joints, indices = [], [], [], [], []
		for joint, ( _, _, box, box_material ) in JOINTS.items():
			if box_material != material:
				continue
			for axis in range( 3 ):
				for side in ( 0, 1 ):
					u, v = ( axis + 1 ) % 3, ( axis + 2 ) % 3
					first = len( positions )
					for a, b in ( ( 0, 0 ), ( 1, 0 ), ( 1, 1 ), ( 0, 1 ) ):
						point = [ 0, 0, 0 ]
						point[ axis ], point[ u ], point[ v ] = box[ side ][ axis ], box[ a ][ u ], box[ b ][ v ]
						normal = [ 0, 0, 0 ]
						normal[ axis ] = 1 if side else -1
						positions.append( ToGltf( point ) )
						normals.append( [ normal[ 1 ], normal[ 2 ], normal[ 0 ] ] )
						coords.append( [ point[ u ] / 32, point[ v ] / 32 ] )
						joints.append( [ names.index( joint ), 0, 0, 0 ] )
					order = ( 0, 1, 2, 0, 2, 3 ) if side else ( 0, 2, 1, 0, 3, 2 )
					indices += [ [ first + k ] for k in order ]
		primitives.append( {
			"attributes": {
				"POSITION": buffer.Add( positions, "f", 5126, "VEC3", min=[ min( c ) for c in zip( *positions ) ], max=[ max( c ) for c in zip( *positions ) ] ),
				"NORMAL": buffer.Add( normals, "f", 5126, "VEC3" ),
				"TEXCOORD_0": buffer.Add( coords, "f", 5126, "VEC2" ),
				"JOINTS_0": buffer.Add( joints, "B", 5121, "VEC4" ),
				"WEIGHTS_0": buffer.Add( [ [ 1, 0, 0, 0 ] ] * len( joints ), "f", 5126, "VEC4" ),
			},
			"indices": buffer.Add( indices, "H", 5123, "SCALAR" ),
			"material": i,
		} )

	nodes = []
	inverse = []
	for name, ( parent, position, _, _ ) in JOINTS.items():
		start = JOINTS[ parent ][ 1 ] if parent else ( 0, 0, 0 )
		node = { "name": name, "translation": ToGltf( [ a - b for a, b in zip( position, start ) ] ) }
		children = [ names.index( child ) for child in names if JOINTS[ child ][ 0 ] == name ]
		if children:
			node[ "children" ] = children
		nodes.append( node )
		x, y, z = ToGltf( position )
		inverse.append( [ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1 ] )
	matrices = buffer.Add( inverse, "f", 5126, "MAT4" )
	# standing still
	times = buffer.Add( [ [ 0 ], [ 1 ] ], "f", 5126, "SCALAR", min=[ 0 ], max=[ 1 ] )
	still = buffer.Add( [ [ 0, 0, 0 ] ] * 2, "f", 5126, "VEC3" )
	nodes.append( { "name": "ragdoll", "mesh": 0, "skin": 0 } )

	model = {
		"asset": { "version": "2.0", "generator": "make_ragdoll.py" },
		"scene": 0,
		"scenes": [ { "nodes": [ 0, len( names ) ] } ],
		"nodes": nodes,
		"meshes": [ { "name": "ragdoll", "primitives": primitives } ],
		"materials": [ { "name": ORANGE }, { "name": GREEN } ],
		"skins": [ { "joints": list( range( len( names ) ) ), "skeleton": 0, "inverseBindMatrices": matrices } ],
		"animations": [ { "name": "idle", "channels": [ { "sampler": 0, "target": { "node": 0, "path": "translation" } } ],
			"samplers": [ { "input": times, "output": still } ] } ],
		"accessors": buffer.accessors,
		"bufferViews": buffer.views,
		"buffers": [ { "byteLength": len( buffer.data ), "uri": "data:application/octet-stream;base64," + base64.b64encode( buffer.data ).decode() } ],
	}
	os.makedirs( os.path.dirname( MODEL ), exist_ok=True )
	with open( MODEL, "w", newline="\n" ) as f:
		json.dump( model, f, indent="\t" )
		f.write( "\n" )


MakeModel()
