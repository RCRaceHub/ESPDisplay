#pragma once
#include <FS.h>

#include <cstddef>
#include <functional>
#include <string>

// The logos and the picture on the microSD card, for the settings page. Only these names can be changed: logo.jpg to
// logo4.jpg, and picture.jpg. What can go wrong is told in words for the page, and is empty when nothing did.
namespace pictures {

// The page makes them small. A large one would keep the display busy for as long as it takes to arrive.
constexpr size_t kLargest = 300 * 1024;

bool known(const std::string& name);

// {"problem":"","pictures":[{"name":"logo.jpg","size":41234}]}
std::string list();

// Opens one of them, for as long as `use` runs.
std::string read(const std::string& name, const std::function<void(fs::File&)>& use);

std::string remove(const std::string& name);

// One that arrives in pieces. The card is in use from start() until finish() or cancel(), which must be called by the
// same task. The old picture stays unless finish() goes well.
void start(const std::string& name, size_t size);
void add(const void* data, size_t n);
std::string finish();
void cancel();

}  // namespace pictures
