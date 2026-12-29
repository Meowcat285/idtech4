#!/usr/bin/env python3
"""
Makes the level around the model that get_sponza.py downloads. The long side of the atrium is along the Y axis.
"""

import math
import os
import sys

ROOT = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." )
sys.path.insert( 0, os.path.join( ROOT, ".." ) )

from levels import Entity, Numbers, Placement, World, WriteLevel


def ShineAlong( x, y, z ):
	"""the rotation of a light"""
	length = math.sqrt( x * x + y * y + z * z )
	x, y, z = x / length, y / length, z / length
	side = math.hypot( x, y )
	left = ( -y / side, x / side, 0 )
	return Numbers( ( x, y, z, *left, -z * left[ 1 ], z * left[ 0 ], side ) )


world = World()
world.Box( ( -8000, -8000, 700 ), ( 8000, 8000, 716 ), "sky" )
# things can only move between the lowest and the highest mesh of a level
world.Box( ( -512, -768, -80 ), ( 512, 768, -64 ), "textures/common/nodraw" )

entities = [
	Placement( "model", "atrium", ( 0, 0, 0 ), model="models/sponza.glb", static=1 ),
	Entity( "info_player_start", "start", ( 0, -330, 8 ), angle=90 ),
	# Only the light that walls reflect is baked. The sun itself is live, for sharp shadows and those of moving things
	Entity( "light_directional", "sun", ( 0, 0, 500 ), rotation=ShineAlong( 0.3, 0.25, -1 ), brightness=500, temperature=5200, mobility="stationary", shadow_distance=1500 ),
	# light from everywhere that has no roof. All of it is baked
	Entity( "light_volume", "sky", ( 0, 0, 300 ), size="2000 2000 1000", brightness=300, _color="0.8 0.9 1", mobility="static" ),
	Entity( "env_probe", "probe", ( 0, 0, 100 ) ),
]
for i, ( x, y ) in enumerate( ( ( -190, -200 ), ( -190, 200 ), ( 190, -200 ), ( 190, 200 ) ) ):
	entities.append( Entity( "light_point", "lamp_%d" % ( i + 1 ), ( x, y, 90 ), brightness=1500, temperature=2700, radius=300, mobility="static" ) )

os.makedirs( os.path.join( ROOT, "content", "maps" ), exist_ok=True )
WriteLevel( os.path.join( ROOT, "content", "maps", "sponza.level" ), {}, world, entities )
