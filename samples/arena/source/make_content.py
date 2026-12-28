#!/usr/bin/env python3
"""
Makes the level and the models of the Arena sample. The results are checked in, so this is only needed to change them:

	python3 samples/arena/source/make_content.py

Compile the level again afterwards, see the README of the sample.
"""

import base64
import json
import math
import os
import struct
import sys

SOURCE = os.path.dirname( os.path.abspath( __file__ ) )
CONTENT = os.path.join( SOURCE, "..", "content" )

sys.path.append( os.path.join( SOURCE, "..", ".." ) )
from levels import Entity, World, WriteLevel

FLOOR	= "textures/dev/gray"
WALL	= "textures/dev/dark"
BLOCK	= "textures/dev/orange"
NODRAW	= "textures/common/nodraw"

UNITS	= 39.37		# in a meter


#
# level
#

def MakeLevel():
	size, height, t = 640, 288, 16
	world = World()
	world.Box( ( -size - t, -size - t, -t ), ( size + t, size + t, 0 ), NODRAW, top=FLOOR )
	world.Box( ( -size - t, -size - t, height ), ( size + t, size + t, height + t ), NODRAW, bottom=WALL )
	world.Box( ( -size - t, -size, 0 ), ( -size, size, height ), NODRAW, east=WALL )
	world.Box( ( size, -size, 0 ), ( size + t, size, height ), NODRAW, west=WALL )
	world.Box( ( -size - t, size, 0 ), ( size + t, size + t, height ), NODRAW, south=WALL )
	world.Box( ( -size - t, -size - t, 0 ), ( size + t, -size, height ), NODRAW, north=WALL )
	# a platform in the middle with steps on two sides
	world.Box( ( -128, -128, 0 ), ( 128, 128, 64 ), BLOCK, top=FLOOR )
	for i in range( 4 ):
		world.Box( ( -64, 128 + i * 24, 0 ), ( 64, 152 + i * 24, 52 - i * 13 ), BLOCK, top=FLOOR )
		world.Box( ( -64, -152 - i * 24, 0 ), ( 64, -128 - i * 24, 52 - i * 13 ), BLOCK, top=FLOOR )
	# cover
	for x in ( -1, 1 ):
		for y in ( -1, 1 ):
			world.Box( ( x * 340 - 32, y * 340 - 32, 0 ), ( x * 340 + 32, y * 340 + 32, height ), BLOCK )
		world.Box( ( x * 320 - 16, -96, 0 ), ( x * 320 + 16, 96, 56 ), BLOCK )

	entities = [ Entity( "info_player_start", "start", ( 0, -560, 8 ), angle=90 ) ]
	# with teams, the west belongs to the first one and the east to the second one
	for i, y in enumerate( ( -540, -180, 180, 540 ) ):
		entities.append( Entity( "info_player_spawn", "west_%d" % i, ( -560, y, 8 ), angle=0, team=1 ) )
		entities.append( Entity( "info_player_spawn", "east_%d" % i, ( 560, y, 8 ), angle=180, team=2 ) )
	for x in ( -1, 1 ):
		for y in ( -1, 1 ):
			entities.append( Entity( "light_point", "light_%d_%d" % ( x, y ), ( x * 330, y * 200, 210 ), brightness=40000, radius=800, _color="0.82 0.88 1" ) )
	entities.append( Entity( "env_probe", "probe", ( 0, 0, height / 2 ), probe_radius="%g %g %g" % ( size, size, height / 2 ), probe_center="0 0 20", probe_strength=2 ) )

	os.makedirs( os.path.join( CONTENT, "maps" ), exist_ok=True )
	settings = { "spawnclass": "MultiplayerMap", "scoreLimit": 10, "timeLimit": 10 }
	WriteLevel( os.path.join( CONTENT, "maps", "arena.level" ), settings, world, entities )


#
# models
#

class Mesh:
	def __init__( self, material ):
		self.material = material
		self.positions = []
		self.normals = []
		self.indexes = []

	def Rings( self, rings, sides ):
		"""
		A round shape around the vertical axis. The rings are ( radius, height ) from the bottom to the top, in units.
		Every flat piece has its own corners, so the edges are hard.
		"""
		for ( r0, z0 ), ( r1, z1 ) in zip( rings, rings[ 1: ] ):
			for i in range( sides ):
				a0, a1 = 2 * math.pi * i / sides, 2 * math.pi * ( i + 1 ) / sides
				corners = [ ( r0 * math.cos( a0 ), r0 * math.sin( a0 ), z0 ), ( r0 * math.cos( a1 ), r0 * math.sin( a1 ), z0 ),
					( r1 * math.cos( a1 ), r1 * math.sin( a1 ), z1 ), ( r1 * math.cos( a0 ), r1 * math.sin( a0 ), z1 ) ]
				self.Quad( corners )

	def Box( self, mins, maxs ):
		x0, y0, z0 = mins
		x1, y1, z1 = maxs
		self.Quad( ( ( x1, y0, z0 ), ( x1, y1, z0 ), ( x1, y1, z1 ), ( x1, y0, z1 ) ) )
		self.Quad( ( ( x0, y1, z0 ), ( x0, y0, z0 ), ( x0, y0, z1 ), ( x0, y1, z1 ) ) )
		self.Quad( ( ( x1, y1, z0 ), ( x0, y1, z0 ), ( x0, y1, z1 ), ( x1, y1, z1 ) ) )
		self.Quad( ( ( x0, y0, z0 ), ( x1, y0, z0 ), ( x1, y0, z1 ), ( x0, y0, z1 ) ) )
		self.Quad( ( ( x0, y0, z1 ), ( x1, y0, z1 ), ( x1, y1, z1 ), ( x0, y1, z1 ) ) )
		self.Quad( ( ( x0, y1, z0 ), ( x1, y1, z0 ), ( x1, y0, z0 ), ( x0, y0, z0 ) ) )

	def Quad( self, corners ):
		"""counterclockwise when seen from outside, in the axes of the engine"""
		a, b, c, d = corners
		u = [ c[ i ] - a[ i ] for i in range( 3 ) ]
		v = [ d[ i ] - b[ i ] for i in range( 3 ) ]
		n = ( u[ 1 ] * v[ 2 ] - u[ 2 ] * v[ 1 ], u[ 2 ] * v[ 0 ] - u[ 0 ] * v[ 2 ], u[ 0 ] * v[ 1 ] - u[ 1 ] * v[ 0 ] )
		length = math.sqrt( sum( x * x for x in n ) )
		first = len( self.positions )
		for x, y, z in corners:
			# glTF has meters, Y is up and Z is forward
			self.positions.append( ( y / UNITS, z / UNITS, x / UNITS ) )
			self.normals.append( ( n[ 1 ] / length, n[ 2 ] / length, n[ 0 ] / length ) )
		# the ends of a round shape are triangles
		if a != b:
			self.indexes += [ first, first + 1, first + 2 ]
		if c != d:
			self.indexes += [ first, first + 2, first + 3 ]


def SaveModel( name, meshes ):
	FLOAT, UNSIGNED_SHORT = 5126, 5123
	data = b""
	views, accessors, primitives, materials = [], [], [], []

	def Add( part, componentType, count, kind, **more ):
		nonlocal data
		views.append( { "buffer": 0, "byteOffset": len( data ), "byteLength": len( part ) } )
		accessors.append( { "bufferView": len( views ) - 1, "componentType": componentType, "count": count, "type": kind, **more } )
		data += part + b"\0" * ( -len( part ) % 4 )
		return len( accessors ) - 1

	for mesh in meshes:
		limits = { "min": [ min( p[ i ] for p in mesh.positions ) for i in range( 3 ) ], "max": [ max( p[ i ] for p in mesh.positions ) for i in range( 3 ) ] }
		count = len( mesh.positions )
		attributes = {
			"POSITION": Add( b"".join( struct.pack( "<3f", *p ) for p in mesh.positions ), FLOAT, count, "VEC3", **limits ),
			"NORMAL": Add( b"".join( struct.pack( "<3f", *n ) for n in mesh.normals ), FLOAT, count, "VEC3" ),
			"TEXCOORD_0": Add( b"".join( struct.pack( "<2f", p[ 0 ] + p[ 2 ], -p[ 1 ] ) for p in mesh.positions ), FLOAT, count, "VEC2" ),
		}
		indexes = Add( struct.pack( "<%dH" % len( mesh.indexes ), *mesh.indexes ), UNSIGNED_SHORT, len( mesh.indexes ), "SCALAR" )
		primitives.append( { "attributes": attributes, "indices": indexes, "material": len( materials ) } )
		materials.append( { "name": mesh.material } )

	model = {
		"asset": { "version": "2.0" },
		"scene": 0,
		"scenes": [ { "nodes": [ 0 ] } ],
		"nodes": [ { "name": name, "mesh": 0 } ],
		"meshes": [ { "primitives": primitives } ],
		"materials": materials,
		"accessors": accessors,
		"bufferViews": views,
		"buffers": [ { "byteLength": len( data ), "uri": "data:application/octet-stream;base64," + base64.b64encode( data ).decode() } ],
	}
	os.makedirs( os.path.join( CONTENT, "models" ), exist_ok=True )
	with open( os.path.join( CONTENT, "models", name + ".gltf" ), "w", newline="\n" ) as f:
		json.dump( model, f, indent="\t" )
		f.write( "\n" )


def MakeModels():
	body = Mesh( "arena/robot" )
	body.Rings( ( ( 0, 4 ), ( 9, 4 ), ( 14, 14 ), ( 15, 40 ), ( 11, 48 ), ( 0, 48 ) ), 10 )
	body.Rings( ( ( 0, 50 ), ( 9, 50 ), ( 11, 58 ), ( 9, 67 ), ( 0, 70 ) ), 10 )
	eye = Mesh( "arena/eye" )
	eye.Box( ( 6, -7, 56 ), ( 12, 7, 62 ) )
	SaveModel( "robot", ( body, eye ) )

	shot = Mesh( "arena/shot" )
	shot.Rings( ( ( 0, -5 ), ( 4, -3 ), ( 5, 0 ), ( 4, 3 ), ( 0, 5 ) ), 8 )
	SaveModel( "shot", ( shot, ) )


MakeLevel()
MakeModels()
