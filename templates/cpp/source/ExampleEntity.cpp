/***********************************************************************

ExampleEntity.cpp

***********************************************************************/

#include "sys/platform.h"
#include "gamesys/SaveGame.h"
#include "Game_local.h"

#include "ExampleEntity.h"

// scripts call this as SetHeight( 32 )
const idEventDef EV_Example_SetHeight( "setHeight", "f" );

// keys for the entity definition and the map
FIELD_TABLE( ExampleEntity )
	FIELD(			"height",		FIELD_FLOAT,	"16",		"how far it moves up and down" )
	FIELD(			"cycleTime",	FIELD_FLOAT,	"2",		"seconds for the way up and down" )
END_FIELD_TABLE

CLASS_DECLARATION( idEntity, ExampleEntity )
	EVENT( EV_Example_SetHeight,		ExampleEntity::Event_SetHeight )
END_CLASS

/*
================
ExampleEntity::ExampleEntity
================
*/
ExampleEntity::ExampleEntity( void ) {
	startOrigin.Zero();
	height = 0.0f;
	cycleTime = 1.0f;
}

/*
================
ExampleEntity::Spawn
================
*/
void ExampleEntity::Spawn( void ) {
	spawnArgs.GetFloat( "height", "16", height );
	spawnArgs.GetFloat( "cycleTime", "2", cycleTime );
	cycleTime = Max( cycleTime, 0.1f );
	startOrigin = GetPhysics()->GetOrigin();

	BecomeActive( TH_THINK );
}

/*
================
ExampleEntity::Save
================
*/
void ExampleEntity::Save( idSaveGame *savefile ) const {
	savefile->WriteVec3( startOrigin );
	savefile->WriteFloat( height );
	savefile->WriteFloat( cycleTime );
}

/*
================
ExampleEntity::Restore
================
*/
void ExampleEntity::Restore( idRestoreGame *savefile ) {
	savefile->ReadVec3( startOrigin );
	savefile->ReadFloat( height );
	savefile->ReadFloat( cycleTime );
}

/*
================
ExampleEntity::Think
================
*/
void ExampleEntity::Think( void ) {
	if ( thinkFlags & TH_THINK ) {
		const float angle = idMath::TWO_PI * MS2SEC( gameLocal.time ) / cycleTime;
		SetOrigin( startOrigin + idVec3( 0.0f, 0.0f, height * idMath::Sin( angle ) ) );
	}
	idEntity::Think();
}

/*
================
ExampleEntity::Event_SetHeight
================
*/
void ExampleEntity::Event_SetHeight( float newHeight ) {
	height = newHeight;
}
