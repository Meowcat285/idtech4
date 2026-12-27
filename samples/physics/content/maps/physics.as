/***********************************************************************

physics.as

Drops, stacks, pushes and throws things, and prints where they are after
a while. The numbers can be compared between Jolt and the original
physics code, and between different frame rates.

***********************************************************************/

const float TEST_SECONDS = 12;

class PhysicsMap : idWorldspawn {
	array<idEntity@>	things;
	array<idVec3>		starts;
	array<float>		restTimes;
	array<float>		highest;

	/*
	=====================
	Main
	=====================
	*/
	void Main() {
		bool jolt = FindCVar( "physics_jolt" ).GetBool();

		idPlayer@ player = GetLocalPlayer();
		if ( player !is null ) {
			player.SetHudParm( "title", jolt ? "Jolt" : "Original physics" );
			player.SetHudParm( "help", "physics_jolt " + ( jolt ? "0" : "1" ) + " and then map physics shows the other one" );
		}

		Find( "ramp_", 3 );
		Find( "tower_", 8 );
		for ( int row = 0; row < 5; row++ ) {
			Find( "wall_" + row + "_", 6 - row % 2 );
		}
		Find( "ball", 0 );
		Find( "bounce_", 3 );
		Find( "domino_", 10 );
		Find( "bullet", 0 );
		Find( "lift_", 2 );
		Find( "barrel_", 4 );
		Find( "crate_", 4 );

		Wait( 1 );
		for ( uint i = 0; i < things.length(); i++ ) {
			things[i].Activate( this );
		}
		StartThread( threadFunc_t( this.RunLift ) );
		StartThread( threadFunc_t( this.RunBomb ) );

		float start = GetTime();
		while( GetTime() - start < TEST_SECONDS ) {
			WaitFrame();
			for ( uint i = 0; i < things.length(); i++ ) {
				bool atRest = cast<idMoveable>( things[i] ).IsAtRest();
				if ( !atRest ) {
					restTimes[i] = -1;
				} else if ( restTimes[i] < 0 ) {
					restTimes[i] = GetTime() - start;
				}
				// how high it gets after it was on the floor
				if ( GetTime() - start > 0.9 ) {
					highest[i] = Max( highest[i], things[i].GetWorldOrigin().z );
				}
			}
		}
		Report( jolt );
	}

	/*
	=====================
	Find
	=====================
	*/
	void Find( const idStr &in name, int count ) {
		for ( int i = 0; i < ( count > 0 ? count : 1 ); i++ ) {
			idEntity@ ent = FindEntity( count > 0 ? name + i : name );
			things.insertLast( ent );
			starts.insertLast( ent.GetWorldOrigin() );
			restTimes.insertLast( -1 );
			highest.insertLast( 0 );
		}
	}

	/*
	=====================
	RunLift
	=====================
	*/
	void RunLift() {
		idMover@ lift = cast<idMover>( FindEntity( "lift" ) );

		lift.Time( 2.5 );
		lift.AccelTime( 0.5 );
		lift.DecelTime( 0.5 );
		while( true ) {
			lift.Move( UP, 128 );
			WaitFor( lift );
			Wait( 0.5 );
			lift.Move( DOWN, 128 );
			WaitFor( lift );
			Wait( 0.5 );
		}
	}

	/*
	=====================
	RunBomb
	=====================
	*/
	void RunBomb() {
		Wait( 3 );
		FindEntity( "bomb" ).Activate( this );
	}

	/*
	=====================
	Report
	=====================
	*/
	void Report( bool jolt ) {
		int resting = 0;
		int standing = 0;

		Print( "physics test: " + ( jolt ? "Jolt" : "original" ) + ", " + GetCVarString( "com_engineHz" ) + " updates per second\n" );
		for ( uint i = 0; i < things.length(); i++ ) {
			idVec3 origin = things[i].GetWorldOrigin();
			idVec3 moved = origin - starts[i];
			idStr name = things[i].GetName();
			if ( restTimes[i] >= 0 ) {
				resting++;
			}
			if ( i >= 3 && i < 11 && Fabs( moved.z ) < 8 ) {
				standing++;
			}
			Print( "result " + name + " at " + origin.x + " " + origin.y + " " + origin.z + " moved " + moved.Length()
				+ " highest " + highest[i] + " rest " + restTimes[i] + "\n" );
		}

		idStr text = "After " + int( TEST_SECONDS ) + " seconds: " + resting + " of " + int( things.length() ) + " are at rest, "
			+ standing + " of 8 in the tower are where they were";
		Print( text + "\n" );
		idPlayer@ player = GetLocalPlayer();
		if ( player !is null ) {
			player.SetHudParm( "result", text );
		}
	}
}
