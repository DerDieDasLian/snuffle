#pragma once
// Alles, was Namen und Herkunft betrifft, steht nur hier. Leere Links werden in der App nicht angezeigt.
namespace Brand {
inline constexpr const char *app = "Snuffle";
inline constexpr const char *version = "0.9.0";
#ifdef SNUFFLE_LITE
inline constexpr const char *claim = "Git and databases in one small app";
#else
inline constexpr const char *claim = "The fast file manager for Linux";
#endif
inline constexpr const char *author = "DerDieDasLian";
inline constexpr const char *homeUrl = "https://whirlybyte.dev";
inline constexpr const char *project = "Since Us";     // Hauptprojekt, erscheint unter "Mehr von mir"
inline constexpr const char *projectUrl = "https://github.com/DerDieDasLian/sinceus";
inline constexpr const char *repoUrl = "https://github.com/DerDieDasLian/snuffle"; // Von hier kommen auch die Updates
inline constexpr const char *note = "Snuffle is a side project. My main project is Since Us, so I can only read and answer some of the issues.";
inline constexpr const char *made = "Developed with the help of an AI coding assistant. I decide what gets built and try it out, and automated tests check the important parts. A bug can still slip through now and then.";
}
