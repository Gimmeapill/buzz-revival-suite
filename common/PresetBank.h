#pragma once

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace BuzzRevival {

struct Preset {
  std::string name;
  std::vector<std::pair<std::string, int>> values;

  int get(const std::string &key, int fallback) const {
    for (const auto &kv : values) {
      if (kv.first == key)
        return kv.second;
    }
    return fallback;
  }
};

class PresetBank {
public:
  static constexpr int kMaxPresets = 64;

  explicit PresetBank(std::string pluginName)
      : pluginName_(std::move(pluginName)) {}

  std::string configPath() const {
#if defined(_WIN32)
    const char *appdata = std::getenv("APPDATA");
    std::string base = (appdata && *appdata) ? std::string(appdata) : ".";
    return base + "\\BuzzRevival\\" + pluginName_ + "\\presets.json";
#elif defined(__APPLE__)
    const char *home = std::getenv("HOME");
    std::string base = (home && *home) ? std::string(home) : ".";
    return base + "/Library/Application Support/BuzzRevival/" + pluginName_ + "/presets.json";
#else
    const char *home = std::getenv("HOME");
    std::string base = (home && *home) ? std::string(home) : ".";
    return base + "/.config/" + pluginName_ + "/presets.json";
#endif
  }

  void load(const std::vector<Preset> &factoryPresets,
            const std::vector<std::string> &keys) {
    keys_ = keys;
    factory_ = factoryPresets;
    presets_.clear();

    std::ifstream in(configPath());
    if (in.is_open()) {
      std::ostringstream ss;
      ss << in.rdbuf();
      parseJson(ss.str());
    }

    if (presets_.empty()) {
      presets_ = factory_;
    }
  }

  void reload() { load(factory_, keys_); }

  const std::vector<Preset> &presets() const { return presets_; }
  int count() const { return (int)presets_.size(); }

  const Preset *at(int oneBasedIdx) const {
    if (oneBasedIdx < 1 || oneBasedIdx > (int)presets_.size())
      return nullptr;
    return &presets_[oneBasedIdx - 1];
  }

  bool saveOverwrite(int oneBasedIdx,
                     const std::vector<std::pair<std::string, int>> &values) {
    if (oneBasedIdx < 1 || oneBasedIdx > (int)presets_.size())
      return false;
    presets_[oneBasedIdx - 1].values = values;
    return writeDisk();
  }

  int saveAsNew(const std::vector<std::pair<std::string, int>> &values,
                const std::string &customName = "") {
    if ((int)presets_.size() >= kMaxPresets)
      return (int)presets_.size();
    Preset pr;
    int nextNum = (int)presets_.size() + 1;
    if (!customName.empty()) {
      pr.name = customName;
    } else {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "Snapshot %02d", nextNum);
      pr.name = buf;
    }
    pr.values = values;
    presets_.push_back(std::move(pr));
    writeDisk();
    return (int)presets_.size();
  }

  bool writeDisk() const {
    try {
      std::filesystem::path p(configPath());
      std::filesystem::create_directories(p.parent_path());
      std::filesystem::path tmp = p;
      tmp += ".tmp";

      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out.is_open())
        return false;

      out << "{\n  \"presets\": [\n";
      for (size_t i = 0; i < presets_.size(); ++i) {
        const auto &pr = presets_[i];
        out << "    {\n";
        out << "      \"name\": \"" << escapeJson(pr.name) << "\"";
        for (const auto &kv : pr.values) {
          out << ",\n      \"" << escapeJson(kv.first) << "\": " << kv.second;
        }
        out << "\n    }" << (i + 1 < presets_.size() ? "," : "") << "\n";
      }
      out << "  ]\n}\n";
      out.close();
      if (!out.good())
        return false;

      std::filesystem::rename(tmp, p);
      return true;
    } catch (...) {
      return false;
    }
  }

private:
  std::string pluginName_;
  std::vector<std::string> keys_;
  std::vector<Preset> factory_;
  std::vector<Preset> presets_;

  static std::string escapeJson(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
      if (c == '"' || c == '\\')
        out.push_back('\\');
      if ((unsigned char)c >= 0x20)
        out.push_back(c);
    }
    return out;
  }

  static std::string extractStr(const std::string &obj, const std::string &key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return "";
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    pos = obj.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    std::string res;
    for (size_t i = pos + 1; i < obj.size(); ++i) {
      if (obj[i] == '\\' && i + 1 < obj.size()) {
        res.push_back(obj[++i]);
      } else if (obj[i] == '"') {
        return res;
      } else {
        res.push_back(obj[i]);
      }
    }
    return "";
  }

  static bool extractInt(const std::string &obj, const std::string &key, int &out) {
    std::string needle = "\"" + key + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return false;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    const char *s = obj.c_str() + pos + 1;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    char *endptr = nullptr;
    long v = std::strtol(s, &endptr, 10);
    if (endptr == s) return false;
    out = (int)v;
    return true;
  }

  void parseJson(const std::string &content) {
    size_t pos = 0;
    while ((int)presets_.size() < kMaxPresets) {
      size_t ob = content.find('{', pos);
      if (ob == std::string::npos) break;
      size_t cb = content.find('}', ob);
      if (cb == std::string::npos) break;
      std::string obj = content.substr(ob, cb - ob + 1);
      pos = cb + 1;

      bool hasAnyKey = false;
      std::vector<std::pair<std::string, int>> vals;
      vals.reserve(keys_.size());
      for (const auto &k : keys_) {
        int v = 0;
        if (extractInt(obj, k, v)) {
          hasAnyKey = true;
          vals.emplace_back(k, v);
        }
      }
      if (!hasAnyKey)
        continue;

      Preset pr;
      pr.name = extractStr(obj, "name");
      if (pr.name.empty()) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "Preset %02d", (int)presets_.size() + 1);
        pr.name = buf;
      }
      pr.values = std::move(vals);
      presets_.push_back(std::move(pr));
    }
  }
};

} // namespace BuzzRevival
