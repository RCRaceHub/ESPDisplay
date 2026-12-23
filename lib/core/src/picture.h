#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

enum class PictureProblem { None, NotJpg, Progressive, Unsupported, TooLarge };

// As much as the display can draw without keeping a tap waiting for long.
constexpr int kMaxPicturePixels = 1280 * 960;

struct PictureInfo {
  PictureProblem problem = PictureProblem::NotJpg;
  int width = 0, height = 0;  // 0 when they weren't reached
};

// Reads the start of a JPG file, to say what is wrong with one the display library can't draw: it only says
// that it failed. `read` gives how many bytes it could; `skip` moves on.
PictureInfo checkJpg(const std::function<size_t(uint8_t*, size_t)>& read, const std::function<void(size_t)>& skip);

// What to do about a problem, in a few words.
const char* pictureAdvice(PictureProblem p);
