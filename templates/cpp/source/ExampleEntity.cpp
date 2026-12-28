/***********************************************************************

ExampleEntity.cpp

***********************************************************************/

#include "sys/platform.h"
#include "Game_local.h"

#include "ExampleEntity.h"

// scripts call this as SetHeight( 32 )
const idEventDef EV_Example_SetHeight( "setHeight", "f" );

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
	cycleTime = Max( cycleTime, 0.1f );
	startOrigin = GetPhysics()->GetOrigin();

	BecomeActive( TH_THINK );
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
