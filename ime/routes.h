// Shared profile format generated from Languages.js. Each vocabulary is
// indexed by physical keys. Ambiguous words give no evidence for any target.
#pragma once
#include "table.h"
#include <algorithm>
#include <string>
#include <string_view>

namespace routes {
using Id = std::string_view;
constexpr Id script(char32_t c) {
  if (c >= U'a' && c <= U'z')
    return "us";
  if (c >= U'א' && c <= U'ת')
    return "il";
  if ((c >= U'а' && c <= U'я') || c == U'ё')
    return "ru";
  return {};
}
constexpr std::u32string_view chars(Id id) {
  for (auto &profile : profiles)
    if (profile.id == id)
      return profile.chars;
  return {};
}
inline Id language(std::string_view keys, Id typing = {}) {
  if (keys.size() < 2 || keys.size() > 16)
    return {};
  const auto first = std::begin(wordOffsets), end = std::end(wordOffsets);
  auto it =
      std::lower_bound(first, end, keys, [](unsigned offset, auto needle) {
        return std::string_view(words + offset + 1) < needle;
      });
  if (it == end || std::string_view(words + *it + 1) != keys)
    return {};
  // After a short opener, guard prefixes of longer source words.
  if (!typing.empty() && prefixMasks[it - first])
    for (size_t i = 0; i < std::size(profiles); ++i)
      if (profiles[i].id == typing && (prefixMasks[it - first] & (1u << i)))
        return {};
  return profiles[words[*it] - '0'].id;
}

// Incremental work: one lookup at a word boundary, then only if the
// preceding word gives a plausible destination. No allocation or I/O.
struct Stream {
  char keys[16]{};
  size_t length = 0, span = 0, letters = 0;
  Id previous;
  void clear() {
    length = span = letters = 0;
    previous = {};
  }
  Id word(Id typing = {}) const {
    return length > sizeof keys ? Id{} : language({keys, length}, typing);
  }
  Id push(char32_t c, Id from) {
    if (c == U' ') {
      Id confirmed;
      if (length) {
        const Id id = word();
        if (id.empty() || id == from) {
          clear();
          return {};
        }
        if (id != previous) {
          span = letters = 0;
        }
        if (id == previous && letters + length >= 6)
          confirmed = id;
        previous = id;
        span += length;
        letters += length;
        length = 0;
      }
      if (span)
        ++span;
      return confirmed;
    }
    const auto i = chars(from).find(c);
    if (i == Id::npos) {
      clear();
      return {};
    }
    if (length < sizeof keys)
      keys[length] = char(chars("us")[i]);
    ++length;
    if (previous.empty() || letters + length < 6 || length < 2)
      return {};
    return word(letters <= 3 ? from : Id{}) == previous ? previous : Id{};
  }
};

inline bool prose(std::string_view prefix) {
  prefix.remove_prefix(prefix.rfind('\n') + 1);
  if (prefix.empty())
    return true;
  if (!prefix.ends_with(' ') && !prefix.ends_with('\t'))
    return false;
  if (prefix.find_first_of("/@#=$<>_{}|\\:`") != prefix.npos)
    return false;
  auto start = prefix.find_first_not_of(" \t");
  if (start == prefix.npos)
    return true;
  auto command =
      prefix.substr(start, prefix.find_first_of(" \t", start) - start);
  for (auto blocked :
       {"sudo", "git",  "npm",   "pnpm",   "yarn", "cargo", "python", "python3",
        "pip",  "curl", "echo",  "docker", "cd",   "ls",    "make",   "ssh",
        "bash", "sh",   "const", "let",    "var",  "def",   "return"})
    if (command == blocked)
      return false;
  return true;
}
// A slow editor may have acknowledged only the beginning of this run.
// Remember the offset, never a copy of the surrounding document.
inline size_t lagStart(std::string_view before, std::string_view expected) {
  if (expected.size() < 3)
    return before.npos;
  for (auto n = std::min(before.size(), expected.size() - 1); n >= 2; --n) {
    if (before.ends_with(expected.substr(0, n)) &&
        prose(before.substr(0, before.size() - n)))
      return before.size() - n;
  }
  return before.npos;
}
} // namespace routes
