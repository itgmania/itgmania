/** @brief IniFile - Reading and writing .INI files. */

#ifndef INIFILE_H
#define INIFILE_H

#include <cstddef>
#include <map>
#include <string>

class RageFileBasic;

/** @brief The functions to read and write .INI files. */
class IniFile {
 public:
  class Section {
   public:
    using Map = std::map<std::string, std::string>;
    using const_iterator = Map::const_iterator;

    bool GetValue(const std::string& name, std::string& out) const;
    bool GetValue(const std::string& name, int& out) const;
    bool GetValue(const std::string& name, float& out) const;
    bool GetValue(const std::string& name, bool& out) const;
    bool GetValue(const std::string& name, unsigned& out) const;

    void SetValue(const std::string& name, const std::string& value);
    void SetValue(const std::string& name, const char* value);
    void SetValue(const std::string& name, int value);
    void SetValue(const std::string& name, float value);
    void SetValue(const std::string& name, bool value);
    void SetValue(const std::string& name, unsigned value);

    const_iterator begin() const { return values_.begin(); }
    const_iterator end() const { return values_.end(); }
    const_iterator lower_bound(const std::string& name) const {
      return values_.lower_bound(name);
    }
    size_t size() const { return values_.size(); }
    bool empty() const { return values_.empty(); }
    void clear() { values_.clear(); }

   private:
    friend class IniFile;
    const std::string* FindValue(const std::string& name) const;
    Map values_;
  };

  using SectionMap = std::map<std::string, Section>;

  /** @brief Set up an INI file with the defaults. */
  IniFile() = default;

  /**
   * @brief Retrieve the filename of the last file loaded.
   * @return the filename. */
  std::string GetPath() const { return path_; }
  /**
   * @brief Retrieve any errors that have occurred.
   * @return the latest error. */
  const std::string& GetError() const { return error_; }

  bool ReadFile(const std::string& path);
  bool ReadFile(RageFileBasic& file);
  bool WriteFile(const std::string& path) const;
  bool WriteFile(RageFileBasic& file) const;

  void Clear();

  const Section* GetSection(const std::string& section) const;
  Section& GetOrCreateSection(const std::string& section);
  const SectionMap& GetSections() const { return sections_; }

  template <typename T>
  bool GetValue(
      const std::string& section, const std::string& value_name,
      T& value) const {
    const Section* sec = GetSection(section);
    if (sec == nullptr) {
      return false;
    }
    return sec->GetValue(value_name, value);
  }
  template <typename T>
  void SetValue(
      const std::string& section, const std::string& value_name,
      const T& value) {
    GetOrCreateSection(section).SetValue(value_name, value);
  }

  /**
   * @brief Rename a section.
   *
   * For example, call RenameSection("foo", "main") after reading an INI
   * where [foo] is an alias to [main].  If to already exists,
   * nothing happens.
   * @param from the section to rename.
   * @param to the new section name.
   * @return its success or failure. */
  bool RenameSection(const std::string& from, const std::string& to);

  /**
   * @brief Move sections and entries from `from` into `*this` when they do not
   * already exist in `*this`. Existing entries in `*this` are preserved.
   * `from` is cleared. */
  void MergeUnder(IniFile&& from);

 private:
  SectionMap sections_;
  std::string path_;

  mutable std::string error_;
};

#endif

/**
 * @file
 * @author Adam Clauss, Chris Danford (c) 2001-2004
 * @section LICENSE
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
