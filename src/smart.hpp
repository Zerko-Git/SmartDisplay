#pragma once
#include <filesystem>
#include "settings.hpp"
#include <string>
#include <unistd.h>

static std::string smartPath(const char *file) {
  return (std::filesystem::read_symlink("/proc/self/exe").parent_path() / file)
      .string();
}

static bool smartAllowed() {
  const auto path =
      std::string(getenv("HOME")) + "/.config/smartdisplay/config";
  Settings config;
  if (!config.load(path))
    return access(path.c_str(), F_OK) != 0;
  return config.enabled() && access(smartPath("smart-stream").c_str(), X_OK) == 0;
}
