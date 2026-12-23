package io.github.nemo22.mdk.game;

/**
 * libmain.so (the C++ game, with SDL3 inside), loaded once by the first class of this package
 * used: the setup screen calls the game's code before SDL's activity loads it again (a no-op).
 */
final class NativeLibrary {
    private static final String LIBRARY = "main";
    private static boolean loaded;

    private NativeLibrary() {
    }

    static synchronized void load() {
        if (loaded) {
            return;
        }

        System.loadLibrary(LIBRARY);

        if (!bind()) {
            throw new UnsatisfiedLinkError("libmain.so: a Java class it calls is missing");
        }

        loaded = true;
    }

    /** Looks up the Java classes the game calls; false when one is missing. */
    private static native boolean bind();
}
