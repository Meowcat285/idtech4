#!/usr/bin/env python3
"""
Downloads the Sponza atrium and converts it for the engine: the model to glTF, the images to TGA, and a material for each.

Nothing of it is in the repository, because it was "donated to the public" without a clear license.
"""

import array
import hashlib
import json
import multiprocessing
import os
import re
import struct
import sys
import urllib.request
import zipfile
import zlib

URL			= "https://casual-effects.com/g3d/data10/common/model/crytek_sponza/sponza.zip"
SHA256		= "da005cbee0be2df2abc8513f3ceb61bcb6f69aac112babcd9c00169a27c2770c"
SCALE		= 0.008				# from the units of the file to meters

ROOT		= os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." )
CONTENT		= os.path.join( ROOT, "content" )
ARCHIVE		= os.path.join( ROOT, "downloads", "sponza.zip" )

ROUGHNESS	= { "floor": 0.45, "vase": 0.5, "vase_round": 0.5, "vase_hanging": 0.5, "Material__298": 0.6, "flagpole": 0.5, "chain": 0.5 }
TWO_SIDED	= re.compile( "leaf|Material__57|chain|fabric" )
METAL		= { "chain", "flagpole", "vase_hanging" }


def Download():
	if not os.path.exists( ARCHIVE ):
		print( "Downloading 76 MB from " + URL )
		os.makedirs( os.path.dirname( ARCHIVE ), exist_ok=True )
		with urllib.request.urlopen( urllib.request.Request( URL, headers={ "User-Agent": "Mozilla/5.0" } ) ) as response:
			data = response.read()
		with open( ARCHIVE + ".part", "wb" ) as f:
			f.write( data )
		os.replace( ARCHIVE + ".part", ARCHIVE )
	with open( ARCHIVE, "rb" ) as f:
		if hashlib.sha256( f.read() ).hexdigest() != SHA256:
			sys.exit( "%s isn't the expected file. Delete it to download it again" % os.path.normpath( ARCHIVE ) )


def ReadPng( data ):
	"""returns the width, the height, and a list of channels with one byte for each pixel"""
	pos, parts = 8, []
	while pos < len( data ):
		size, kind = struct.unpack( ">I4s", data[ pos:pos + 8 ] )
		if kind == b"IHDR":
			width, height, depth, color, _, _, interlace = struct.unpack( ">IIBBBBB", data[ pos + 8:pos + 21 ] )
		elif kind == b"IDAT":
			parts.append( data[ pos + 8:pos + 8 + size ] )
		pos += size + 12
	channels = { 0: 1, 2: 3, 4: 2, 6: 4 }[ color ]
	assert interlace == 0 and ( depth == 8 or ( depth == 1 and channels == 1 ) )
	raw = zlib.decompress( b"".join( parts ) )
	stride = ( width * channels * depth + 7 ) // 8
	last, pixels = bytearray( stride ), bytearray()
	for y in range( height ):
		start = y * ( stride + 1 )
		method, line = raw[ start ], bytearray( raw[ start + 1:start + 1 + stride ] )
		if method == 1:
			for i in range( channels, stride ):
				line[ i ] = ( line[ i ] + line[ i - channels ] ) & 255
		elif method == 2:
			line = bytearray( ( a + b ) & 255 for a, b in zip( line, last ) )
		elif method == 3:
			for i in range( stride ):
				line[ i ] = ( line[ i ] + ( ( line[ i - channels ] if i >= channels else 0 ) + last[ i ] >> 1 ) ) & 255
		elif method == 4:
			for i in range( stride ):
				a, c = ( line[ i - channels ], last[ i - channels ] ) if i >= channels else ( 0, 0 )
				b = last[ i ]
				da, db, dc = abs( b - c ), abs( a - c ), abs( a + b - c - c )
				line[ i ] = ( line[ i ] + ( a if da <= db and da <= dc else b if db <= dc else c ) ) & 255
		pixels += line
		last = line
	if depth == 1:
		pixels = bytearray( 255 if pixels[ y * stride + ( x >> 3 ) ] & 128 >> ( x & 7 ) else 0 for y in range( height ) for x in range( width ) )
	return width, height, [ pixels[ i::channels ] for i in range( channels ) ]


def WriteTga( path, width, height, channels ):
	"""from the top to the bottom"""
	alpha = len( channels ) == 4
	pixels = bytearray( width * height * len( channels ) )
	for i, channel in enumerate( channels ):
		pixels[ ( 2, 1, 0, 3 )[ i ]::len( channels ) ] = channel
	with open( path, "wb" ) as f:
		f.write( struct.pack( "<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32 if alpha else 24, 0x28 if alpha else 0x20 ) )
		f.write( pixels )


def ConvertImage( job ):
	source, mask, target = job
	with zipfile.ZipFile( ARCHIVE ) as archive:
		width, height, channels = ReadPng( archive.read( source ) )
		if len( channels ) < 3:
			channels = channels[ :1 ] * 3
		channels = channels[ :3 ]
		if mask:
			maskWidth, maskHeight, maskChannels = ReadPng( archive.read( mask ) )
			assert ( maskWidth, maskHeight ) == ( width, height )
			channels.append( maskChannels[ 0 ] )
	WriteTga( os.path.join( CONTENT, "textures", "sponza", target ), width, height, channels )
	return target


def ReadMaterials( archive ):
	"""name -> ( color image, mask, bump image )"""
	found, name = {}, None
	names = { entry.lower(): entry for entry in archive.namelist() }
	for line in archive.read( "sponza.mtl" ).decode( "latin-1" ).splitlines():
		words = line.split()
		if len( words ) < 2:
			continue
		if words[ 0 ] == "newmtl":
			name = words[ 1 ]
			found[ name ] = {}
		elif words[ 0 ] in ( "map_Kd", "map_d", "map_bump" ):
			found[ name ][ words[ 0 ] ] = names[ words[ -1 ].replace( "\\", "/" ).lower() ]
	return found


def WriteMaterial( name, images ):
	settings = [ ( "model", "pbr" ) ]
	image = lambda path: "textures/sponza/" + os.path.basename( path ).replace( ".png", ".tga" )
	if "map_Kd" in images:
		settings.append( ( "baseColorMap", image( images[ "map_Kd" ] ) ) )
	else:
		settings.append( ( "baseColor", "0.6 0.6 0.6" ) )
	if "map_bump" in images:
		settings.append( ( "normalMap", "heightmap( %s, 4 )" % image( images[ "map_bump" ] ) ) )
	settings.append( ( "roughness", ROUGHNESS.get( name, 0.85 ) ) )
	if name in METAL:
		settings.append( ( "metallic", 1 ) )
	if "map_d" in images:
		settings.append( ( "blend", "masked" ) )
	if TWO_SIDED.search( name ):
		settings.append( ( "twoSided", 1 ) )
	with open( os.path.join( CONTENT, "materials", "sponza", name.lower() + ".decl" ), "w", newline="\n" ) as f:
		f.write( "material sponza/%s {\n" % name.lower() )
		for key, value in settings:
			f.write( "\t%s%s%s\n" % ( key, "\t" * ( 6 - len( key ) // 4 ), value ) )
		f.write( "}\n" )


def ConvertModel( text, path ):
	positions, normals, coords, surfaces = [], [], [], {}
	surface = None
	for line in text.splitlines():
		words = line.split()
		if not words:
			continue
		if words[ 0 ] == "v":
			positions.append( tuple( float( word ) * SCALE for word in words[ 1:4 ] ) )
		elif words[ 0 ] == "vn":
			normals.append( tuple( map( float, words[ 1:4 ] ) ) )
		elif words[ 0 ] == "vt":
			coords.append( ( float( words[ 1 ] ), 1.0 - float( words[ 2 ] ) ) )
		elif words[ 0 ] == "usemtl":
			surface = surfaces.setdefault( words[ 1 ].lower(), ( {}, array.array( "f" ), array.array( "f" ), array.array( "f" ), array.array( "I" ) ) )
		elif words[ 0 ] == "f":
			known, verts, vertNormals, vertCoords, indexes = surface
			corners = []
			for word in words[ 1: ]:
				if word not in known:
					v, t, n = ( int( number ) for number in word.split( "/" ) )
					known[ word ] = len( known )
					verts.extend( positions[ v - 1 if v > 0 else v ] )
					normal = normals[ n - 1 if n > 0 else n ]
					length = sum( x * x for x in normal ) ** 0.5 or 1.0
					vertNormals.extend( x / length for x in normal )
					vertCoords.extend( coords[ t - 1 if t > 0 else t ] )
				corners.append( known[ word ] )
			for i in range( 2, len( corners ) ):
				indexes.extend( ( corners[ 0 ], corners[ i - 1 ], corners[ i ] ) )

	data, views, accessors, primitives = bytearray(), [], [], []
	def Add( values, componentType, kind, size, **more ):
		views.append( { "buffer": 0, "byteOffset": len( data ), "byteLength": len( values ) * 4 } )
		accessors.append( { "bufferView": len( views ) - 1, "componentType": componentType, "count": len( values ) // size, "type": kind, **more } )
		if sys.byteorder == "big":
			values.byteswap()
		data.extend( values.tobytes() )
		return len( accessors ) - 1
	for known, verts, vertNormals, vertCoords, indexes in surfaces.values():
		mins = [ min( verts[ i::3 ] ) for i in range( 3 ) ]
		maxs = [ max( verts[ i::3 ] ) for i in range( 3 ) ]
		primitives.append( {
			"attributes": {
				"POSITION": Add( verts, 5126, "VEC3", 3, min=mins, max=maxs ),
				"NORMAL": Add( vertNormals, 5126, "VEC3", 3 ),
				"TEXCOORD_0": Add( vertCoords, 5126, "VEC2", 2 ),
			},
			"indices": Add( indexes, 5125, "SCALAR", 1 ),
			"material": len( primitives ),
		} )
	document = json.dumps( {
		"asset": { "version": "2.0" },
		"scene": 0,
		"scenes": [ { "nodes": [ 0 ] } ],
		"nodes": [ { "name": "sponza", "mesh": 0 } ],
		"meshes": [ { "primitives": primitives } ],
		"materials": [ { "name": "sponza/" + name } for name in surfaces ],
		"accessors": accessors,
		"bufferViews": views,
		"buffers": [ { "byteLength": len( data ) } ],
	} ).encode()
	document += b" " * ( -len( document ) % 4 )
	with open( path, "wb" ) as f:
		f.write( struct.pack( "<4sII", b"glTF", 2, 28 + len( document ) + len( data ) ) )
		f.write( struct.pack( "<I4s", len( document ), b"JSON" ) + document )
		f.write( struct.pack( "<I4s", len( data ), b"BIN\0" ) + data )


def Main():
	Download()
	for folder in ( "models", "textures/sponza", "materials/sponza" ):
		os.makedirs( os.path.join( CONTENT, folder ), exist_ok=True )
	with zipfile.ZipFile( ARCHIVE ) as archive:
		materials = ReadMaterials( archive )
		print( "Converting the model" )
		ConvertModel( archive.read( "sponza.obj" ).decode( "latin-1" ), os.path.join( CONTENT, "models", "sponza.glb" ) )
	jobs = set()
	for name, images in materials.items():
		WriteMaterial( name, images )
		for key in ( "map_Kd", "map_bump" ):
			if key in images:
				jobs.add( ( images[ key ], images.get( "map_d" ) if key == "map_Kd" else None, os.path.basename( images[ key ] ).replace( ".png", ".tga" ) ) )
	with multiprocessing.Pool() as pool:
		for i, name in enumerate( pool.imap_unordered( ConvertImage, sorted( jobs, key=str ) ) ):
			print( "Converting images, %d of %d: %s" % ( i + 1, len( jobs ), name ) )
	print( "Done. Start it with ./build.py run samples/sponza" )


if __name__ == "__main__":
	Main()
