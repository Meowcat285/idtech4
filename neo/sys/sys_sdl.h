// just a wrapper for #include <SDL3/SDL.h>

#ifndef NEO_SYS_SYS_SDL_H_
#define NEO_SYS_SYS_SDL_H_

// HACK: I don't want SDL.h to drag in SDL_oldnames.h to avoid all the warnings about redefined definitions
#define SDL_oldnames_h_
#include <SDL3/SDL.h>

#endif /* NEO_SYS_SYS_SDL_H_ */
