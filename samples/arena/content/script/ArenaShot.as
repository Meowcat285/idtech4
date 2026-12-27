/***********************************************************************

ArenaShot.as

A shot flies in a straight line. The server only sends where and when it
started, and every computer works out where it is right now. That looks
smooth, although clients don't hear from the server in every frame.

***********************************************************************/

class ArenaShot : idStaticEntity {

	[replicated]
	idVec3		start;
	[replicated]
	idVec3		velocity;
	[replicated]
	float		startTime = 0;
	[replicated]
	idVec3		color = idVec3( 1, 1, 1 );

	ArenaPlayer@ shooter;					// only known to the server
	idVec3		lastPosition;

	/*
	=====================
	Launch
	=====================
	*/
	void Launch( ArenaPlayer@ player, const idVec3 &in origin, const idVec3 &in newVelocity ) {
		@shooter = player;
		start = origin;
		lastPosition = origin;
		velocity = newVelocity;
		startTime = GetTime();
		color = player.GetPlayerColor();
		SetOrigin( origin );
	}

	/*
	=====================
	GetPosition
	=====================
	*/
	idVec3 GetPosition() {
		return start + velocity * Max( 0, GetTime() - startTime );
	}

	/*
	=====================
	Think

	Only runs on the server
	=====================
	*/
	void Think() {
		const idVec3 position = GetPosition();

		idEntity@ owner = shooter !is null && shooter.IsValid() ? shooter : null;
		const trace_t trace = TracePoint( lastPosition, position, MASK_SHOT_BOUNDINGBOX, owner );
		lastPosition = position;
		SetOrigin( position );

		if ( trace.fraction < 1 ) {
			ArenaPlayer@ target = cast<ArenaPlayer>( GetTraceEntity( trace ) );
			if ( target !is null ) {
				Damage( target, this, owner, velocity, "damage_shot" );
			}
			Remove();
		} else if ( GetTime() > startTime + SHOT_TIME ) {
			Remove();
		}
	}

	/*
	=====================
	ClientThink
	=====================
	*/
	void ClientThink() {
		SetOrigin( GetPosition() );
		SetColor( color.x, color.y, color.z );
	}
}
