/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "sys/platform.h"
#include "idlib/geometry/JointTransform.h"
#include "idlib/geometry/TraceModel.h"
#include "idlib/CmdArgs.h"
#include "framework/Common.h"
#include "renderer/Material.h"

#include "framework/DeclAF.h"

/*
===============================================================================

	idDeclAF

===============================================================================
*/

FIELD_TABLE( idDeclAF )
	FIELD_OPTIONS(	"model",					FIELD_DECL,		"",					"model whose joints the bodies move", "model" )
	FIELD_OPTIONS(	"skin",						FIELD_DECL,		"",					"skin of the model", "skin" )
	FIELD(			"friction",					FIELD_NUMBERS,	"0.01 0.01 0.8 0.5",	"friction for linear movement, rotation, contacts and constraints" )
	FIELD(			"totalMass",				FIELD_FLOAT,	"-1",				"mass of all bodies together, -1 to use their densities" )
	FIELD(			"suspendVelocity",			FIELD_NUMBERS,	"20 30",			"linear and angular velocity below which it can come to rest" )
	FIELD(			"suspendAcceleration",		FIELD_NUMBERS,	"40 60",			"linear and angular acceleration below which it can come to rest" )
	FIELD(			"noMoveTime",				FIELD_FLOAT,	"1",				"seconds with almost no movement until it comes to rest" )
	FIELD(			"noMoveTranslation",		FIELD_FLOAT,	"10",				"distance that counts as no movement" )
	FIELD(			"noMoveRotation",			FIELD_FLOAT,	"10",				"rotation that counts as no movement" )
	FIELD(			"minMoveTime",				FIELD_FLOAT,	"-1",				"seconds that it moves at least, -1 for no limit" )
	FIELD(			"maxMoveTime",				FIELD_FLOAT,	"-1",				"seconds after which it stops, -1 for no limit" )
	FIELD_OPTIONS(	"contents",					FIELD_FLAGS,	"corpse",			"what the bodies are", "solid;body;corpse;playerclip;monsterclip" )
	FIELD_OPTIONS(	"clipMask",					FIELD_FLAGS,	"solid corpse",		"what the bodies collide with", "solid;body;corpse;playerclip;monsterclip" )
	FIELD(			"selfCollision",			FIELD_BOOL,		"1",				"the bodies collide with each other" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Body )
	FIELD(			"joint",					FIELD_STRING,	"",					"joint that the body moves" )
	FIELD_OPTIONS(	"mod",						FIELD_CHOICE,	"orientation",		"what it changes of the joint", "orientation;position;both" )
	FIELD(			"containedJoints",			FIELD_STRING,	"*origin",			"joints that move with the body, * adds all below a joint and - leaves one out" )
	FIELD_OPTIONS(	"shape",					FIELD_CHOICE,	"box",				"shape of the body", "box;octahedron;dodecahedron;cylinder;cone;bone" )
	FIELD(			"point1",					FIELD_STRING,	"-10 -10 -10",		"lowest corner, or the start of a bone: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"point2",					FIELD_STRING,	"10 10 10",			"highest corner, or the end of a bone: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"sides",					FIELD_INT,		"3",				"number of sides of a cylinder or cone" )
	FIELD(			"width",					FIELD_FLOAT,	"0",				"width of a bone" )
	FIELD(			"origin",					FIELD_STRING,	"0 0 0",			"position: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"angles",					FIELD_ANGLES,	"0 0 0",			"rotation of the shape" )
	FIELD(			"density",					FIELD_FLOAT,	"0.2",				"mass for its size" )
	FIELD(			"inertiaScale",				FIELD_NUMBERS,	"1 0 0 0 1 0 0 0 1",	"matrix that changes how hard it is to turn" )
	FIELD(			"friction",					FIELD_NUMBERS,	"",					"friction for linear movement, rotation and contacts, normally the one of the figure" )
	FIELD_OPTIONS(	"contents",					FIELD_FLAGS,	"",					"what the body is, normally the same as the figure", "solid;body;corpse;playerclip;monsterclip" )
	FIELD_OPTIONS(	"clipMask",					FIELD_FLAGS,	"",					"what the body collides with, normally the same as the figure", "solid;body;corpse;playerclip;monsterclip" )
	FIELD(			"selfCollision",			FIELD_BOOL,		"1",				"collides with the other bodies" )
	FIELD(			"frictionDirection",		FIELD_STRING,	"0 0 0",			"the only direction with friction: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"contactMotorDirection",	FIELD_STRING,	"0 0 0",			"direction in which contacts push it: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Constraint )
	FIELD(			"body1",					FIELD_STRING,	"",					"body that is held" )
	FIELD(			"body2",					FIELD_STRING,	"",					"body that holds it, or world" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_BallAndSocket )
	FIELD(			"anchor",					FIELD_STRING,	"0 0 0",			"position of the joint: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"friction",					FIELD_FLOAT,	"0.5",				"friction of the joint" )
	FIELD_OPTIONS(	"limit",					FIELD_CHOICE,	"none",				"shape that limits the movement", "none;cone;pyramid" )
	FIELD(			"limitAxis",				FIELD_STRING,	"0 0 -1",			"direction of the limit: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"limitAngles",				FIELD_NUMBERS,	"0 0 0",			"angle of a cone, or two angles and the roll of a pyramid" )
	FIELD(			"shaft",					FIELD_STRING,	"0 0 0",			"direction of body1 that stays inside the limit: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Universal )
	FIELD(			"anchor",					FIELD_STRING,	"0 0 0",			"position of the joint: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"friction",					FIELD_FLOAT,	"0.5",				"friction of the joint" )
	FIELD_OPTIONS(	"limit",					FIELD_CHOICE,	"none",				"shape that limits the movement", "none;cone;pyramid" )
	FIELD(			"limitAxis",				FIELD_STRING,	"0 0 -1",			"direction of the limit: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"limitAngles",				FIELD_NUMBERS,	"0 0 0",			"angle of a cone, or two angles and the roll of a pyramid" )
	FIELD(			"shaft",					FIELD_STRING,	"0 0 0",			"direction of body1 from the joint: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"shaft2",					FIELD_STRING,	"0 0 0",			"direction of body2 from the joint: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Hinge )
	FIELD(			"anchor",					FIELD_STRING,	"0 0 0",			"position of the hinge: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"axis",						FIELD_STRING,	"0 0 0",			"direction that it turns around: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"friction",					FIELD_FLOAT,	"0.5",				"friction of the hinge" )
	FIELD(			"limitAngles",				FIELD_NUMBERS,	"",					"middle of the allowed range, its size and the angle of body1, there is no limit without them" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Slider )
	FIELD(			"axis",						FIELD_STRING,	"1 0 0",			"direction that it slides in: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"friction",					FIELD_FLOAT,	"0.5",				"friction of the slider" )
END_FIELD_TABLE

FIELD_TABLE( idDeclAF_Spring )
	FIELD(			"anchor",					FIELD_STRING,	"0 0 0",			"end of the spring at body1: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"anchor2",					FIELD_STRING,	"0 0 0",			"end of the spring at body2: three numbers, joint <name>, bonecenter <name> <name> or bonedir <name> <name>" )
	FIELD(			"friction",					FIELD_FLOAT,	"0.5",				"friction of the spring" )
	FIELD(			"stretch",					FIELD_FLOAT,	"0",				"force against being stretched" )
	FIELD(			"compress",					FIELD_FLOAT,	"0",				"force against being compressed" )
	FIELD(			"damping",					FIELD_FLOAT,	"0",				"how fast it stops swinging" )
	FIELD(			"restLength",				FIELD_FLOAT,	"0",				"length without any force" )
	FIELD(			"minLength",				FIELD_FLOAT,	"0",				"shortest length, 0 for no limit" )
	FIELD(			"maxLength",				FIELD_FLOAT,	"0",				"longest length, 0 for no limit" )
END_FIELD_TABLE

// each constraint is a block with this type
static const struct {
	const char *			name;
	declAFConstraintType_t	type;
	const char *			fields;
} constraintTypes[] = {
	{ "fixed",				DECLAF_CONSTRAINT_FIXED,				NULL },
	{ "ballAndSocketJoint",	DECLAF_CONSTRAINT_BALLANDSOCKETJOINT,	"idDeclAF_BallAndSocket" },
	{ "universalJoint",		DECLAF_CONSTRAINT_UNIVERSALJOINT,		"idDeclAF_Universal" },
	{ "hinge",				DECLAF_CONSTRAINT_HINGE,				"idDeclAF_Hinge" },
	{ "slider",				DECLAF_CONSTRAINT_SLIDER,				"idDeclAF_Slider" },
	{ "spring",				DECLAF_CONSTRAINT_SPRING,				"idDeclAF_Spring" }
};

static const int numConstraintTypes = sizeof( constraintTypes ) / sizeof( constraintTypes[0] );

/*
================
idAFVector::idAFVector
================
*/
idAFVector::idAFVector( void ) {
	type = VEC_COORDS;
	vec.Zero();
	negate = false;
}

/*
================
idAFVector::Parse

  The text is three numbers or one of these, and a - in front of the word turns it around:

  joint <name>
  bonecenter <name> <name>
  bonedir <name> <name>
================
*/
bool idAFVector::Parse( const char *text ) {
	static const struct {
		const char *	name;
		vectorType_t	type;
		int				numJoints;
	} types[] = {
		{ "joint",		VEC_JOINT,		1 },
		{ "bonecenter",	VEC_BONECENTER,	2 },
		{ "bonedir",	VEC_BONEDIR,	2 }
	};
	idCmdArgs	args;
	int			i;

	// joint names can have characters that end a token
	args.TokenizeString( text, true );
	negate = false;

	const char *word = args.Argv( 0 );
	if ( word[0] == '-' && idStr::CharIsAlpha( word[1] ) ) {
		negate = true;
		word++;
	}
	for( i = 0; i < (int)( sizeof( types ) / sizeof( types[0] ) ); i++ ) {
		if ( idStr::Icmp( word, types[i].name ) == 0 && args.Argc() == types[i].numJoints + 1 ) {
			type = types[i].type;
			joint1 = args.Argv( 1 );
			joint2 = args.Argv( 2 );
			return true;
		}
	}

	type = VEC_COORDS;
	return !negate && sscanf( text, "%f %f %f", &vec.x, &vec.y, &vec.z ) == 3;
}

/*
================
idAFVector::Finish
================
*/
bool idAFVector::Finish( const char *fileName, const getJointTransform_t GetJointTransform, const idJointMat *frame, void *model ) const {
	idMat3 axis;
	idVec3 start, end;

	switch( type ) {
		case idAFVector::VEC_COORDS: {
			break;
		}
		case idAFVector::VEC_JOINT: {
			if ( !GetJointTransform( model, frame, joint1, vec, axis ) ) {
				common->Warning( "invalid joint %s in joint() in '%s'", joint1.c_str(), fileName );
				vec.Zero();
			}
			break;
		}
		case idAFVector::VEC_BONECENTER: {
			if ( !GetJointTransform( model, frame, joint1, start, axis ) ) {
				common->Warning( "invalid joint %s in bonecenter() in '%s'", joint1.c_str(), fileName );
				start.Zero();
			}
			if ( !GetJointTransform( model, frame, joint2, end, axis ) ) {
				common->Warning( "invalid joint %s in bonecenter() in '%s'", joint2.c_str(), fileName );
				end.Zero();
			}
			vec = ( start + end ) * 0.5f;
			break;
		}
		case idAFVector::VEC_BONEDIR: {
			if ( !GetJointTransform( model, frame, joint1, start, axis ) ) {
				common->Warning( "invalid joint %s in bonedir() in '%s'", joint1.c_str(), fileName );
				start.Zero();
			}
			if ( !GetJointTransform( model, frame, joint2, end, axis ) ) {
				common->Warning( "invalid joint %s in bonedir() in '%s'", joint2.c_str(), fileName );
				end.Zero();
			}
			vec = ( end - start );
			break;
		}
		default: {
			vec.Zero();
			break;
		}
	}

	if ( negate ) {
		vec = -vec;
	}

	return true;
}

/*
================
idDeclAF_Body::SetDefault
================
*/
void idDeclAF_Body::SetDefault( const idDeclAF *file ) {
	name = "noname";
	modelType = TRM_BOX;
	v1.type = idAFVector::VEC_COORDS;
	v1.ToVec3().x = v1.ToVec3().y = v1.ToVec3().z = -10.0f;
	v2.type = idAFVector::VEC_COORDS;
	v2.ToVec3().x = v2.ToVec3().y = v2.ToVec3().z = 10.0f;
	numSides = 3;
	width = 0.0f;
	origin.ToVec3().Zero();
	angles.Zero();
	density = 0.2f;
	inertiaScale.Identity();
	linearFriction = file->defaultLinearFriction;
	angularFriction = file->defaultAngularFriction;
	contactFriction = file->defaultContactFriction;
	contents = file->contents;
	clipMask = file->clipMask;
	selfCollision = file->selfCollision;
	frictionDirection.ToVec3().Zero();
	contactMotorDirection.ToVec3().Zero();
	jointName = "origin";
	jointMod = DECLAF_JOINTMOD_AXIS;
	containedJoints = "*origin";
}

/*
================
idDeclAF_Constraint::SetDefault
================
*/
void idDeclAF_Constraint::SetDefault( const idDeclAF *file ) {
	name = "noname";
	type = DECLAF_CONSTRAINT_UNIVERSALJOINT;
	if ( file->bodies.Num() ) {
		body1 = file->bodies[0]->name;
	}
	else {
		body1 = "world";
	}
	body2 = "world";
	friction = file->defaultConstraintFriction;
	anchor.ToVec3().Zero();
	anchor2.ToVec3().Zero();
	axis.ToVec3().Set( 1.0f, 0.0f, 0.0f );
	shaft[0].ToVec3().Set( 0.0f, 0.0f, -1.0f );
	shaft[1].ToVec3().Set( 0.0f, 0.0f, 1.0f );
	limit = idDeclAF_Constraint::LIMIT_NONE;
	limitAngles[0] =
	limitAngles[1] =
	limitAngles[2] = 0.0f;
	limitAxis.ToVec3().Set( 0.0f, 0.0f, -1.0f );
}

/*
================
idDeclAF::ContentsFromString
================
*/
int idDeclAF::ContentsFromString( const char *str ) {
	int c;
	idToken token;
	idLexer src( str, idStr::Length( str ), "idDeclAF::ContentsFromString" );

	c = 0;
	while( src.ReadToken( &token ) ) {
		if ( token.Icmp( "none" ) == 0 ) {
			c = 0;
		}
		else if ( token.Icmp( "solid" ) == 0 ) {
			c |= CONTENTS_SOLID;
		}
		else if ( token.Icmp( "body" ) == 0 ) {
			c |= CONTENTS_BODY;
		}
		else if ( token.Icmp( "corpse" ) == 0 ) {
			c |= CONTENTS_CORPSE;
		}
		else if ( token.Icmp( "playerclip" ) == 0 ) {
			c |= CONTENTS_PLAYERCLIP;
		}
		else if ( token.Icmp( "monsterclip" ) == 0 ) {
			c |= CONTENTS_MONSTERCLIP;
		}
		else if ( token == "," ) {
			continue;
		}
		else {
			return c;
		}
	}
	return c;
}

/*
================
idDeclAF::JointModFromString
================
*/
declAFJointMod_t idDeclAF::JointModFromString( const char *str ) {
	if ( idStr::Icmp( str, "orientation" ) == 0 ) {
		return DECLAF_JOINTMOD_AXIS;
	}
	if ( idStr::Icmp( str, "position" ) == 0 ) {
		return DECLAF_JOINTMOD_ORIGIN;
	}
	if ( idStr::Icmp( str, "both" ) == 0 ) {
		return DECLAF_JOINTMOD_BOTH;
	}
	return DECLAF_JOINTMOD_AXIS;
}

/*
=================
idDeclAF::Size
=================
*/
size_t idDeclAF::Size( void ) const {
	return sizeof( idDeclAF );
}

/*
================
idDeclAF::GetBlockFields
================
*/
bool idDeclAF::GetBlockFields( const char *blockType, idFieldList &fields ) const {
	int i;

	if ( !blockType[0] ) {
		return fields.AddTable( "idDeclAF" );
	}
	if ( idStr::Icmp( blockType, "body" ) == 0 ) {
		return fields.AddTable( "idDeclAF_Body" );
	}
	for( i = 0; i < numConstraintTypes; i++ ) {
		if ( idStr::Icmp( blockType, constraintTypes[i].name ) == 0 ) {
			fields.AddTable( "idDeclAF_Constraint" );
			if ( constraintTypes[i].fields ) {
				fields.AddTable( constraintTypes[i].fields );
			}
			return true;
		}
	}
	return false;
}

/*
================
idDeclAF::GetBlockTypes
================
*/
void idDeclAF::GetBlockTypes( const char *blockType, idStrList &types ) const {
	int i;

	if ( !blockType[0] ) {
		types.Append( "body" );
		for( i = 0; i < numConstraintTypes; i++ ) {
			types.Append( constraintTypes[i].name );
		}
	}
}

/*
================
idDeclAF::ParseVector
================
*/
bool idDeclAF::ParseVector( const idDeclBlock &block, const char *key, idAFVector &vector ) const {
	if ( !block.HasKey( key ) || vector.Parse( block.GetString( key ) ) ) {
		return true;
	}
	common->Warning( "articulated figure '%s': '%s' in %s of '%s' isn't a vector", GetName(), block.GetString( key ), key, block.GetName() );
	return false;
}

/*
================
idDeclAF::ParseBody
================
*/
bool idDeclAF::ParseBody( const idDeclBlock &block ) {
	static const struct {
		const char *	name;
		int				type;
	} shapes[] = {
		{ "box",			TRM_BOX },
		{ "octahedron",		TRM_OCTAHEDRON },
		{ "dodecahedron",	TRM_DODECAHEDRON },
		{ "cylinder",		TRM_CYLINDER },
		{ "cone",			TRM_CONE },
		{ "bone",			TRM_BONE }
	};
	const int		numShapes = sizeof( shapes ) / sizeof( shapes[0] );
	float			friction[3];
	int				i;
	idDeclAF_Body	*body = new idDeclAF_Body;

	bodies.Append( body );
	body->SetDefault( this );
	body->name = block.GetName();

	if ( !body->name.Length() || !body->name.Icmp( "origin" ) || !body->name.Icmp( "world" ) ) {
		common->Warning( "articulated figure '%s': a body needs a name that isn't 'origin' or 'world'", GetName() );
		return false;
	}
	if ( !block.HasKey( "joint" ) ) {
		common->Warning( "articulated figure '%s': body '%s' has no joint", GetName(), body->name.c_str() );
		return false;
	}
	body->jointName = block.GetString( "joint" );
	body->jointMod = JointModFromString( block.GetString( "mod" ) );

	const char *shape = block.GetString( "shape", "box" );
	for( i = 0; i < numShapes; i++ ) {
		if ( idStr::Icmp( shape, shapes[i].name ) == 0 ) {
			break;
		}
	}
	if ( i == numShapes ) {
		common->Warning( "articulated figure '%s': body '%s' has the unknown shape '%s'", GetName(), body->name.c_str(), shape );
		return false;
	}
	body->modelType = shapes[i].type;

	if ( !ParseVector( block, "point1", body->v1 ) || !ParseVector( block, "point2", body->v2 ) ||
			!ParseVector( block, "origin", body->origin ) ||
			!ParseVector( block, "frictionDirection", body->frictionDirection ) ||
			!ParseVector( block, "contactMotorDirection", body->contactMotorDirection ) ) {
		return false;
	}
	body->numSides = block.GetInt( "sides", body->numSides );
	body->width = block.GetFloat( "width", body->width );
	block.GetFloats( "angles", &body->angles.pitch, 3 );
	body->density = block.GetFloat( "density", body->density );
	block.GetFloats( "inertiaScale", body->inertiaScale[0].ToFloatPtr(), 9 );

	friction[0] = body->linearFriction;
	friction[1] = body->angularFriction;
	friction[2] = body->contactFriction;
	block.GetFloats( "friction", friction, 3 );
	body->linearFriction = friction[0];
	body->angularFriction = friction[1];
	body->contactFriction = friction[2];

	if ( block.HasKey( "contents" ) ) {
		body->contents = ContentsFromString( block.GetString( "contents" ) );
	}
	if ( block.HasKey( "clipMask" ) ) {
		body->clipMask = ContentsFromString( block.GetString( "clipMask" ) );
	}
	body->clipMask |= CONTENTS_MOVEABLECLIP;
	body->selfCollision = block.GetBool( "selfCollision", body->selfCollision );
	body->containedJoints = block.GetString( "containedJoints", body->containedJoints );

	return true;
}

/*
================
idDeclAF::ParseConstraint
================
*/
bool idDeclAF::ParseConstraint( const idDeclBlock &block, declAFConstraintType_t type ) {
	idDeclAF_Constraint *constraint = new idDeclAF_Constraint;

	constraints.Append( constraint );
	constraint->SetDefault( this );
	constraint->type = type;
	constraint->name = block.GetName();
	constraint->body1 = block.GetString( "body1" );
	constraint->body2 = block.GetString( "body2" );
	constraint->friction = block.GetFloat( "friction", 0.5f );

	if ( !constraint->name.Length() || !constraint->body1.Length() || !constraint->body2.Length() ) {
		common->Warning( "articulated figure '%s': the %s '%s' needs a name, body1 and body2", GetName(), block.GetType(), block.GetName() );
		return false;
	}

	if ( type == DECLAF_CONSTRAINT_UNIVERSALJOINT || type == DECLAF_CONSTRAINT_BALLANDSOCKETJOINT ) {
		constraint->shaft[0].ToVec3().Zero();
		constraint->shaft[1].ToVec3().Zero();
	}
	if ( type == DECLAF_CONSTRAINT_HINGE ) {
		constraint->axis.ToVec3().Zero();
	}
	if ( !ParseVector( block, "anchor", constraint->anchor ) || !ParseVector( block, "anchor2", constraint->anchor2 ) ||
			!ParseVector( block, "shaft", constraint->shaft[0] ) || !ParseVector( block, "shaft2", constraint->shaft[1] ) ||
			!ParseVector( block, "axis", constraint->axis ) || !ParseVector( block, "limitAxis", constraint->limitAxis ) ) {
		return false;
	}

	const char *limit = block.GetString( "limit", "none" );
	if ( idStr::Icmp( limit, "cone" ) == 0 ) {
		constraint->limit = idDeclAF_Constraint::LIMIT_CONE;
	} else if ( idStr::Icmp( limit, "pyramid" ) == 0 ) {
		constraint->limit = idDeclAF_Constraint::LIMIT_PYRAMID;
	} else if ( idStr::Icmp( limit, "none" ) != 0 ) {
		common->Warning( "articulated figure '%s': the %s '%s' has the unknown limit '%s'", GetName(), block.GetType(), block.GetName(), limit );
		return false;
	}
	if ( block.GetFloats( "limitAngles", constraint->limitAngles, 3 ) && type == DECLAF_CONSTRAINT_HINGE ) {
		constraint->limit = idDeclAF_Constraint::LIMIT_CONE;
	}

	constraint->stretch = block.GetFloat( "stretch" );
	constraint->compress = block.GetFloat( "compress" );
	constraint->damping = block.GetFloat( "damping" );
	constraint->restLength = block.GetFloat( "restLength" );
	constraint->minLength = block.GetFloat( "minLength" );
	constraint->maxLength = block.GetFloat( "maxLength" );

	return true;
}

/*
================
idDeclAF::ParseSettings
================
*/
void idDeclAF::ParseSettings( const idDeclBlock &block ) {
	float friction[4] = { defaultLinearFriction, defaultAngularFriction, defaultContactFriction, defaultConstraintFriction };

	model = block.GetString( "model" );
	skin = block.GetString( "skin" );

	block.GetFloats( "friction", friction, 4 );
	defaultLinearFriction = friction[0];
	defaultAngularFriction = friction[1];
	defaultContactFriction = friction[2];
	defaultConstraintFriction = friction[3];

	totalMass = block.GetFloat( "totalMass", totalMass );
	block.GetFloats( "suspendVelocity", suspendVelocity.ToFloatPtr(), 2 );
	block.GetFloats( "suspendAcceleration", suspendAcceleration.ToFloatPtr(), 2 );
	noMoveTime = block.GetFloat( "noMoveTime", noMoveTime );
	noMoveTranslation = block.GetFloat( "noMoveTranslation", noMoveTranslation );
	noMoveRotation = block.GetFloat( "noMoveRotation", noMoveRotation );
	minMoveTime = block.GetFloat( "minMoveTime", minMoveTime );
	maxMoveTime = block.GetFloat( "maxMoveTime", maxMoveTime );
	if ( block.HasKey( "contents" ) ) {
		contents = ContentsFromString( block.GetString( "contents" ) );
	}
	if ( block.HasKey( "clipMask" ) ) {
		clipMask = ContentsFromString( block.GetString( "clipMask" ) );
	}
	selfCollision = block.GetBool( "selfCollision", selfCollision );
}

/*
================
idDeclAF::ParseBlocks
================
*/
bool idDeclAF::ParseBlocks( const idDeclBlock &block ) {
	int i, j;

	ParseSettings( block );

	for( i = 0; i < block.NumBlocks(); i++ ) {
		const idDeclBlock &child = block.GetBlock( i );

		if ( idStr::Icmp( child.GetType(), "body" ) == 0 ) {
			if ( !ParseBody( child ) ) {
				return false;
			}
			continue;
		}
		for( j = 0; j < numConstraintTypes; j++ ) {
			if ( idStr::Icmp( child.GetType(), constraintTypes[j].name ) == 0 ) {
				if ( !ParseConstraint( child, constraintTypes[j].type ) ) {
					return false;
				}
				break;
			}
		}
	}

	for( i = 0; i < bodies.Num(); i++ ) {
		for( j = i + 1; j < bodies.Num(); j++ ) {
			if ( bodies[i]->name == bodies[j]->name ) {
				common->Warning( "articulated figure '%s' has two bodies with the name '%s'", GetName(), bodies[i]->name.c_str() );
				return false;
			}
		}
	}
	for( i = 0; i < constraints.Num(); i++ ) {
		for( j = i + 1; j < constraints.Num(); j++ ) {
			if ( constraints[i]->name == constraints[j]->name ) {
				common->Warning( "articulated figure '%s' has two constraints with the name '%s'", GetName(), constraints[i]->name.c_str() );
				return false;
			}
		}
	}

	// make sure the body which modifies the origin comes first
	for( i = 0; i < bodies.Num(); i++ ) {
		if ( bodies[i]->jointName == "origin" ) {
			if ( i != 0 ) {
				idDeclAF_Body *b = bodies[0];
				bodies[0] = bodies[i];
				bodies[i] = b;
			}
			break;
		}
	}
	return true;
}

/*
================
idDeclAF::Parse
================
*/
bool idDeclAF::Parse( const char *text, const int textLength ) {
	idDeclBlock block;

	if ( !ParseBlock( text, textLength, block ) || !ParseBlocks( block ) ) {
		MakeDefault();
		return false;
	}
	return true;
}

/*
================
idDeclAF::DefaultDefinition
================
*/
const char *idDeclAF::DefaultDefinition( void ) const {
	return
		"{\n"
	"\t"	"body body {\n"
	"\t\t"		"joint\torigin\n"
	"\t"	"}\n"
		"}\n";
}

/*
================
idDeclAF::FreeData
================
*/
void idDeclAF::FreeData( void ) {
	defaultLinearFriction = 0.01f;
	defaultAngularFriction = 0.01f;
	defaultContactFriction = 0.8f;
	defaultConstraintFriction = 0.5f;
	totalMass = -1;
	suspendVelocity.Set( 20.0f, 30.0f );
	suspendAcceleration.Set( 40.0f, 60.0f );
	noMoveTime = 1.0f;
	noMoveTranslation = 10.0f;
	noMoveRotation = 10.0f;
	minMoveTime = -1.0f;
	maxMoveTime = -1.0f;
	selfCollision = true;
	contents = CONTENTS_CORPSE;
	clipMask = CONTENTS_SOLID | CONTENTS_CORPSE;
	bodies.DeleteContents( true );
	constraints.DeleteContents( true );
}

/*
================
idDeclAF::Finish
================
*/
void idDeclAF::Finish( const getJointTransform_t GetJointTransform, const idJointMat *frame, void *model ) const {
	int i;

	const char *name = GetName();
	for ( i = 0; i < bodies.Num(); i++ ) {
		idDeclAF_Body *body = bodies[i];
		body->v1.Finish( name, GetJointTransform, frame, model );
		body->v2.Finish( name, GetJointTransform, frame, model );
		body->origin.Finish( name, GetJointTransform, frame, model );
		body->frictionDirection.Finish( name, GetJointTransform, frame, model );
		body->contactMotorDirection.Finish( name, GetJointTransform, frame, model );
	}
	for ( i = 0; i < constraints.Num(); i++ ) {
		idDeclAF_Constraint *constraint = constraints[i];
		constraint->anchor.Finish( name, GetJointTransform, frame, model );
		constraint->anchor2.Finish( name, GetJointTransform, frame, model );
		constraint->shaft[0].Finish( name, GetJointTransform, frame, model );
		constraint->shaft[1].Finish( name, GetJointTransform, frame, model );
		constraint->axis.Finish( name, GetJointTransform, frame, model );
		constraint->limitAxis.Finish( name, GetJointTransform, frame, model );
	}
}

/*
================
idDeclAF::idDeclAF
================
*/
idDeclAF::idDeclAF( void ) {
	FreeData();
}

/*
================
idDeclAF::~idDeclAF
================
*/
idDeclAF::~idDeclAF( void ) {
	bodies.DeleteContents( true );
	constraints.DeleteContents( true );
}
