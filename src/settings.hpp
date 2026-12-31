#pragma once
#include <fstream>
#include <map>
#include <string>
#include <vector>

struct Settings {
  std::map<std::string,std::map<std::string,std::string>> values;
  std::vector<std::string> commands;

  static std::string trim(const std::string &s) {
    auto first = s.find_first_not_of(" \t\r");
    return first == s.npos ? "" : s.substr(first, s.find_last_not_of(" \t\r")-first+1);
  }
  bool load(const std::string &path) {
    std::ifstream file(path);
    if (!file) return false;
    std::string section, line;
    while (std::getline(file,line)) {
      line = trim(line);
      if (line.empty() || line[0]==';' || line[0]=='#') continue;
      if (line[0]=='[' && line.back()==']') {
        section = trim(line.substr(1,line.size()-2));
        continue;
      }
      auto pos = line.find('=');
      if (section=="commands") {
        if (pos!=line.npos && trim(line.substr(0,pos))=="exec")
          line = trim(line.substr(pos+1));
        if (!line.empty() && line[0]!=';' && line[0]!='#') commands.push_back(line);
      } else if (pos!=line.npos) {
        values[section][trim(line.substr(0,pos))] = trim(line.substr(pos+1));
      }
    }
    return !file.bad();
  }
  bool enabled() {
    auto v = values["display"]["enabled"];
    return v.empty() || v=="1" || v=="true";
  }
};
