/* Konoko-NX experimental profiling. Main thread only, no forced GPU waits. */
#include "BFW_SwitchProfile.h"
#if defined(__SWITCH__) && defined(ONI_SWITCH_PROFILE)
#include <switch.h>
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

#define CSV "sdmc:/switch/oni/oni_profile.csv"
#define BATCH 120
#define GPU_SAMPLE_PERIOD 8
#define TIME_ELAPSED 0x88BFu
#define QUERY_COUNTER_BITS 0x8864u
#define QUERY_RESULT 0x8866u
#define QUERY_RESULT_AVAILABLE 0x8867u

int ONSPActive, ONSPDetailedDraw;
static int initialized, enabled, gpu_enabled, cpu_supported;
static uint64_t serial, previous_start, last_id, start_cpu, freq;
static unsigned previous_level, previous_quality;
static double previous_flush_ms;
typedef struct {
    uint64_t id, start, phase[SP_COUNT];
    unsigned level, quality, ticks, arrays, verts, states, reads, sorted, batch_draws, batched_triangles;
    double frame, interval, cpu, gpu, flush;
    uint64_t gpu_id;
    int gpu_status;
} Sample;
static Sample current, batch[BATCH];
static unsigned used;
static int cpu_start_valid;
static double to_ms(uint64_t ticks) { return (double)ticks * 1000.0 / (double)freq; }
uint64_t ONSPNow(void) { return armGetSystemTick(); }
static int marker(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
static int thread_ticks(uint64_t *out) {
    return R_SUCCEEDED(svcGetInfo(out, hosversionAtLeast(13,0,0) ?
        InfoType_ThreadTickCount : InfoType_ThreadTickCountDeprecated,
        CUR_THREAD_HANDLE, TickCountInfo_Total));
}
static const char *phase_names[SP_COUNT] = {
    "update_ms","ai_ms","character_update_ms","physics_ms","particle_update_ms",
    "audio_ms","display_ms","visibility_ms","environment_draw_ms","character_draw_ms",
    "object_draw_ms","particle_draw_ms","decals_ms","overlay_ms","window_ms",
    "frame_end_ms","sort_replay_ms","swap_ms","depth_read_ms","idle_ms","array_submit_ms"
};
static void init(void) {
    FILE *f;
    unsigned i;
    initialized = 1;
    if (marker("sdmc:/switch/oni/oni_perf_off.flag")) return;
    freq = armGetSystemTickFreq();
    if (!freq) return;
    gpu_enabled = !marker("sdmc:/switch/oni/oni_perf_cpu_only.flag");
    ONSPDetailedDraw = marker("sdmc:/switch/oni/oni_perf_draw_timing.flag");
    cpu_supported = thread_ticks(&start_cpu);
    f = fopen(CSV, "w");
    if (!f) return;
    fprintf(f, "frame_id,level,quality,game_ticks,loop_ms,interval_ms,main_cpu_ms,main_cpu_pct,prior_flush_ms,gpu_sample_frame,gpu_span_ms,gpu_status,array_draws,array_vertices,state_updates,depth_reads,sorted_objects,detailed_draw,batch_draws,batched_triangles");
    for (i=0;i<SP_COUNT;i++) fprintf(f,",%s",phase_names[i]);
    fprintf(f,"\n");
    enabled = fclose(f) == 0;
}
void ONSPFlush(void) {
    unsigned j,i;
    FILE *f;
    uint64_t t;
    if (!enabled || !used) return;
    t=ONSPNow();
    f=fopen(CSV,"a");
    if (!f) { enabled=0; used=0; return; }
    for(j=0;j<used;j++) {
        Sample *s=&batch[j];
        double pct=s->cpu>=0 && s->frame>0 ? 100.0*s->cpu/s->frame : -1;
        fprintf(f,"%" PRIu64 ",%u,%u,%u,%.4f,%.4f,%.4f,%.2f,%.4f,%" PRIu64 ",%.4f,%d,%u,%u,%u,%u,%u,%d,%u,%u",
            s->id,s->level,s->quality,s->ticks,s->frame,s->interval,s->cpu,pct,s->flush,s->gpu_id,s->gpu,s->gpu_status,
            s->arrays,s->verts,s->states,s->reads,s->sorted,ONSPDetailedDraw,s->batch_draws,s->batched_triangles);
        for(i=0;i<SP_COUNT;i++) fprintf(f,",%.4f",to_ms(s->phase[i]));
        fprintf(f,"\n");
    }
    if (ferror(f)) enabled=0;
    if (fclose(f)!=0) enabled=0;
    used=0;
    previous_flush_ms=to_ms(ONSPNow()-t);
}
void ONSPBreak(void) {
    ONSPActive=0;
    previous_start=0;
}
void ONSPBegin(unsigned level,unsigned quality) {
    if (!initialized) init();
    ONSPActive=enabled;
    if (!enabled) return;
    memset(&current,0,sizeof(current));
    current.id=++serial;
    current.level=level; current.quality=quality;
    current.cpu=-1; current.gpu=-1; current.interval=-1;
    current.flush=previous_flush_ms; previous_flush_ms=0;
    current.start=ONSPNow();
    if (previous_start && last_id+1==current.id && previous_level==level && previous_quality==quality)
        current.interval=to_ms(current.start-previous_start);
    cpu_start_valid=cpu_supported && thread_ticks(&start_cpu);
}
void ONSPAdd(unsigned section,uint64_t start) {
    if (ONSPActive && section<SP_COUNT) current.phase[section]+=ONSPNow()-start;
}
void ONSPArray(unsigned vertices) { if(ONSPActive){current.arrays++;current.verts+=vertices;} }
void ONSPBatch(unsigned triangles) { if(ONSPActive){current.batch_draws++;current.batched_triangles+=triangles;} }
void ONSPState(void) { if(ONSPActive) current.states++; }
void ONSPRead(void) { if(ONSPActive) current.reads++; }
void ONSPSorted(unsigned count) { if(ONSPActive) current.sorted+=count; }

/* Optional async GL queries; one pending at a time, never block for a result.
 * Elapsed span includes starvation/idle gaps; not GPU utilization percent. */
static void (*gen_query)(int,unsigned *);
static void (*delete_query)(int,const unsigned *);
static void (*begin_query)(unsigned,unsigned);
static void (*end_query)(unsigned);
static void (*get_query)(unsigned,unsigned,int *);
static void (*get_object)(unsigned,unsigned,int *);
static void (*get_result)(unsigned,unsigned,uint64_t *);
static unsigned query;
static int query_status, pending, open_query;
static uint64_t query_frame, issued_frame;
static SDL_GLContext query_context;
static void gpu_init(void) {
    int bits=0,major=0,minor=0;
    query_status=-1;
    query_context=SDL_GL_GetCurrentContext();
    if (!gpu_enabled || !query_context) return;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,&major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,&minor);
    if (!(major>3 || (major==3 && minor>=3)) &&
        !SDL_GL_ExtensionSupported("GL_ARB_timer_query")) return;
#define LOAD(ptr,name) do { ptr=(__typeof__(ptr))SDL_GL_GetProcAddress(name); if(!ptr)return; } while(0)
    LOAD(gen_query,"glGenQueries");
    LOAD(delete_query,"glDeleteQueries");
    LOAD(begin_query,"glBeginQuery");
    LOAD(end_query,"glEndQuery");
    LOAD(get_query,"glGetQueryiv");
    LOAD(get_object,"glGetQueryObjectiv");
    LOAD(get_result,"glGetQueryObjectui64v");
#undef LOAD
    get_query(TIME_ELAPSED,QUERY_COUNTER_BITS,&bits);
    if (bits<=0) return;
    gen_query(1,&query);
    if (query) query_status=1;
}
void ONSPGpuBegin(void) {
    int ready=0;
    uint64_t ns=0;
    if (!ONSPActive || !gpu_enabled) return;
    if (!query_status) gpu_init();
    if (query_status!=1 || SDL_GL_GetCurrentContext()!=query_context) return;
    if (pending) {
        get_object(query,QUERY_RESULT_AVAILABLE,&ready);
        if (ready) {
            get_result(query,QUERY_RESULT,&ns);
            current.gpu=(double)ns/1000000.0;
            current.gpu_id=query_frame;
            pending=0;
        }
    }
    if (!pending && !open_query && current.id%GPU_SAMPLE_PERIOD==0 && issued_frame!=current.id) {
        begin_query(TIME_ELAPSED,query);
        open_query=1; query_frame=issued_frame=current.id;
    }
}
void ONSPGpuEnd(void) {
    if (open_query && SDL_GL_GetCurrentContext()==query_context) {
        end_query(TIME_ELAPSED);
        open_query=0;pending=1;
    }
}
void ONSPGpuDispose(void) {
    if (query && SDL_GL_GetCurrentContext()==query_context) {
        ONSPGpuEnd();
        delete_query(1,&query);
    }
    query=0;query_status=0;pending=0;open_query=0;query_context=NULL;issued_frame=0;
}
void ONSPEnd(unsigned ticks) {
    uint64_t end_cpu, end;
    if (!ONSPActive) return;
    ONSPGpuEnd();
    end=ONSPNow();
    current.frame=to_ms(end-current.start);
    if (cpu_start_valid && thread_ticks(&end_cpu) && end_cpu>=start_cpu)
        current.cpu=to_ms(end_cpu-start_cpu);
    current.ticks=ticks;
    current.gpu_status=gpu_enabled?query_status:0;
    previous_start=current.start;previous_level=current.level;previous_quality=current.quality;last_id=current.id;
    ONSPActive=0;
    batch[used++]=current;
    if (used==BATCH) ONSPFlush();
}
#endif
