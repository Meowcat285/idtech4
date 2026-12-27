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

	// the ragdolls, and how far their joints get apart at most
	array<idAnimatedEntity@> ragdolls;
	array<idVec3>		ragdollOrigins;
	array<float>		ragdollRestTimes;
	array<float>		stretch;

	array<idStr>		boneStarts = { "pelvis", "chest", "chest", "upperarm_l", "chest", "upperarm_r", "pelvis", "upperleg_l", "pelvis", "upperleg_r" };
	array<idStr>		boneEnds = { "chest", "head", "upperarm_l", "lowerarm_l", "upperarm_r", "lowerarm_r", "upperleg_l", "lowerleg_l", "upperleg_r", "lowerleg_r" };
	array<float>		boneLengths;

	PhysicsWalker@		walker;

	idAFEntity_Vehicle@	car;
	float				carHighest = 0;
	float				carFastest = 0;
	idEntity@			parked;
	idVec3				parkedStart;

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

		// the names of prefabs are in front of the names of what is in them
		Find( "ramp/crate_", 3, "/crate" );
		Find( "tower/crate_", 8, "/crate" );
		for ( int row = 0; row < 5; row++ ) {
			Find( "wall/crate_" + row + "_", 6 - row % 2, "/crate" );
		}
		Find( "wall/ball" );
		Find( "bounce/box_", 3 );
		Find( "dominoes/domino_", 10 );
		Find( "bullet/bullet" );
		Find( "lift/crate_", 2, "/crate" );
		Find( "playground/barrel_", 4, "/barrel" );
		Find( "playground/box_", 4 );
		Find( "chain/box" );
		FindRagdolls( { "stairs/ragdoll", "pile/ragdoll_0", "pile/ragdoll_1", "pile/ragdoll_2" } );

		@walker = cast<PhysicsWalker>( FindEntity( "patrol/walker" ) );

		@car = cast<idAFEntity_Vehicle>( FindEntity( "track/car" ) );
		@parked = FindEntity( "track/parked" );

		Wait( 1 );
		parkedStart = parked.GetWorldOrigin();
		walker.Patrol( { FindEntity( "patrol/goal_1" ), FindEntity( "patrol/goal_2" ), FindEntity( "patrol/goal_1" ), FindEntity( "patrol/goal_0" ) } );
		for ( uint i = 0; i < things.length(); i++ ) {
			things[i].Activate( this );
		}
		for ( uint i = 0; i < ragdolls.length(); i++ ) {
			ragdolls[i].Activate( this );
		}
		StartThread( threadFunc_t( this.RunLift ) );
		StartThread( threadFunc_t( this.RunBomb ) );
		StartThread( threadFunc_t( this.RunCar ) );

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
			CheckRagdolls( GetTime() - start );
			carHighest = Max( carHighest, car.GetWorldOrigin().z );
			carFastest = Max( carFastest, Fabs( car.GetSpeed() ) );
		}
		Report( jolt );
	}

	/*
	=====================
	Find
	=====================
	*/
	void Find( const idStr &in name, int count = 0, const idStr &in end = "" ) {
		for ( int i = 0; i < ( count > 0 ? count : 1 ); i++ ) {
			idEntity@ ent = FindEntity( count > 0 ? name + i + end : name );
			things.insertLast( ent );
			starts.insertLast( ent.GetWorldOrigin() );
			restTimes.insertLast( -1 );
			highest.insertLast( 0 );
		}
	}

	/*
	=====================
	FindRagdolls
	=====================
	*/
	void FindRagdolls( const array<idStr> &in names ) {
		for ( uint i = 0; i < names.length(); i++ ) {
			idAnimatedEntity@ ent = cast<idAnimatedEntity>( FindEntity( names[i] ) );
			ragdolls.insertLast( ent );
			ragdollOrigins.insertLast( idVec3( 0, 0, 0 ) );
			ragdollRestTimes.insertLast( -1 );
			stretch.insertLast( 0 );
		}
		for ( uint i = 0; i < boneStarts.length(); i++ ) {
			boneLengths.insertLast( BoneLength( ragdolls[0], i ) );
		}
	}

	/*
	=====================
	BoneLength
	=====================
	*/
	float BoneLength( idAnimatedEntity@ ent, uint bone ) {
		idVec3 start = ent.GetJointPos( ent.GetJointHandle( boneStarts[bone] ) );
		idVec3 end = ent.GetJointPos( ent.GetJointHandle( boneEnds[bone] ) );
		return ( end - start ).Length();
	}

	/*
	=====================
	CheckRagdolls
	=====================
	*/
	void CheckRagdolls( float time ) {
		for ( uint i = 0; i < ragdolls.length(); i++ ) {
			idVec3 origin = ragdolls[i].GetJointPos( ragdolls[i].GetJointHandle( "chest" ) );
			if ( ( origin - ragdollOrigins[i] ).Length() > 0.001 ) {
				ragdollRestTimes[i] = -1;
			} else if ( ragdollRestTimes[i] < 0 ) {
				ragdollRestTimes[i] = time;
			}
			ragdollOrigins[i] = origin;
			for ( uint j = 0; j < boneStarts.length(); j++ ) {
				stretch[i] = Max( stretch[i], Fabs( BoneLength( ragdolls[i], j ) - boneLengths[j] ) );
			}
		}
	}

	/*
	=====================
	RunLift
	=====================
	*/
	void RunLift() {
		idMover@ lift = cast<idMover>( FindEntity( "lift/lift" ) );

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
		FindEntity( "window/bomb" ).Activate( this );
	}

	/*
	=====================
	RunCar

	Drives over the ramp, turns around and comes back
	=====================
	*/
	void RunCar() {
		car.Drive( 1, 0 );
		while ( car.GetWorldOrigin().x < 300 ) {
			WaitFrame();
		}
		// slower in the curve
		car.Drive( -1, 0 );
		while ( car.GetSpeed() > 200 ) {
			WaitFrame();
		}
		car.Drive( 0.4, 1 );
		while ( Fabs( car.GetAngles().y ) < 170 ) {
			WaitFrame();
		}
		car.Drive( 0.5, 0 );
		while ( car.GetWorldOrigin().x > -300 ) {
			WaitFrame();
		}
		car.Drive( 0, 0 );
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

		for ( uint i = 0; i < ragdolls.length(); i++ ) {
			idVec3 origin = ragdollOrigins[i];
			Print( "ragdoll " + ragdolls[i].GetName() + " at " + origin.x + " " + origin.y + " " + origin.z
				+ " stretched " + stretch[i] + " rest " + ragdollRestTimes[i] + "\n" );
		}

		idVec3 origin = walker.GetWorldOrigin();
		Print( "walker at " + origin.x + " " + origin.y + " " + origin.z + " arrived " + walker.arrivals + " times, highest " + walker.highest + "\n" );

		origin = car.GetWorldOrigin();
		Print( "car at " + origin.x + " " + origin.y + " " + origin.z + " angles " + car.GetAngles().x + " " + car.GetAngles().y + " " + car.GetAngles().z
			+ " speed " + car.GetSpeed() + " highest " + carHighest + " fastest " + carFastest + "\n" );
		Print( "the parked car moved " + ( parked.GetWorldOrigin() - parkedStart ).Length() + "\n" );

		idStr text = "After " + int( TEST_SECONDS ) + " seconds: " + resting + " of " + int( things.length() ) + " are at rest, "
			+ standing + " of 8 in the tower are where they were";
		Print( text + "\n" );
		idPlayer@ player = GetLocalPlayer();
		if ( player !is null ) {
			player.SetHudParm( "result", text );
		}
	}
}
