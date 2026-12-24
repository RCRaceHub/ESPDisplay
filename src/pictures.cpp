#include "pictures.h"

#include <memory>

#include "card.h"
#include "picture.h"

namespace {

const char* const kNames[] = {"logo.jpg", "logo2.jpg", "logo3.jpg", "logo4.jpg", "picture.jpg"};

// The display takes both of these for the same picture.
std::string jpg(const std::string& name) { return "/" + name; }
std::string jpeg(const std::string& name) { return "/" + name.substr(0, name.size() - 3) + "jpeg"; }

struct Upload {
  Upload(const std::string& n, size_t s) : name(n), size(s), file(sd, jpg(n)) {}
  const std::string name;
  const size_t size;
  size_t got = 0;
  card::Mounted sd;
  card::Replacement file;  // after sd, to be closed first
};
std::unique_ptr<Upload> upload;

}  // namespace

namespace pictures {

bool known(const std::string& name) {
  for (const char* n : kNames)
    if (name == n) return true;
  return false;
}

std::string list() {
  card::Mounted sd;
  std::string found;
  for (const char* name : kNames) {
    long size = sd.size(jpg(name));
    if (size < 0) size = sd.size(jpeg(name));
    if (size < 0) continue;
    found += std::string(found.empty() ? "" : ",") + "{\"name\":\"" + name + "\",\"size\":" + std::to_string(size) + "}";
  }
  return std::string("{\"problem\":\"") + card::problem(sd.state) + "\",\"pictures\":[" + found + "]}";
}

std::string read(const std::string& name, const std::function<void(fs::File&)>& use) {
  card::Mounted sd;
  if (!sd) return card::problem(sd.state);
  for (const std::string& path : {jpg(name), jpeg(name)}) {
    if (sd.size(path) < 0) continue;
    fs::File f = sd.files().open(path.c_str());
    if (!f) break;
    use(f);
    f.close();
    return "";
  }
  return "Can't read " + name;
}

std::string remove(const std::string& name) {
  card::Mounted sd;
  if (!sd) return card::problem(sd.state);
  return sd.remove(jpg(name)) && sd.remove(jpeg(name)) ? "" : "Could not delete it from the card";
}

void start(const std::string& name, size_t size) {
  upload.reset();
  upload.reset(new Upload(name, size));
}

void add(const void* data, size_t n) {
  if (!upload) return;
  upload->got += n;
  upload->file.add(data, n);
}

std::string finish() {
  const std::unique_ptr<Upload> u = std::move(upload);
  if (!u) return "The picture didn't arrive";
  if (!u->sd) return card::problem(u->sd.state);
  if (u->got != u->size) return "Only part of the picture arrived";
  std::string problem = "Could not write to the card";
  const bool kept = u->file.finish([&](FILE* f) {
    const PictureInfo info = checkJpg([&](uint8_t* to, size_t n) { return fread(to, 1, n, f); }, [&](size_t n) { fseek(f, n, SEEK_CUR); });
    if (info.problem != PictureProblem::None) problem = pictureAdvice(info.problem);
    return info.problem == PictureProblem::None;
  });
  if (!kept) return problem;
  // Or both would take turns.
  return u->sd.remove(jpeg(u->name)) ? "" : "It is on the card, but the older " + jpeg(u->name).substr(1) + " could not be deleted";
}

void cancel() { upload.reset(); }

}  // namespace pictures
