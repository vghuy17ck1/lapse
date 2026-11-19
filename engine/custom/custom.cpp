#include "custom.h"

#include <cstdlib>
#include <cstring>

static bool env_is(const char* name, const char* value) {
    const char* got = std::getenv(name);
    return got && std::strcmp(got, value) == 0;
}

bool custom_enabled() {
    static const bool on = !env_is("LAPSE_CUSTOM", "0");
    return on;
}

bool custom_debug() {
    static const bool on = env_is("LAPSE_CUSTOM_DEBUG", "1");
    return on;
}
