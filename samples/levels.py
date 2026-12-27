"""
Writes level and prefab files, for the scripts that make the content of the samples. docs/Levels.md describes the format.

Positions are relative to the level or prefab that something is in, also those of the meshes of an entity.
"""

import hashlib
import math

TEXTURE_SCALE	= 1 / 128		# a texture is 128 units wide


def Dot( a, b ):
	return sum( x * y for x, y in zip( a, b ) )


def Number( value ):
	"""six digits after the point are enough"""
	text = ( "%.6f" % value ).rstrip( "0" ).rstrip( "." )
	return "0" if text == "-0" else text


def Numbers( values ):
	return " ".join( Number( value ) for value in values )


def MakeId( *names ):
	"""the ids stay the same when the script runs again, and start with a letter so they are never read as a number"""
	number = int( hashlib.md5( "/".join( str( name ) for name in names ).encode() ).hexdigest()[ :16 ], 16 )
	return "%016x" % ( number | 0xa << 60 )


def BoxPlanes( mins, maxs, material, **faces ):
	"""The faces are east, west, north, south, top and bottom, and can have their own material"""
	planes = []
	for axis, sign, name in ( ( 0, 1, "east" ), ( 0, -1, "west" ), ( 1, 1, "north" ), ( 1, -1, "south" ), ( 2, 1, "top" ), ( 2, -1, "bottom" ) ):
		assert mins[ axis ] < maxs[ axis ]
		normal = [ 0, 0, 0 ]
		normal[ axis ] = sign
		planes.append( ( normal, maxs[ axis ] if sign > 0 else -mins[ axis ], faces.get( name, material ) ) )
	return planes


def Corner( a, b, c ):
	"""where three planes meet, or None"""
	( n0, d0, _ ), ( n1, d1, _ ), ( n2, d2, _ ) = a, b, c
	def Cross( u, v ):
		return ( u[ 1 ] * v[ 2 ] - u[ 2 ] * v[ 1 ], u[ 2 ] * v[ 0 ] - u[ 0 ] * v[ 2 ], u[ 0 ] * v[ 1 ] - u[ 1 ] * v[ 0 ] )
	c12, c20, c01 = Cross( n1, n2 ), Cross( n2, n0 ), Cross( n0, n1 )
	det = Dot( n0, c12 )
	if abs( det ) < 1e-6:
		return None
	return tuple( ( d0 * c12[ i ] + d1 * c20[ i ] + d2 * c01[ i ] ) / det for i in range( 3 ) )


def TextureAxes( normal ):
	"""the texture is upright on walls"""
	length = math.hypot( normal[ 0 ], normal[ 1 ] )
	if length < 1e-6:
		return ( 0, 1, 0 ), ( normal[ 2 ], 0, 0 )
	x, y = normal[ 0 ] / length, normal[ 1 ] / length
	return ( -y, x, 0 ), ( normal[ 2 ] * x, normal[ 2 ] * y, -length )


class Mesh:
	"""a closed convex shape. The planes are ( normal, distance, material )"""
	def __init__( self, planes ):
		self.verts = []
		self.faces = []
		corners = [ [] for plane in planes ]
		for i in range( len( planes ) ):
			for j in range( i + 1, len( planes ) ):
				for k in range( j + 1, len( planes ) ):
					corner = Corner( planes[ i ], planes[ j ], planes[ k ] )
					if corner is None or any( Dot( normal, corner ) > dist + 1e-4 for normal, dist, material in planes ):
						continue
					index = next( ( n for n, v in enumerate( self.verts ) if math.dist( v, corner ) < 1e-3 ), len( self.verts ) )
					if index == len( self.verts ):
						self.verts.append( corner )
					for plane in ( i, j, k ):
						if index not in corners[ plane ]:
							corners[ plane ].append( index )
		for ( normal, dist, material ), face in zip( planes, corners ):
			assert len( face ) >= 3
			# counter-clockwise when looking at the front
			s, t = TextureAxes( normal )
			middle = [ sum( self.verts[ index ][ i ] for index in face ) / len( face ) for i in range( 3 ) ]
			def Angle( index ):
				d = [ a - b for a, b in zip( self.verts[ index ], middle ) ]
				return -math.atan2( Dot( d, t ), Dot( d, s ) )
			self.faces.append( ( normal, material, sorted( face, key=Angle ) ) )

	def Write( self, f, id, origin, indent ):
		mins = [ min( v[ i ] for v in self.verts ) for i in range( 3 ) ]
		materials = []
		for normal, material, face in self.faces:
			if material not in materials:
				materials.append( material )

		f.write( indent + "mesh {\n" )
		f.write( indent + "\tid\t%s\n" % id )
		f.write( indent + "\torigin\t%s\n" % Numbers( a - b for a, b in zip( mins, origin ) ) )
		for i, material in enumerate( materials ):
			f.write( indent + "\tmaterial\t%d %s\n" % ( i + 1, material ) )
		for i, v in enumerate( self.verts ):
			f.write( indent + "\tvertex\t%d %s\n" % ( i + 1, Numbers( a - b for a, b in zip( v, mins ) ) ) )
		for i, ( normal, material, face ) in enumerate( self.faces ):
			axes = []
			for axis in TextureAxes( normal ):
				axis = [ a * TEXTURE_SCALE for a in axis ]
				# textures continue from one mesh to the next
				axes += [ *axis, Dot( axis, mins ) % 1 ]
			corners = " ".join( str( index + 1 ) for index in face )
			f.write( indent + "\tface\t%d %d %s %s\n" % ( i + 1, materials.index( material ) + 1, " ".join( "%.9g" % ( a + 0 ) for a in axes ), corners ) )
		f.write( indent + "}\n" )


class Volume:
	"""a convex shape that can't be seen, with one material"""
	def __init__( self, planes ):
		self.planes = planes

	def Write( self, f, id, origin, indent ):
		f.write( indent + "volume {\n" )
		f.write( indent + "\tid\t%s\n" % id )
		f.write( indent + "\tmaterial\t%s\n" % self.planes[ 0 ][ 2 ] )
		for normal, dist, material in self.planes:
			f.write( indent + "\tside\t%s\n" % Numbers( ( *normal, Dot( normal, origin ) - dist ) ) )
		f.write( indent + "}\n" )


class Entity:
	def __init__( self, classname, name, origin, **keys ):
		self.name = name
		self.origin = origin
		self.keys = { "classname": classname, "origin": Numbers( origin ) }
		self.keys.update( { key: str( value ) for key, value in keys.items() } )
		self.shapes = []

	def Box( self, mins, maxs, material, **faces ):
		self.shapes.append( Mesh( BoxPlanes( mins, maxs, material, **faces ) ) )

	def Convex( self, planes ):
		self.shapes.append( Mesh( planes ) )

	def Cylinder( self, center, radius, height, sides, material ):
		planes = [ ( ( 0, 0, 1 ), center[ 2 ] + height / 2, material ), ( ( 0, 0, -1 ), height / 2 - center[ 2 ], material ) ]
		for i in range( sides ):
			angle = 2 * math.pi * i / sides
			normal = ( math.cos( angle ), math.sin( angle ), 0 )
			planes.append( ( normal, radius + Dot( normal, center ), material ) )
		self.Convex( planes )

	def Volume( self, mins, maxs, material ):
		self.shapes.append( Volume( BoxPlanes( mins, maxs, material ) ) )

	def WriteShapes( self, f, path, indent ):
		for i, shape in enumerate( self.shapes ):
			shape.Write( f, MakeId( path, "shape", i ), self.origin, indent )

	def Write( self, f, path ):
		f.write( "\tentity %s {\n" % self.name )
		f.write( "\t\tid\t%s\n" % MakeId( path, self.name ) )
		for key, value in self.keys.items():
			f.write( "\t\t%s\t%s\n" % ( key, value ) )
		self.WriteShapes( f, path + "/" + self.name, "\t\t" )
		f.write( "\t}\n" )


class World( Entity ):
	"""the meshes that don't belong to an entity"""
	def __init__( self ):
		super().__init__( "worldspawn", "world", ( 0, 0, 0 ) )


class Placement:
	"""a prefab, or a model without an entity. overrides has the keys that are different for an entity in the prefab"""
	def __init__( self, kind, name, origin, overrides=None, **keys ):
		self.kind = kind
		self.name = name
		self.keys = { "origin": Numbers( origin ) }
		self.keys.update( { key: str( value ) for key, value in keys.items() } )
		self.overrides = overrides or {}

	def Write( self, f, path ):
		f.write( "\t%s %s {\n\t\tid\t%s\n" % ( self.kind, self.name, MakeId( path, self.name ) ) )
		for key, value in self.keys.items():
			f.write( "\t\t%s\t%s\n" % ( key, value ) )
		for entity, keys in self.overrides.items():
			f.write( "\t\toverride %s {\n" % entity )
			for key, value in keys.items():
				f.write( "\t\t\t%s\t%s\n" % ( key, value ) )
			f.write( "\t\t}\n" )
		f.write( "\t}\n" )


def WritePrefab( path, name, world, entities ):
	with open( path, "w", newline="\n" ) as f:
		f.write( "prefab %s {\n\tversion\t1\n" % name )
		world.WriteShapes( f, name, "\t" )
		for entity in entities:
			entity.Write( f, name )
		f.write( "}\n" )


def WriteLevel( path, settings, world, entities ):
	with open( path, "w", newline="\n" ) as f:
		f.write( "level {\n\tversion\t1\n\tsettings {\n" )
		for key, value in settings.items():
			f.write( "\t\t%s\t%s\n" % ( key, value ) )
		f.write( "\t}\n" )
		world.WriteShapes( f, "level", "\t" )
		for entity in entities:
			entity.Write( f, "level" )
		f.write( "}\n" )
