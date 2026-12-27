#!/usr/bin/env python3
"""
Makes the textures, sounds and the map of the Relay sample.

The results are checked in, so this is only needed to change them:

	pip install pillow numpy
	python3 samples/relay/source/make_content.py

Compile the map again afterwards, see the README of the sample.
"""

import hashlib
import os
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


def SaveTexture( name, height, color, bumpiness, shine ):
	"""writes the diffuse, normal and specular map of a height map"""
	size = height.shape[ 0 ]
	diffuse = np.clip( color * 255.0, 0, 255 ).astype( np.uint8 )
	Image.fromarray( diffuse, "RGB" ).save( Path( "textures/relay/%s.tga" % name ), compression="tga_rle" )

	dx = ( np.roll( height, 1, 1 ) - np.roll( height, -1, 1 ) ) * bumpiness
	dy = ( np.roll( height, 1, 0 ) - np.roll( height, -1, 0 ) ) * bumpiness
	normal = np.dstack( ( dx, -dy, np.ones( ( size, size ) ) ) )
	normal /= np.linalg.norm( normal, axis=2, keepdims=True )
	Image.fromarray( ( normal * 127.0 + 128.0 ).astype( np.uint8 ), "RGB" ).save( Path( "textures/relay/%s_local.tga" % name ), compression="tga_rle" )

	specular = np.clip( shine * height * 255.0, 0, 255 ).astype( np.uint8 )
	Image.fromarray( specular, "L" ).convert( "RGB" ).save( Path( "textures/relay/%s_s.tga" % name ), compression="tga_rle" )


def Colorize( base, shade ):
	return np.array( base )[ None, None, : ] * shade[ :, :, None ]


def MakeTextures():
	size = 256
	fine = TileNoise( size, 0.2, 1 )
	coarse = TileNoise( size, 1.5, 2 )

	height = Panels( size, 2, 2, 5.0 )
	SaveTexture( "floor", height + fine * 0.15, Colorize( ( 0.36, 0.38, 0.42 ), ( 0.45 + 0.55 * height ) * ( 0.75 + 0.35 * coarse ) ), 2.0, 0.35 )

	height = Panels( size, 1, 2, 6.0 )
	SaveTexture( "wall", height + fine * 0.25, Colorize( ( 0.42, 0.44, 0.47 ), ( 0.4 + 0.6 * height ) * ( 0.75 + 0.3 * coarse ) ), 2.0, 0.15 )

	height = Panels( size, 4, 4, 4.0 )
	SaveTexture( "ceiling", height + fine * 0.2, Colorize( ( 0.26, 0.28, 0.32 ), 0.5 + 0.5 * height ), 2.0, 0.1 )

	height = Panels( size, 2, 2, 8.0 )
	SaveTexture( "metal", height + fine * 0.08, Colorize( ( 0.52, 0.34, 0.16 ), ( 0.5 + 0.5 * height ) * ( 0.8 + 0.25 * coarse ) ), 2.5, 0.6 )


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


def WriteSection( name, world, entities ):
	with open( Path( "maps/relay/%s.section" % name ), "w", newline="\n" ) as f:
		f.write( "section %s {\n\tversion\t1\n" % name )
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


def Light( name, origin, radius, color, **keys ):
	return Entity( "light", name, origin, light_radius="%g %g %g" % radius, _color=color, **keys )


def Core( number, origin ):
	name = "core_%d" % number
	core = Entity( "relay_core", name, origin, model=name )
	x, y, z = origin
	core.Box( ( x - 10, y - 10, z - 10 ), ( x + 10, y + 10, z + 10 ), CORE )
	light = Light( name + "_light", ( x, y, z + 14 ), ( 140, 140, 140 ), "1 0.55 0.2", noshadows=1 )
	core.keys[ "glow" ] = light.keys[ "name" ]
	return [ core, light ]


def MakeMap():
	# every room is a section of the level
	# the rooms touch at their walls, so both walls together are 32 thick
	def Portal( world, y ):
		world.Box( ( -48, y - 2, 0 ), ( 48, y + 2, 112 ), NODRAW, south=PORTAL )

	# first room: crates and the first core behind them
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -256, -256, 0 ), ( 256, 256, 192 ), doorNorth=True )
	entities.append( Entity( "info_player_start", "start", ( 0, -192, 8 ), angle=90 ) )
	world.Box( ( -216, 40, 0 ), ( -152, 104, 64 ), METAL )
	world.Box( ( -216, 112, 0 ), ( -168, 160, 48 ), METAL )
	world.Box( ( -144, 56, 0 ), ( -104, 96, 40 ), METAL )
	entities += Core( 1, ( -216, 208, 40 ) )
	entities.append( Light( "start_light", ( 0, 0, 160 ), ( 420, 420, 260 ), "0.5 0.53 0.6" ) )
	world.Box( ( -32, -32, 184 ), ( 32, 32, 192 ), METAL, bottom=LAMP )

	WriteSection( "start", world, entities )

	# second room: steps to the second core
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -384, 288, 0 ), ( 384, 928, 288 ), doorNorth=True, doorSouth=True )
	Portal( world, 272 )
	Portal( world, 944 )
	for i in range( 5 ):
		world.Box( ( 256, 400 + i * 72, 0 ), ( 384, 472 + i * 72, 16 + i * 16 ), METAL )
	entities += Core( 2, ( 320, 724, 116 ) )

	# and a lift to the third one
	world.Box( ( -384, 640, 0 ), ( -256, 896, 144 ), METAL, top=FLOOR )
	entities += Core( 3, ( -336, 840, 184 ) )
	lift = Entity( "func_mover", "lift", ( -320, 588, 4 ), model="lift" )
	lift.Box( ( -368, 540, 0 ), ( -272, 636, 8 ), METAL )
	entities.append( lift )

	for i, ( x, y ) in enumerate( ( ( -176, 448 ), ( 176, 448 ), ( -176, 768 ), ( 176, 768 ) ) ):
		entities.append( Light( "hall_light_%d" % i, ( x, y, 240 ), ( 360, 360, 340 ), "0.36 0.43 0.54" ) )
		world.Box( ( x - 24, y - 24, 280 ), ( x + 24, y + 24, 288 ), METAL, bottom=LAMP )
	for x in ( -128, 128 ):
		world.Box( ( x - 16, 592, 0 ), ( x + 16, 624, 288 ), METAL )

	# the gate, opened by the script when all cores are found
	gate = Entity( "func_door", "gate", ( 0, 944, 56 ), model="gate", movedir=-1, speed=80, wait=-1, lip=2, no_touch=1, locked=1, snd_open="relay_door" )
	gate.Box( ( -48, 938, 0 ), ( 48, 950, 112 ), METAL )
	entities.append( gate )
	entities.append( Light( "gate_light", ( 0, 900, 136 ), ( 160, 160, 160 ), "1 0.1 0.05", noshadows=1 ) )

	# a bit of light everywhere, so the shadows aren't black
	entities.append( Light( "ambient", ( 0, 544, 144 ), ( 640, 1100, 420 ), "0.05 0.055 0.07", texture="lights/ambient" ) )

	WriteSection( "hall", world, entities )

	# last room: the relay
	world = Entity( "worldspawn" )
	entities = []
	Room( world, ( -192, 960, 0 ), ( 192, 1344, 256 ), doorSouth=True )
	world.Box( ( -64, 1120, 0 ), ( 64, 1248, 16 ), METAL )
	world.Box( ( -16, 1168, 16 ), ( 16, 1200, 160 ), METAL )
	ring = Entity( "func_rotating", "ring", ( 0, 1184, 184 ), model="ring", speed=90 )
	ring.Box( ( -40, 1176, 180 ), ( 40, 1192, 188 ), CORE )
	ring.Box( ( -8, 1144, 180 ), ( 8, 1224, 188 ), CORE )
	entities.append( ring )
	entities.append( Light( "relay_dim", ( 0, 1040, 200 ), ( 300, 300, 260 ), "0.3 0.36 0.48" ) )
	entities.append( Light( "relay_light", ( 0, 1100, 210 ), ( 420, 420, 320 ), "0.4 0.9 1", start_off=1 ) )
	finish = Entity( "trigger_once", "finish", ( 0, 1184, 48 ), call="PowerUp" )
	finish.keys[ "model" ] = "finish"
	finish.Box( ( -112, 1072, 0 ), ( 112, 1296, 96 ), TRIGGER )
	entities.append( finish )

	WriteSection( "relay", world, entities )

	with open( Path( "maps/relay.level" ), "w", newline="\n" ) as f:
		f.write( "level {\n\tversion\t1\n\tsettings {\n\t\tspawnclass\tRelayMap\n\t}\n" )
		for name in ( "start", "hall", "relay" ):
			f.write( "\tsection %s {\n\t\tid\t%s\n\t}\n" % ( name, MakeId( name ) ) )
		f.write( "}\n" )


MakeTextures()
MakeSounds()
MakeMap()
