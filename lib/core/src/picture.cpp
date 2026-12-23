#include "picture.h"

PictureInfo checkJpg(const std::function<size_t(uint8_t*, size_t)>& read, const std::function<void(size_t)>& skip) {
  PictureInfo info;
  uint8_t b[15];
  if (read(b, 2) != 2 || b[0] != 0xFF || b[1] != 0xD8) return info;
  for (int i = 0; i < 200; i++) {  // more parts than any real file has
    if (read(b, 1) != 1 || b[0] != 0xFF) return info;
    do {
      if (read(b, 1) != 1) return info;
    } while (b[0] == 0xFF);
    const uint8_t marker = b[0];
    if (read(b, 2) != 2) return info;
    const size_t length = b[0] << 8 | b[1];
    if (length < 2) return info;
    // C0 to CF start the picture, apart from these three. Only C0 is a plain one.
    const bool frame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
    if (!frame) {
      if (marker == 0xDA) return info;  // the picture itself, with no size before it
      skip(length - 2);
      continue;
    }
    if (read(b, 6) != 6) return info;
    info.height = b[1] << 8 | b[2];
    info.width = b[3] << 8 | b[4];
    if (marker == 0xC2) info.problem = PictureProblem::Progressive;
    else if (marker != 0xC0 || b[0] != 8 || (b[5] != 1 && b[5] != 3) || !info.width || !info.height)
      info.problem = PictureProblem::Unsupported;
    else if (read(b + 6, 3 * b[5]) != 3u * b[5]) return info;
    // How finely the brightness is stored against the colours: the library knows these three.
    else if (b[7] != 0x11 && b[7] != 0x21 && b[7] != 0x22) info.problem = PictureProblem::Unsupported;
    else if (b[5] == 3 && (b[10] != 0x11 || b[13] != 0x11)) info.problem = PictureProblem::Unsupported;
    else if ((int64_t)info.width * info.height > kMaxPicturePixels) info.problem = PictureProblem::TooLarge;
    else info.problem = PictureProblem::None;
    return info;
  }
  return info;
}

const char* pictureAdvice(PictureProblem p) {
  switch (p) {
    case PictureProblem::NotJpg: return "It isn't a JPG picture";
    case PictureProblem::Progressive: return "Save it as a JPG that isn't progressive";
    case PictureProblem::Unsupported: return "Save it again as an ordinary JPG";
    case PictureProblem::TooLarge: return "Too large: make it 320 x 240";
    default: return "";
  }
}
