#pragma once
// Diagnostic log at sdmc:/switch/HorizonUpdateTool/hut.log, recreated at each
// start. It records results and identifiers, never keys or account data.

#include <switch.h>

#include <cstdio>

namespace hut::log {

bool open();
void close();
const char* path();
/// The open log file, for libraries that write their own lines (borealis).
FILE* file();

void line(const char* format, ...) __attribute__((format(printf, 1, 2)));
void result(const char* operation, Result rc);
void bytes(const char* name, const void* data, size_t size);

} // namespace hut::log
