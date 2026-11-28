/* Asset-free test of the legacy desktop GL path used by Oni's renderer. */
#include <switch.h>
#include <SDL_opengl.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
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
    ret (APIENTRY *p_##name) args = (ret (APIENTRY *) args) eglGetProcAddress(#name); \
    if (!p_##name) { report("Missing GL function: %s\n", #name); goto cleanup; }

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    EGLConfig config;
    EGLint count = 0;
    EGLBoolean initialized = EGL_FALSE;
    int result = 1;
    int width = 0, height = 0;
    GLubyte pixel[4] = {0};
    logfile = fopen("sdmc:/switch/oni-gl-probe.log", "w");
    report("Oni Horizon direct EGL desktop OpenGL probe v0.3\n");

    /* Set the native buffer dimensions BEFORE EGL registers buffers. */
    NWindow *window = nwindowGetDefault();
    u32 native_width = 0, native_height = 0;
    Result rc = nwindowGetDimensions(window, &native_width, &native_height);
    report("Native window initial: %u x %u (rc=0x%x)\n",
        (unsigned)native_width, (unsigned)native_height, (unsigned)rc);
    rc = nwindowSetDimensions(window, 1280, 720);
    if (R_FAILED(rc)) {
        report("nwindowSetDimensions failed: 0x%x\n", (unsigned)rc);
        goto cleanup;
    }
    rc = nwindowGetDimensions(window, &native_width, &native_height);
    report("Native window configured: %u x %u (rc=0x%x)\n",
        (unsigned)native_width, (unsigned)native_height, (unsigned)rc);
    if (R_FAILED(rc) || native_width == 0 || native_height == 0) goto cleanup;

    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) {
        report("eglInitialize failed: 0x%x\n", (unsigned)eglGetError());
        goto cleanup;
    }
    initialized = EGL_TRUE;
    const char *apis = eglQueryString(display, EGL_CLIENT_APIS);
    report("EGL_CLIENT_APIS: %s\n", apis ? apis : "(null)");
    if (!eglBindAPI(EGL_OPENGL_API)) {
        report("eglBindAPI desktop GL failed: 0x%x\n", (unsigned)eglGetError());
        goto cleanup;
    }
    const EGLint config_attrs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24,
        EGL_NONE
    };
    if (!eglChooseConfig(display, config_attrs, &config, 1, &count) || count == 0) {
        report("No desktop GL window config; count=%d EGL error=0x%x\n",
            (int)count, (unsigned)eglGetError());
        goto cleanup;
    }
    surface = eglCreateWindowSurface(display, config, window, NULL);
    if (surface == EGL_NO_SURFACE) {
        report("eglCreateWindowSurface failed: 0x%x\n", (unsigned)eglGetError());
        goto cleanup;
    }
    /* A pre-3.2 context request does not take a profile mask. */
    const EGLint legacy_attrs[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 2,
        EGL_CONTEXT_MINOR_VERSION_KHR, 1,
        EGL_NONE
    };
    const EGLint compat_attrs[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
        EGL_CONTEXT_MINOR_VERSION_KHR, 3,
        EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR, EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT_KHR,
        EGL_NONE
    };
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, legacy_attrs);
    if (context == EGL_NO_CONTEXT) {
        report("Desktop GL 2.1 request failed: 0x%x; trying 3.3 compatibility\n",
            (unsigned)eglGetError());
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, compat_attrs);
    }
    if (context == EGL_NO_CONTEXT) {
        report("Compatibility context failed: 0x%x\n", (unsigned)eglGetError());
        goto cleanup;
    }
    if (!eglMakeCurrent(display, surface, surface, context)) {
        report("eglMakeCurrent failed: 0x%x\n", (unsigned)eglGetError());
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
    if (strncmp((const char *)version, "OpenGL ES", 9) == 0) {
        report("FAIL: EGL returned ES instead of desktop GL\n");
        goto cleanup;
    }
    EGLint surface_width = 0, surface_height = 0;
    if (!eglQuerySurface(display, surface, EGL_WIDTH, &surface_width) ||
        !eglQuerySurface(display, surface, EGL_HEIGHT, &surface_height)) {
        report("eglQuerySurface failed: 0x%x\n", (unsigned)eglGetError());
        goto cleanup;
    }
    report("EGL drawable before draw: %d x %d\n", (int)surface_width, (int)surface_height);
    /* Some EGL implementations report zero until the first buffer is acquired.
       Use the explicitly configured native size in that case, then verify
       actual framebuffer contents and report dimensions again after swapping. */
    width = surface_width > 0 ? surface_width : (int)native_width;
    height = surface_height > 0 ? surface_height : (int)native_height;
    report("Viewport: %d x %d\n", width, height);
    if (width <= 0 || height <= 0) goto cleanup;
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
    if (!eglSwapBuffers(display, surface)) {
        report("eglSwapBuffers failed: 0x%x\n", (unsigned)eglGetError());
        result = 1;
        goto cleanup;
    }

    surface_width = 0;
    surface_height = 0;
    if (eglQuerySurface(display, surface, EGL_WIDTH, &surface_width) &&
        eglQuerySurface(display, surface, EGL_HEIGHT, &surface_height)) {
        report("EGL drawable after swap: %d x %d\n",
            (int)surface_width, (int)surface_height);
    } else {
        report("Post-swap size query failed: 0x%x\n", (unsigned)eglGetError());
    }

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        svcSleepThread(16000000ULL);
    }

cleanup:
    if (result) report("Probe failed; see preceding diagnostics.\n");
    if (initialized) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
        eglTerminate(display);
    }
    if (logfile) fclose(logfile);
    return result;
}
