/***********************************************************************

ExampleEntity.h

An entity type in C++. It floats up and down.

***********************************************************************/

#ifndef __EXAMPLEENTITY_H__
#define __EXAMPLEENTITY_H__

#include "Entity.h"

SAVE_MEMBERS
class ExampleEntity : public idEntity {
public:
	CLASS_PROTOTYPE( ExampleEntity );

							ExampleEntity( void );

	void					Spawn( void );

	virtual void			Think( void );

private:
	idVec3					startOrigin;
	KEY( "height", "16" )
	SCRIPT_VAR float		height;				// how far it moves up and down
	KEY( "cycleTime", "2" )
	SCRIPT_VAR float		cycleTime;			// seconds for the way up and down

	void					Event_SetHeight( float newHeight );
};

#endif /* !__EXAMPLEENTITY_H__ */
