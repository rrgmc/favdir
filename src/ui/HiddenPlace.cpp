#include "HiddenPlace.h"

#include <QGuiApplication>
#include <QScreen>

#include <utility>

namespace {
constexpr Qt::WindowStates KeptStates = Qt::WindowMaximized | Qt::WindowFullScreen;
} // namespace

void HiddenPlace::hide(QWidget *window)
{
    clear();
    if (window->isVisible()) {
        m_window = window;
        m_geometry = window->normalGeometry();
        m_state = window->windowState() & KeptStates;
    }
    window->hide();
}

void HiddenPlace::restore()
{
    QWidget *w = std::exchange(m_window, nullptr);
    if (!w || w->isVisible() || !m_geometry.isValid()
        || !QGuiApplication::screenAt(m_geometry.center()))
        return;
    // setGeometry() ends the maximised state: set the normal geometry, then the state again.
    // Qt follows the system's moves of a hidden window, so this moves it back.
    w->setWindowState(w->windowState() & ~KeptStates);
    w->setGeometry(m_geometry);
    if (m_state)
        w->setWindowState(w->windowState() | m_state);
}

void HiddenPlace::clear()
{
    m_window = nullptr;
}
