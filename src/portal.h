#pragma once
// Dienst fuer andere Programme (snuffle --service), wird von D-Bus bei Bedarf gestartet und beendet sich danach selbst:
// Dateiauswahl (xdg-desktop-portal) und "Im Ordner zeigen" (org.freedesktop.FileManager1).
bool startService();
inline constexpr const char *portalName = "org.freedesktop.impl.portal.desktop.snuffle";
