#!/usr/bin/env python3
"""
Makes the level of the physics test. The result is checked in, so this is only needed to change it:

	python3 samples/physics/source/make_map.py

Compile the level again afterwards, see the README of the sample.
"""

import hashlib
import math
import os

MAPS = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "content", "maps" )

FLOOR	= "textures/dev/gray"
WALL	= "textures/dev/dark"
CRATE	= "textures/dev/orange"
MARK	= "textures/dev/green"
NODRAW	= "textures/common/nodraw"
GLASS	= "textures/physics/glass"


class Entity:
	def __init__( self, classname, name=None, origin=None, **keys ):
		self.keys = { "classname": classname }
		if name:
			self.keys[ "name" ] = name
		self.origin = origin or ( 0, 0, 0 )
		if origin:
			self.keys[ "origin" ] = "%g %g %g" % tuple( origin )
		self.keys.update( { key: str( value ) for key, value in keys.items() } )
		self.brushes = []

	def Brush( self, planes ):
		"""planes are ( normal, distance from the world's origin, material )"""
		lines = []
		for normal, dist, material in planes:
			dist -= sum( n * o for n, o in zip( normal, self.origin ) )
			lines.append( "%.7g %.7g %.7g %.7g 0.0078125 0 0 0 0.0078125 0 %s" % ( *normal, -dist, material ) )
		self.brushes.append( lines )

	def Box( self, mins, maxs, material, **faces ):
		planes = []
		for axis, sign, name in ( ( 0, 1, "east" ), ( 0, -1, "west" ), ( 1, 1, "north" ), ( 1, -1, "south" ), ( 2, 1, "top" ), ( 2, -1, "bottom" ) ):
			assert mins[ axis ] < maxs[ axis ]
			normal = [ 0, 0, 0 ]
			normal[ axis ] = sign
			planes.append( ( normal, maxs[ axis ] if sign > 0 else -mins[ axis ], faces.get( name, material ) ) )
		self.Brush( planes )

	def Cylinder( self, center, radius, height, sides, material ):
		planes = [ ( ( 0, 0, 1 ), center[ 2 ] + height / 2, material ), ( ( 0, 0, -1 ), height / 2 - center[ 2 ], material ) ]
		for i in range( sides ):
			angle = 2 * math.pi * i / sides
			normal = ( math.cos( angle ), math.sin( angle ), 0 )
			planes.append( ( normal, radius + normal[ 0 ] * center[ 0 ] + normal[ 1 ] * center[ 1 ], material ) )
		self.Brush( planes )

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


entities = []


def Crate( name, center, size, **keys ):
	crate = Entity( "moveable", name, center, model=name, **keys )
	crate.Box( [ c - s / 2 for c, s in zip( center, size ) ], [ c + s / 2 for c, s in zip( center, size ) ], CRATE )
	entities.append( crate )


def MakeMap():
	world = Entity( "worldspawn" )

	x0, y0, z0, x1, y1, z1, t = -768, -512, 0, 768, 512, 384, 16
	world.Box( ( x0 - t, y0 - t, z0 - t ), ( x1 + t, y1 + t, z0 ), NODRAW, top=FLOOR )
	world.Box( ( x0 - t, y0 - t, z1 ), ( x1 + t, y1 + t, z1 + t ), NODRAW, bottom=WALL )
	world.Box( ( x0 - t, y0, z0 ), ( x0, y1, z1 ), NODRAW, east=WALL )
	world.Box( ( x1, y0, z0 ), ( x1 + t, y1, z1 ), NODRAW, west=WALL )
	world.Box( ( x0 - t, y1, z0 ), ( x1 + t, y1 + t, z1 ), NODRAW, south=WALL )
	world.Box( ( x0 - t, y0 - t, z0 ), ( x1 + t, y0, z1 ), NODRAW, north=WALL )

	entities.append( Entity( "info_player_start", "start", ( 0, -440, 8 ), angle=90 ) )
	for i, ( x, y ) in enumerate( ( ( -480, -200 ), ( 0, -200 ), ( 480, -200 ), ( -480, 240 ), ( 0, 240 ), ( 480, 240 ) ) ):
		entities.append( Entity( "light", "light_%d" % i, ( x, y, 330 ), light_radius="480 480 420", _color="0.42 0.45 0.5" ) )
	entities.append( Entity( "light", "ambient", ( 0, 0, 192 ), light_radius="1000 800 500", _color="0.12 0.12 0.14", texture="lights/ambient" ) )

	# crates with different friction on a ramp, which rises by 1 for 2 units to the north
	length = math.sqrt( 5 )
	world.Brush( (
		( ( -1, 0, 0 ), 736, WALL ), ( ( 1, 0, 0 ), -480, WALL ), ( ( 0, 1, 0 ), 496, WALL ), ( ( 0, 0, -1 ), 0, NODRAW ),
		( ( 0, -1 / length, 2 / length ), -112 / length, FLOOR ) ) )
	for i, friction in enumerate( ( 0.1, 0.4, 0.9 ) ):
		x = -688 + i * 80
		Crate( "ramp_%d" % i, ( x, 400, 180 ), ( 32, 32, 32 ), friction=friction, bouncyness=0, nodrop=1 )

	# a tower that has to stay
	for i in range( 8 ):
		Crate( "tower_%d" % i, ( -340, 300, 16.25 + i * 32.25 ), ( 32, 32, 32 ), bouncyness=0, nodrop=1 )

	# a wall of crates and something heavy that flies into it
	for row in range( 5 ):
		for column in range( 6 - row % 2 ):
			Crate( "wall_%d_%d" % ( row, column ), ( -80 + column * 32.5 + row % 2 * 16, 300, 16.25 + row * 32.25 ), ( 32, 32, 32 ), bouncyness=0.1, nodrop=1 )
	ball = Entity( "moveable", "ball", ( 0, -60, 60 ), model="ball", mass=200, init_velocity="0 700 120", nodrop=1 )
	ball.Cylinder( ( 0, -60, 60 ), 24, 48, 10, MARK )
	entities.append( ball )

	# falls onto the floor and bounces
	for i, bouncyness in enumerate( ( 0, 0.5, 0.9 ) ):
		Crate( "bounce_%d" % i, ( 200 + i * 60, 400, 250 ), ( 24, 24, 24 ), bouncyness=bouncyness, nodrop=1 )

	# dominoes
	for i in range( 10 ):
		keys = { "init_velocity": "60 0 0" } if i == 0 else {}
		Crate( "domino_%d" % i, ( 220 + i * 40, 180, 32.25 ), ( 8, 32, 64 ), bouncyness=0, nodrop=1, **keys )

	# too fast for a thin wall?
	world.Box( ( 700, -100, 0 ), ( 702, 100, 128 ), WALL )
	# keeps it away from the lift when it bounces back
	world.Box( ( 220, -100, 0 ), ( 228, 100, 128 ), WALL )
	Crate( "bullet", ( 300, 0, 64 ), ( 8, 8, 8 ), init_velocity="4000 0 0", nodrop=1, mass=2 )

	# carried by a lift
	lift = Entity( "func_mover", "lift", ( -600, -100, 4 ), model="lift" )
	lift.Box( ( -664, -164, 0 ), ( -536, -36, 8 ), MARK )
	entities.append( lift )
	Crate( "lift_0", ( -620, -100, 24.25 ), ( 32, 32, 32 ), bouncyness=0, nodrop=1 )
	Crate( "lift_1", ( -570, -100, 24.25 ), ( 32, 32, 32 ), bouncyness=0, nodrop=1 )

	# a barrel that explodes, throws pieces around and breaks a window
	bomb = Entity( "moveable", "bomb", ( 480, -330, 24.25 ), model="bomb", spawnclass="idExplodingBarrel", nodrop=1, mass=30 )
	bomb.Cylinder( ( 480, -330, 24.25 ), 14, 48, 10, MARK )
	for i in range( 8 ):
		bomb.keys[ "def_debris%d" % i ] = "physics_debris"
	entities.append( bomb )
	world.Box( ( 400, -272, 0 ), ( 416, -256, 144 ), WALL )
	world.Box( ( 544, -272, 0 ), ( 560, -256, 144 ), WALL )
	glass = Entity( "func_static", "glass", ( 480, -264, 80 ), model="glass", spawnclass="idBrittleFracture", friction=0.5 )
	glass.Box( ( 417, -264.5, 17 ), ( 543, -263.5, 143 ), NODRAW, south=GLASS )
	entities.append( glass )
	# the shape of the pieces
	debris = Entity( "func_static", "debris_model", ( 750, -500, 4 ), model="debris_model", hide=1 )
	debris.Box( ( 746, -506, 2 ), ( 754, -494, 6 ), MARK )
	entities.append( debris )

	# somebody who falls down the stairs, and three more who fall on top of each other
	world.Box( ( -440, 60, 0 ), ( -320, 140, 128 ), WALL, top=FLOOR )
	for i in range( 7 ):
		world.Box( ( -440, 44 - i * 16, 0 ), ( -320, 60 - i * 16, 112 - i * 16 ), WALL, top=FLOOR )
	entities.append( Entity( "physics_ragdoll", "ragdoll_0", ( -380, 90, 129 ), angle=270, nodrop=1, init_velocity="0 -250 0" ) )
	for i in range( 3 ):
		entities.append( Entity( "physics_ragdoll", "ragdoll_%d" % ( i + 1 ), ( -240 + i * 6, -40, 20 + i * 80 ), angle=i * 70, nodrop=1 ) )

	# a chain, and a crate that hits it
	entities.append( Entity( "physics_chain", "chain", ( -150, -100, 384 ), links=8, length=240, width=6 ) )
	link = Entity( "func_static", "chain_link", ( 750, -480, 20 ), model="chain_link", hide=1 )
	link.Box( ( 748, -482, 6 ), ( 752, -478, 34 ), MARK )
	entities.append( link )
	Crate( "chain_crate", ( -150, -190, 200 ), ( 24, 24, 24 ), init_velocity="0 500 150", nodrop=1, mass=20 )

	# to play with
	for i in range( 4 ):
		barrel = Entity( "moveable", "barrel_%d" % i, ( 80 + i * 50, -300, 24.25 ), model="barrel_%d" % i, nodrop=1, mass=30 )
		barrel.Cylinder( ( 80 + i * 50, -300, 24.25 ), 14, 48, 10, CRATE )
		entities.append( barrel )
	for i in range( 4 ):
		Crate( "crate_%d" % i, ( -200 + i * 50, -300, 12.25 + i * 4 ), ( 24 + i * 8, 24 + i * 8, 24 + i * 8 ), nodrop=1, mass=10 + i * 20 )

	os.makedirs( os.path.join( MAPS, "physics" ), exist_ok=True )
	with open( os.path.join( MAPS, "physics", "main.section" ), "w", newline="\n" ) as f:
		f.write( "section main {\n\tversion\t1\n" )
		world.WriteBrushes( f, "main", "\t" )
		for entity in entities:
			entity.Write( f, "main" )
		f.write( "}\n" )

	with open( os.path.join( MAPS, "physics.level" ), "w", newline="\n" ) as f:
		f.write( "level {\n\tversion\t1\n\tsettings {\n\t\tspawnclass\tPhysicsMap\n\t}\n" )
		f.write( "\tsection main {\n\t\tid\t%s\n\t}\n}\n" % MakeId( "main" ) )


MakeMap()
