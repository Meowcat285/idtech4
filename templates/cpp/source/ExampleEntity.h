/***********************************************************************

ExampleEntity.h

An entity type in C++. It floats up and down.

***********************************************************************/

#ifndef __EXAMPLEENTITY_H__
#define __EXAMPLEENTITY_H__

#include "Entity.h"

class ExampleEntity : public idEntity {
public:
	CLASS_PROTOTYPE( ExampleEntity );

							ExampleEntity( void );

	void					Spawn( void );

	void					Save( idSaveGame *savefile ) const;
	void					Restore( idRestoreGame *savefile );

	virtual void			Think( void );

private:
	idVec3					startOrigin;
	SCRIPT_VAR float		height;
	SCRIPT_VAR float		cycleTime;			// in seconds

	void					Event_SetHeight( float newHeight );
};

#endif /* !__EXAMPLEENTITY_H__ */
