/***********************************************************************

relay.as

Find three power cores to open the gate, then start the relay. The
worldspawn entity of the map uses this class as its spawnclass.

***********************************************************************/

const int NUM_CORES = 3;

class RelayMap : idWorldspawn {

	/*
	=====================
	Main
	=====================
	*/
	void Main() {
		GetLocalPlayer().SetHudParm( "objective", "Find three power cores" );

		StartThread( threadFunc_t( this.RunLift ) );
		StartThread( threadFunc_t( this.WatchCores ) );
	}

	/*
	=====================
	RunLift

	Moves the lift up and down for as long as the map runs
	=====================
	*/
	void RunLift() {
		idMover@ lift = cast<idMover>( FindEntity( "hall/lift" ) );

		lift.Time( 2.5 );
		lift.AccelTime( 0.5 );
		lift.DecelTime( 0.5 );

		while( true ) {
			Wait( 1.5 );
			lift.Move( UP, 136 );
			WaitFor( lift );
			Wait( 1.5 );
			lift.Move( DOWN, 136 );
			WaitFor( lift );
		}
	}

	/*
	=====================
	WatchCores

	Opens the gate as soon as the player has all cores
	=====================
	*/
	void WatchCores() {
		idPlayer@ player = GetLocalPlayer();
		int count;

		do {
			count = int( player.GetItemCount( "core" ) );
			player.SetHudParm( "cores", "Cores: " + count + " / " + NUM_CORES );
			Wait( 0.1 );
		} while( count < NUM_CORES );

		player.SetHudParm( "objective", "The gate is open" );
		cast<idLight>( FindEntity( "hall/gate_light" ) ).SetColor( 0.1, 1, 0.2 );

		idDoor@ gate = cast<idDoor>( FindEntity( "hall/gate" ) );
		gate.Lock( 0 );
		gate.Open();
	}

	/*
	=====================
	PowerUp

	Called by the trigger around the relay
	=====================
	*/
	void PowerUp() {
		idPlayer@ player = GetLocalPlayer();

		FindEntity( "relay/ring" ).Activate( player );

		idLight@ light = cast<idLight>( FindEntity( "relay/relay_light" ) );
		light.On();
		light.FadeInLight( 1 );
		SetPrefabEnabled( "powered", true );

		player.StartSoundShader( "relay_powered", SND_CHANNEL_ITEM );
		player.SetHudParm( "objective", "The relay is running" );
		player.HudEvent( "finished" );

		// the ambient light and the reflections are still those of the dark rooms
		Wait( 1.1 );
		FindEntity( "relay/relay_probe" ).Activate( player );
		FindEntity( "hall/hall_probe" ).Activate( player );
	}
}
