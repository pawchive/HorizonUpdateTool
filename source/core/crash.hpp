#pragma once
// Writes a crash report (fault address, registers, backtrace) to hut.log.

namespace hut::crash {

/// Call once, after log::open().
void install();

} // namespace hut::crash
