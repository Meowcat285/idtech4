/***********************************************************************

PhysicsWalker.as

A character that stands around until the map's script tells it where to
walk, for testing how AI moves up steps and down ramps.

***********************************************************************/

class PhysicsWalker : idAI {
	array<idEntity@>	goals;

	int					arrivals;
	float				highest;

	/*
	=====================
	Spawn
	=====================
	*/
	void Spawn() {
		AnimState( ANIMCHANNEL_TORSO, "Torso_Stand", 0 );
		AnimState( ANIMCHANNEL_LEGS, "Legs_Stand", 0 );
		SetState( "state_Wait" );
	}

	/*
	=====================
	state_Wait
	=====================
	*/
	void state_Wait() {
		while( true ) {
			WaitFrame();
		}
	}

	/*
	=====================
	Patrol
	=====================
	*/
	void Patrol( const array<idEntity@> &in entities ) {
		goals = entities;
		SetState( "state_Patrol" );
	}

	/*
	=====================
	state_Patrol
	=====================
	*/
	void state_Patrol() {
		uint next = 0;
		while( true ) {
			MoveToPosition( goals[next].GetWorldOrigin() );
			while( !AI_MOVE_DONE ) {
				highest = Max( highest, GetWorldOrigin().z );
				WaitFrame();
			}
			if ( AI_DEST_UNREACHABLE ) {
				Print( GetName() + " can't reach " + goals[next].GetName() + "\n" );
				SetState( "state_Wait" );
			}
			arrivals++;
			next = ( next + 1 ) % goals.length();
		}
	}

	/*
	=====================
	state_Killed
	=====================
	*/
	void state_Killed() {
		StopMove();
	}

	/*
	=====================
	animations
	=====================
	*/
	void Torso_Stand() {
		OverrideAnim( ANIMCHANNEL_TORSO );
	}
	void Legs_Stand() {
		PlayCycle( ANIMCHANNEL_LEGS, "stand" );
		while( !AI_FORWARD ) {
			WaitFrame();
		}
		AnimState( ANIMCHANNEL_LEGS, "Legs_Walk", 4 );
	}
	void Legs_Walk() {
		PlayCycle( ANIMCHANNEL_LEGS, "walk" );
		while( AI_FORWARD ) {
			WaitFrame();
		}
		AnimState( ANIMCHANNEL_LEGS, "Legs_Stand", 4 );
	}
}
