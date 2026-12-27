#!/usr/bin/env python3
"""
Makes the level of the physics test and its prefabs. The result is checked in, so this is only needed to change it:

	python3 samples/physics/source/make_map.py

Compile the level again afterwards, see the README of the sample.
"""

import hashlib
import math
import os

CONTENT = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "content" )

FLOOR	= "textures/dev/gray"
WALL	= "textures/dev/dark"
CRATE	= "textures/dev/orange"
MARK	= "textures/dev/green"
NODRAW	= "textures/common/nodraw"
GLASS	= "textures/physics/glass"
LADDER	= "textures/physics/ladder"
WATER	= "textures/physics/water"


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
		"""planes are ( normal, distance from the origin of the prefab, material )"""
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


class Placement:
	"""a prefab in a level or in another prefab, overrides has the keys that are different for an entity in it"""
	def __init__( self, name, source, origin, overrides=None ):
		self.name = name
		self.source = source
		self.origin = origin
		self.overrides = overrides or {}

	def Write( self, f, path ):
		f.write( "\tprefab %s {\n\t\tid\t%s\n" % ( self.name, MakeId( path, self.name ) ) )
		f.write( "\t\tsource\t%s\n\t\torigin\t%g %g %g\n" % ( self.source, *self.origin ) )
		for entity, keys in self.overrides.items():
			f.write( "\t\toverride %s {\n" % entity )
			for key, value in keys.items():
				f.write( "\t\t\t%s\t%s\n" % ( key, value ) )
			f.write( "\t\t}\n" )
		f.write( "\t}\n" )


class Prefab:
	"""positions are relative to where the prefab is placed"""
	def __init__( self, name ):
		self.name = name
		self.world = Entity( "worldspawn" )
		self.entities = []

	def Add( self, classname, name, origin, **keys ):
		self.entities.append( Entity( classname, name, origin, **keys ) )
		return self.entities[ -1 ]

	def Box( self, name, center, size, **keys ):
		"""a crate of any size"""
		box = self.Add( "moveable", name, center, model=name, nodrop=1, **keys )
		box.Box( [ c - s / 2 for c, s in zip( center, size ) ], [ c + s / 2 for c, s in zip( center, size ) ], CRATE )

	def Crate( self, name, center, **keys ):
		self.entities.append( Placement( name, "prefabs/crate", center, { "crate": keys } if keys else None ) )

	def Write( self, folder ):
		os.makedirs( os.path.join( CONTENT, folder ), exist_ok=True )
		with open( os.path.join( CONTENT, folder, self.name + ".prefab" ), "w", newline="\n" ) as f:
			f.write( "prefab %s {\n\tversion\t1\n" % self.name )
			self.world.WriteBrushes( f, self.name, "\t" )
			for entity in self.entities:
				entity.Write( f, self.name )
			f.write( "}\n" )


def MakePrefabs():
	"""the ones that are placed more than once"""
	crate = Prefab( "crate" )
	crate.Box( "crate", ( 0, 0, 0 ), ( 32, 32, 32 ), bouncyness=0 )
	crate.Write( "prefabs" )

	barrel = Prefab( "barrel" )
	barrel.Add( "moveable", "barrel", ( 0, 0, 0 ), model="barrel", nodrop=1, mass=30 ).Cylinder( ( 0, 0, 0 ), 14, 48, 10, CRATE )
	barrel.Write( "prefabs" )


def Room():
	room = Prefab( "room" )
	world = room.world
	x0, y0, z0, x1, y1, z1, t = -768, -1024, 0, 768, 512, 384, 16
	world.Box( ( x0 - t, y0 - t, z0 - t ), ( x1 + t, y1 + t, z0 ), NODRAW, top=FLOOR )
	world.Box( ( x0 - t, y0 - t, z1 ), ( x1 + t, y1 + t, z1 + t ), NODRAW, bottom=WALL )
	world.Box( ( x0 - t, y0, z0 ), ( x0, y1, z1 ), NODRAW, east=WALL )
	world.Box( ( x1, y0, z0 ), ( x1 + t, y1, z1 ), NODRAW, west=WALL )
	world.Box( ( x0 - t, y1, z0 ), ( x1 + t, y1 + t, z1 ), NODRAW, south=WALL )
	world.Box( ( x0 - t, y0 - t, z0 ), ( x1 + t, y0, z1 ), NODRAW, north=WALL )

	room.Add( "info_player_start", "start", ( 0, -440, 8 ), angle=90 )
	for i, ( x, y ) in enumerate( ( ( -480, -200 ), ( 0, -200 ), ( 480, -200 ), ( -480, 240 ), ( 0, 240 ), ( 480, 240 ),
							( -480, -760 ), ( 0, -760 ), ( 480, -760 ) ) ):
		room.Add( "light", "light_%d" % i, ( x, y, 330 ), light_radius="480 480 420", _color="0.56 0.6 0.67" )
	room.Add( "env_probe", "probe", ( ( x0 + x1 ) / 2, ( y0 + y1 ) / 2, ( z0 + z1 ) / 2 ), probe_radius="%g %g %g" % ( ( x1 - x0 ) / 2, ( y1 - y0 ) / 2, ( z1 - z0 ) / 2 ), probe_strength=2 )
	return room


def Ramp():
	"""crates with different friction on a ramp, which rises by 1 for 2 units to the north"""
	ramp = Prefab( "ramp" )
	length = math.sqrt( 5 )
	ramp.world.Brush( (
		( ( -1, 0, 0 ), 128, WALL ), ( ( 1, 0, 0 ), 128, WALL ), ( ( 0, 1, 0 ), 192, WALL ), ( ( 0, 0, -1 ), 0, NODRAW ),
		( ( 0, -1 / length, 2 / length ), 192 / length, FLOOR ) ) )
	for i, friction in enumerate( ( 0.1, 0.4, 0.9 ) ):
		ramp.Crate( "crate_%d" % i, ( -80 + i * 80, 96, 180 ), friction=friction )
	return ramp


def Tower():
	"""has to stay"""
	tower = Prefab( "tower" )
	for i in range( 8 ):
		tower.Crate( "crate_%d" % i, ( 0, 0, 16.25 + i * 32.25 ) )
	return tower


def Wall():
	"""a wall of crates and something heavy that flies into it"""
	wall = Prefab( "wall" )
	for row in range( 5 ):
		for column in range( 6 - row % 2 ):
			wall.Crate( "crate_%d_%d" % ( row, column ), ( -80 + column * 32.5 + row % 2 * 16, 0, 16.25 + row * 32.25 ), bouncyness=0.1 )
	ball = wall.Add( "moveable", "ball", ( 0, -360, 60 ), model="ball", mass=200, init_velocity="0 700 120", nodrop=1 )
	ball.Cylinder( ( 0, -360, 60 ), 24, 48, 10, MARK )
	return wall


def Bounce():
	"""falls onto the floor and bounces"""
	bounce = Prefab( "bounce" )
	for i, bouncyness in enumerate( ( 0, 0.5, 0.9 ) ):
		bounce.Box( "box_%d" % i, ( -60 + i * 60, 0, 250 ), ( 24, 24, 24 ), bouncyness=bouncyness )
	return bounce


def Dominoes():
	dominoes = Prefab( "dominoes" )
	for i in range( 10 ):
		keys = { "init_velocity": "60 0 0" } if i == 0 else {}
		dominoes.Box( "domino_%d" % i, ( -180 + i * 40, 0, 32.25 ), ( 8, 32, 64 ), bouncyness=0, **keys )
	return dominoes


def Bullet():
	"""too fast for a thin wall?"""
	bullet = Prefab( "bullet" )
	bullet.world.Box( ( 240, -100, 0 ), ( 242, 100, 128 ), WALL )
	# keeps it away from the lift when it bounces back
	bullet.world.Box( ( -240, -100, 0 ), ( -232, 100, 128 ), WALL )
	bullet.Box( "bullet", ( -160, 0, 64 ), ( 8, 8, 8 ), init_velocity="4000 0 0", mass=2 )
	return bullet


def Lift():
	"""carries two crates"""
	lift = Prefab( "lift" )
	lift.Add( "func_mover", "lift", ( 0, 0, 4 ), model="lift" ).Box( ( -64, -64, 0 ), ( 64, 64, 8 ), MARK )
	lift.Crate( "crate_0", ( -20, 0, 24.25 ) )
	lift.Crate( "crate_1", ( 30, 0, 24.25 ) )
	return lift


def Window():
	"""a barrel that explodes, throws pieces around and breaks a window"""
	window = Prefab( "window" )
	bomb = window.Add( "moveable", "bomb", ( 0, -66, 24.25 ), model="bomb", spawnclass="idExplodingBarrel", nodrop=1, mass=30 )
	bomb.Cylinder( ( 0, -66, 24.25 ), 14, 48, 10, MARK )
	for i in range( 8 ):
		bomb.keys[ "def_debris%d" % i ] = "physics_debris"
	window.world.Box( ( -80, -8, 0 ), ( -64, 8, 144 ), WALL )
	window.world.Box( ( 64, -8, 0 ), ( 80, 8, 144 ), WALL )
	glass = window.Add( "func_static", "glass", ( 0, 0, 80 ), model="glass", spawnclass="idBrittleFracture", friction=0.5 )
	glass.Box( ( -63, -0.5, 17 ), ( 63, 0.5, 143 ), NODRAW, south=GLASS )
	# the shape of the pieces, physics_debris.decl has its full name
	window.Add( "func_static", "debris_model", ( 0, 40, 4 ), model="debris_model", hide=1 ).Box( ( -4, 34, 2 ), ( 4, 46, 6 ), MARK )
	return window


def Stairs():
	"""somebody falls down the stairs"""
	stairs = Prefab( "stairs" )
	stairs.world.Box( ( -60, 0, 0 ), ( 60, 80, 128 ), WALL, top=FLOOR )
	for i in range( 7 ):
		stairs.world.Box( ( -60, -16 - i * 16, 0 ), ( 60, -i * 16, 112 - i * 16 ), WALL, top=FLOOR )
	stairs.Add( "physics_ragdoll", "ragdoll", ( 0, 30, 129 ), angle=270, nodrop=1, init_velocity="0 -250 0" )
	return stairs


def Pile():
	"""three fall on top of each other"""
	pile = Prefab( "pile" )
	for i in range( 3 ):
		pile.Add( "physics_ragdoll", "ragdoll_%d" % i, ( i * 6, 0, 20 + i * 80 ), angle=i * 70, nodrop=1 )
	return pile


def Chain():
	"""a chain, and a crate that hits it"""
	chain = Prefab( "chain" )
	chain.Add( "physics_chain", "chain", ( 0, 0, 384 ), model="link", links=8, length=240, width=6 )
	chain.Add( "func_static", "link", ( 0, 60, 20 ), model="link", hide=1 ).Box( ( -2, 58, 6 ), ( 2, 62, 34 ), MARK )
	chain.Box( "box", ( 0, -90, 200 ), ( 24, 24, 24 ), init_velocity="0 500 150", mass=20 )
	return chain


def Furniture():
	"""things that aren't convex: a box flies through an arch, others are on and below tables"""
	furniture = Prefab( "furniture" )
	arch = furniture.Add( "moveable", "arch", ( -180, 0, 40 ), model="arch", nodrop=1, mass=80 )
	stones, inner, outer, top = 7, 24, 40, 40
	for side in ( -1, 1 ):
		center = -180 + side * ( inner + outer ) / 2
		arch.Box( ( center - 8, -12, 0.25 ), ( center + 8, 12, top ), CRATE )
	for i in range( stones ):
		a, b = math.pi * i / stones, math.pi * ( i + 1 ) / stones
		middle = ( a + b ) / 2
		c, s, flat = math.cos( middle ), math.sin( middle ), math.cos( ( b - a ) / 2 )
		# the planes go through the center of the arch, which is between its feet
		def Plane( normal, dist, material ):
			return ( normal, dist + normal[ 0 ] * -180 + normal[ 2 ] * top, material )
		arch.Brush( (
			Plane( ( c, 0, s ), outer * flat, CRATE ), Plane( ( -c, 0, -s ), -inner * flat, CRATE ),
			Plane( ( math.sin( a ), 0, -math.cos( a ) ), 0, MARK ), Plane( ( -math.sin( b ), 0, math.cos( b ) ), 0, MARK ),
			( ( 0, 1, 0 ), 12, CRATE ), ( ( 0, -1, 0 ), 12, CRATE ) ) )
	furniture.Box( "arch_box", ( -180, -70, 30 ), ( 16, 16, 16 ), init_velocity="0 400 40" )

	table = furniture.Add( "moveable", "table", ( -50, 0, 20 ), model="table", nodrop=1, mass=30 )
	table.Box( ( -90, -30, 32.25 ), ( -10, 30, 36.25 ), CRATE )
	for x in ( -87, -19 ):
		for y in ( -27, 21 ):
			table.Box( ( x, y, 0.25 ), ( x + 6, y + 6, 32.25 ), WALL )
	furniture.Box( "table_box", ( -50, 0, 12.25 ), ( 24, 24, 24 ) )
	furniture.Box( "table_load", ( -60, 5, 60 ), ( 16, 16, 16 ) )

	# this one is a model
	furniture.Add( "moveable", "round_table", ( 90, 0, 40 ), model="models/table.gltf", nodrop=1, mass=30, bouncyness=0.2, init_velocity="30 0 0" )
	return furniture


def Playground():
	playground = Prefab( "playground" )
	for i in range( 4 ):
		playground.entities.append( Placement( "barrel_%d" % i, "prefabs/barrel", ( 80 + i * 50, 0, 24.25 ) ) )
	for i in range( 4 ):
		size = 24 + i * 8
		playground.Box( "box_%d" % i, ( -200 + i * 50, 0, 12.25 + i * 4 ), ( size, size, size ), mass=10 + i * 20 )
	return playground


def Pool():
	"""a ladder leads up to it"""
	pool = Prefab( "pool" )
	x, y, t, height = 72, 128, 12, 112
	pool.world.Box( ( -x, -y, 0 ), ( x, -y + t, height ), WALL, top=FLOOR )
	pool.world.Box( ( -x, y - t, 0 ), ( x, y, height ), WALL, top=FLOOR )
	pool.world.Box( ( -x, -y + t, 0 ), ( -x + t, y - t, height ), WALL, top=FLOOR )
	pool.world.Box( ( x - t, -y + t, 0 ), ( x, y - t, height ), WALL, top=FLOOR )
	pool.world.Box( ( -x + t, -y + t, 0 ), ( x - t, y - t, height - 12 ), WATER )
	# outside and inside
	pool.world.Box( ( -20, -y - 4, 0 ), ( 20, -y, height ), LADDER )
	pool.world.Box( ( -20, -y + t, 0 ), ( 20, -y + t + 4, height ), LADDER )
	return pool


def Patrol():
	"""a character that walks over steps and a ramp"""
	patrol = Prefab( "patrol" )
	for i in range( 3 ):
		patrol.world.Box( ( -120 + i * 24, -48, 0 ), ( -96 + i * 24, 48, 16 + i * 16 ), WALL, top=FLOOR )
	patrol.world.Box( ( -48, -48, 0 ), ( 32, 48, 48 ), WALL, top=FLOOR )
	length = math.sqrt( 5 )
	patrol.world.Brush( (
		( ( -1, 0, 0 ), -32, WALL ), ( ( 0, 1, 0 ), 48, WALL ), ( ( 0, -1, 0 ), 48, WALL ), ( ( 0, 0, -1 ), 0, NODRAW ),
		( ( 1 / length, 0, 2 / length ), 128 / length, FLOOR ) ) )
	for i, position in enumerate( ( ( -184, 0, 8 ), ( -8, 0, 56 ), ( 192, 0, 8 ) ) ):
		patrol.Add( "path_corner", "goal_%d" % i, position )
	patrol.Add( "physics_walker", "walker", ( -220, 0, 1 ) )
	return patrol


def Track():
	"""a car drives over bumps and a ramp, turns around and comes back. Another one is parked on a slope"""
	track = Prefab( "track" )
	for i in range( 4 ):
		# the bumps are only below the wheels of one side
		y = 29 if i % 2 else -29
		track.world.Box( ( -420 + i * 60, y - 16, 0 ), ( -404 + i * 60, y + 16, 5 ), MARK )
	# both rise by 1 for 4 units to the east
	length = math.sqrt( 17 )
	for x, y in ( ( 0, 0 ), ( 560, -240 ) ):
		track.world.Brush( (
			( ( 1, 0, 0 ), x + 160, WALL ), ( ( 0, 1, 0 ), y + 48, WALL ), ( ( 0, -1, 0 ), 48 - y, WALL ), ( ( 0, 0, -1 ), 0, NODRAW ),
			( ( -1 / length, 0, 4 / length ), -x / length, FLOOR ) ) )
	track.Add( "physics_car", "car", ( -600, 0, 1 ) )
	track.Add( "physics_car", "parked", ( 650, -240, 26 ) )
	return track


def MakeLevel():
	parts = (
		( Room(), ( 0, 0, 0 ) ),
		( Ramp(), ( -608, 304, 0 ) ),
		( Tower(), ( -340, 300, 0 ) ),
		( Wall(), ( 0, 300, 0 ) ),
		( Bounce(), ( 260, 400, 0 ) ),
		( Dominoes(), ( 400, 180, 0 ) ),
		( Bullet(), ( 460, 0, 0 ) ),
		( Lift(), ( -600, -100, 0 ) ),
		( Window(), ( 480, -264, 0 ) ),
		( Stairs(), ( -380, 60, 0 ) ),
		( Pile(), ( -240, -40, 0 ) ),
		( Chain(), ( -150, -100, 0 ) ),
		( Playground(), ( 0, -300, 0 ) ),
		( Furniture(), ( -540, -280, 0 ) ),
		( Pool(), ( 684, 368, 0 ) ),
		( Patrol(), ( -400, -440, 0 ) ),
		( Track(), ( 0, -620, 0 ) ),
	)
	with open( os.path.join( CONTENT, "maps", "physics.level" ), "w", newline="\n" ) as f:
		f.write( "level {\n\tversion\t1\n\tsettings {\n\t\tspawnclass\tPhysicsMap\n\t}\n" )
		for prefab, origin in parts:
			prefab.Write( "maps/physics" )
			Placement( prefab.name, "maps/physics/" + prefab.name, origin ).Write( f, "level" )
		f.write( "}\n" )


MakePrefabs()
MakeLevel()
