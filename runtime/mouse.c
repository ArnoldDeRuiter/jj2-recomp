/* The mouse held in the window. pcrecomp's screen.c calls this for SDL's function of the same purpose. */
#include <SDL.h>
#include <string.h>

/* On X11 SDL fences the rectangle with XFixes barriers, and one past the screen's edge ends the program: there the window's grab alone holds the mouse. */
#if SDL_VERSION_ATLEAST(2, 0, 18)
int mouse_window_rect(SDL_Window *window, const SDL_Rect *rect);
int mouse_window_rect(SDL_Window *window, const SDL_Rect *rect)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    return SDL_SetWindowMouseRect(window, driver && !strcmp(driver, "x11") ? NULL : rect);
}
#endif
