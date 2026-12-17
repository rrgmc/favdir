#pragma once

// Lets the running favdir bring its window to the front when this short-lived second process
// asks it to. Windows only gives that right to the process the user is working in (or one it
// started), which is this one and not the running copy, so this one passes it on before
// sending its message. Nothing to do elsewhere.
namespace Foreground {

void allowOtherProcess();

} // namespace Foreground
