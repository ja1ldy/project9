/* Project9 adapter for the SDL fdlibm source subset */
#ifndef P9_FDLIBM_ADAPTER
#define P9_FDLIBM_ADAPTER
#include <stdint.h>
#include <string.h>
#include <assert.h>
typedef uint64_t Uint64;
#define SDL_BIG_ENDIAN 4321
#define SDL_FLOATWORDORDER 1234
#define SDL_assert assert
#define SDL_memset memset
#define SDL_arraysize(a) (sizeof(a)/sizeof((a)[0]))
#define SDL_zero(a) memset(&(a),0,sizeof(a))
#define SDL_UINT64_C UINT64_C
#endif
