/*
 * sdl_dyn.h - SDL2, found when the program starts (dlopen) instead of linked with: the handheld's own library, built for its
 * screen and its buttons, and nothing of SDL is needed for the ARM build but its headers. Only what SDL 2.0.0 had; the rest is
 * looked for and may be missing (SDL_GameControllerRumble, 2.0.9).
 */
#ifndef PM_SDL_DYN_H
#define PM_SDL_DYN_H

#include <SDL.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>

#define SDL_FNS(X) \
    X(SDL_Init) X(SDL_Quit) X(SDL_GetError) X(SDL_SetHint) X(SDL_GetVersion) X(SDL_CreateWindow) X(SDL_DestroyWindow) \
    X(SDL_ShowCursor) X(SDL_GetCurrentDisplayMode) X(SDL_GetCurrentVideoDriver) \
    X(SDL_CreateRenderer) X(SDL_DestroyRenderer) X(SDL_GetRendererInfo) X(SDL_GetRendererOutputSize) \
    X(SDL_CreateTexture) X(SDL_DestroyTexture) X(SDL_UpdateTexture) X(SDL_SetTextureBlendMode) X(SDL_GetTextureBlendMode) X(SDL_SetTextureColorMod) \
    X(SDL_SetRenderTarget) X(SDL_SetRenderDrawColor) X(SDL_RenderClear) X(SDL_RenderCopy) X(SDL_RenderCopyEx) \
    X(SDL_RenderPresent) X(SDL_RenderReadPixels) \
    X(SDL_PollEvent) X(SDL_NumJoysticks) X(SDL_IsGameController) X(SDL_GameControllerOpen) X(SDL_GameControllerClose) \
    X(SDL_GameControllerName) X(SDL_GameControllerGetButton) X(SDL_GameControllerGetAxis) X(SDL_GameControllerGetAttached) \
    X(SDL_GameControllerGetJoystick) X(SDL_JoystickInstanceID) X(SDL_JoystickNameForIndex) \
    X(SDL_OpenAudioDevice) X(SDL_CloseAudioDevice) X(SDL_PauseAudioDevice)

#define SDL_DECL(f) static __typeof__(f) *dyn_##f;
SDL_FNS(SDL_DECL)
#undef SDL_DECL
static int (*dyn_rumble)(SDL_GameController *, Uint16, Uint16, Uint32);
static int (*dyn_flush)(SDL_Renderer *);           /* (2.0.10; for crt_gl.h, that does without) */
static void *(*dyn_glproc)(const char *);

/* SDL2 found on the device when the program starts: nothing to link, any version will do */
static bool sdl_load(void)
{
    static const char *const NAME[] = { "libSDL2-2.0.so.0", "libSDL2-2.0.so", "libSDL2.so" };
    void *lib = NULL;
    for (int i = 0; i < 3 && !lib; i++) lib = dlopen(NAME[i], RTLD_NOW | RTLD_GLOBAL);
    if (!lib) { fprintf(stderr, "SDL2 was not found: %s\n", dlerror()); return false; }
#define SDL_FIND(f) *(void **)&dyn_##f = dlsym(lib, #f); if (!dyn_##f) { fprintf(stderr, "SDL2 has no " #f "\n"); return false; }
    SDL_FNS(SDL_FIND)
#undef SDL_FIND
    *(void **)&dyn_rumble = dlsym(lib, "SDL_GameControllerRumble");
    *(void **)&dyn_flush = dlsym(lib, "SDL_RenderFlush");
    *(void **)&dyn_glproc = dlsym(lib, "SDL_GL_GetProcAddress");
    return true;
}

#define SDL_Init dyn_SDL_Init
#define SDL_Quit dyn_SDL_Quit
#define SDL_GetError dyn_SDL_GetError
#define SDL_SetHint dyn_SDL_SetHint
#define SDL_GetVersion dyn_SDL_GetVersion
#define SDL_CreateWindow dyn_SDL_CreateWindow
#define SDL_DestroyWindow dyn_SDL_DestroyWindow
#define SDL_ShowCursor dyn_SDL_ShowCursor
#define SDL_GetCurrentDisplayMode dyn_SDL_GetCurrentDisplayMode
#define SDL_GetCurrentVideoDriver dyn_SDL_GetCurrentVideoDriver
#define SDL_CreateRenderer dyn_SDL_CreateRenderer
#define SDL_DestroyRenderer dyn_SDL_DestroyRenderer
#define SDL_GetRendererInfo dyn_SDL_GetRendererInfo
#define SDL_GetRendererOutputSize dyn_SDL_GetRendererOutputSize
#define SDL_CreateTexture dyn_SDL_CreateTexture
#define SDL_DestroyTexture dyn_SDL_DestroyTexture
#define SDL_UpdateTexture dyn_SDL_UpdateTexture
#define SDL_SetTextureBlendMode dyn_SDL_SetTextureBlendMode
#define SDL_GetTextureBlendMode dyn_SDL_GetTextureBlendMode
#define SDL_SetTextureColorMod dyn_SDL_SetTextureColorMod
#define SDL_SetRenderTarget dyn_SDL_SetRenderTarget
#define SDL_SetRenderDrawColor dyn_SDL_SetRenderDrawColor
#define SDL_RenderClear dyn_SDL_RenderClear
#define SDL_RenderCopy dyn_SDL_RenderCopy
#define SDL_RenderCopyEx dyn_SDL_RenderCopyEx
#define SDL_RenderPresent dyn_SDL_RenderPresent
#define SDL_RenderReadPixels dyn_SDL_RenderReadPixels
#define SDL_PollEvent dyn_SDL_PollEvent
#define SDL_NumJoysticks dyn_SDL_NumJoysticks
#define SDL_IsGameController dyn_SDL_IsGameController
#define SDL_GameControllerOpen dyn_SDL_GameControllerOpen
#define SDL_GameControllerClose dyn_SDL_GameControllerClose
#define SDL_GameControllerName dyn_SDL_GameControllerName
#define SDL_GameControllerGetButton dyn_SDL_GameControllerGetButton
#define SDL_GameControllerGetAxis dyn_SDL_GameControllerGetAxis
#define SDL_GameControllerGetAttached dyn_SDL_GameControllerGetAttached
#define SDL_GameControllerGetJoystick dyn_SDL_GameControllerGetJoystick
#define SDL_JoystickInstanceID dyn_SDL_JoystickInstanceID
#define SDL_JoystickNameForIndex dyn_SDL_JoystickNameForIndex
#define SDL_OpenAudioDevice dyn_SDL_OpenAudioDevice
#define SDL_CloseAudioDevice dyn_SDL_CloseAudioDevice
#define SDL_PauseAudioDevice dyn_SDL_PauseAudioDevice

#endif
