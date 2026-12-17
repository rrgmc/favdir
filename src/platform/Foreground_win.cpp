#include "Foreground.h"

#include <qt_windows.h>

namespace Foreground {

void allowOtherProcess()
{
    // The running copy's process id is not known here; any process may take the foreground,
    // and only until the next input, so this hands it on to whoever acts first: the running copy.
    AllowSetForegroundWindow(ASFW_ANY);
}

} // namespace Foreground
