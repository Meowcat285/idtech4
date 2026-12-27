/***********************************************************************

RelayCore.as

A power core that the player can pick up. This entity type exists only in
the project: def/relay_core.decl uses this class as its spawnclass.

***********************************************************************/

class RelayCore : idRotater {

	[field "distance at which the player picks it up" min 0]
	float		pickupDistance = 72;

	[field "light that goes out when the core is picked up"]
	idLight@	glow;

	/*
	=====================
	Main
	=====================
	*/
	void Main() {
		while( DistanceTo( GetLocalPlayer() ) >= pickupDistance ) {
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
		if ( glow !is null ) {
			glow.FadeOutLight( 0.5 );
		}

		player.GiveItem( "core", 1 );
		player.StartSoundShader( "relay_pickup", SND_CHANNEL_ITEM );
		Hide();
	}
}
