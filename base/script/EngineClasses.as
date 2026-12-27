/***********************************************************************

EngineClasses.as

The parts of the engine's script classes that are written as scripts. The
engine makes the rest from its C++ classes and uses what is here, so a
project can't leave this file out.

A mixin like idAI_Script becomes a part of the class idAI. C++ code asks
for it with SCRIPT_MIXIN( idAI ).

***********************************************************************/

// scripts have objects for entities, and the engine only gets their ids
int __GetId( idEntity@ ent ) {
	return ent is null ? 0 : ent.__id;
}

idEntity@ __GetEntity( int id ) {
	idEntity@ ent;
	__native::GetInstance( id, @ent );
	return ent;
}

abstract class idDecl {
	// the engine sets it, and it has to be the first variable
	idStr __name;

	const idStr GetName() const {
		return __name;
	}
}

mixin class idEntity_Script {
	// the engine sets it, and it has to be the first variable
	int __id;

	bool IsValid() const {
		return __native::IsValid( __id );
	}

	// script classes replace the ones that they need
	void Spawn() {}
	void Main() {}
	void Think() {}
	void ClientMain() {}
	void ClientThink() {}

	// returns how much the health goes down
	int TakeDamage( idDeclDamage@ damage, int amount, idEntity@ inflictor, idEntity@ attacker ) {
		return amount;
	}
}

mixin class idAI_Script {
	void WaitAction( const idStr &in action ) {
		SetWaitState( action );
		while( IsWaitingForAction() ) {
			WaitFrame();
		}
	}

	void WaitMove() {
		while( !IsMoveDone() ) {
			WaitFrame();
		}
	}
}
