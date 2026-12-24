# Dear ImGui (vendored)

Dear ImGui v1.93.1 (https://github.com/ocornut/imgui, tag `v1.93.1`,
commit 1ddd7ee13d12cf2663ca175141e38398fab39711), MIT license (LICENSE.txt).

Only the core library and the SDL2 + SDL_Renderer2 backends are kept; the
files are unmodified, except that imgui_impl_sdlrenderer2.cpp gives SDL only the
vertices each command uses (marked "SaturnValley"). It draws the desktop port's in-game settings menu
(port/unix/platform/sdl2_menu.cpp). To update, copy the same files from a newer
release, apply that change again and rebuild.
