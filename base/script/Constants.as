/***********************************************************************

Constants.as

Constants that match the ones in the game code, for all scripts. The console
command writeScriptApi writes a list of the classes and functions that
scripts can use.

***********************************************************************/

const float M_PI				= 3.1415926535f;

// move directions, for Move() and the movedir key
const int UP					= -1;
const int DOWN					= -2;
const int LEFT					= -3;
const int RIGHT					= -4;
const int FORWARD				= -5;
const int BACK					= -6;
const int REL_UP				= -7;
const int REL_DOWN				= -8;
const int REL_LEFT				= -9;
const int REL_RIGHT				= -10;
const int REL_FORWARD			= -11;
const int REL_BACK				= -12;

// axis
const int X_AXIS				= 0;
const int Y_AXIS				= 1;
const int Z_AXIS				= 2;

// signals, for SetSignal()
const int SIG_TOUCH				= 0;		// object was touched
const int SIG_USE				= 1;		// object was used
const int SIG_TRIGGER			= 2;		// object was activated
const int SIG_REMOVED			= 3;		// object was removed from the game
const int SIG_DAMAGE			= 4;		// object was damaged
const int SIG_BLOCKED			= 5;		// object was blocked
const int SIG_MOVER_POS1		= 6;		// mover at position 1 (door closed)
const int SIG_MOVER_POS2		= 7;		// mover at position 2 (door open)
const int SIG_MOVER_1TO2		= 8;		// mover changing from position 1 to 2
const int SIG_MOVER_2TO1		= 9;		// mover changing from position 2 to 1

// sound channels
const int SND_CHANNEL_ANY		= 0;
const int SND_CHANNEL_VOICE		= 1;
const int SND_CHANNEL_VOICE2	= 2;
const int SND_CHANNEL_BODY		= 3;
const int SND_CHANNEL_BODY2		= 4;
const int SND_CHANNEL_BODY3		= 5;
const int SND_CHANNEL_WEAPON	= 6;
const int SND_CHANNEL_ITEM		= 7;
const int SND_CHANNEL_GUI		= 8;
const int SND_CHANNEL_MUSIC		= 9;

// animation channels
const int ANIMCHANNEL_ALL		= 0;
const int ANIMCHANNEL_TORSO		= 1;
const int ANIMCHANNEL_LEGS		= 2;
const int ANIMCHANNEL_HEAD		= 3;
const int ANIMCHANNEL_EYELIDS	= 4;

// joint modifiers, for SetJointPos() and SetJointAngle()
const int JOINTMOD_NONE			= 0;		// no modification
const int JOINTMOD_LOCAL		= 1;		// modifies the joint in joint local space
const int JOINTMOD_LOCAL_OVERRIDE	= 2;		// sets the joint in joint local space
const int JOINTMOD_WORLD		= 3;		// modifies the joint in model space
const int JOINTMOD_WORLD_OVERRIDE	= 4;		// sets the joint in model space

// contents, for traces and SetContents()
const int CONTENTS_SOLID		= 1;		// an eye is never valid in a solid
const int CONTENTS_OPAQUE		= 2;		// blocks visibility for AI
const int CONTENTS_WATER		= 4;		// used for water
const int CONTENTS_PLAYERCLIP	= 8;		// solid to players
const int CONTENTS_MONSTERCLIP	= 16;		// solid to monsters
const int CONTENTS_MOVEABLECLIP	= 32;		// solid to moveable entities
const int CONTENTS_IKCLIP		= 64;		// solid to IK
const int CONTENTS_BODY			= 256;		// used for actors
const int CONTENTS_PROJECTILE	= 512;		// used for projectiles
const int CONTENTS_CORPSE		= 1024;		// used for dead bodies
const int CONTENTS_RENDERMODEL	= 2048;		// used for render models for collision detection
const int CONTENTS_TRIGGER		= 4096;		// used for triggers

const int MASK_SOLID			= CONTENTS_SOLID;
const int MASK_MONSTERSOLID		= CONTENTS_SOLID | CONTENTS_MONSTERCLIP | CONTENTS_BODY;
const int MASK_PLAYERSOLID		= CONTENTS_SOLID | CONTENTS_PLAYERCLIP | CONTENTS_BODY;
const int MASK_WATER			= CONTENTS_WATER;
const int MASK_OPAQUE			= CONTENTS_OPAQUE;
const int MASK_SHOT_RENDERMODEL	= CONTENTS_SOLID | CONTENTS_RENDERMODEL;
const int MASK_SHOT_BOUNDINGBOX	= CONTENTS_SOLID | CONTENTS_BODY;

// GetButtons() of the player
const int BUTTON_ATTACK			= 1;
const int BUTTON_RUN			= 2;
const int BUTTON_ZOOM			= 4;
const int BUTTON_SCORES			= 8;

// most players that a multiplayer game can have, for GetPlayer()
const int MAX_PLAYERS			= 32;

// AI move types
const int MOVETYPE_DEAD			= 0;
const int MOVETYPE_ANIM			= 1;
const int MOVETYPE_SLIDE		= 2;
const int MOVETYPE_FLY			= 3;
const int MOVETYPE_STATIC		= 4;

// AI move status
const int MOVE_STATUS_DONE		= 0;
const int MOVE_STATUS_MOVING	= 1;
const int MOVE_STATUS_WAITING	= 2;
const int MOVE_STATUS_DEST_NOT_FOUND	= 3;
const int MOVE_STATUS_DEST_UNREACHABLE	= 4;
const int MOVE_STATUS_BLOCKED_BY_WALL	= 5;
const int MOVE_STATUS_BLOCKED_BY_OBJECT	= 6;
const int MOVE_STATUS_BLOCKED_BY_ENEMY	= 7;
const int MOVE_STATUS_BLOCKED_BY_MONSTER	= 8;

// projectile states
const int PROJECTILE_SPAWNED	= 0;
const int PROJECTILE_CREATED	= 1;
const int PROJECTILE_LAUNCHED	= 2;
const int PROJECTILE_FIZZLED	= 3;
const int PROJECTILE_EXPLODED	= 4;
