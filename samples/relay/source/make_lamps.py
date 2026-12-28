#!/usr/bin/env python3
"""
Makes the level "lamps" of the Relay sample: a room with many lights, to measure how long they take.

	pip install pillow numpy
	python3 samples/relay/source/make_lamps.py
	mapcompiler samples/relay lamps
"""

import colorsys
import os
import sys

import numpy as np
from PIL import Image

SOURCE = os.path.dirname( os.path.abspath( __file__ ) )
CONTENT = os.path.join( SOURCE, "..", "content" )

sys.path.append( os.path.join( SOURCE, "..", ".." ) )
from levels import Entity, World, WriteLevel

FLOOR	= "textures/relay/floor"
WALL	= "textures/relay/wall"
CEILING	= "textures/relay/ceiling"
METAL	= "textures/relay/metal"
NODRAW	= "textures/common/nodraw"

HALF	= 640
HEIGHT	= 256


def Color( number ):
	return "%.2f %.2f %.2f" % colorsys.hsv_to_rgb( number * 0.381966 % 1.0, 0.45, 1.0 )


# what the spot lights show on the floor
y, x = np.mgrid[ 0:256, 0:256 ]
bars = np.where( ( x % 64 < 10 ) | ( y % 64 < 10 ), 30, 255 ).astype( np.uint8 )
Image.fromarray( np.dstack( ( bars, bars, bars ) ), "RGB" ).save( os.path.join( CONTENT, "textures/relay/grate.tga" ), compression="tga_rle" )
with open( os.path.join( CONTENT, "materials/textures/relay/grate_light.decl" ), "w", newline="\n" ) as f:
	f.write( "// for spot lights that shine through a grate\nmaterial textures/relay/grate_light {\n\t{\n\t\tmap\t\ttextures/relay/grate.tga\n\t\tcolored\n\t}\n}\n" )

world = World()
t = 16
world.Box( ( -HALF - t, -HALF - t, -t ), ( HALF + t, HALF + t, 0 ), NODRAW, top=FLOOR )
world.Box( ( -HALF - t, -HALF - t, HEIGHT ), ( HALF + t, HALF + t, HEIGHT + t ), NODRAW, bottom=CEILING )
world.Box( ( -HALF - t, -HALF, 0 ), ( -HALF, HALF, HEIGHT ), NODRAW, east=WALL )
world.Box( ( HALF, -HALF, 0 ), ( HALF + t, HALF, HEIGHT ), NODRAW, west=WALL )
world.Box( ( -HALF - t, HALF, 0 ), ( HALF + t, HALF + t, HEIGHT ), NODRAW, south=WALL )
world.Box( ( -HALF - t, -HALF - t, 0 ), ( HALF + t, -HALF, HEIGHT ), NODRAW, north=WALL )
for i in range( 5 ):
	for j in range( 5 ):
		x, y = -480 + i * 240, -480 + j * 240
		world.Box( ( x - 16, y - 16, 0 ), ( x + 16, y + 16, HEIGHT ), METAL )
		world.Box( ( x + 60, y + 60, 0 ), ( x + 100, y + 100, 40 + 20 * ( ( i + j ) % 3 ) ), METAL )

entities = [ Entity( "info_player_start", "start", ( 0, -600, 8 ), angle=90 ) ]

# 36 lamps, 16 spot lights with a texture, and 4 rects
for i in range( 6 ):
	for j in range( 6 ):
		number = i * 6 + j
		entities.append( Entity( "light_point", "lamp_%d" % number, ( -560 + i * 224, -560 + j * 224, 110 + 40 * ( number % 3 ) ),
								brightness=1800, radius=260, _color=Color( number ) ) )
for i in range( 4 ):
	for j in range( 4 ):
		entities.append( Entity( "light_spot", "spot_%d" % ( i * 4 + j ), ( -360 + i * 240, -400 + j * 240, 250 ), rotation="0 0 -1 0 1 0 1 0 0",
								brightness=4000, radius=400, inner_angle=25, outer_angle=35, texture="textures/relay/grate_light", _color=Color( 40 + i * 4 + j ) ) )
for i, ( x, facing ) in enumerate( ( ( -HALF + 1, "1 0 0 0 1 0 0 0 1" ), ( HALF - 1, "-1 0 0 0 -1 0 0 0 1" ) ) ):
	for j, y in enumerate( ( -120, 240 ) ):
		entities.append( Entity( "light_rect", "panel_%d" % ( i * 2 + j ), ( x, y, 128 ), rotation=facing, width=96, height=48, brightness=6000, radius=400 ) )

WriteLevel( os.path.join( CONTENT, "maps/lamps.level" ), { "environment": "relay" }, world, entities )
