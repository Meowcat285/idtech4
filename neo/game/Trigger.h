/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#ifndef __GAME_TRIGGER_H__
#define __GAME_TRIGGER_H__

#include "gamesys/Event.h"
#include "Entity.h"

extern const idEventDef EV_Enable;
extern const idEventDef EV_Disable;

/*
===============================================================================

  Trigger base.

===============================================================================
*/

class idTrigger : public idEntity {
public:
	CLASS_PROTOTYPE( idTrigger );

	static void			DrawDebugInfo( void );

	void				Spawn( void );

	virtual void		Enable( void );
	virtual void		Disable( void );

protected:
	void				CallScript( void ) const;

	void				Event_Enable( void );
	void				Event_Disable( void );
};


/*
===============================================================================

  Trigger which can be activated multiple times.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_Multi : public idTrigger {
public:
	CLASS_PROTOTYPE( idTrigger_Multi );

						idTrigger_Multi( void );

	void				Spawn( void );

private:
	KEY( "wait", "0.5" )
	float				wait;				// seconds until it works again, -1 for only once
	KEY( "random", "0" )
	float				random;				// random seconds that are added to wait or taken off
	KEY( "delay", "0" )
	float				delay;				// seconds until it activates its targets
	KEY( "random_delay", "0" )
	float				random_delay;		// random seconds that are added to delay or taken off
	int					nextTriggerTime;
	KEY( "requires", "" )
	idStr				requiredItem;		// item that the player needs
	KEY( "removeItem", "0" )
	int					removeItem;			// takes the needed item away
	bool				touchClient;
	bool				touchOther;
	KEY( "triggerFirst", "0" )
	bool				triggerFirst;		// has to be activated once before touching it works
	KEY( "triggerWithSelf", "0" )
	bool				triggerWithSelf;	// the targets see this trigger as the one that activated them, not the player

	bool				CheckFacing( idEntity *activator );
	void				TriggerAction( idEntity *activator );
	void				Event_TriggerAction( idEntity *activator );
	void				Event_Trigger( idEntity *activator );
	void				Event_Touch( idEntity *other, trace_t *trace );
};


/*
===============================================================================

  Trigger which can only be activated by an entity with a specific name.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_EntityName : public idTrigger {
public:
	CLASS_PROTOTYPE( idTrigger_EntityName );

						idTrigger_EntityName( void );

	void				Spawn( void );

private:
	KEY( "wait", "0.5" )
	float				wait;			// seconds until it works again, -1 for only once
	KEY( "random", "0" )
	float				random;			// random seconds that are added to wait or taken off
	KEY( "delay", "0" )
	float				delay;			// seconds until it activates its targets
	KEY( "random_delay", "0" )
	float				random_delay;	// random seconds that are added to delay or taken off
	int					nextTriggerTime;
	KEY( "triggerFirst", "0" )
	bool				triggerFirst;	// has to be activated once before touching it works
	KEY( "entityname", "" )
	idStr				entityName;		// name of the only entity that activates it

	void				TriggerAction( idEntity *activator );
	void				Event_TriggerAction( idEntity *activator );
	void				Event_Trigger( idEntity *activator );
	void				Event_Touch( idEntity *other, trace_t *trace );
};

/*
===============================================================================

  Trigger which repeatedly fires targets.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_Timer : public idTrigger {
public:
	CLASS_PROTOTYPE( idTrigger_Timer );

						idTrigger_Timer( void );

	void				Spawn( void );

	virtual void		Enable( void );
	virtual void		Disable( void );

private:
	KEY( "random", "1" )
	float				random;		// random seconds that are added to wait or taken off
	KEY( "wait", "1" )
	float				wait;		// seconds between activations
	KEY( "start_on", "0" )
	bool				on;			// starts turned on
	KEY( "delay", "0" )
	float				delay;		// seconds until it starts
	KEY( "onName", "" )
	idStr				onName;		// name of an entity that only turns it on
	KEY( "offName", "" )
	idStr				offName;	// name of an entity that only turns it off

	void				Event_Timer( void );
	void				Event_Use( idEntity *activator );
};


/*
===============================================================================

  Trigger which fires targets after being activated a specific number of times.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_Count : public idTrigger {
public:
	CLASS_PROTOTYPE( idTrigger_Count );

						idTrigger_Count( void );

	void				Spawn( void );

private:
	KEY( "count", "1" )
	int					goal;	// how often it has to be activated
	int					count;
	KEY( "delay", "0" )
	float				delay;	// seconds until it activates its targets

	void				Event_Trigger( idEntity *activator );
	void				Event_TriggerAction( idEntity *activator );
};


/*
===============================================================================

  Trigger which hurts touching entities.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_Hurt : public idTrigger {
public:
	CLASS_PROTOTYPE( idTrigger_Hurt );

						idTrigger_Hurt( void );

	void				Spawn( void );

private:
	KEY( "on", "1" )
	bool				on;		// starts turned on
	KEY( "delay", "1" )
	float				delay;	// seconds between hits
	int					nextTime;

	void				Event_Touch( idEntity *other, trace_t *trace );
	void				Event_Toggle( idEntity *activator );
};


/*
===============================================================================

  Trigger which fades the player view.

===============================================================================
*/

class idTrigger_Fade : public idTrigger {
public:

	CLASS_PROTOTYPE( idTrigger_Fade );

private:
	void				Event_Trigger( idEntity *activator );
};


/*
===============================================================================

  Trigger which continuously tests whether other entities are touching it.

===============================================================================
*/

SAVE_MEMBERS
class idTrigger_Touch : public idTrigger {
public:

	CLASS_PROTOTYPE( idTrigger_Touch );

						idTrigger_Touch( void );

	void				Spawn( void );
	virtual void		Think( void );

	virtual void		Enable( void );
	virtual void		Disable( void );

	void				TouchEntities( void );

private:
	idClipModel *		clipModel;

	void				Event_Trigger( idEntity *activator );
};

#endif /* !__GAME_TRIGGER_H__ */
