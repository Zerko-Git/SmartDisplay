#pragma once
#include <filesystem>
#include <string>
#include <unistd.h>

static std::string smartPath(const char *file) {
  return (std::filesystem::read_symlink("/proc/self/exe").parent_path() / file)
      .string();
}

static bool smartAllowed() {
  return access(smartPath("smart-stream").c_str(), X_OK) == 0;
}
