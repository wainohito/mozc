// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#ifndef MOZC_HAIKU_INPUT_METHOD_MODE_ICON_H_
#define MOZC_HAIKU_INPUT_METHOD_MODE_ICON_H_

#include <SupportDefs.h>

#include <array>
#include <cstdint>
#include <vector>

#include "protocol/commands.pb.h"

class BInputServerMethod;

namespace mozc {
namespace haiku {

// The input_server wants 16x16 B_CMAP8 icons for input methods.
inline constexpr int kModeIconSize = 16;
using ModeIcon = std::array<uint8, kModeIconSize * kModeIconSize>;

// The Deskbar icon of a composition mode: a key cap with the mode's
// character on it (あ, ア, Ａ, ｱ, _A), or a plain A for direct input.
struct ModeIcons {
  ModeIcon bitmap;
  // The same icon in the flat icon format, for the Deskbar to draw sharply
  // at any size (a large font, a high resolution screen). Empty if no font
  // has the character.
  std::vector<uint8_t> vector;
};

// Must be called from a thread that may talk to the app_server.
ModeIcons MakeModeIcons(commands::CompositionMode mode);

// Gives the icons to the input_server. The vector icon is only used if the
// input_server can take one; older ones get the 16x16 icon alone.
status_t SetModeIcons(BInputServerMethod* method, const ModeIcons& icons);

}  // namespace haiku
}  // namespace mozc

#endif  // MOZC_HAIKU_INPUT_METHOD_MODE_ICON_H_
