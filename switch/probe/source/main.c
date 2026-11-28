/* Asset-free test of the legacy desktop GL path used by Oni's renderer. */
#include <switch.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include <stdio.h>
#include <stdarg.h>

static FILE *logfile;
static void report(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    if (logfile) {
        va_start(args, fmt);
        vfprintf(logfile, fmt, args);
        va_end(args);
        fflush(logfile);
    }
}

#define LOAD(ret, name, args) \
    ret (APIENTRY *p_##name) args = (ret (APIENTRY *) args) SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { report("Missing GL function: %s\n", #name); goto cleanup; }

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    SDL_Window *window = NULL;
    SDL_GLContext context = NULL;
    int result = 1;
    int width = 0, height = 0;
    GLubyte pixel[4] = {0};
    logfile = fopen("sdmc:/switch/oni-gl-probe.log", "w");
    report("Oni Horizon SDL/OpenGL compatibility probe\n");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
        report("SDL_Init failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    /* Request desktop GL 2.1 rather than GLES or a core-only profile.
       Resolve functions dynamically, as availability is what we are testing. */
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2) ||
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1) ||
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24) ||
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1)) {
        report("SDL_GL_SetAttribute failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    window = SDL_CreateWindow("Oni GL probe", SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED, 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
    if (!window) {
        report("SDL_CreateWindow failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    context = SDL_GL_CreateContext(window);
    if (!context || SDL_GL_MakeCurrent(window, context) != 0) {
        report("SDL GL context failed: %s\n", SDL_GetError());
        goto cleanup;
    }

    LOAD(const GLubyte *, glGetString, (GLenum))
    LOAD(GLenum, glGetError, (void))
    LOAD(void, glViewport, (GLint, GLint, GLsizei, GLsizei))
    LOAD(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))
    LOAD(void, glClear, (GLbitfield))
    LOAD(void, glMatrixMode, (GLenum))
    LOAD(void, glLoadIdentity, (void))
    LOAD(void, glBegin, (GLenum))
    LOAD(void, glEnd, (void))
    LOAD(void, glColor4ub, (GLubyte, GLubyte, GLubyte, GLubyte))
    LOAD(void, glVertex3f, (GLfloat, GLfloat, GLfloat))
    LOAD(void, glTexCoord4f, (GLfloat, GLfloat, GLfloat, GLfloat))
    LOAD(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, GLvoid *))

    const GLubyte *version = p_glGetString(GL_VERSION);
    const GLubyte *renderer = p_glGetString(GL_RENDERER);
    report("GL_VERSION: %s\nGL_RENDERER: %s\n",
        version ? (const char *)version : "(null)",
        renderer ? (const char *)renderer : "(null)");
    if (!version || !renderer) goto cleanup;
    SDL_GL_GetDrawableSize(window, &width, &height);
    report("Drawable: %d x %d\n", width, height);
    if (width <= 0 || height <= 0) goto cleanup;

    p_glViewport(0, 0, width, height);
    p_glClearColor(0.03f, 0.05f, 0.12f, 1.0f);
    p_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    p_glMatrixMode(GL_PROJECTION);
    p_glLoadIdentity();
    p_glMatrixMode(GL_MODELVIEW);
    p_glLoadIdentity();
    p_glBegin(GL_TRIANGLES);
    p_glColor4ub(255, 0, 0, 255);
    p_glTexCoord4f(0, 0, 0, 1); p_glVertex3f(-0.8f, -0.8f, 0);
    p_glTexCoord4f(1, 0, 0, 1); p_glVertex3f( 0.8f, -0.8f, 0);
    p_glTexCoord4f(0, 1, 0, 1); p_glVertex3f( 0.0f,  0.8f, 0);
    p_glEnd();
    p_glReadPixels(width / 2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    GLenum error = p_glGetError();
    report("GL error: 0x%x; center RGBA: %u %u %u %u\n",
        (unsigned)error, (unsigned)pixel[0], (unsigned)pixel[1],
        (unsigned)pixel[2], (unsigned)pixel[3]);
    if (error != GL_NO_ERROR || pixel[0] < 200 || pixel[1] > 30 || pixel[2] > 30) {
        report("FAIL: legacy drawing/readback\n");
        goto cleanup;
    }
    result = 0;
    report("PASS: legacy desktop GL triangle and readback. Press + to exit.\n");
    SDL_GL_SwapWindow(window);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) goto cleanup;
        }
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        SDL_Delay(16);
    }

cleanup:
    if (result) report("Probe failed; see preceding diagnostics.\n");
    if (context) SDL_GL_DeleteContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    if (logfile) fclose(logfile);
    return result;
}
