package com.example.sdl3demo;

import org.libsdl.app.SDLActivity;

public class MainActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        // Load order matters: dependencies first, the app (libmain.so, which holds SDL_main) last.
        return new String[] {
            "SDL3",
            "SDL3_image",
            "SDL3_mixer",
            "SDL3_ttf",
            "main"
        };
    }
}
