#include "NotesLoader.h"

#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "NotesLoaderDWI.h"
#include "NotesLoaderSM.h"
#include "NotesLoaderSMA.h"
#include "NotesLoaderSSC.h"
#include "RageUtil.h"
#include "StdString.h"

void NotesLoader::GetMainAndSubTitlesFromFullTitle(
    const std::string& full_title, std::string& main_title_out,
    std::string& sub_title_out) {
  struct LeftSeparator {
    std::string_view text;
    bool keep_opening_character;
  };
  static constexpr LeftSeparator kLeftSeps[] = {
      {"\t", false}, {" -", false}, {" ~", true}, {" (", true}, {" [", true}};

  size_t begin_index = std::string::npos;
  const LeftSeparator* left_sep = nullptr;
  for (const auto& sep : kLeftSeps) {
    const size_t index = full_title.find(sep.text);
    if (index != std::string::npos &&
        (begin_index == std::string::npos || index < begin_index)) {
      begin_index = index;
      left_sep = &sep;
    }
  }
  if (left_sep == nullptr) {
    main_title_out = full_title;
    sub_title_out.clear();
    return;
  }

  main_title_out = Left(full_title, static_cast<int>(begin_index));
  size_t subtitle_start = begin_index + left_sep->text.size();
  if (left_sep->keep_opening_character) {
    --subtitle_start;
  }
  sub_title_out = full_title.substr(subtitle_start);
  if (!left_sep->keep_opening_character) {
    TrimLeft(sub_title_out);
  }
}

bool NotesLoader::LoadFromDir(
    const std::string& path, Song& out,
    std::set<std::string>& blacklisted_images, bool load_autosave) {
  std::vector<std::string> list;

  blacklisted_images.clear();
  SSCLoader loader_ssc;
  loader_ssc.GetApplicableFiles(path, list, load_autosave);
  if (!list.empty()) {
    if (!loader_ssc.LoadFromDir(path, out, load_autosave)) {
      return false;
    }
    return true;
  }
  SMALoader loader_sma;
  loader_sma.GetApplicableFiles(path, list);
  if (!list.empty()) {
    return loader_sma.LoadFromDir(path, out);
  }
  SMLoader loader_sm;
  loader_sm.GetApplicableFiles(path, list);
  if (!list.empty()) {
    return loader_sm.LoadFromDir(path, out);
  }
  DWILoader::GetApplicableFiles(path, list);
  if (!list.empty()) {
    return DWILoader::LoadFromDir(path, out, blacklisted_images);
  }
  return false;
}

/*
 * (c) 2001-2004,2007 Chris Danford, Glenn Maynard, Steve Checkoway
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
