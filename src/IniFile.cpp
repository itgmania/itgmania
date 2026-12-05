/*
http://en.wikipedia.org/wiki/INI_file
 - names and values are trimmed on both sides
 - semicolons start a comment line
 - backslash followed by a newline doesn't break the line
*/
#include "IniFile.h"

#include <cstddef>
#include <cstdlib>
#include <string>
#include <utility>

#include "RageFile.h"
#include "RageLog.h"
#include "RageThreads.h"
#include "RageUtil.h"
#include "global.h"

const std::string* IniFile::Section::FindValue(const std::string& name) const {
  const auto it = values_.find(name);
  if (it == values_.end()) {
    return nullptr;
  }
  return &it->second;
}

bool IniFile::Section::GetValue(
    const std::string& name, std::string& out) const {
  const std::string* val = FindValue(name);
  if (val == nullptr) {
    return false;
  }
  out = *val;
  return true;
}

bool IniFile::Section::GetValue(const std::string& name, int& out) const {
  const std::string* val = FindValue(name);
  if (val == nullptr) {
    return false;
  }
  out = StringToInt(*val);
  return true;
}

bool IniFile::Section::GetValue(const std::string& name, float& out) const {
  const std::string* val = FindValue(name);
  if (val == nullptr) {
    return false;
  }
  out = StringToFloat(*val);
  return true;
}

bool IniFile::Section::GetValue(const std::string& name, bool& out) const {
  const std::string* val = FindValue(name);
  if (val == nullptr) {
    return false;
  }
  out = StringToInt(*val) != 0;
  return true;
}

bool IniFile::Section::GetValue(const std::string& name, unsigned& out) const {
  const std::string* val = FindValue(name);
  if (val == nullptr) {
    return false;
  }
  out = strtoul(val->c_str(), nullptr, 0);
  return true;
}

void IniFile::Section::SetValue(
    const std::string& name, const std::string& value) {
  values_[name] = value;
}

void IniFile::Section::SetValue(const std::string& name, const char* value) {
  values_[name] = value;
}

void IniFile::Section::SetValue(const std::string& name, int value) {
  values_[name] = ssprintf("%d", value);
}

void IniFile::Section::SetValue(const std::string& name, float value) {
  values_[name] = ssprintf("%f", value);
}

void IniFile::Section::SetValue(const std::string& name, bool value) {
  values_[name] = value ? "1" : "0";
}

void IniFile::Section::SetValue(const std::string& name, unsigned value) {
  values_[name] = ssprintf("%u", value);
}

void IniFile::Clear() { sections_.clear(); }

const IniFile::Section* IniFile::GetSection(const std::string& section) const {
  const auto it = sections_.find(section);
  if (it == sections_.end()) {
    return nullptr;
  }
  return &it->second;
}

IniFile::Section& IniFile::GetOrCreateSection(const std::string& section) {
  return sections_[section];
}

bool IniFile::ReadFile(const std::string& path) {
  path_ = path;
  CHECKPOINT_M(ssprintf("Reading '%s'", path_.c_str()));

  RageFile f;
  if (!f.Open(path_)) {
    LOG->Trace("Reading '%s' failed: %s", path_.c_str(), f.GetError().c_str());
    error_ = f.GetError();
    return false;
  }

  return ReadFile(f);
}

bool IniFile::ReadFile(RageFileBasic& f) {
  // current_section caches the section that values are being added to.
  Section* current_section = nullptr;
  for (;;) {
    std::string line;
    // Read lines until we reach a line that doesn't end in a backslash
    for (;;) {
      std::string s;
      switch (f.GetLine(s)) {
        case -1:
          error_ = f.GetError();
          LOG->Warn(
              "Error reading line in file '%s': %s", path_.c_str(),
              error_.c_str());
          return false;
        case 0:
          return true;  // eof
      }

      utf8_remove_bom(s);

      line += s;

      if (line.empty() || line.back() != '\\') {
        break;
      }
      line.pop_back();
    }

    if (line.empty()) {
      continue;
    }
    switch (line[0]) {
      case ';':
      case '#':
        continue;  // comment
      case '/':
      case '-':
        if (line.size() > 1 && line[0] == line[1]) {
          continue;
        }  // comment (Lua or C++ style)
        goto keyvalue;
      case '[':
        if (line.back() == ']') {
          // New section.
          std::string section_name = line.substr(1, line.size() - 2);
          current_section = &sections_[section_name];
          break;
        }
        [[fallthrough]];
      default:
      keyvalue:
        if (current_section == nullptr) {
          break;
        }
        // New value.
        size_t equal_index = line.find('=');
        if (equal_index != std::string::npos) {
          std::string valuename = line.substr(0, equal_index);
          std::string value = line.substr(equal_index + 1);
          Trim(valuename);
          if (!valuename.empty()) {
            current_section->SetValue(valuename, value);
          }
        } else {
          LOG->Warn(
              "No '=' found in line of file '%s': %s", path_.c_str(),
              line.c_str());
        }

        break;
    }
  }
}

bool IniFile::WriteFile(const std::string& path) const {
  RageFile f;
  if (!f.Open(path, RageFile::WRITE)) {
    LOG->Warn("Writing '%s' failed: %s", path.c_str(), f.GetError().c_str());
    error_ = f.GetError();
    return false;
  }

  bool success = IniFile::WriteFile(f);
  int flush = f.Flush();
  success &= (flush != -1);
  return success;
}

bool IniFile::WriteFile(RageFileBasic& f) const {
  for (const auto& [section_name, section] : sections_) {
    if (f.PutLine(ssprintf("[%s]", section_name.c_str())) == -1) {
      error_ = f.GetError();
      LOG->Warn(
          "Error when writing key to file '%s': %s", path_.c_str(),
          error_.c_str());
      return false;
    }

    for (const auto& [name, value] : section) {
      // TODO: Are there escape rules for these?
      // take a cue from how multi-line Lua functions are parsed
      DEBUG_ASSERT(name.find('\n') == name.npos);
      DEBUG_ASSERT(name.find('=') == name.npos);

      if (f.PutLine(ssprintf("%s=%s", name.c_str(), value.c_str())) == -1) {
        error_ = f.GetError();
        LOG->Warn("Error when writing attribute: %s", error_.c_str());
        return false;
      }
    }

    if (f.PutLine("") == -1) {
      error_ = f.GetError();
      LOG->Warn("Error when writing newline: %s", error_.c_str());
      return false;
    }
  }
  return true;
}

bool IniFile::RenameSection(const std::string& from, const std::string& to) {
  // If to already exists, do nothing.
  if (sections_.find(to) != sections_.end()) {
    return false;
  }

  auto node = sections_.extract(from);
  if (node.empty()) {
    LOG->Warn("Section '%s' not found.", from.c_str());
    return false;
  }

  node.key() = to;
  sections_.insert(std::move(node));
  return true;
}

void IniFile::MergeUnder(IniFile&& from) {
  if (&from == this) {
    return;
  }

  sections_.merge(from.sections_);
  for (auto& [section_name, from_section] : from.sections_) {
    sections_[section_name].values_.merge(from_section.values_);
  }
  from.sections_.clear();
}

/*
 * (c) 2001-2004 Adam Clauss, Chris Danford
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
