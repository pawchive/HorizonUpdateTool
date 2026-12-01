#pragma once

#include "ui/model.hpp"

namespace hut::ui {

/// Hosts a local update room for `title` until the user leaves.
void pushShareActivity(TitlePtr title);

} // namespace hut::ui
