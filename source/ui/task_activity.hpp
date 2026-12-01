#pragma once
// Full-screen progress for long operations. The work runs on a worker
// thread; B requests cancellation; leaving the app is blocked until it ends.

#include "core/util.hpp"

#include <functional>
#include <string>

namespace hut::ui {

/// Returns the message to show on success.
using TaskWork = std::function<std::string(const Progress&)>;
/// Called on the UI thread after the result dialog is dismissed.
using TaskDone = std::function<void(bool succeeded)>;

void runTask(const std::string& title, TaskWork work, TaskDone done = [](bool) {});

} // namespace hut::ui
