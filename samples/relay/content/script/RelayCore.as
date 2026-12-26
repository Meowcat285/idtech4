/***********************************************************************

RelayCore.as

A power core that the player can pick up. This entity type exists only in
the project: def/relay_core.def uses this class as its spawnclass.

***********************************************************************/

const float CORE_PICKUP_DISTANCE = 72;

class RelayCore : idRotater {

	/*
	=====================
	Main
	=====================
	*/
	void Main() {
		while( DistanceTo( GetLocalPlayer() ) >= CORE_PICKUP_DISTANCE ) {
			Wait( 0.1 );
		}
		PickUp( GetLocalPlayer() );
	}

	/*
	=====================
	PickUp
	=====================
	*/
	void PickUp( idPlayer@ player ) {
		idLight@ glow = cast<idLight>( GetEntityKey( "glow" ) );
		if ( glow !is null ) {
			glow.FadeOutLight( 0.5 );
		}

		player.GiveItem( "core", 1 );
		player.StartSoundShader( "relay_pickup", SND_CHANNEL_ITEM );
		Hide();
	}
}
