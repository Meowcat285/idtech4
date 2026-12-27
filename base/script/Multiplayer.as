/***********************************************************************

Multiplayer.as

Default rules of multiplayer games. A map uses them if its worldspawn has a
class that inherits from MultiplayerMap, and the players need one that
inherits from MultiplayerPlayer. Replace the functions that should work
differently. Single player games don't need any of this.

***********************************************************************/

const int MAX_TEAMS				= 4;
const int MAX_CHAT_LENGTH		= 80;
const int NUM_CHAT_LINES		= 5;		// on the HUD
const float VOTE_TIME			= 20;		// seconds until a vote ends
const float VOTE_DELAY			= 30;		// seconds until a player can start another one

/*
=====================
FindPlayer

Finds a player by number or name, for console commands
=====================
*/
MultiplayerPlayer@ FindPlayer( const idStr &in name ) {
	if ( name.Length() == 0 ) {
		return null;
	}
	for( int i = 0; i < MAX_PLAYERS; i++ ) {
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
		if ( player !is null && ( name == "" + i || player.GetPlayerName().Icmp( name ) == 0 ) ) {
			return player;
		}
	}
	return null;
}

/***********************************************************************

	MultiplayerMap

***********************************************************************/

class MultiplayerMap : idWorldspawn {

	[field "number of teams, 0 if everyone plays alone" min 0 max 4 replicated]
	int			numTeams = 0;

	[field "score that ends the match, 0 for no limit" min 0 replicated]
	int			scoreLimit = 10;

	[field "minutes until the match ends, 0 for no limit" min 0 replicated]
	float		timeLimit = 10;

	[field "players can hurt others in their team"]
	bool		friendlyFire = false;

	[field "seconds until a dead player can come back" min 0]
	float		respawnDelay = 2;

	[field "seconds from the end of a match to the next one" min 1]
	float		matchDelay = 10;

	[replicated]
	float		matchEnd = 0;			// time when the match ends, 0 if there is no limit
	[replicated]
	bool		matchOver = false;
	[replicated]
	idStr		matchResult;			// text for the end of the match

	// score of each team. There are no lists of replicated variables
	[replicated]
	int			teamScore1 = 0;
	[replicated]
	int			teamScore2 = 0;
	[replicated]
	int			teamScore3 = 0;
	[replicated]
	int			teamScore4 = 0;

	// the running vote
	[replicated]
	idStr		voteText;				// empty if there is none
	[replicated]
	int			votesYes = 0;
	[replicated]
	int			votesNo = 0;
	[replicated]
	float		voteEnd = 0;
	idEntity@	voteTarget;				// player who gets kicked

	/*
	=====================
	Main
	=====================
	*/
	void Main() {
		if ( !IsMultiplayer() ) {
			return;
		}
		if ( timeLimit > 0 ) {
			matchEnd = GetTime() + timeLimit * 60;
		}
		while( !matchOver ) {
			UpdateVote();
			if ( matchEnd > 0 && GetTime() >= matchEnd ) {
				EndMatch();
			}
			Wait( 0.1 );
		}
		Wait( matchDelay );
		NextMatch();
	}

	/*
	=====================
	NextMatch

	A project with several maps can start another one here
	=====================
	*/
	void NextMatch() {
		ExecuteCommand( "serverMapRestart" );
	}

	/*
	=====================
	AllowPlayer

	Returns why somebody may not join, or an empty text if they may. The version of idWorldspawn checks the password.
	=====================
	*/
	idStr AllowPlayer( const idStr &in address, const idStr &in password ) {
		return idWorldspawn::AllowPlayer( address, password );
	}

	/*
	=====================
	PlayerJoined

	The player doesn't have a place in the map yet, so this can choose a team. Also called for everyone when a map starts.
	=====================
	*/
	void PlayerJoined( idEntity@ ent ) {
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( ent );
		if ( player is null ) {
			Warning( "The player needs a class that inherits from MultiplayerPlayer" );
			return;
		}
		if ( numTeams > 0 ) {
			player.SetTeam( SmallestTeam( player ) );
		}
		if ( player.IsNewPlayer() ) {
			Announce( player.GetPlayerName() + " joined" );
		}
	}

	/*
	=====================
	PlayerLeft
	=====================
	*/
	void PlayerLeft( idEntity@ ent ) {
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( ent );
		if ( player is null ) {
			return;
		}
		Announce( player.GetPlayerName() + " left" );
		if ( voteText.Length() > 0 ) {
			if ( player is voteTarget ) {
				EndVote();
			} else {
				CountVotes( player );
			}
		}
	}

	/*
	=====================
	PlayerKilled
	=====================
	*/
	void PlayerKilled( idEntity@ ent, idEntity@ attacker ) {
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( ent );
		MultiplayerPlayer@ killer = cast<MultiplayerPlayer>( attacker );
		if ( player is null || !IsMultiplayer() ) {
			return;
		}

		player.deaths++;
		if ( killer is null || killer is player ) {
			Announce( player.GetPlayerName() + " died" );
			AddScore( player, -1 );
		} else {
			Announce( killer.GetPlayerName() + " killed " + player.GetPlayerName() );
			AddScore( killer, SameTeam( player, killer ) ? -1 : 1 );
		}
	}

	/*
	=====================
	CanDamagePlayer
	=====================
	*/
	bool CanDamagePlayer( idEntity@ player, idEntity@ attacker ) {
		if ( matchOver ) {
			return false;
		}
		return friendlyFire || player is attacker || !SameTeam( cast<idPlayer>( player ), cast<idPlayer>( attacker ) );
	}

	/*
	=====================
	AddScore
	=====================
	*/
	void AddScore( MultiplayerPlayer@ player, int points ) {
		if ( matchOver ) {
			return;
		}
		player.score += points;

		int total = player.score;
		if ( numTeams > 0 ) {
			AddTeamScore( player.GetTeam(), points );
			total = GetTeamScore( player.GetTeam() );
		}
		if ( scoreLimit > 0 && total >= scoreLimit ) {
			EndMatch();
		}
	}

	/*
	=====================
	EndMatch
	=====================
	*/
	void EndMatch() {
		if ( matchOver ) {
			return;
		}
		matchResult = GetMatchResult();
		matchOver = true;
		EndVote();
		Announce( matchResult );
	}

	/*
	=====================
	GetMatchResult
	=====================
	*/
	idStr GetMatchResult() {
		idStr winner;
		int best = 0;
		bool draw = true;

		if ( numTeams > 0 ) {
			for( int i = 1; i <= numTeams; i++ ) {
				if ( i == 1 || GetTeamScore( i ) > best ) {
					best = GetTeamScore( i );
					winner = GetTeamName( i );
					draw = false;
				} else if ( GetTeamScore( i ) == best ) {
					draw = true;
				}
			}
		} else {
			for( int i = 0; i < MAX_PLAYERS; i++ ) {
				MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
				if ( player is null ) {
					continue;
				}
				if ( winner.Length() == 0 || player.score > best ) {
					best = player.score;
					winner = player.GetPlayerName();
					draw = false;
				} else if ( player.score == best ) {
					draw = true;
				}
			}
		}
		return draw ? idStr( "Nobody wins" ) : winner + " wins";
	}

	/*
	=====================
	Announce

	Shows a line of text to everyone
	=====================
	*/
	void Announce( const idStr &in text ) {
		if ( GetLocalPlayer() is null ) {
			// a dedicated server
			Print( text );
		}
		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
			if ( player !is null ) {
				player.ShowMessage( text );
			}
		}
	}

	// ---------------------------- teams ----------------------------------

	/*
	=====================
	GetTeamName
	=====================
	*/
	idStr GetTeamName( int team ) {
		switch( team ) {
		case 1: return "Red";
		case 2: return "Blue";
		case 3: return "Green";
		case 4: return "Yellow";
		}
		return "";
	}

	/*
	=====================
	GetTeamColor
	=====================
	*/
	idVec3 GetTeamColor( int team ) {
		switch( team ) {
		case 1: return idVec3( 1, 0.2, 0.15 );
		case 2: return idVec3( 0.2, 0.4, 1 );
		case 3: return idVec3( 0.2, 0.9, 0.3 );
		case 4: return idVec3( 1, 0.85, 0.2 );
		}
		return idVec3( 1, 1, 1 );
	}

	/*
	=====================
	GetTeamScore
	=====================
	*/
	int GetTeamScore( int team ) {
		switch( team ) {
		case 1: return teamScore1;
		case 2: return teamScore2;
		case 3: return teamScore3;
		case 4: return teamScore4;
		}
		return 0;
	}

	/*
	=====================
	AddTeamScore
	=====================
	*/
	void AddTeamScore( int team, int points ) {
		switch( team ) {
		case 1: teamScore1 += points; break;
		case 2: teamScore2 += points; break;
		case 3: teamScore3 += points; break;
		case 4: teamScore4 += points; break;
		}
	}

	/*
	=====================
	SameTeam

	Players without a team are never in the same one
	=====================
	*/
	bool SameTeam( idPlayer@ a, idPlayer@ b ) {
		return a !is null && b !is null && a.GetTeam() != 0 && a.GetTeam() == b.GetTeam();
	}

	/*
	=====================
	CountTeam

	Number of players in a team, without the given one
	=====================
	*/
	int CountTeam( int team, idPlayer@ ignore ) {
		int count = 0;
		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			idPlayer@ player = GetPlayer( i );
			if ( player !is null && player !is ignore && player.GetTeam() == team ) {
				count++;
			}
		}
		return count;
	}

	/*
	=====================
	SmallestTeam
	=====================
	*/
	int SmallestTeam( idPlayer@ ignore ) {
		int best = 1;
		for( int i = 2; i <= numTeams; i++ ) {
			if ( CountTeam( i, ignore ) < CountTeam( best, ignore ) ) {
				best = i;
			}
		}
		return best;
	}

	/*
	=====================
	CanJoinTeam

	Players can't make the teams more uneven
	=====================
	*/
	bool CanJoinTeam( idPlayer@ player, int team ) {
		return team >= 1 && team <= numTeams && team != player.GetTeam()
			&& CountTeam( team, player ) <= CountTeam( SmallestTeam( player ), player );
	}

	// ---------------------------- chat -----------------------------------

	/*
	=====================
	Chat

	Replace this to filter or to ignore what a player says
	=====================
	*/
	void Chat( MultiplayerPlayer@ from, const idStr &in text, bool teamOnly ) {
		const idStr line = from.GetPlayerName() + ( teamOnly ? " (team): " : ": " ) + text;

		if ( GetLocalPlayer() is null ) {
			Print( line );
		}
		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
			if ( player !is null && ( !teamOnly || player is from || SameTeam( player, from ) ) ) {
				player.ShowMessage( line );
			}
		}
	}

	// ---------------------------- votes ----------------------------------

	/*
	=====================
	StartKickVote
	=====================
	*/
	void StartKickVote( MultiplayerPlayer@ from, MultiplayerPlayer@ target ) {
		if ( matchOver || voteText.Length() > 0 || GetTime() < from.nextVoteTime ) {
			from.ShowMessage( "You can't start a vote right now" );
			return;
		}
		if ( target is from ) {
			return;
		}
		from.nextVoteTime = GetTime() + VOTE_DELAY;

		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
			if ( player !is null ) {
				player.vote = 0;
			}
		}
		@voteTarget = target;
		voteText = "Kick " + target.GetPlayerName() + "?";
		voteEnd = GetTime() + VOTE_TIME;
		Announce( from.GetPlayerName() + " started a vote: " + voteText );
		CastVote( from, true );
	}

	/*
	=====================
	CastVote
	=====================
	*/
	void CastVote( MultiplayerPlayer@ player, bool yes ) {
		if ( voteText.Length() == 0 || player.vote != 0 ) {
			return;
		}
		player.vote = yes ? 1 : -1;
		CountVotes( null );
	}

	/*
	=====================
	CountVotes

	More than half of all players have to agree. The given one is leaving and doesn't count.
	=====================
	*/
	void CountVotes( MultiplayerPlayer@ ignore ) {
		int numPlayers = 0;

		votesYes = 0;
		votesNo = 0;
		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
			if ( player is null || player is ignore ) {
				continue;
			}
			numPlayers++;
			if ( player.vote > 0 ) {
				votesYes++;
			} else if ( player.vote < 0 ) {
				votesNo++;
			}
		}

		if ( votesYes * 2 > numPlayers ) {
			idPlayer@ target = cast<idPlayer>( voteTarget );
			Announce( "The vote passed" );
			EndVote();
			target.Kick();
		} else if ( votesNo * 2 >= numPlayers ) {
			Announce( "The vote failed" );
			EndVote();
		}
	}

	/*
	=====================
	UpdateVote
	=====================
	*/
	void UpdateVote() {
		if ( voteText.Length() > 0 && GetTime() >= voteEnd ) {
			Announce( "The vote failed" );
			EndVote();
		}
	}

	/*
	=====================
	EndVote
	=====================
	*/
	void EndVote() {
		voteText = "";
		@voteTarget = null;
	}
}

/***********************************************************************

	MultiplayerPlayer

***********************************************************************/

class MultiplayerPlayer : idPlayer {

	[replicated]
	int			score = 0;
	[replicated]
	int			deaths = 0;
	[replicated]
	int			ping = 0;

	// only used by the server
	int			vote = 0;				// 1 for yes, -1 for no
	float		nextVoteTime = 0;
	float		deathTime = 0;
	float		nextPingTime = 0;
	float		chatTime = 0;			// when the player has been quiet for long enough

	// only used by the computer of the player
	array<idStr> chatLines( NUM_CHAT_LINES );
	array<float> chatEnd( NUM_CHAT_LINES );

	/*
	=====================
	GetMap
	=====================
	*/
	MultiplayerMap@ GetMap() {
		return cast<MultiplayerMap>( GetWorld() );
	}

	/*
	=====================
	GetPlayerName
	=====================
	*/
	idStr GetPlayerName() {
		return GetUserInfo( "ui_name" ).Replace( "\n", " " ).Left( 32 );
	}

	/*
	=====================
	UpdateRespawn

	Called in every frame while the player is dead
	=====================
	*/
	void UpdateRespawn() {
		MultiplayerMap@ map = GetMap();
		if ( map is null || !IsMultiplayer() ) {
			idPlayer::UpdateRespawn();
			return;
		}
		if ( deathTime == 0 ) {
			deathTime = GetTime();
		}
		if ( !map.matchOver && GetTime() >= deathTime + map.respawnDelay && ( GetButtons() & BUTTON_ATTACK ) != 0 ) {
			deathTime = 0;
			Respawn();
		}
	}

	/*
	=====================
	Think
	=====================
	*/
	void Think() {
		if ( GetTime() >= nextPingTime ) {
			nextPingTime = GetTime() + 2;
			ping = GetPing();
		}
	}

	// ------------- called on the computer of the player -------------------

	/*
	=====================
	Say
	=====================
	*/
	[server]
	void Say( const idStr &in text, bool teamOnly ) {
		MultiplayerMap@ map = GetMap();
		const idStr line = text.Replace( "\n", " " ).Replace( "\r", " " ).Left( MAX_CHAT_LENGTH );

		// about one line per second, and a few at once
		if ( map is null || line.Length() == 0 || chatTime > GetTime() + 4 ) {
			return;
		}
		chatTime = Max( chatTime, GetTime() ) + 1;
		map.Chat( this, line, teamOnly );
	}

	/*
	=====================
	JoinTeam
	=====================
	*/
	[server]
	void JoinTeam( int team ) {
		MultiplayerMap@ map = GetMap();
		if ( map is null || map.matchOver ) {
			return;
		}
		if ( !map.CanJoinTeam( this, team ) ) {
			ShowMessage( "You can't join this team" );
			return;
		}
		SetTeam( team );
		map.Announce( GetPlayerName() + " joined " + map.GetTeamName( team ) );
		deathTime = 0;
		Respawn();
	}

	/*
	=====================
	StartKickVote
	=====================
	*/
	[server]
	void StartKickVote( idPlayer@ target ) {
		MultiplayerMap@ map = GetMap();
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( target );
		if ( map !is null && player !is null ) {
			map.StartKickVote( this, player );
		}
	}

	/*
	=====================
	Vote
	=====================
	*/
	[server]
	void Vote( bool yes ) {
		MultiplayerMap@ map = GetMap();
		if ( map !is null ) {
			map.CastVote( this, yes );
		}
	}

	// ------------------------ called by the server -------------------------

	/*
	=====================
	ShowMessage

	A line of chat, or something that happened
	=====================
	*/
	[client]
	void ShowMessage( const idStr &in text ) {
		Print( text );
		for( int i = 0; i < NUM_CHAT_LINES - 1; i++ ) {
			chatLines[ i ] = chatLines[ i + 1 ];
			chatEnd[ i ] = chatEnd[ i + 1 ];
		}
		chatLines[ NUM_CHAT_LINES - 1 ] = text;
		chatEnd[ NUM_CHAT_LINES - 1 ] = GetTime() + 8;
	}

	// ------------------------------- HUD -----------------------------------

	/*
	=====================
	ClientThink
	=====================
	*/
	void ClientThink() {
		if ( this is GetLocalPlayer() && IsMultiplayer() ) {
			UpdateMultiplayerHud();
		}
	}

	/*
	=====================
	UpdateMultiplayerHud

	Sets the variables of guis/multiplayer.gui. The HUD of a project can use them too.
	=====================
	*/
	void UpdateMultiplayerHud() {
		MultiplayerMap@ map = GetMap();
		if ( map is null ) {
			return;
		}

		idStr chat;
		for( int i = 0; i < NUM_CHAT_LINES; i++ ) {
			if ( chatEnd[ i ] > GetTime() ) {
				chat += chatLines[ i ] + "\n";
			}
		}
		SetHudParm( "mp_chat", chat );
		SetHudParm( "mp_health", health > 0 ? "" + health : "" );

		idStr voteLine;
		if ( map.voteText.Length() > 0 ) {
			voteLine = map.voteText + "  yes " + map.votesYes + ", no " + map.votesNo + "  (" + int( Max( 0, map.voteEnd - GetTime() ) ) + ")";
		}
		SetHudParm( "mp_vote", voteLine );

		idStr timeLeft;
		if ( map.matchEnd > 0 && !map.matchOver ) {
			const int seconds = int( Max( 0, map.matchEnd - GetTime() ) );
			timeLeft = "" + ( seconds / 60 ) + ( seconds % 60 < 10 ? ":0" : ":" ) + ( seconds % 60 );
		}
		SetHudParm( "mp_time", timeLeft );

		idStr status;
		if ( map.matchOver ) {
			status = map.matchResult;
		} else if ( health <= 0 ) {
			status = "Press attack to come back";
		}
		SetHudParm( "mp_status", status );

		idStr scoreLine = "Score: " + score;
		if ( map.numTeams > 0 ) {
			scoreLine = "";
			for( int i = 1; i <= map.numTeams; i++ ) {
				scoreLine += map.GetTeamName( i ) + ": " + map.GetTeamScore( i ) + "   ";
			}
		}
		SetHudParm( "mp_score", scoreLine );

		const bool showScores = map.matchOver || health <= 0 || ( GetButtons() & BUTTON_SCORES ) != 0;
		SetHudParm( "mp_showscores", showScores ? "1" : "0" );
		if ( showScores ) {
			UpdateScoreboard( map );
		}
	}

	/*
	=====================
	UpdateScoreboard

	The best players first, sorted by team
	=====================
	*/
	void UpdateScoreboard( MultiplayerMap@ map ) {
		array<MultiplayerPlayer@> players;

		for( int i = 0; i < MAX_PLAYERS; i++ ) {
			MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
			if ( player is null ) {
				continue;
			}
			uint pos = 0;
			while( pos < players.length() && ( players[ pos ].GetTeam() < player.GetTeam()
					|| ( players[ pos ].GetTeam() == player.GetTeam() && players[ pos ].score >= player.score ) ) ) {
				pos++;
			}
			players.insertAt( pos, player );
		}

		idStr names = "Player\n", teams = map.numTeams > 0 ? "Team\n" : "\n", scores = "Score\n", deathCounts = "Deaths\n", pings = "Ping\n";
		for( uint i = 0; i < players.length(); i++ ) {
			names += players[ i ].GetPlayerName() + "\n";
			teams += map.GetTeamName( players[ i ].GetTeam() ) + "\n";
			scores += players[ i ].score + "\n";
			deathCounts += players[ i ].deaths + "\n";
			pings += players[ i ].ping + "\n";
		}
		SetHudParm( "mp_names", names );
		SetHudParm( "mp_teams", teams );
		SetHudParm( "mp_scores", scores );
		SetHudParm( "mp_deaths", deathCounts );
		SetHudParm( "mp_pings", pings );
	}
}

/***********************************************************************

	Console commands

***********************************************************************/

idCommand say( "say", Say_f, 0, "says something to everyone: say <text>" );
idCommand sayTeam( "sayTeam", SayTeam_f, 0, "says something to the own team: sayTeam <text>" );
idCommand joinTeam( "joinTeam", JoinTeam_f, 0, "goes to another team: joinTeam <number>" );
idCommand voteKick( "voteKick", VoteKick_f, 0, "starts a vote to kick a player: voteKick <number or name>" );
idCommand vote( "vote", Vote_f, 0, "votes in the running vote: vote <yes or no>" );
idCommand listPlayers( "listPlayers", ListPlayers_f, 0, "lists the players with their numbers and scores" );

/*
=====================
GetCommandPlayer
=====================
*/
MultiplayerPlayer@ GetCommandPlayer() {
	MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetLocalPlayer() );
	if ( player is null || !IsMultiplayer() ) {
		Print( "This only works in a multiplayer game" );
		return null;
	}
	return player;
}

void Say_f( const idCmdArgs &in args ) {
	MultiplayerMap@ map = cast<MultiplayerMap>( GetWorld() );
	if ( IsServer() && GetLocalPlayer() is null && map !is null ) {
		map.Announce( "Server: " + args.Args().Left( MAX_CHAT_LENGTH ) );
		return;
	}
	MultiplayerPlayer@ player = GetCommandPlayer();
	if ( player !is null ) {
		player.Say( args.Args().Left( MAX_CHAT_LENGTH ), false );
	}
}

void SayTeam_f( const idCmdArgs &in args ) {
	MultiplayerPlayer@ player = GetCommandPlayer();
	if ( player !is null ) {
		player.Say( args.Args().Left( MAX_CHAT_LENGTH ), true );
	}
}

void JoinTeam_f( const idCmdArgs &in args ) {
	MultiplayerPlayer@ player = GetCommandPlayer();
	if ( player !is null ) {
		player.JoinTeam( args.Argv( 1 ).ToInt() );
	}
}

void VoteKick_f( const idCmdArgs &in args ) {
	MultiplayerPlayer@ player = GetCommandPlayer();
	if ( player is null ) {
		return;
	}
	MultiplayerPlayer@ target = FindPlayer( args.Argv( 1 ) );
	if ( target is null ) {
		Print( "There is no such player, see listPlayers" );
		return;
	}
	player.StartKickVote( target );
}

void Vote_f( const idCmdArgs &in args ) {
	MultiplayerPlayer@ player = GetCommandPlayer();
	if ( player is null ) {
		return;
	}
	if ( args.Argv( 1 ).Icmp( "yes" ) == 0 ) {
		player.Vote( true );
	} else if ( args.Argv( 1 ).Icmp( "no" ) == 0 ) {
		player.Vote( false );
	} else {
		Print( "usage: vote <yes or no>" );
	}
}

void ListPlayers_f( const idCmdArgs &in args ) {
	for( int i = 0; i < MAX_PLAYERS; i++ ) {
		MultiplayerPlayer@ player = cast<MultiplayerPlayer>( GetPlayer( i ) );
		if ( player !is null ) {
			Print( "" + i + "  " + player.GetPlayerName() + "  score " + player.score + ", deaths " + player.deaths + ", ping " + player.ping );
		}
	}
}
