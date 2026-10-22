#pragma once

#include "core/auth/MicrosoftAuth.h"

#include <QString>

// Helpers for local ("offline") sessions. An offline session plays the game
// in singleplayer without contacting the Microsoft or Minecraft services. It
// deliberately does not own any game content, so online features stay
// unavailable.
namespace OfflineSession {

// The UUID the vanilla client derives from the player name
// (UUID v3 over "OfflinePlayer:<name>").
QString uuidForName(const QString &name);

// Builds the session that is handed to the game launcher.
AuthResult makeResult(const QString &name);

// A player name must be 1-16 characters long and must not be blank.
bool isValidName(const QString &name);

} // namespace OfflineSession
