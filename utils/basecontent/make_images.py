#!/usr/bin/env python3
"""
Makes the images and fonts of the engine content in base/.

They are checked in, so this is only needed to change them:

	pip install pillow numpy matplotlib
	python3 utils/basecontent/make_images.py

The fonts are rendered from DejaVu Sans and DejaVu Sans Mono, which come with
matplotlib. Everything else is drawn here.
"""

import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "base" )

GLYPHS_PER_FONT = 256
FIRST_CHAR = 32


def SaveImage( image, name ):
	path = os.path.join( BASE, name )
	os.makedirs( os.path.dirname( path ), exist_ok=True )
	image.save( path, compression="tga_rle" )


def FontFolder():
	if len( sys.argv ) > 1:
		return sys.argv[ 1 ]
	import matplotlib
	return os.path.join( os.path.dirname( matplotlib.__file__ ), "mpl-data", "fonts", "ttf" )


def MakeFont( fontFile, folder, pointSize, detail ):
	"""
	Writes fontImage_<size>.dat and its pages, see idRenderSystemLocal::RegisterFont.
	The pages have detail times the resolution of the metrics, so text stays sharp
	on high resolutions.
	"""
	pageSize = 512
	font = ImageFont.truetype( fontFile, pointSize * detail )
	pages = []
	x = y = rowHeight = 0
	glyphs = []

	for i in range( GLYPHS_PER_FONT ):
		char = bytes( [ i ] ).decode( "cp1252", "replace" )
		if i < FIRST_CHAR or char == "\ufffd":
			glyphs.append( ( 0, 0, 0, 0, 0, 0, 0, 0.0, 0.0, 0.0, 0.0, 0 ) )
			continue

		skip = int( round( font.getlength( char ) / detail ) )
		left, top, right, bottom = font.getbbox( char, anchor="ls" )

		# whole units in the metrics, there is no left bearing in the format
		top = -( -top // detail + 1 ) if top < 0 else top // detail
		bottom = -( -bottom // detail )
		width = max( -( -right // detail ), 0 )
		height = max( bottom - top, 0 )
		cellWidth = width * detail
		cellHeight = height * detail

		if x + cellWidth + 2 > pageSize:
			x = 0
			y += rowHeight + 2
			rowHeight = 0
		if not pages or y + cellHeight + 2 > pageSize:
			pages.append( Image.new( "L", ( pageSize, pageSize ), 0 ) )
			x = y = rowHeight = 0

		ImageDraw.Draw( pages[ -1 ] ).text( ( x, y - top * detail ), char, font=font, fill=255, anchor="ls" )
		glyphs.append( ( height, -top, bottom, width, skip, width, height,
			x / pageSize, y / pageSize, ( x + cellWidth ) / pageSize, ( y + cellHeight ) / pageSize, len( pages ) - 1 ) )
		x += cellWidth + 2
		rowHeight = max( rowHeight, cellHeight )

	data = b""
	for glyph in glyphs:
		shader = "fonts/fontImage_%d_%d.tga" % ( glyph[ 11 ], pointSize )
		data += struct.pack( "<7i4fi32s", *glyph[ :11 ], 0, shader.encode() )
	data += struct.pack( "<f", 48.0 / pointSize )
	data += ( "fonts/fontImage_%d.dat" % pointSize ).encode().ljust( 64, b"\0" )

	os.makedirs( os.path.join( BASE, folder ), exist_ok=True )
	with open( os.path.join( BASE, folder, "fontImage_%d.dat" % pointSize ), "wb" ) as f:
		f.write( data )
	for i, page in enumerate( pages ):
		white = Image.new( "L", page.size, 255 )
		SaveImage( Image.merge( "RGBA", ( white, white, white, page ) ), "%s/fontImage_%d_%d.tga" % ( folder, i, pointSize ) )


def MakeConsoleFont( fontFile ):
	"""16 x 16 characters, the console squeezes every cell to half its width"""
	cell = 32
	image = Image.new( "L", ( cell * 16, cell * 16 ), 0 )
	font = ImageFont.truetype( fontFile, 26 )
	for i in range( FIRST_CHAR, 256 ):
		char = bytes( [ i ] ).decode( "cp1252", "replace" )
		if char == "\ufffd":
			continue
		glyph = Image.new( "L", ( cell // 2, cell ), 0 )
		ImageDraw.Draw( glyph ).text( ( 0, 24 ), char, font=font, fill=255, anchor="ls" )
		image.paste( glyph.resize( ( cell, cell ), Image.BICUBIC ), ( ( i % 16 ) * cell, ( i // 16 ) * cell ) )
	# the cursors: overstrike and insert
	draw = ImageDraw.Draw( image )
	draw.rectangle( ( 10 * cell, 26, 11 * cell - 3, 29 ), fill=255 )
	draw.rectangle( ( 11 * cell, 4, 12 * cell - 3, 29 ), fill=255 )
	white = Image.new( "L", image.size, 255 )
	SaveImage( Image.merge( "RGBA", ( white, white, white, image ) ), "textures/bigchars.tga" )


def Gray( values ):
	return Image.fromarray( np.clip( values * 255.0 + 0.5, 0, 255 ).astype( np.uint8 ), "L" ).convert( "RGB" )


def MakeLights():
	size = 128
	axis = ( np.arange( size ) + 0.5 ) / size * 2.0 - 1.0
	x, y = np.meshgrid( axis, axis )

	# the border has to be black, because the images are clamped
	radius = np.sqrt( x * x + y * y )
	SaveImage( Gray( np.clip( 1.0 - radius * 1.02, 0.0, 1.0 ) ** 0.8 ), "lights/round.tga" )
	SaveImage( Gray( np.clip( ( 0.95 - radius ) / 0.25, 0.0, 1.0 ) ), "lights/spot.tga" )
	edge = np.maximum( np.abs( x ), np.abs( y ) )
	SaveImage( Gray( np.clip( ( 0.97 - edge ) / 0.2, 0.0, 1.0 ) ), "lights/square.tga" )

	falloff = np.clip( 1.0 - np.abs( axis ) * 1.02, 0.0, 1.0 ) ** 0.8
	SaveImage( Gray( np.tile( falloff, ( 8, 1 ) ) ), "lights/falloff.tga" )
	# for projected lights: bright at the light, black at the end
	falloff = np.clip( ( 1.0 - axis ) * 0.51, 0.0, 1.0 ) ** 0.5
	falloff[ -1 ] = 0.0
	SaveImage( Gray( np.tile( falloff, ( 8, 1 ) ) ), "lights/falloff_projected.tga" )


def MakeGrid( name, dark, light ):
	"""a 128 unit tile with lines every 32 units, to judge sizes in test maps"""
	size = 256
	image = Image.new( "RGB", ( size, size ), dark )
	draw = ImageDraw.Draw( image )
	mid = tuple( ( a * 2 + b ) // 3 for a, b in zip( dark, light ) )
	for i in range( 0, size, size // 4 ):
		draw.line( ( i, 0, i, size ), fill=mid )
		draw.line( ( 0, i, size, i ), fill=mid )
	draw.rectangle( ( 0, 0, size - 1, size - 1 ), outline=light, width=2 )
	SaveImage( image, "textures/dev/%s.tga" % name )


def MakeLabel( name, text, color, fontFile ):
	size = 128
	image = Image.new( "RGBA", ( size, size ), color + ( 160, ) )
	draw = ImageDraw.Draw( image )
	draw.rectangle( ( 0, 0, size - 1, size - 1 ), outline=( 255, 255, 255, 200 ), width=2 )
	font = ImageFont.truetype( fontFile, 20 )
	draw.text( ( size // 2, size // 2 ), text, font=font, fill=( 255, 255, 255, 255 ), anchor="mm", align="center" )
	SaveImage( image, "textures/editor/%s.tga" % name )


def MakeGuiAssets():
	SaveImage( Image.new( "RGBA", ( 8, 8 ), ( 255, 255, 255, 255 ) ), "guis/assets/white.tga" )

	# drawn at four times the size and scaled down
	big = Image.new( "RGBA", ( 128, 128 ), ( 0, 0, 0, 0 ) )
	arrow = [ ( 6, 4 ), ( 6, 100 ), ( 28, 78 ), ( 44, 114 ), ( 62, 106 ), ( 46, 72 ), ( 76, 70 ) ]
	ImageDraw.Draw( big ).polygon( arrow, fill=( 255, 255, 255, 255 ), outline=( 0, 0, 0, 255 ), width=6 )
	SaveImage( big.resize( ( 32, 32 ), Image.LANCZOS ), "ui/assets/guicursor_arrow.tga" )

	big = Image.new( "RGBA", ( 128, 128 ), ( 0, 0, 0, 0 ) )
	draw = ImageDraw.Draw( big )
	draw.ellipse( ( 8, 8, 72, 72 ), outline=( 0, 0, 0, 255 ), width=18 )
	draw.ellipse( ( 12, 12, 68, 68 ), outline=( 255, 255, 255, 255 ), width=10 )
	draw.ellipse( ( 32, 32, 48, 48 ), fill=( 255, 255, 255, 255 ) )
	SaveImage( big.resize( ( 32, 32 ), Image.LANCZOS ), "ui/assets/guicursor_hand.tga" )

	bar = Image.new( "RGBA", ( 16, 16 ), ( 255, 255, 255, 40 ) )
	thumb = Image.new( "RGBA", ( 16, 16 ), ( 255, 255, 255, 180 ) )
	for folder in ( "ui/assets", "guis/assets" ):
		SaveImage( bar, folder + "/scrollbarh.tga" )
		SaveImage( bar, folder + "/scrollbarv.tga" )
		SaveImage( thumb, folder + "/scrollbar_thumb.tga" )
	up = [ ( 8, 4 ), ( 13, 11 ), ( 3, 11 ) ]
	for name, angle in ( ( "up", 0 ), ( "left", 90 ), ( "down", 180 ), ( "right", 270 ) ):
		button = bar.copy()
		ImageDraw.Draw( button ).polygon( up, fill=( 255, 255, 255, 220 ) )
		SaveImage( button.rotate( angle ), "ui/assets/scrollbar_%s.tga" % name )


def main():
	fonts = FontFolder()
	sans = os.path.join( fonts, "DejaVuSans.ttf" )
	mono = os.path.join( fonts, "DejaVuSansMono-Bold.ttf" )

	for pointSize, detail in ( ( 12, 3 ), ( 24, 2 ), ( 48, 2 ) ):
		MakeFont( sans, "fonts/english", pointSize, detail )
	with open( os.path.join( fonts, "LICENSE_DEJAVU" ), "rb" ) as src, open( os.path.join( BASE, "fonts", "LICENSE_DEJAVU.txt" ), "wb" ) as dst:
		dst.write( src.read() )

	MakeConsoleFont( mono )
	MakeLights()
	MakeGuiAssets()

	MakeGrid( "gray", ( 90, 92, 96 ), ( 170, 172, 176 ) )
	MakeGrid( "dark", ( 42, 44, 48 ), ( 96, 100, 108 ) )
	MakeGrid( "orange", ( 176, 92, 30 ), ( 236, 178, 120 ) )
	MakeGrid( "green", ( 52, 112, 70 ), ( 140, 200, 150 ) )

	for name, text, color in (
			( "nodraw", "no draw", ( 90, 90, 90 ) ),
			( "clip", "clip", ( 160, 60, 160 ) ),
			( "playerclip", "player\nclip", ( 60, 90, 180 ) ),
			( "monsterclip", "monster\nclip", ( 180, 60, 60 ) ),
			( "trigger", "trigger", ( 190, 120, 20 ) ),
			( "visportal", "portal", ( 30, 140, 140 ) ),
			( "room", "room", ( 40, 110, 190 ) ),
			( "doorway", "doorway", ( 40, 160, 100 ) ),
			( "navobstacle", "nav\nobstacle", ( 120, 130, 30 ) ) ):
		MakeLabel( name, text, color, sans )


main()
