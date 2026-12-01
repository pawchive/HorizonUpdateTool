// Host stand-in for core/ns_session.cpp: records.cpp only needs the
// application-manager session type, which the tests never dispatch on.
#include "core/ns_session.hpp"

namespace hut::ns {
ApplicationManager::ApplicationManager() {}
ApplicationManager::~ApplicationManager() {}
} // namespace hut::ns
