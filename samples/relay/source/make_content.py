#!/usr/bin/env python3
"""
Makes the textures, sounds and the map of the Relay sample.

The results are checked in, so this is only needed to change them:

	pip install pillow numpy
	python3 samples/relay/source/make_content.py

Compile the map again afterwards, see the README of the sample.
"""

import base64
import hashlib
import json
import os
import struct
import wave

import numpy as np
from PIL import Image

CONTENT = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "content" )

FLOOR	= "textures/relay/floor"
WALL	= "textures/relay/wall"
CEILING	= "textures/relay/ceiling"
METAL	= "textures/relay/metal"
CORE	= "textures/relay/core"
LAMP	= "textures/relay/lamp"
NODRAW	= "textures/common/nodraw"
PORTAL	= "textures/editor/visportal"
ROOM	= "textures/editor/room"
DOORWAY	= "textures/editor/doorway"
TRIGGER	= "textures/common/trigger"


def Path( name ):
	path = os.path.join( CONTENT, name )
	os.makedirs( os.path.dirname( path ), exist_ok=True )
	return path


#
# textures
#

def TileNoise( size, blur, seed ):
	"""noise from 0 to 1 that repeats without a seam"""
	noise = np.random.default_rng( seed ).random( ( size, size ) )
	freq = np.fft.fftfreq( size )
	fx, fy = np.meshgrid( freq, freq )
	noise = np.fft.ifft2( np.fft.fft2( noise ) * np.exp( -( fx * fx + fy * fy ) * ( blur * size / 8 ) ** 2 ) ).real
	return ( noise - noise.min() ) / ( noise.max() - noise.min() )


def Panels( size, columns, rows, gap ):
	"""height map of a grid of panels with rounded edges"""
	y, x = np.mgrid[ 0:size, 0:size ]
	cellX = size / columns
	cellY = size / rows
	distX = np.minimum( x % cellX, cellX - 1 - x % cellX )
	distY = np.minimum( y % cellY, cellY - 1 - y % cellY )
	return np.clip( np.minimum( distX, distY ) / gap, 0.0, 1.0 )


def SaveTexture( name, height, color, bumpiness, roughness, metal=0.0 ):
	"""writes the color, normal and roughness map of a height map. The gaps are always rough"""
	size = height.shape[ 0 ]
	pixels = np.clip( color * 255.0, 0, 255 ).astype( np.uint8 )
	Image.fromarray( pixels, "RGB" ).save( Path( "textures/relay/%s.tga" % name ), compression="tga_rle" )

	dx = ( np.roll( height, 1, 1 ) - np.roll( height, -1, 1 ) ) * bumpiness
	dy = ( np.roll( height, 1, 0 ) - np.roll( height, -1, 0 ) ) * bumpiness
	normal = np.dstack( ( dx, -dy, np.ones( ( size, size ) ) ) )
	normal /= np.linalg.norm( normal, axis=2, keepdims=True )
	Image.fromarray( ( normal * 127.0 + 128.0 ).astype( np.uint8 ), "RGB" ).save( Path( "textures/relay/%s_local.tga" % name ), compression="tga_rle" )

	# like in glTF, roughness is in the green channel and metal in the blue one
	rough = 1.0 + ( roughness - 1.0 ) * np.clip( height, 0.0, 1.0 )
	pixels = np.dstack( ( np.ones( ( size, size ) ), rough, np.full( ( size, size ), metal ) ) )
	Image.fromarray( ( pixels * 255.0 ).astype( np.uint8 ), "RGB" ).save( Path( "textures/relay/%s_rough.tga" % name ), compression="tga_rle" )


def Colorize( base, shade ):
	return np.array( base )[ None, None, : ] * shade[ :, :, None ]


def MakeTextures():
	size = 256
	fine = TileNoise( size, 0.2, 1 )
	coarse = TileNoise( size, 1.5, 2 )

	height = Panels( size, 2, 2, 5.0 )
	SaveTexture( "floor", height + fine * 0.15, Colorize( ( 0.36, 0.38, 0.42 ), ( 0.45 + 0.55 * height ) * ( 0.75 + 0.35 * coarse ) ), 2.0, 0.5 )

	height = Panels( size, 1, 2, 6.0 )
	SaveTexture( "wall", height + fine * 0.25, Colorize( ( 0.42, 0.44, 0.47 ), ( 0.4 + 0.6 * height ) * ( 0.75 + 0.3 * coarse ) ), 2.0, 0.7 )

	height = Panels( size, 4, 4, 4.0 )
	SaveTexture( "ceiling", height + fine * 0.2, Colorize( ( 0.26, 0.28, 0.32 ), 0.5 + 0.5 * height ), 2.0, 0.8 )

	height = Panels( size, 2, 2, 8.0 )
	SaveTexture( "metal", height + fine * 0.08, Colorize( ( 0.95, 0.72, 0.45 ), ( 0.5 + 0.5 * height ) * ( 0.8 + 0.25 * coarse ) ), 2.5, 0.4, 1.0 )


#
# sounds
#

def SaveSound( name, samples ):
	with wave.open( Path( "sound/relay/%s.wav" % name ), "wb" ) as f:
		f.setnchannels( 1 )
		f.setsampwidth( 2 )
		f.setframerate( 22050 )
		f.writeframes( ( np.clip( samples, -1.0, 1.0 ) * 32000.0 ).astype( "<i2" ).tobytes() )


def Tone( freq, length ):
	time = np.arange( int( 22050 * length ) ) / 22050.0
	return np.sin( 2.0 * np.pi * freq * time ), time


def MakeSounds():
	parts = []
	for freq in ( 660.0, 880.0, 1320.0 ):
		tone, time = Tone( freq, 0.12 )
		parts.append( tone * np.exp( -time * 14.0 ) * 0.5 )
	SaveSound( "pickup", np.concatenate( parts ) )

	total = 0.0
	for freq in ( 220.0, 277.2, 329.6, 440.0 ):
		tone, time = Tone( freq, 2.0 )
		total = total + tone * np.minimum( time * 4.0, 1.0 ) * np.exp( -time * 1.5 ) * 0.22
	SaveSound( "powered", total )

	noise = np.random.default_rng( 3 ).random( 22050 ) * 2.0 - 1.0
	rumble = np.convolve( noise, np.ones( 60 ) / 60.0, "same" ) * 3.0
	fade = np.minimum( np.arange( 22050 ) / 2000.0, np.arange( 22050 )[ ::-1 ] / 8000.0 )
	SaveSound( "door", rumble * np.minimum( fade, 1.0 ) )


#
# map
#

class Entity:
	def __init__( self, classname, name=None, origin=None, **keys ):
		self.keys = { "classname": classname }
		if name:
			self.keys[ "name" ] = name
		self.origin = origin
		if origin:
			self.keys[ "origin" ] = "%g %g %g" % tuple( origin )
		self.keys.update( { key: str( value ) for key, value in keys.items() } )
		self.brushes = []

	def Box( self, mins, maxs, material, **faces ):
		"""
		An axis aligned brush in world coordinates. The faces are east, west,
		north, south, top and bottom and can have their own material.
		"""
		o = self.origin or ( 0, 0, 0 )
		lines = []
		for axis, sign, name in ( ( 0, 1, "east" ), ( 0, -1, "west" ), ( 1, 1, "north" ), ( 1, -1, "south" ), ( 2, 1, "top" ), ( 2, -1, "bottom" ) ):
			assert mins[ axis ] < maxs[ axis ]
			normal = [ 0, 0, 0 ]
			normal[ axis ] = sign
			dist = -( maxs[ axis ] - o[ axis ] ) if sign > 0 else ( mins[ axis ] - o[ axis ] )
			lines.append( "%d %d %d %g 0.0078125 0 0 0 0.0078125 0 %s" % ( *normal, dist, faces.get( name, material ) ) )
		self.brushes.append( lines )

	def WriteBrushes( self, f, path, indent ):
		for i, lines in enumerate( self.brushes ):
			f.write( indent + "brush {\n" )
			f.write( indent + "\tid\t%s\n" % MakeId( path, "brush", i ) )
			for line in lines:
				f.write( indent + "\tside\t%s\n" % line )
			f.write( indent + "}\n" )

	def Write( self, f, path ):
		name = self.keys[ "name" ]
		f.write( "\tentity %s {\n" % name )
		f.write( "\t\tid\t%s\n" % MakeId( path, name ) )
		for key, value in self.keys.items():
			if key != "name":
				f.write( "\t\t%s\t%s\n" % ( key, value ) )
		self.WriteBrushes( f, path + "/" + name, "\t\t" )
		f.write( "\t}\n" )


def MakeId( *names ):
	"""the ids stay the same when the script runs again, and start with a letter so they are never read as a number"""
	number = int( hashlib.md5( "/".join( str( name ) for name in names ).encode() ).hexdigest()[ :16 ], 16 )
	return "%016x" % ( number | 0xa << 60 )


class Placement:
	"""a prefab, or a model without an entity"""
	def __init__( self, kind, name, origin, **keys ):
		self.kind = kind
		self.name = name
		self.keys = { "origin": "%g %g %g" % tuple( origin ) }
		self.keys.update( { key: str( value ) for key, value in keys.items() } )

	def Write( self, f, path ):
		f.write( "\t%s %s {\n\t\tid\t%s\n" % ( self.kind, self.name, MakeId( path, self.name ) ) )
		for key, value in self.keys.items():
			f.write( "\t\t%s\t%s\n" % ( key, value ) )
		f.write( "\t}\n" )


def WritePrefab( folder, name, world, entities ):
	with open( Path( "%s/%s.prefab" % ( folder, name ) ), "w", newline="\n" ) as f:
		f.write( "prefab %s {\n\tversion\t1\n" % name )
		world.WriteBrushes( f, name, "\t" )
		for entity in entities:
			entity.Write( f, name )
		f.write( "}\n" )


def Room( world, mins, maxs, doorNorth=False, doorSouth=False ):
	"""a closed room, the doors are 96 wide and 112 high in the middle of a wall"""
	t = 16
	x0, y0, z0 = mins
	x1, y1, z1 = maxs
	world.Box( ( x0 - t, y0 - t, z0 - t ), ( x1 + t, y1 + t, z0 ), NODRAW, top=FLOOR )
	world.Box( ( x0 - t, y0 - t, z1 ), ( x1 + t, y1 + t, z1 + t ), NODRAW, bottom=CEILING )
	world.Box( ( x0 - t, y0, z0 ), ( x0, y1, z1 ), NODRAW, east=WALL )
	world.Box( ( x1, y0, z0 ), ( x1 + t, y1, z1 ), NODRAW, west=WALL )
	for door, ya, yb, face in ( ( doorNorth, y1, y1 + t, "south" ), ( doorSouth, y0 - t, y0, "north" ) ):
		sides = { face: WALL }
		if door:
			world.Box( ( x0 - t, ya, z0 ), ( -48, yb, z1 ), NODRAW, east=METAL, **sides )
			world.Box( ( 48, ya, z0 ), ( x1 + t, yb, z1 ), NODRAW, west=METAL, **sides )
			world.Box( ( -48, ya, z0 + 112 ), ( 48, yb, z1 ), NODRAW, bottom=METAL, **sides )
		else:
			world.Box( ( x0 - t, ya, z0 ), ( x1 + t, yb, z1 ), NODRAW, **sides )


def Volume( classname, name, mins, maxs, material, **keys ):
	"""a room or a doorway"""
	volume = Entity( classname, name, ( 0, 0, 0 ), **keys )
	volume.Box( mins, maxs, material )
	return volume


def Light( name, origin, radius, color, **keys ):
	return Entity( "light", name, origin, light_radius="%g %g %g" % radius, _color=color, **keys )


def Probe( name, low, high, **keys ):
	"""ambient light and reflections for a room, up to the middle of its door ways"""
	origin = tuple( ( a + b ) / 2 for a, b in zip( low, high ) )
	return Entity( "env_probe", name, origin, probe_radius="%g %g %g" % tuple( ( b - a ) / 2 for a, b in zip( low, high ) ), probe_fade=16, **keys )


def Core( number, origin ):
	return Placement( "prefab", "core_%d" % number, origin, source="prefabs/core" )


def MakePrefabs():
	# a power core with the light that goes out when the player picks it up
	core = Entity( "relay_core", "core", ( 0, 0, 0 ), model="core", glow="light" )
	core.Box( ( -10, -10, -10 ), ( 10, 10, 10 ), CORE )
	light = Light( "light", ( 0, 0, 14 ), ( 140, 140, 140 ), "1 0.55 0.2", noshadows=1 )
	WritePrefab( "prefabs", "core", Entity( "worldspawn" ), [ core, light ] )

	# a lamp for the ceiling of the hall, which is at the origin
	world = Entity( "worldspawn" )
	world.Box( ( -24, -24, -8 ), ( 24, 24, 0 ), METAL, bottom=LAMP )
	light = Light( "light", ( 0, 0, -48 ), ( 360, 360, 340 ), "0.36 0.43 0.54" )
	WritePrefab( "prefabs", "hall_lamp", world, [ light ] )


def MakeModels():
	"""a crate of one meter, in the units and axes of glTF: meters, with Y up"""
	positions, normals, texCoords, indexes = [], [], [], []
	for axis in range( 3 ):
		for sign in ( 1, -1 ):
			normal = [ 0, 0, 0 ]
			normal[ axis ] = sign
			first = len( positions )
			for s, t in ( ( -1, -1 ), ( 1, -1 ), ( 1, 1 ), ( -1, 1 ) ):
				corner = [ 0, 0, 0 ]
				corner[ axis ] = 0.5 * sign
				corner[ ( axis + 1 ) % 3 ] = 0.5 * s * sign
				corner[ ( axis + 2 ) % 3 ] = 0.5 * t
				corner[ 1 ] += 0.5
				positions.append( corner )
				normals.append( normal )
				texCoords.append( ( 0.5 + 0.5 * s, 0.5 - 0.5 * t ) )
			indexes += [ first, first + 1, first + 2, first, first + 2, first + 3 ]

	parts = [ np.array( part, "<f4" ).tobytes() for part in ( positions, normals, texCoords ) ]
	parts.append( struct.pack( "<%dH" % len( indexes ), *indexes ) )
	views = []
	for part in parts:
		views.append( { "buffer": 0, "byteOffset": sum( view[ "byteLength" ] for view in views ), "byteLength": len( part ) } )

	FLOAT, UNSIGNED_SHORT = 5126, 5123
	crate = {
		"asset": { "version": "2.0" },
		"scene": 0,
		"scenes": [ { "nodes": [ 0 ] } ],
		"nodes": [ { "name": "crate", "mesh": 0 } ],
		"meshes": [ { "primitives": [ { "attributes": { "POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2 }, "indices": 3, "material": 0 } ] } ],
		"materials": [ { "name": METAL } ],
		"accessors": [
			{ "bufferView": 0, "componentType": FLOAT, "count": len( positions ), "type": "VEC3", "min": [ -0.5, 0, -0.5 ], "max": [ 0.5, 1, 0.5 ] },
			{ "bufferView": 1, "componentType": FLOAT, "count": len( positions ), "type": "VEC3" },
			{ "bufferView": 2, "componentType": FLOAT, "count": len( positions ), "type": "VEC2" },
			{ "bufferView": 3, "componentType": UNSIGNED_SHORT, "count": len( indexes ), "type": "SCALAR" },
		],
		"bufferViews": views,
		"buffers": [ { "byteLength": sum( len( part ) for part in parts ), "uri": "data:application/octet-stream;base64," + base64.b64encode( b"".join( parts ) ).decode() } ],
	}
	with open( Path( "models/crate.gltf" ), "w", newline="\n" ) as f:
		json.dump( crate, f, indent="\t" )
		f.write( "\n" )


def MakeMap():
	# every room is a prefab in the folder of the level
	# the rooms touch at their walls, so both walls together are 32 thick
	def Portal( world, entities, name, y ):
		world.Box( ( -48, y - 2, 0 ), ( 48, y + 2, 112 ), NODRAW, south=PORTAL )
		entities.append( Volume( "doorway", name, ( -48, y - 16, 0 ), ( 48, y + 16, 112 ), DOORWAY ) )

	# first room: crates and the first core behind them
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -256, -256, 0 ), ( 256, 256, 192 ), doorNorth=True )
	entities.append( Volume( "room", "room", ( -256, -256, 0 ), ( 256, 256, 192 ), ROOM, location="Storage" ) )
	entities.append( Entity( "info_player_start", "start", ( 0, -192, 8 ), angle=90 ) )
	world.Box( ( -216, 40, 0 ), ( -152, 104, 64 ), METAL )
	world.Box( ( -216, 112, 0 ), ( -168, 160, 48 ), METAL )
	world.Box( ( -144, 56, 0 ), ( -104, 96, 40 ), METAL )
	entities.append( Core( 1, ( -216, 208, 40 ) ) )
	entities.append( Light( "start_light", ( 0, 0, 160 ), ( 420, 420, 260 ), "0.5 0.53 0.6" ) )
	entities.append( Probe( "start_probe", ( -256, -256, 0 ), ( 256, 256, 192 ) ) )
	world.Box( ( -32, -32, 184 ), ( 32, 32, 192 ), METAL, bottom=LAMP )

	WritePrefab( "maps/relay", "start", world, entities )

	# second room: steps to the second core
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -384, 288, 0 ), ( 384, 928, 288 ), doorNorth=True, doorSouth=True )
	Portal( world, entities, "from_start", 272 )
	Portal( world, entities, "to_relay", 944 )
	entities.append( Volume( "room", "room", ( -384, 288, 0 ), ( 384, 928, 288 ), ROOM, location="Generator hall" ) )
	for i in range( 5 ):
		world.Box( ( 256, 400 + i * 72, 0 ), ( 384, 472 + i * 72, 16 + i * 16 ), METAL )
	entities.append( Core( 2, ( 320, 724, 116 ) ) )

	# and a lift to the third one
	world.Box( ( -384, 640, 0 ), ( -256, 896, 144 ), METAL, top=FLOOR )
	entities.append( Core( 3, ( -336, 840, 184 ) ) )
	lift = Entity( "func_mover", "lift", ( -320, 588, 4 ), model="lift" )
	lift.Box( ( -368, 540, 0 ), ( -272, 636, 8 ), METAL )
	entities.append( lift )

	for i, ( x, y ) in enumerate( ( ( -176, 448 ), ( 176, 448 ), ( -176, 768 ), ( 176, 768 ) ) ):
		entities.append( Placement( "prefab", "lamp_%d" % i, ( x, y, 288 ), source="prefabs/hall_lamp" ) )
	for x in ( -128, 128 ):
		world.Box( ( x - 16, 592, 0 ), ( x + 16, 624, 288 ), METAL )

	# crates that nothing refers to don't need an entity
	entities.append( Placement( "model", "crate_1", ( -300, 380, 0 ), model="models/crate.gltf", angle=15 ) )
	entities.append( Placement( "model", "crate_2", ( -340, 336, 0 ), model="models/crate.gltf", angle=80 ) )
	entities.append( Placement( "model", "crate_3", ( -316, 362, 39.37 ), model="models/crate.gltf", angle=40 ) )

	# the gate, opened by the script when all cores are found
	gate = Entity( "func_door", "gate", ( 0, 944, 56 ), model="gate", movedir=-1, speed=80, wait=-1, lip=2, no_touch=1, locked=1, snd_open="relay_door" )
	gate.Box( ( -48, 938, 0 ), ( 48, 950, 112 ), METAL )
	entities.append( gate )
	entities.append( Light( "gate_light", ( 0, 900, 136 ), ( 160, 160, 160 ), "1 0.1 0.05", noshadows=1 ) )

	entities.append( Probe( "hall_probe", ( -384, 288, 0 ), ( 384, 928, 288 ) ) )

	WritePrefab( "maps/relay", "hall", world, entities )

	# last room: the relay
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -192, 960, 0 ), ( 192, 1344, 256 ), doorSouth=True )
	entities.append( Volume( "room", "room", ( -192, 960, 0 ), ( 192, 1344, 256 ), ROOM, location="Relay" ) )
	world.Box( ( -64, 1120, 0 ), ( 64, 1248, 16 ), METAL )
	world.Box( ( -16, 1168, 16 ), ( 16, 1200, 160 ), METAL )
	ring = Entity( "func_rotating", "ring", ( 0, 1184, 184 ), model="ring", speed=90 )
	ring.Box( ( -40, 1176, 180 ), ( 40, 1192, 188 ), CORE )
	ring.Box( ( -8, 1144, 180 ), ( 8, 1224, 188 ), CORE )
	entities.append( ring )
	entities.append( Light( "relay_dim", ( 0, 1040, 200 ), ( 300, 300, 260 ), "0.3 0.36 0.48" ) )
	entities.append( Light( "relay_light", ( 0, 1100, 210 ), ( 420, 420, 320 ), "0.4 0.9 1", start_off=1 ) )
	entities.append( Probe( "relay_probe", ( -192, 960, 0 ), ( 192, 1344, 256 ), probe_center="0 -96 0" ) )
	finish = Entity( "trigger_once", "finish", ( 0, 1184, 48 ), call="PowerUp" )
	finish.keys[ "model" ] = "finish"
	finish.Box( ( -112, 1072, 0 ), ( 112, 1296, 96 ), TRIGGER )
	entities.append( finish )

	WritePrefab( "maps/relay", "relay", world, entities )

	# more light in the hall, which the script enables when the relay runs
	entities = []
	for i, y in enumerate( ( 400, 800 ) ):
		entities.append( Light( "light_%d" % i, ( 0, y, 60 ), ( 380, 260, 200 ), "0.1 0.5 0.6" ) )
	WritePrefab( "maps/relay", "powered", Entity( "worldspawn" ), entities )

	with open( Path( "maps/relay.level" ), "w", newline="\n" ) as f:
		f.write( "level {\n\tversion\t1\n\tsettings {\n\t\tspawnclass\tRelayMap\n\t}\n" )
		for prefab in ( "start", "hall", "relay" ):
			Placement( "prefab", prefab, ( 0, 0, 0 ), source="maps/relay/" + prefab ).Write( f, "level" )
		Placement( "prefab", "powered", ( 0, 0, 0 ), source="maps/relay/powered", enabled=0 ).Write( f, "level" )
		f.write( "}\n" )


MakeTextures()
MakeSounds()
MakeModels()
MakePrefabs()
MakeMap()
