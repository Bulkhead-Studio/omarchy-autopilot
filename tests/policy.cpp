// Load isolated configuration fixtures through the production parser.
// A malformed scope must never expand the set of allowed applications.
#include "../ime/policy.h"
#include <cassert>
int main(int argc, char **argv) {
  assert(argc == 2);
  setenv("XDG_CONFIG_HOME", argv[1], 1);
  auto allowed = [&](const char *settings) {
    std::ofstream(std::string(argv[1]) + "/omarchy/autopilot.json") << settings;
    return Policy::read("demo").allowed;
  };
  assert(allowed(R"({"scope":"system"})"));
  assert(allowed(R"({"scope":"apps","apps":["demo"]})"));
  assert(!allowed(R"({"scope":"panel"})"));
  assert(!allowed(R"({"scope":"apps","apps":["other"]})"));
  assert(!allowed(R"({"scope":"system"}corrupt)"));
  assert(!allowed(R"({"scope":"system\u0000wrong"})"));
  assert(!allowed(R"({"scope":"apps","apps":["demo\u0000wrong"]})"));
  assert(allowed(R"({"scope":"system","languages":["us","ru"]})"));
  auto settings = Policy::read("demo");
  assert(settings.includes("us") && settings.includes("ru") &&
         !settings.includes("il"));
  allowed(R"({"scope":"apps","apps":["demo"],"languages":[]})");
  assert(!Policy::read("demo").languages);
  allowed(R"({"scope":"system","languages":null})");
  assert(!Policy::read("demo").languages);
  allowed(R"({"scope":"system","languages":["us\u0000wrong","other"]})");
  assert(!Policy::read("demo").languages);
  setenv("XDG_RUNTIME_DIR", argv[1], 1);
  setenv("HYPRLAND_INSTANCE_SIGNATURE", "isolated", 1);
  const auto path = std::string(argv[1]) + "/autopilot-isolated.json";
  assert(!Policy::compatible("us", "il"));
  std::ofstream(path) << R"({"active":"us","available":["us","il"]})";
  assert(Policy::compatible("us", "il"));
  assert(!Policy::compatible("il", "us"));
  assert(!Policy::compatible("us", "ru"));
  std::ofstream(path) << R"({"active":"","available":["us","il"]})";
  assert(!Policy::compatible("us", "il"));
  std::ofstream(path) << R"({"active":"us","available":"il"})";
  assert(!Policy::compatible("us", "il"));
}
