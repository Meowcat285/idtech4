#!/usr/bin/env python3
"""
Makes the models of the physics test: a figure of boxes for the ragdolls and the walker, a car, and a table. The results are
checked in, so this is only needed to change them:

	python3 samples/physics/source/make_models.py

The bodies and joints for the physics are in content/def/physics_ragdoll.decl and physics_car.decl.
"""

import base64
import json
import math
import os
import struct

MODELS = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "content", "models" )

ORANGE	= "textures/dev/orange"
GREEN	= "textures/dev/green"
DARK	= "textures/dev/dark"

# in the engine's units, x is forward, y is left and z is up
# name: ( parent, position of the joint, corners of the box, material ). Wheels have their radius and width instead of corners
RAGDOLL = {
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

CAR = {
	"origin":		( None,			( 0, 0, 0 ),	None, None ),
	"body":			( "origin",		( 0, 0, 14 ),	( ( -52, -24, 13 ), ( 52, 24, 32 ) ), ORANGE ),
	"back":			( "body",		( -40, 0, 32 ),	( ( -52, -24, 32 ), ( -28, 24, 44 ) ), ORANGE ),
	"dashboard":	( "body",		( 20, 0, 32 ),	( ( 16, -22, 32 ), ( 24, 22, 40 ) ), DARK ),
	"steering":		( "body",		( 13, 8, 42 ),	( ( 12, 2, 41 ), ( 14, 14, 43 ) ), GREEN ),
	"eyes":			( "body",		( -12, 8, 62 ),	None, None ),
	"wheel_fl":		( "body",		( 34, 29, 14 ),	( 14, 9 ), DARK ),
	"wheel_fr":		( "body",		( 34, -29, 14 ), ( 14, 9 ), DARK ),
	"wheel_rl":		( "body",		( -34, 29, 14 ), ( 14, 9 ), DARK ),
	"wheel_rr":		( "body",		( -34, -29, 14 ), ( 14, 9 ), DARK ),
}


# parts that each are convex and closed can be moved by physics without a separate collision model
TABLE = (
	( ( 0, 34, 0 ),		( 30, 4 ), ORANGE ),
	( ( 0, 0, 0 ),		( ( 14, -3, 0 ), ( 20, 3, 32 ) ), DARK ),
	( ( 0, 0, 0 ),		( ( -12, 11, 0 ), ( -6, 17, 32 ) ), DARK ),
	( ( 0, 0, 0 ),		( ( -12, -17, 0 ), ( -6, -11, 32 ) ), DARK ),
)


def ToGltf( v ):
	"""up is y and forward is z there, in meters"""
	return [ v[ 1 ] * 0.0254, v[ 2 ] * 0.0254, v[ 0 ] * 0.0254 ]


# the arms hang down, they are stretched out in the model
STAND = { "upperarm_l": ( 0, -80 ), "upperarm_r": ( 0, 80 ) }

# one second of walking, which is a step with each foot
WALK_FRAMES	= 24
WALK_LENGTH	= 56


def Rotation( swing, side ):
	"""in degrees, first around the axis to the front, then around the one to the left"""
	a, b = math.radians( side ) / 2, math.radians( swing ) / 2
	# swing * side, in the engine's axes
	x, y, z, w = math.cos( b ) * math.sin( a ), math.sin( b ) * math.cos( a ), -math.sin( b ) * math.sin( a ), math.cos( b ) * math.cos( a )
	return [ y, z, x, w ]


def WalkPose( time ):
	angle = math.sin( 2 * math.pi * time )
	bend = math.cos( 2 * math.pi * time )
	return {
		"upperleg_l": ( -25 * angle, 0 ), "lowerleg_l": ( 35 * max( 0, bend ), 0 ),
		"upperleg_r": ( 25 * angle, 0 ), "lowerleg_r": ( 35 * max( 0, -bend ), 0 ),
		"upperarm_l": ( 20 * angle, -80 ), "upperarm_r": ( -20 * angle, 80 ),
	}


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


def Faces( position, shape ):
	"""polygons of a box or a wheel, as ( normal, points, texture coordinates )"""
	if not isinstance( shape[ 0 ], tuple ):
		radius, width = shape
		sides = 12
		ring = [ ( radius * math.cos( 2 * math.pi * i / sides ), radius * math.sin( 2 * math.pi * i / sides ) ) for i in range( sides ) ]
		x, y, z = position
		for i in range( sides ):
			( a, b ), ( c, d ) = ring[ i ], ring[ ( i + 1 ) % sides ]
			middle = 2 * math.pi * ( i + 0.5 ) / sides
			yield ( math.cos( middle ), 0, math.sin( middle ) ), [ ( x + a, y - width / 2, z + b ), ( x + a, y + width / 2, z + b ),
				( x + c, y + width / 2, z + d ), ( x + c, y - width / 2, z + d ) ], [ ( width / 32, 0 ), ( 0, 0 ), ( 0, 0.25 ), ( width / 32, 0.25 ) ]
		for side in ( 1, -1 ):
			points = ring[ ::-1 ] if side > 0 else ring
			yield ( 0, side, 0 ), [ ( x + a, y + side * width / 2, z + b ) for a, b in points ], [ ( a / 32, b / 32 ) for a, b in points ]
		return
	for axis in range( 3 ):
		for side in ( 0, 1 ):
			u, v = ( axis + 1 ) % 3, ( axis + 2 ) % 3
			normal = [ 0, 0, 0 ]
			normal[ axis ] = 1 if side else -1
			points = []
			for a, b in ( ( 0, 0 ), ( 1, 0 ), ( 1, 1 ), ( 0, 1 ) ):
				point = [ 0, 0, 0 ]
				point[ axis ], point[ u ], point[ v ] = shape[ side ][ axis ], shape[ a ][ u ], shape[ b ][ v ]
				points.append( point )
			if not side:
				points = [ points[ 0 ], points[ 3 ], points[ 2 ], points[ 1 ] ]
			yield normal, points, [ ( point[ u ] / 32, point[ v ] / 32 ) for point in points ]


def AddMesh( buffer, material, faces ):
	"""faces are ( normal, points, texture coordinates, joint ), with None as the joint in models without a skeleton"""
	positions, normals, coords, joints, indices = [], [], [], [], []
	for normal, points, texture, joint in faces:
		first = len( positions )
		positions += [ ToGltf( point ) for point in points ]
		normals += [ [ normal[ 1 ], normal[ 2 ], normal[ 0 ] ] ] * len( points )
		coords += [ list( coord ) for coord in texture ]
		if joint is not None:
			joints += [ [ joint, 0, 0, 0 ] ] * len( points )
		for k in range( 1, len( points ) - 1 ):
			indices += [ [ first ], [ first + k ], [ first + k + 1 ] ]
	attributes = {
		"POSITION": buffer.Add( positions, "f", 5126, "VEC3", min=[ min( c ) for c in zip( *positions ) ], max=[ max( c ) for c in zip( *positions ) ] ),
		"NORMAL": buffer.Add( normals, "f", 5126, "VEC3" ),
		"TEXCOORD_0": buffer.Add( coords, "f", 5126, "VEC2" ),
	}
	if joints:
		attributes[ "JOINTS_0" ] = buffer.Add( joints, "B", 5121, "VEC4" )
		attributes[ "WEIGHTS_0" ] = buffer.Add( [ [ 1, 0, 0, 0 ] ] * len( joints ), "f", 5126, "VEC4" )
	return { "attributes": attributes, "indices": buffer.Add( indices, "H", 5123, "SCALAR" ), "material": material }


def WriteModel( model_name, buffer, model ):
	model = {
		"asset": { "version": "2.0", "generator": "make_models.py" },
		"scene": 0,
		**model,
		"accessors": buffer.accessors,
		"bufferViews": buffer.views,
		"buffers": [ { "byteLength": len( buffer.data ), "uri": "data:application/octet-stream;base64," + base64.b64encode( buffer.data ).decode() } ],
	}
	os.makedirs( MODELS, exist_ok=True )
	with open( os.path.join( MODELS, model_name + ".gltf" ), "w", newline="\n" ) as f:
		json.dump( model, f, indent="\t" )
		f.write( "\n" )


def MakeModel( model_name, skeleton, MakeAnimations ):
	names = list( skeleton )
	buffer = Buffer()
	primitives = []

	materials = sorted( { material for _, _, _, material in skeleton.values() if material }, reverse=True )
	for i, material in enumerate( materials ):
		faces = []
		for joint, ( _, position, shape, joint_material ) in skeleton.items():
			if joint_material == material:
				faces += [ ( *face, names.index( joint ) ) for face in Faces( position, shape ) ]
		primitives.append( AddMesh( buffer, i, faces ) )

	nodes = []
	inverse = []
	for name, ( parent, position, _, _ ) in skeleton.items():
		start = skeleton[ parent ][ 1 ] if parent else ( 0, 0, 0 )
		node = { "name": name, "translation": ToGltf( [ a - b for a, b in zip( position, start ) ] ) }
		children = [ names.index( child ) for child in names if skeleton[ child ][ 0 ] == name ]
		if children:
			node[ "children" ] = children
		nodes.append( node )
		x, y, z = ToGltf( position )
		inverse.append( [ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1 ] )
	matrices = buffer.Add( inverse, "f", 5126, "MAT4" )

	animations = []

	def AddAnimation( name, poses, length ):
		"""poses are one for each frame, with the rotations of joints. The model moves forward by length"""
		count = len( poses )
		times = buffer.Add( [ [ i / WALK_FRAMES ] for i in range( count ) ], "f", 5126, "SCALAR", min=[ 0 ], max=[ ( count - 1 ) / WALK_FRAMES ] )
		tracks = [ ( "origin", "translation", buffer.Add( [ ToGltf( ( length * i / ( count - 1 ), 0, 0 ) ) for i in range( count ) ], "f", 5126, "VEC3" ) ) ]
		for joint in poses[ 0 ]:
			tracks.append( ( joint, "rotation", buffer.Add( [ Rotation( *pose[ joint ] ) for pose in poses ], "f", 5126, "VEC4" ) ) )
		animations.append( { "name": name,
			"channels": [ { "sampler": i, "target": { "node": names.index( joint ), "path": path } } for i, ( joint, path, _ ) in enumerate( tracks ) ],
			"samplers": [ { "input": times, "output": output } for _, _, output in tracks ] } )

	MakeAnimations( AddAnimation )
	nodes.append( { "name": model_name, "mesh": 0, "skin": 0 } )

	WriteModel( model_name, buffer, {
		"scenes": [ { "nodes": [ 0, len( names ) ] } ],
		"nodes": nodes,
		"meshes": [ { "name": model_name, "primitives": primitives } ],
		"materials": [ { "name": material } for material in materials ],
		"skins": [ { "joints": list( range( len( names ) ) ), "skeleton": 0, "inverseBindMatrices": matrices } ],
		"animations": animations,
	} )


def MakeStaticModel( model_name, parts ):
	buffer = Buffer()
	materials = sorted( { material for _, _, material in parts }, reverse=True )
	primitives = []
	for i, material in enumerate( materials ):
		faces = []
		for position, shape, part_material in parts:
			if part_material != material:
				continue
			for normal, points, texture in Faces( position, shape ):
				if not isinstance( shape[ 0 ], tuple ):
					# a wheel that lies on its side
					normal, *points = [ ( x, -z, y ) for x, y, z in ( normal, *points ) ]
				faces.append( ( normal, points, texture, None ) )
		primitives.append( AddMesh( buffer, i, faces ) )
	WriteModel( model_name, buffer, {
		"scenes": [ { "nodes": [ 0 ] } ],
		"nodes": [ { "name": model_name, "mesh": 0 } ],
		"meshes": [ { "name": model_name, "primitives": primitives } ],
		"materials": [ { "name": material } for material in materials ],
	} )


def RagdollAnimations( Add ):
	Add( "idle", [ {} ] * ( WALK_FRAMES + 1 ), 0 )
	Add( "stand", [ STAND ] * ( WALK_FRAMES + 1 ), 0 )
	Add( "walk", [ WalkPose( i / WALK_FRAMES ) for i in range( WALK_FRAMES + 1 ) ], WALK_LENGTH )


MakeModel( "ragdoll", RAGDOLL, RagdollAnimations )
MakeModel( "car", CAR, lambda Add: Add( "idle", [ {} ] * ( WALK_FRAMES + 1 ), 0 ) )
MakeStaticModel( "table", TABLE )
