#pragma once

// Registers the launcher in the Windows Start Menu and keeps the shortcut in
// sync with the location of the running executable. A no-op on other platforms.
namespace StartMenuShortcut {

void ensure();

} // namespace StartMenuShortcut
