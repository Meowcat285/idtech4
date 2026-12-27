/***********************************************************************

ArenaPlayer.as

A player who throws slow, glowing shots. The server decides about shots
and hits, and all computers show them. Names, scores, teams, chat and votes
come from script/Multiplayer.as of the engine.

***********************************************************************/

const float SHOT_DELAY			= 0.4;		// seconds between two shots
const float SHOT_SPEED			= 900;
const float SHOT_TIME			= 4;		// seconds until a shot disappears
const float EYE_HEIGHT			= 60;

class ArenaPlayer : MultiplayerPlayer {

	float		nextShotTime = 0;			// only used by the server

	/*
	=====================
	Think

	The server knows which buttons a player holds down, so shooting needs no function call over the network
	=====================
	*/
	void Think() {
		MultiplayerPlayer::Think();

		if ( health <= 0 || GetTime() < nextShotTime || ( GetButtons() & BUTTON_ATTACK ) == 0 ) {
			return;
		}
		if ( IsMultiplayer() && GetMap().matchOver ) {
			return;
		}
		nextShotTime = GetTime() + SHOT_DELAY;

		const idAngles angles( GetViewAngles() );
		ArenaShot@ shot = cast<ArenaShot>( SpawnEntity( "arena_shot" ) );
		shot.Launch( this, GetWorldOrigin() + idVec3( 0, 0, EYE_HEIGHT ), angles.ToForward() * SHOT_SPEED );
	}

	/*
	=====================
	GetPlayerColor

	The color of the team, or one for each player if there are no teams
	=====================
	*/
	idVec3 GetPlayerColor() {
		MultiplayerMap@ map = GetMap();
		if ( map !is null && map.numTeams > 0 ) {
			return map.GetTeamColor( GetTeam() );
		}
		const float hue = GetPlayerNum() * 137.5;
		return idVec3( 0.6 + 0.4 * Cos( hue ), 0.6 + 0.4 * Cos( hue - 120 ), 0.6 + 0.4 * Cos( hue + 120 ) );
	}

	/*
	=====================
	ClientThink
	=====================
	*/
	void ClientThink() {
		MultiplayerPlayer::ClientThink();

		const idVec3 color = GetPlayerColor();
		SetColor( color.x, color.y, color.z );
	}
}
