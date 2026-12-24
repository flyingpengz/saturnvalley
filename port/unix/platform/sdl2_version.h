#ifndef SDL2_VERSION_H
#define SDL2_VERSION_H

/* The release this source makes. Change it before packaging one: the packaging
 * scripts read it, and the game compares it with the latest release on GitHub. */
#define SV_VERSION "0.8.0"
#ifdef __ANDROID__ /* released on its own, from the saturnvalley-android repo */
#undef SV_VERSION
#define SV_VERSION "0.9.0"
#endif

#endif
