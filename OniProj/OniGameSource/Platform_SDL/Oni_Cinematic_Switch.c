/* Switch-only original Bink movie playback. Separate GL context protects
 * the gameplay renderer's state cache; audio uses the existing OpenAL context.
 * Retail assets are supplied by the user, not distributed with the port. */
#include "BFW.h"
#include "Oni_Platform.h"
#include "Oni_Persistance.h"
#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/mem.h>
#include <libavutil/channel_layout.h>
#include <libavutil/mathematics.h>
#include <libavutil/error.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>

#define MOVIE_BUFFERS 32
#define MOVIE_AUDIO_RATE 48000

/* fsdev paths contain a colon. Use stdio-backed AVIO rather than letting
 * libavformat interpret sdmc: as a URL protocol. */
static int movie_read(void *opaque, uint8_t *buf, int size)
{
    FILE *f = opaque;
    size_t n = fread(buf, 1, (size_t)size, f);
    if (n) return (int)n;
    return ferror(f) ? AVERROR(EIO) : AVERROR_EOF;
}
static int64_t movie_seek(void *opaque, int64_t offset, int whence)
{
    FILE *f = opaque;
    whence &= ~AVSEEK_FORCE;
    if (whence == AVSEEK_SIZE) {
        off_t pos = ftello(f);
        if (pos < 0 || fseeko(f, 0, SEEK_END)) return AVERROR(EIO);
        off_t end = ftello(f);
        if (fseeko(f, pos, SEEK_SET) || end < 0) return AVERROR(EIO);
        return end;
    }
    if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END)
        return AVERROR(EINVAL);
    if (fseeko(f, (off_t)offset, whence)) return AVERROR(EIO);
    off_t result = ftello(f);
    return result < 0 ? AVERROR(EIO) : result;
}

typedef struct {
    __typeof__(&glViewport) Viewport;
    __typeof__(&glClearColor) ClearColor;
    __typeof__(&glClear) Clear;
    __typeof__(&glEnable) Enable;
    __typeof__(&glDisable) Disable;
    __typeof__(&glGenTextures) GenTextures;
    __typeof__(&glDeleteTextures) DeleteTextures;
    __typeof__(&glBindTexture) BindTexture;
    __typeof__(&glTexParameteri) TexParameteri;
    __typeof__(&glTexImage2D) TexImage2D;
    __typeof__(&glTexSubImage2D) TexSubImage2D;
    __typeof__(&glPixelStorei) PixelStorei;
    __typeof__(&glEnableClientState) EnableClientState;
    __typeof__(&glDisableClientState) DisableClientState;
    __typeof__(&glVertexPointer) VertexPointer;
    __typeof__(&glTexCoordPointer) TexCoordPointer;
    __typeof__(&glDrawArrays) DrawArrays;
    __typeof__(&glGetError) GetError;
} MovieGL;

static int movie_load_gl(MovieGL *g)
{
#define LOAD(name) do { g->name = (__typeof__(g->name))SDL_GL_GetProcAddress("gl" #name); if (!g->name) return 0; } while (0)
    LOAD(Viewport); LOAD(ClearColor); LOAD(Clear); LOAD(Enable); LOAD(Disable);
    LOAD(GenTextures); LOAD(DeleteTextures); LOAD(BindTexture); LOAD(TexParameteri);
    LOAD(TexImage2D); LOAD(TexSubImage2D); LOAD(PixelStorei);
    LOAD(EnableClientState); LOAD(DisableClientState); LOAD(VertexPointer);
    LOAD(TexCoordPointer); LOAD(DrawArrays); LOAD(GetError);
#undef LOAD
    return 1;
}

typedef struct {
    ALuint source;
    ALuint buffers[MOVIE_BUFFERS];
    ALuint free_buffers[MOVIE_BUFFERS];
    int free_count;
    int enabled;
    int started;
    unsigned frames;
    SwrContext *swr;
} MovieAudio;

typedef struct {
    SDL_Window *window;
    SDL_GLContext context;
    MovieGL gl;
    GLuint texture;
    uint8_t *rgba;
    int width, height;
    struct SwsContext *sws;
    int64_t first_pts;
    uint64_t start_ms;
    double frame_ms;
    unsigned frames;
    int skipped;
    int failed;
    MovieAudio audio;
} MoviePlayer;

static int movie_events(MoviePlayer *p)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT || e.type == SDL_KEYDOWN ||
            e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_JOYBUTTONDOWN) {
            p->skipped = 1;
        }
    }
    return !p->skipped;
}

static AVCodecContext *movie_decoder(AVFormatContext *fmt, int idx)
{
    AVCodecParameters *par = fmt->streams[idx]->codecpar;
    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
    if (!codec) return NULL;
    AVCodecContext *ctx = avcodec_alloc_context3(codec);
    if (!ctx) return NULL;
    if (avcodec_parameters_to_context(ctx, par) < 0 || avcodec_open2(ctx, codec, NULL) < 0)
        avcodec_free_context(&ctx);
    return ctx;
}

static void movie_audio_destroy(MovieAudio *a)
{
    if (a->source) {
        alSourceStop(a->source);
        alDeleteSources(1, &a->source);
        a->source = 0;
    }
    for (int i=0;i<MOVIE_BUFFERS;i++)
        if (a->buffers[i]) alDeleteBuffers(1, &a->buffers[i]);
    memset(a->buffers, 0, sizeof(a->buffers));
    swr_free(&a->swr);
    a->enabled = 0;
}

static int movie_audio_init(MovieAudio *a)
{
    if (!alcGetCurrentContext()) return 0;
    (void)alGetError();
    alGenSources(1, &a->source);
    if (alGetError() != AL_NO_ERROR || !a->source) return 0;
    alGenBuffers(MOVIE_BUFFERS, a->buffers);
    if (alGetError() != AL_NO_ERROR) return 0;
    memcpy(a->free_buffers, a->buffers, sizeof(a->buffers));
    a->free_count = MOVIE_BUFFERS;
    alSourcei(a->source, AL_SOURCE_RELATIVE, AL_TRUE);
    alSourcef(a->source, AL_ROLLOFF_FACTOR, 0.0f);
    alSourcef(a->source, AL_GAIN, ONrPersist_GetOverallVolume());
    a->enabled = alGetError() == AL_NO_ERROR;
    return a->enabled;
}

static void movie_audio_reclaim(MovieAudio *a)
{
    ALint processed = 0;
    alGetSourcei(a->source, AL_BUFFERS_PROCESSED, &processed);
    while (processed-- > 0 && a->free_count < MOVIE_BUFFERS) {
        ALuint id = 0;
        alSourceUnqueueBuffers(a->source, 1, &id);
        if (!id || alGetError() != AL_NO_ERROR) break;
        a->free_buffers[a->free_count++] = id;
    }
}

static void movie_audio_start(MovieAudio *a)
{
    if (!a->enabled) return;
    ALint queued = 0, state = 0;
    alGetSourcei(a->source, AL_BUFFERS_QUEUED, &queued);
    alGetSourcei(a->source, AL_SOURCE_STATE, &state);
    if (queued && state != AL_PLAYING) alSourcePlay(a->source);
    a->started = 1;
}

static void movie_audio_frame(MoviePlayer *p, AVFrame *f)
{
    MovieAudio *a = &p->audio;
    if (!a->enabled) return;
    if (!a->swr) {
        AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        if (f->sample_rate <= 0 || f->ch_layout.nb_channels <= 0 ||
            swr_alloc_set_opts2(&a->swr, &stereo, AV_SAMPLE_FMT_S16, MOVIE_AUDIO_RATE,
                &f->ch_layout, (enum AVSampleFormat)f->format, f->sample_rate, 0, NULL) < 0 ||
            swr_init(a->swr) < 0) goto audio_error;
    }
    int count = swr_get_out_samples(a->swr, f->nb_samples);
    if (count < 0 || count > MOVIE_AUDIO_RATE * 4) goto audio_error;
    if (!count) return;
    uint8_t *pcm = av_malloc((size_t)count * 4);
    if (!pcm) goto audio_error;
    int samples = swr_convert(a->swr, &pcm, count,
                               (const uint8_t **)f->extended_data, f->nb_samples);
    if (samples < 0) { av_free(pcm); goto audio_error; }
    if (!samples) { av_free(pcm); return; }
    movie_audio_reclaim(a);
    /* Normally Bink interleaves audio with video. Bound backpressure in
     * case a malformed file/device stalls; never hang the game startup. */
    uint64_t deadline = SDL_GetTicks64() + 2000;
    while (!a->free_count && movie_events(p) && SDL_GetTicks64() < deadline) {
        movie_audio_start(a);
        SDL_Delay(2);
        movie_audio_reclaim(a);
    }
    if (p->skipped) { av_free(pcm); return; }
    if (!a->free_count) { av_free(pcm); goto audio_error; }
    ALuint id = a->free_buffers[--a->free_count];
    alBufferData(id, AL_FORMAT_STEREO16, pcm, samples*4, MOVIE_AUDIO_RATE);
    av_free(pcm);
    alSourceQueueBuffers(a->source, 1, &id);
    if (alGetError() != AL_NO_ERROR) goto audio_error;
    ++a->frames;
    if (p->frames || a->started) movie_audio_start(a);
    return;
audio_error:
    UUrStartupMessage("[Switch movie] audio conversion/queue failed; continuing video");
    movie_audio_destroy(a);
}

static int movie_video_frame(MoviePlayer *p, AVFrame *f, AVRational tb, AVRational sar)
{
    if (f->width <= 0 || f->height <= 0 || f->width > 2048 || f->height > 2048)
        return 0;
    MovieGL *g = &p->gl;
    if (p->width != f->width || p->height != f->height) {
        av_freep(&p->rgba);
        p->rgba = av_malloc((size_t)f->width * f->height * 4);
        if (!p->rgba) return 0;
        p->width = f->width; p->height = f->height;
        g->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p->width, p->height, 0,
                      GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    p->sws = sws_getCachedContext(p->sws, f->width, f->height, f->format,
        f->width, f->height, AV_PIX_FMT_RGBA, SWS_BILINEAR, NULL, NULL, NULL);
    if (!p->sws) return 0;
    uint8_t *dst[4] = {p->rgba, NULL, NULL, NULL};
    int stride[4] = {p->width*4,0,0,0};
    if (sws_scale(p->sws, (const uint8_t *const *)f->data, f->linesize,
                  0, p->height, dst, stride) <= 0) return 0;

    uint64_t now = SDL_GetTicks64();
    if (!p->frames) {
        p->start_ms = now;
        p->first_pts = f->best_effort_timestamp;
    }
    double elapsed = p->frames * p->frame_ms;
    if (f->best_effort_timestamp != AV_NOPTS_VALUE && p->first_pts != AV_NOPTS_VALUE)
        elapsed = (f->best_effort_timestamp - p->first_pts) * av_q2d(tb) * 1000.0;
    if (!isfinite(elapsed) || elapsed < 0) elapsed = p->frames * p->frame_ms;
    /* Reset wall-clock anchor after a long suspend rather than fast-forward. */
    if ((double)now > p->start_ms + elapsed + 1000.0)
        p->start_ms = now - (uint64_t)elapsed;
    double target = p->start_ms + elapsed;
    while ((double)SDL_GetTicks64() < target && movie_events(p)) SDL_Delay(1);
    if (!movie_events(p)) return 1;

    int w=0,h=0;
    SDL_GL_GetDrawableSize(p->window,&w,&h);
    if (w <= 0 || h <= 0) { w=1280; h=720; }
    double aspect = (double)p->width/p->height;
    if (sar.num > 0 && sar.den > 0) aspect *= av_q2d(sar);
    float x=1,y=1;
    if (aspect > (double)w/h) y=(float)((double)w/h/aspect);
    else x=(float)(aspect/((double)w/h));
    const GLfloat vertices[] = {-x,y, -x,-y, x,y, x,-y};
    const GLfloat uv[] = {0,0, 0,1, 1,0, 1,1};
    g->Viewport(0,0,w,h);
    g->Clear(GL_COLOR_BUFFER_BIT);
    g->TexSubImage2D(GL_TEXTURE_2D,0,0,0,p->width,p->height,
                     GL_RGBA,GL_UNSIGNED_BYTE,p->rgba);
    g->EnableClientState(GL_VERTEX_ARRAY);
    g->EnableClientState(GL_TEXTURE_COORD_ARRAY);
    g->VertexPointer(2,GL_FLOAT,0,vertices);
    g->TexCoordPointer(2,GL_FLOAT,0,uv);
    g->DrawArrays(GL_TRIANGLE_STRIP,0,4);
    g->DisableClientState(GL_TEXTURE_COORD_ARRAY);
    g->DisableClientState(GL_VERTEX_ARRAY);
    GLenum err=g->GetError();
    if (err != GL_NO_ERROR) {
        UUrStartupMessage("[Switch movie] GL error=0x%x",(unsigned)err);
        return 0;
    }
    SDL_GL_SwapWindow(p->window);
    if (!p->frames) {
        UUrStartupMessage("[Switch movie] first video frame %dx%d",p->width,p->height);
        movie_audio_start(&p->audio);
    }
    ++p->frames;
    return 1;
}

static int movie_decode(MoviePlayer *p, AVCodecContext *ctx, AVPacket *packet,
                        AVFrame *frame, AVStream *stream, int video)
{
    int ret = avcodec_send_packet(ctx,packet);
    if (ret < 0 && ret != AVERROR_EOF) return 0;
    while (!p->skipped) {
        ret = avcodec_receive_frame(ctx,frame);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return 1;
        if (ret < 0) return 0;
        int ok = 1;
        if (video) {
            AVRational sar = frame->sample_aspect_ratio;
            if (!sar.num) sar=stream->sample_aspect_ratio;
            ok=movie_video_frame(p,frame,stream->time_base,sar);
        } else movie_audio_frame(p,frame);
        av_frame_unref(frame);
        if (!ok) return 0;
    }
    return 1;
}

void ONrSwitchMovie_Play(const char *path, UUtWindow window)
{
    MoviePlayer p = {0};
    FILE *file = NULL;
    AVIOContext *io = NULL;
    AVFormatContext *fmt = NULL;
    AVCodecContext *video = NULL, *audio = NULL;
    AVPacket *packet = NULL;
    AVFrame *frame = NULL;
    SDL_GLContext previous = SDL_GL_GetCurrentContext();
    SDL_Window *previous_window = SDL_GL_GetCurrentWindow();
    int vi=-1, ai=-1, result=0;
    const char *status="failed";
    p.window = window;
    p.frame_ms=1000.0/30.0;
    if (!path || !window) return;
    UUrStartupMessage("[Switch movie] opening %s",path);
    file=fopen(path,"rb");
    if (!file) { status="missing"; goto done; }
    uint8_t *io_buffer=av_malloc(32768);
    if (!io_buffer) goto done;
    io=avio_alloc_context(io_buffer,32768,0,file,movie_read,NULL,movie_seek);
    if (!io) { av_free(io_buffer); goto done; }
    fmt=avformat_alloc_context();
    if (!fmt) goto done;
    fmt->pb=io;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&fmt,NULL,NULL,NULL)<0 || avformat_find_stream_info(fmt,NULL)<0) {
        UUrStartupMessage("[Switch movie] demux/probe failed"); goto done;
    }
    vi=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);
    if (vi<0 || !(video=movie_decoder(fmt,vi))) {
        UUrStartupMessage("[Switch movie] video decoder unavailable"); goto done;
    }
    AVRational rate=av_guess_frame_rate(fmt,fmt->streams[vi],NULL);
    if (rate.num>0 && rate.den>0) p.frame_ms=1000.0/av_q2d(rate);
    if (!isfinite(p.frame_ms) || p.frame_ms<1 || p.frame_ms>1000) p.frame_ms=1000.0/30.0;
    ai=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,vi,NULL,0);
    if (ai>=0) {
        audio=movie_decoder(fmt,ai);
        if (!audio || !movie_audio_init(&p.audio)) {
            UUrStartupMessage("[Switch movie] audio unavailable; video only");
            movie_audio_destroy(&p.audio);
        }
    }
    UUrStartupMessage("[Switch movie] video=%s frame_ms=%.3f audio=%s",
                      video->codec->name,p.frame_ms,p.audio.enabled?"on":"off");
    p.context=SDL_GL_CreateContext(window);
    if (!p.context || SDL_GL_MakeCurrent(window,p.context)!=0 || !movie_load_gl(&p.gl)) {
        UUrStartupMessage("[Switch movie] temporary GL context failed: %s",SDL_GetError()); goto done;
    }
    p.gl.ClearColor(0,0,0,1);
    p.gl.Disable(GL_DEPTH_TEST);
    p.gl.Disable(GL_BLEND);
    p.gl.Enable(GL_TEXTURE_2D);
    p.gl.GenTextures(1,&p.texture);
    p.gl.BindTexture(GL_TEXTURE_2D,p.texture);
    p.gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    p.gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    p.gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    p.gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    p.gl.PixelStorei(GL_UNPACK_ALIGNMENT,1);
    packet=av_packet_alloc(); frame=av_frame_alloc();
    if (!packet || !frame) goto done;
    /* Drop stale menu/button-down events, not current button state. */
    SDL_PumpEvents();
    SDL_FlushEvent(SDL_CONTROLLERBUTTONDOWN);
    SDL_FlushEvent(SDL_JOYBUTTONDOWN);
    SDL_FlushEvent(SDL_KEYDOWN);
    while (movie_events(&p)) {
        result=av_read_frame(fmt,packet);
        if (result<0) break;
        int ok=1;
        if (packet->stream_index==vi)
            ok=movie_decode(&p,video,packet,frame,fmt->streams[vi],1);
        else if (audio && p.audio.enabled && packet->stream_index==ai)
            ok=movie_decode(&p,audio,packet,frame,fmt->streams[ai],0);
        av_packet_unref(packet);
        if (!ok) { p.failed=1; break; }
    }
    if (!p.skipped && !p.failed && result==AVERROR_EOF) {
        if (!movie_decode(&p,video,NULL,frame,fmt->streams[vi],1)) p.failed=1;
        if (audio && p.audio.enabled) movie_decode(&p,audio,NULL,frame,fmt->streams[ai],0);
        /* Retain final frame while the queued sound finishes. Bound drain. */
        uint64_t deadline=SDL_GetTicks64()+3000;
        if (p.audio.enabled) {
            movie_audio_start(&p.audio);
            while (movie_events(&p) && SDL_GetTicks64()<deadline) {
                movie_audio_reclaim(&p.audio);
                if (p.audio.free_count==MOVIE_BUFFERS) break;
                SDL_Delay(5);
            }
        }
        status=p.failed?"decode error":"completed";
    } else if (!p.skipped) status="decode/read error";
    if (p.skipped) status="skipped";
done:
    UUrStartupMessage("[Switch movie] %s video_frames=%u audio_frames=%u",status,p.frames,p.audio.frames);
    movie_audio_destroy(&p.audio);
    if (p.context) {
        if (p.texture && p.gl.DeleteTextures) p.gl.DeleteTextures(1,&p.texture);
        SDL_GL_MakeCurrent(window,NULL);
        SDL_GL_DeleteContext(p.context);
        if (previous && SDL_GL_MakeCurrent(previous_window,previous)!=0)
            UUrStartupMessage("[Switch movie] previous GL context restore failed: %s",SDL_GetError());
    }
    sws_freeContext(p.sws);
    av_free(p.rgba);
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&video);
    avcodec_free_context(&audio);
    avformat_close_input(&fmt);
    if (io) { av_freep(&io->buffer); avio_context_free(&io); }
    if (file) fclose(file);
}
