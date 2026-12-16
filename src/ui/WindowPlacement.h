#pragma once

#include <QList>
#include <QMargins>
#include <QRect>
#include <QString>

// Where the main window goes for each monitor setup.
//
// A monitor that a KVM or HDMI switcher takes away, or that has not woken yet, leaves Windows with
// fewer screens, and it moves the open windows onto those. A position saved then belongs on the
// screens left, not on the full setup, and Qt's saveGeometry() also records the screen Qt has on
// record for the window, which goes stale when its screen goes away and comes back. So the main
// window keeps one geometry per monitor setup and checks it against the screens there are.
namespace WindowPlacement {

// Names a monitor setup by the geometry of each screen, so that the same screens give the same
// name in any order.
QString setupKey(const QList<QRect> &screens);

// Where a window saved at `saved` (its geometry without the frame) goes on screens whose free
// areas are `available`, the primary screen's first. `frame` is the frame's width on each side.
// The window stays on the screen that holds its centre, or else on the one it overlaps most; one
// on no screen is centred on the primary screen. It is made smaller if it does not fit, and moved
// so that its frame is inside that screen.
QRect placed(const QRect &saved, const QList<QRect> &available, const QMargins &frame);

} // namespace WindowPlacement
