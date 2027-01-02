// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace mitcad::geometry::detail {

// [section][loop][segment name]; loop zero is the outside. Returns
// [opening][section] -> loop index. The segment key, not the position of
// the loop, gives each opening continuity through a reordered region.
using HollowSectionKeys = std::vector<std::vector<std::vector<std::string>>>;

inline std::vector<std::vector<std::size_t>> hollow_correspondence(
    const HollowSectionKeys& sections, const std::vector<std::vector<std::string>>& matches) {
  if (sections.size() < 2 || matches.empty()) {
    throw std::invalid_argument("strict hollow loft needs sections and explicit hole correspondence");
  }
  std::vector<std::vector<bool>> used(sections.size());
  for (std::size_t i = 0; i < sections.size(); ++i) {
    if (sections[i].size() < 2) {
      throw std::invalid_argument("section " + std::to_string(i + 1) + ": strict hollow loft needs a region with holes");
    }
    // Every segment in a strict section contributes a potential side face
    // name, even when it is not the anchor chosen in a correspondence row.
    // Refuse aliasing before any loft/cut can assign ambiguous face identity.
    std::unordered_set<std::string> names;
    for (const auto& loop : sections[i]) {
      if (loop.empty()) {
        throw std::invalid_argument("section " + std::to_string(i + 1) + ": empty hollow boundary");
      }
      for (const auto& key : loop) {
        if (key.empty() || !names.insert(key).second) {
          throw std::invalid_argument("section " + std::to_string(i + 1) +
                                      ": absent or ambiguous hollow boundary segment name");
        }
      }
    }
    used[i].resize(sections[i].size(), false);
    used[i][0] = true;
  }
  std::vector<std::vector<std::size_t>> mapped;
  for (std::size_t h = 0; h < matches.size(); ++h) {
    const auto& row = matches[h];
    const std::string which = "opening " + std::to_string(h + 1);
    if (row.size() != sections.size()) {
      throw std::invalid_argument(which + ": correspondence needs one segment per section");
    }
    std::vector<std::size_t> path;
    for (std::size_t i = 0; i < sections.size(); ++i) {
      const auto& loops = sections[i];
      std::size_t match = loops.size();
      std::size_t hits = 0;
      for (std::size_t j = 0; j < loops.size(); ++j) {
        for (const std::string& key : loops[j]) {
          if (!row[i].empty() && key == row[i]) {
            match = j;
            ++hits;
          }
        }
      }
      if (hits != 1 || match == 0 || used[i][match]) {
        throw std::invalid_argument(which + ", section " + std::to_string(i + 1) +
                                    ": absent, ambiguous or repeated hole segment");
      }
      used[i][match] = true;
      path.push_back(match);
    }
    mapped.push_back(path);
  }
  for (std::size_t i = 0; i < sections.size(); ++i) {
    if (std::find(used[i].begin(), used[i].end(), false) != used[i].end()) {
      throw std::invalid_argument("section " + std::to_string(i + 1) + ": unmatched hollow opening");
    }
  }
  return mapped;
}
} // namespace mitcad::geometry::detail
