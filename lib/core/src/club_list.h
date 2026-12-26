#pragma once
#include <string>

#include "follower.h"

// Reads the clubs on RC-Results, so the settings page can offer them by name. Makes one request and returns JSON for
// the page. Throws std::bad_alloc when there isn't the memory.
std::string clubList(const Outside& out);
