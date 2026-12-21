#pragma once

#include <QPointer>
#include <QRect>
#include <QWidget>

// Hides a window to the tray and puts it back where it was before it shows again.
//
// When a monitor is switched off or taken by a KVM switch, Windows 11 lays the remaining screens
// out again from (0,0) and pushes every window that overlaps none of them onto them, hidden or
// shown. When the monitor returns it moves the shown windows back, but not the hidden ones, and
// Qt follows those moves. So a window hidden to the tray would come back on another monitor.
// The windows it owns stay shown when it hides (in Qt and in Windows), so they are not kept.
//
// Not restoreGeometry(): it finds the screen by its index in QGuiApplication::screens(), which
// changes when a monitor leaves and returns.
class HiddenPlace
{
public:
    // Keeps the normal geometry and the maximised or full-screen state of `window`, then hides it.
    void hide(QWidget *window);

    // Puts the window kept by hide() back in its place, when a screen is at its centre, and
    // forgets it. Call it before showing the window again.
    void restore();

    // Forgets the place kept by hide(), for a window placed again by other means.
    void clear();

private:
    QPointer<QWidget> m_window;
    QRect m_geometry;
    Qt::WindowStates m_state;
};
