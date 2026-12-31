#pragma once
#include <filesystem>
#include <json-c/json.h>
#include <string>
#include <unistd.h>

static std::string smartPath(const char *file) {
  return (std::filesystem::read_symlink("/proc/self/exe").parent_path() / file)
      .string();
}

static bool smartAllowed() {
  const auto path =
      std::string(getenv("HOME")) + "/.config/smartdisplay/config.json";
  auto *config = json_object_from_file(path.c_str());
  if (!config)
    return access(path.c_str(), F_OK) != 0;
  json_object *section = nullptr, *enabled = nullptr;
  const bool allowed =
      !(json_object_object_get_ex(config, "display", &section) &&
        json_object_object_get_ex(section, "smartEnabled", &enabled)) ||
      json_object_get_boolean(enabled);
  json_object_put(config);
  return allowed && access(smartPath("smart-stream").c_str(), X_OK) == 0;
}
