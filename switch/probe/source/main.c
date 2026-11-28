/* Asset-free test of the legacy desktop GL path used by Oni's renderer. */
#include <switch.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include <string.h>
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
    SDL_GameController *controller = NULL;
    int result = 1;
    int width = 0, height = 0;
    GLubyte pixel[4] = {0};
    logfile = fopen("sdmc:/switch/oni-gl-probe.log", "w");
    report("Oni Horizon SDL compatibility profile probe v0.4\n");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        report("SDL_Init failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY) ||
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) ||
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) ||
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24) ||
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1)) {
        report("SDL_GL_SetAttribute failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    window = SDL_CreateWindow("Oni SDL GL probe", SDL_WINDOWPOS_UNDEFINED,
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
    report("SDL video driver: %s; joysticks: %d\n", SDL_GetCurrentVideoDriver(), SDL_NumJoysticks());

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
    if (strncmp((const char *)version, "OpenGL ES", 9) == 0) {
        report("FAIL: SDL returned ES instead of desktop GL\n");
        goto cleanup;
    }
    SDL_GL_GetDrawableSize(window, &width, &height);
    report("SDL drawable: %d x %d\n", width, height);
    if (width <= 0 || height <= 0) {
        u32 w = 0, h = 0;
        Result rc = nwindowGetDimensions(nwindowGetDefault(), &w, &h);
        if (R_FAILED(rc) || !w || !h) goto cleanup;
        width = (int)w; height = (int)h;
    }
    report("Viewport: %d x %d\n", width, height);
    report("GL error before rendering: 0x%x\n", (unsigned)p_glGetError());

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
    } else {
        result = 0;
        report("PASS: legacy desktop GL triangle and readback.\n");
    }
    report("Press + to exit.\n");
    SDL_GL_SwapWindow(window);
    report("Frame swap returned.\n");

    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        report("Joystick %d: %s; mapped=%d\n", i, SDL_JoystickNameForIndex(i), SDL_IsGameController(i));
        if (!controller && SDL_IsGameController(i)) controller = SDL_GameControllerOpen(i);
    }
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) goto cleanup;
            if (event.type == SDL_CONTROLLERBUTTONDOWN)
                report("SDL controller button: %u\n", (unsigned)event.cbutton.button);
        }
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        svcSleepThread(16000000ULL);
    }

cleanup:
    if (result) report("Probe failed; see preceding diagnostics.\n");
    if (controller) SDL_GameControllerClose(controller);
    if (context) SDL_GL_DeleteContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    if (logfile) fclose(logfile);
    return result;
}
