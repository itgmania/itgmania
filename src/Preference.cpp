#include "Preference.h"

#include <string>

#include "LuaManager.h"
#include "MessageManager.h"
#include "RageLog.h"
#include "StdString.h"
#include "SubscriptionManager.h"
#include "global.h"

static SubscriptionManager<IPreference> subscribers;

IPreference::IPreference(const std::string& name, PreferenceType type)
    : name_(name),
      do_not_write_(type == PreferenceType::Deprecated),
      immutable_(type == PreferenceType::Immutable) {
  subscribers.Subscribe(this);
}

IPreference::~IPreference() { subscribers.Unsubscribe(this); }

IPreference* IPreference::GetPreferenceByName(const std::string& name) {
  for (IPreference* p : *subscribers.subscribers_) {
    if (!CompareNoCase(p->GetName(), name)) {
      return p;
    }
  }

  return nullptr;
}

std::vector<IPreference*> IPreference::GetAllPreferences() {
  const std::set<IPreference*>& preferences = m_Subscribers.Get();
  return std::vector<IPreference*>(preferences.begin(), preferences.end());
}

void IPreference::LoadAllDefaults() {
  for (IPreference* p : *subscribers.subscribers_) {
    p->LoadDefault();
  }
}

void IPreference::ReadAllPrefsFromSection(
    const IniFile::Section* section, bool is_static) {
  ASSERT(section != nullptr);
  for (IPreference* p : *subscribers.subscribers_) {
    p->ReadFrom(section, is_static);
  }
}

void IPreference::SavePrefsToSection(IniFile::Section* section) {
  for (IPreference* p : *subscribers.subscribers_) {
    p->WriteTo(section);
  }
}

void IPreference::ReadAllDefaultsFromSection(const IniFile::Section* section) {
  if (section == nullptr) {
    return;
  }
  for (IPreference* p : *subscribers.subscribers_) {
    p->ReadDefaultFrom(section);
  }
}

void IPreference::PushValue(lua_State* L) const {
  if (LOG) {
    LOG->Trace(
        "The preference value \"%s\" is of a type not supported by Lua",
        name_.c_str());
  }

  lua_pushnil(L);
}

void IPreference::SetFromStack(lua_State* L) {
  if (LOG) {
    LOG->Trace(
        "The preference value \"%s\" is of a type not supported by Lua",
        name_.c_str());
  }

  lua_pop(L, 1);
}

void IPreference::ReadFrom(const IniFile::Section* section, bool is_static) {
  std::string val;
  if (section->GetValue(name_, val)) {
    FromString(val);
    if (is_static) {
      do_not_write_ = true;
    }
  }
}

void IPreference::WriteTo(IniFile::Section* section) const {
  if (do_not_write_) {
    return;
  }

  section->SetValue(name_, ToString());
}

/* Load our value from the section, and make it the new default. */
void IPreference::ReadDefaultFrom(const IniFile::Section* section) {
  std::string val;
  if (!section->GetValue(name_, val)) {
    return;
  }
  SetDefaultFromString(val);
}

void BroadcastPreferenceChanged(const std::string& preference_name) {
  if (MESSAGEMAN) {
    MESSAGEMAN->Broadcast(preference_name + "Changed");
  }
}

/*
 * (c) 2001-2004 Chris Danford, Chris Gomez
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
