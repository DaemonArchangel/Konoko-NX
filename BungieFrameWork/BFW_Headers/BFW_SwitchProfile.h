#pragma once
/* Experimental Switch-only instrumentation; compiled away in normal builds. */
#if defined(__SWITCH__) && defined(ONI_SWITCH_PROFILE)
#include <stdint.h>
enum {
    SP_UPDATE, SP_AI, SP_CHAR_UPDATE, SP_PHYSICS, SP_PARTICLE_UPDATE,
    SP_AUDIO, SP_DISPLAY, SP_VISIBILITY, SP_ENV_DRAW, SP_CHAR_DRAW,
    SP_OBJECT_DRAW, SP_PARTICLE_DRAW, SP_DECALS, SP_OVERLAY, SP_WINDOW,
    SP_FRAME_END, SP_SORT, SP_SWAP, SP_DEPTH_READ, SP_IDLE, SP_ARRAY_SUBMIT,
    SP_COUNT
};
extern int ONSPActive, ONSPDetailedDraw;
uint64_t ONSPNow(void);
void ONSPAdd(unsigned section, uint64_t start);
void ONSPBegin(unsigned level, unsigned quality);
void ONSPEnd(unsigned ticks);
void ONSPBreak(void);
void ONSPFlush(void);
void ONSPArray(unsigned vertices);
void ONSPBatch(unsigned triangles);
void ONSPState(void);
void ONSPRead(void);
void ONSPSorted(unsigned count);
void ONSPGpuBegin(void);
void ONSPGpuEnd(void);
void ONSPGpuDispose(void);
#define SP_MARK(var) uint64_t var = ONSPActive ? ONSPNow() : 0
#define SP_ADD(section,var) do { if (var) ONSPAdd(section,var); } while (0)
#define SP_MEASURE(section,statement) do { SP_MARK(sp_t); statement; SP_ADD(section,sp_t); } while (0)
#define SP_CALL(statement) do { statement; } while (0)
#else
#define SP_MARK(var)
#define SP_ADD(section,var) ((void)0)
#define SP_MEASURE(section,statement) do { statement; } while (0)
#define SP_CALL(statement) ((void)0)
#endif
