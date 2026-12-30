// Fail closed on missing, malformed or oversized configuration.
// Use exact Fcitx app IDs and byte lengths, never C-string prefixes.
#pragma once
#include <array>
#include <fstream>
#include <json-c/json.h>
#include <memory>
#include <string>
#include <string_view>
struct Policy {
  bool allowed = false, sound = false;
  unsigned languages = 7;
  static unsigned bit(std::string_view id) {
    return id == "us" ? 1u : id == "il" ? 2u : id == "ru" ? 4u : 0u;
  }
  bool includes(std::string_view id) const {
    return (languages & bit(id)) != 0;
  }
  static unsigned mask(json_object *list) {
    if (!json_object_is_type(list, json_type_array) ||
        json_object_array_length(list) > 3)
      return 0;
    unsigned enabled = 0;
    for (size_t i = 0; i < json_object_array_length(list); ++i) {
      auto item = json_object_array_get_idx(list, i);
      if (json_object_is_type(item, json_type_string))
        enabled |= bit({json_object_get_string(item),
                        size_t(json_object_get_string_len(item))});
    }
    return enabled;
  }

  // Only read the widget's per-compositor snapshot on a confirmed match.
  // Never spawn or wait for a layout probe on the input thread.
  static bool compatible(std::string_view from, std::string_view to) {
    const char *dir = getenv("XDG_RUNTIME_DIR"),
               *session = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (!dir || !session || !*session ||
        std::string_view(session).find('/') != std::string_view::npos)
      return false;
    const auto path = std::string(dir) + "/autopilot-" + session + ".json";
    std::unique_ptr<json_object, decltype(&json_object_put)> doc(
        json_object_from_file(path.c_str()), json_object_put);
    if (!doc || !json_object_is_type(doc.get(), json_type_object))
      return false;
    auto active = json_object_object_get(doc.get(), "active");
    auto available = mask(json_object_object_get(doc.get(), "available"));
    return json_object_is_type(active, json_type_string) &&
           std::string_view(json_object_get_string(active),
                            json_object_get_string_len(active)) == from &&
           (available & bit(from)) && (available & bit(to));
  }

  static std::string directory() {
    const char *base = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if ((!base || !*base) && !home)
      return {};
    const std::string dir =
        base && *base ? base : std::string(home) + "/.config";
    return dir + "/omarchy";
  }
  struct Release {
    void operator()(json_object *obj) const { json_object_put(obj); }
  };
  using Settings = std::unique_ptr<json_object, Release>;
  static Settings load() {
    auto dir = directory();
    if (dir.empty())
      return {};
    std::ifstream file(dir + "/autopilot.json");
    std::array<char, 16385> data;
    if (!file || file.read(data.data(), 16384) || !file.eof())
      return {};
    std::unique_ptr<json_tokener, decltype(&json_tokener_free)> tok(
        json_tokener_new(), json_tokener_free);
    if (!tok || std::string_view(data.data(), file.gcount()).find('\0') !=
                    std::string_view::npos)
      return {};
    data[file.gcount()] = 0;
    json_tokener_set_flags(tok.get(),
                           JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    return Settings(
        json_tokener_parse_ex(tok.get(), data.data(), file.gcount()));
  }
  static Policy read(const std::string &program) {
    return lookup(load(), program);
  }
  static Policy lookup(const Settings &doc, const std::string &program) {
    if (!doc || !json_object_is_type(doc.get(), json_type_object))
      return {};
    auto scope = json_object_object_get(doc.get(), "scope");
    if (!json_object_is_type(scope, json_type_string))
      return {};
    auto audio = json_object_object_get(doc.get(), "sound");
    const bool sound = json_object_is_type(audio, json_type_boolean) &&
                       json_object_get_boolean(audio);
    const std::string_view mode(json_object_get_string(scope),
                                json_object_get_string_len(scope));
    json_object *ids = nullptr;
    const auto languages =
        json_object_object_get_ex(doc.get(), "languages", &ids) ? mask(ids)
                                                                : 7u;
    if (mode == "system")
      return {true, sound, languages};
    auto list = json_object_object_get(doc.get(), "apps");
    if (mode != "apps" || program.empty() ||
        !json_object_is_type(list, json_type_array) ||
        json_object_array_length(list) > 64)
      return {};
    for (size_t i = 0; i < json_object_array_length(list); i++) {
      auto item = json_object_array_get_idx(list, i);
      if (json_object_is_type(item, json_type_string) &&
          program == std::string_view(json_object_get_string(item),
                                      json_object_get_string_len(item)))
        return {true, sound, languages};
    }
    return {};
  }
};
