/***********************************************************************

MeshShapes.as

The shapes in the create tool of the map editor. A project adds more with
classes in its own scripts, and it can have its own version of this file.

A shape fills the box from 0 0 0 to the size, with Z up. Its fields are
the settings in the editor. The level stores the finished mesh, so games
don't need these classes to load it.

***********************************************************************/

abstract class idMeshShape {
	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {}
}

// The engine turns what Build makes. The size is that of the box before it is turned
abstract class idTurnedShape : idMeshShape {
	[field "axis that points up" choice "z" "-z" "x" "-x" "y" "-y"]
	idStr up = "z";

	[field "turns it around that axis, in degrees" choice "0" "90" "180" "270"]
	idStr turn = "0";
}

[shape "a box, or a room if its faces point inward"]
class BoxShape : idMeshShape {
	[field "faces point inward, like the walls of a room"]
	bool inside = false;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		array<idVec3> floor = { idVec3( 0, 0, 0 ), idVec3( size.x, 0, 0 ), idVec3( size.x, size.y, 0 ), idVec3( 0, size.y, 0 ) };
		mesh.Extrude( floor, idVec3( 0, 0, size.z ) );
		if ( inside ) {
			mesh.Flip();
		}
	}
}

[shape "a ramp"]
class WedgeShape : idTurnedShape {
	[field "how high the lower end is" min 0]
	float edge = 0;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		array<idVec3> side = { idVec3( 0, 0, 0 ), idVec3( size.x, 0, 0 ), idVec3( size.x, 0, size.z ) };
		if ( edge > 0 ) {
			side.insertLast( idVec3( 0, 0, Min( edge, size.z ) ) );
		}
		mesh.Extrude( side, idVec3( 0, size.y, 0 ) );
	}
}

[shape "a cylinder or a column"]
class CylinderShape : idTurnedShape {
	[field "how many sides it has" min 3 max 128]
	int sides = 16;

	[field "shades the sides as a round surface"]
	bool smooth = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		array<idVec3> outline = { idVec3( 0, 0, 0 ), idVec3( 1, 0, 0 ), idVec3( 1, 0, 1 ), idVec3( 0, 0, 1 ) };
		mesh.Revolve( outline, idVec3( size.x / 2, size.y / 2, 0 ), idVec3( size.x / 2, size.y / 2, size.z ), sides );
		if ( smooth ) {
			mesh.SmoothEdges( 61 );
		}
	}
}

[shape "a cone, or a part of one"]
class ConeShape : idTurnedShape {
	[field "how many sides it has" min 3 max 128]
	int sides = 16;

	[field "width of the top, 0 is a tip and 1 as wide as the bottom" min 0 max 1]
	float top = 0;

	[field "shades the sides as a round surface"]
	bool smooth = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		array<idVec3> outline = { idVec3( 0, 0, 0 ), idVec3( 1, 0, 0 ), idVec3( Clamp( top, 0, 1 ), 0, 1 ) };
		if ( top > 0 ) {
			outline.insertLast( idVec3( 0, 0, 1 ) );
		}
		mesh.Revolve( outline, idVec3( size.x / 2, size.y / 2, 0 ), idVec3( size.x / 2, size.y / 2, size.z ), sides );
		if ( smooth ) {
			mesh.SmoothEdges( 61 );
		}
	}
}

[shape "a sphere"]
class SphereShape : idTurnedShape {
	[field "how many sides it has" min 3 max 64]
	int sides = 16;

	[field "how many rows of faces are above each other" min 2 max 32]
	int rows = 8;

	[field "shades it as a round surface"]
	bool smooth = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		const int numRows = int( Max( rows, 2 ) );
		array<idVec3> outline = { idVec3( 0, 0, -1 ) };
		for ( int i = 1; i < numRows; i++ ) {
			const float angle = 180.0f * i / numRows;
			outline.insertLast( idVec3( Sin( angle ), 0, -Cos( angle ) ) );
		}
		outline.insertLast( idVec3( 0, 0, 1 ) );
		mesh.Revolve( outline, size * 0.5f, size * 0.5f, sides );
		if ( smooth ) {
			mesh.SmoothEdges( 91 );
		}
	}
}

[shape "an arch, or a wall with a round opening"]
class ArchShape : idTurnedShape {
	[field "how many parts the curve has" min 2 max 64]
	int sides = 12;

	[field "how thick it is" min 1]
	float thickness = 16;

	[field "fills the corners at the top, like in a wall"]
	bool square = false;

	[field "shades the curve as a round surface"]
	bool smooth = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		const float middle = size.x / 2;
		const float width = Min( Max( thickness, 1 ), Min( middle, size.z ) * 0.95f );
		const int numSides = int( Clamp( sides, 2, 64 ) );
		array<idVec3> front;

		// over the outside from the right to the left, and back on the inside
		if ( square ) {
			front.insertLast( idVec3( size.x, 0, 0 ) );
			front.insertLast( idVec3( size.x, 0, size.z ) );
			front.insertLast( idVec3( 0, 0, size.z ) );
			front.insertLast( idVec3( 0, 0, 0 ) );
		} else {
			for ( int i = 0; i <= numSides; i++ ) {
				front.insertLast( CurvePoint( middle, middle, size.z, i, numSides ) );
			}
		}
		for ( int i = numSides; i >= 0; i-- ) {
			front.insertLast( CurvePoint( middle, middle - width, size.z - width, i, numSides ) );
		}
		mesh.Extrude( front, idVec3( 0, size.y, 0 ) );
		if ( smooth ) {
			mesh.SmoothEdges( 46 );
		}
	}

	idVec3 CurvePoint( float middle, float width, float height, int i, int numSides ) {
		if ( i == 0 || i == numSides ) {
			return idVec3( i == 0 ? middle + width : middle - width, 0, 0 );
		}
		const float angle = 180.0f * i / numSides;
		return idVec3( middle + Cos( angle ) * width, 0, Sin( angle ) * height );
	}
}

[shape "straight stairs"]
class StairsShape : idTurnedShape {
	[field "how high a step is at most" min 1]
	float stepHeight = 8;

	[field "fills the space below the steps"]
	bool solid = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		const int steps = int( Clamp( Ceil( size.z / Max( stepHeight, 0.5f ) - 0.001f ), 1, 256 ) );
		const float run = size.x / steps;
		const float rise = size.z / steps;
		array<idVec3> side;

		// up over the steps, and back below them
		for ( int i = 0; i < steps; i++ ) {
			side.insertLast( idVec3( run * i, 0, rise * i ) );
			side.insertLast( idVec3( run * i, 0, rise * ( i + 1 ) ) );
		}
		side.insertLast( idVec3( size.x, 0, size.z ) );
		if ( solid || steps == 1 ) {
			side.insertLast( idVec3( size.x, 0, 0 ) );
		} else {
			side.insertLast( idVec3( size.x, 0, size.z - rise ) );
			side.insertLast( idVec3( run, 0, 0 ) );
		}
		mesh.Extrude( side, idVec3( 0, size.y, 0 ) );
	}
}

[shape "stairs that wind around a column"]
class SpiralStairsShape : idTurnedShape {
	[field "how high a step is at most" min 1]
	float stepHeight = 8;

	[field "how far the stairs go around, in degrees" min 30 max 3600]
	float arc = 360;

	[field "how thick the column in the middle is" min 1]
	float column = 16;

	[field "goes around in the other direction"]
	bool clockwise = false;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		const int steps = int( Clamp( Ceil( size.z / Max( stepHeight, 0.5f ) - 0.001f ), 1, 256 ) );
		const float rise = size.z / steps;
		const float angle = Clamp( arc / steps, 1, 180 );
		const float inner = Clamp( column / Min( size.x, size.y ), 0.01f, 0.9f );
		const int sides = int( Ceil( angle / 15 ) );
		const idVec3 center( size.x / 2, size.y / 2, 0 );
		const idVec3 scale( size.x / 2, size.y / 2, 1 );

		array<idVec3> outline = { idVec3( 0, 0, 0 ), idVec3( inner, 0, 0 ), idVec3( inner, 0, size.z ), idVec3( 0, 0, size.z ) };
		mesh.Revolve( outline, center, scale, 12 );
		for ( int i = 0; i < steps; i++ ) {
			// reaches below the next step, so that there is no gap between them
			const float bottom = Max( rise * ( i - 1 ), 0 );
			const float top = rise * ( i + 1 );
			// starts inside of the column
			array<idVec3> step = { idVec3( inner * 0.9f, 0, bottom ), idVec3( 1, 0, bottom ), idVec3( 1, 0, top ), idVec3( inner * 0.9f, 0, top ) };
			mesh.Revolve( step, center, scale, sides, clockwise ? -angle * ( i + 1 ) : angle * i, angle );
		}
	}
}

[shape "a pipe or a round tower"]
class PipeShape : idTurnedShape {
	[field "how many sides it has" min 3 max 128]
	int sides = 16;

	[field "how thick its wall is" min 1]
	float thickness = 8;

	[field "shades the sides as a round surface"]
	bool smooth = true;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		const float inner = Clamp( 1 - thickness * 2 / Min( size.x, size.y ), 0.05f, 0.99f );
		array<idVec3> outline = { idVec3( inner, 0, 0 ), idVec3( 1, 0, 0 ), idVec3( 1, 0, 1 ), idVec3( inner, 0, 1 ) };
		mesh.Revolve( outline, idVec3( size.x / 2, size.y / 2, 0 ), idVec3( size.x / 2, size.y / 2, size.z ), sides );
		if ( smooth ) {
			mesh.SmoothEdges( 61 );
		}
	}
}
