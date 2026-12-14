#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "IniFile.h"
#include "RageFileDriverMemory.h"

namespace {

bool ReadFromString(IniFile& ini, const std::string& content) {
  RageFileObjMem mem;
  mem.Write(content);
  mem.Seek(0);
  return ini.ReadFile(mem);
}

std::string WriteToString(const IniFile& ini) {
  RageFileObjMem mem;
  EXPECT_TRUE(ini.WriteFile(mem));
  return mem.GetString();
}

}  // namespace

TEST(IniFileTest, ReadBasicTypesAndComments) {
  IniFile ini;
  ASSERT_TRUE(ReadFromString(
      ini,
      "\xEF\xBB\xBF; semicolon comment\n"
      "# hash comment\n"
      "// cpp comment\n"
      "-- lua comment\n"
      "OrphanKey=ignored\n"
      "\n"
      "[SectionA]\n"
      "  TrimmedKey  =value with spaces \n"
      "IntVal=-42\n"
      "DupKey=first\n"
      "DupKey=second\n"
      "FloatVal=3.5\n"
      "BoolTrue=1\n"
      "BoolTwo=2\n"
      "BoolNeg=-1\n"
      "BoolFalse=0\n"
      "BoolWord=true\n"
      "BoolEmpty=\n"
      "UnsignedDec=4000000000\n"
      "UnsignedHex=0x10\n"
      "Multi=foo\\\n"
      "bar\\\n"
      "baz\n"
      "/SlashKey=ok\n"
      "-DashKey=ok2\n"
      "[UnclosedBracket=val\n"
      "EqInVal=a=b=c\n"
      "EmptyVal=\n"
      "=empty_key_ignored\n"
      "   =whitespace_key_ignored\n"
      "LineWithoutEquals\n"
      "AfterBadLine=still_parsed\n"
      "\n"
      "[EmptySection]\n"
      "\n"
      "[SectionA]\n"
      "IntVal=99\n"));

  std::string str;
  ASSERT_TRUE(ini.GetValue("SectionA", "TrimmedKey", str));
  EXPECT_EQ(str, "value with spaces ");

  int i = 0;
  ASSERT_TRUE(ini.GetValue("SectionA", "IntVal", i));
  EXPECT_EQ(i, 99);

  ASSERT_TRUE(ini.GetValue("SectionA", "DupKey", str));
  EXPECT_EQ(str, "second");

  float f = 0.0f;
  ASSERT_TRUE(ini.GetValue("SectionA", "FloatVal", f));
  EXPECT_FLOAT_EQ(f, 3.5f);

  bool b = false;
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolTrue", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolTwo", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolNeg", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolFalse", b));
  EXPECT_FALSE(b);
  b = true;
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolWord", b));
  EXPECT_FALSE(b);
  b = true;
  ASSERT_TRUE(ini.GetValue("SectionA", "BoolEmpty", b));
  EXPECT_FALSE(b);

  unsigned u = 0;
  ASSERT_TRUE(ini.GetValue("SectionA", "UnsignedDec", u));
  EXPECT_EQ(u, 4000000000u);
  ASSERT_TRUE(ini.GetValue("SectionA", "UnsignedHex", u));
  EXPECT_EQ(u, 16u);

  ASSERT_TRUE(ini.GetValue("SectionA", "Multi", str));
  EXPECT_EQ(str, "foobarbaz");

  ASSERT_TRUE(ini.GetValue("SectionA", "/SlashKey", str));
  EXPECT_EQ(str, "ok");

  ASSERT_TRUE(ini.GetValue("SectionA", "-DashKey", str));
  EXPECT_EQ(str, "ok2");

  ASSERT_TRUE(ini.GetValue("SectionA", "[UnclosedBracket", str));
  EXPECT_EQ(str, "val");

  ASSERT_TRUE(ini.GetValue("SectionA", "EqInVal", str));
  EXPECT_EQ(str, "a=b=c");

  str = "sentinel";
  ASSERT_TRUE(ini.GetValue("SectionA", "EmptyVal", str));
  EXPECT_EQ(str, "");

  ASSERT_TRUE(ini.GetValue("SectionA", "AfterBadLine", str));
  EXPECT_EQ(str, "still_parsed");

  EXPECT_FALSE(ini.GetValue("SectionA", "", str));

  const IniFile::Section* empty_sec = ini.GetSection("EmptySection");
  ASSERT_NE(empty_sec, nullptr);
  EXPECT_TRUE(empty_sec->empty());
}

TEST(IniFileTest, MissingGetValueLeavesOutputUnmodified) {
  IniFile ini;
  ini.SetValue("Present", "Key", "val");

  std::string s = "keep";
  int i = 123;
  float f = 4.5f;
  bool b = true;
  unsigned u = 77u;

  EXPECT_FALSE(ini.GetValue("Missing", "Key", s));
  EXPECT_FALSE(ini.GetValue("Missing", "Key", i));
  EXPECT_FALSE(ini.GetValue("Missing", "Key", f));
  EXPECT_FALSE(ini.GetValue("Missing", "Key", b));
  EXPECT_FALSE(ini.GetValue("Missing", "Key", u));

  EXPECT_FALSE(ini.GetValue("Present", "MissingKey", s));
  EXPECT_FALSE(ini.GetValue("Present", "MissingKey", i));
  EXPECT_FALSE(ini.GetValue("Present", "MissingKey", f));
  EXPECT_FALSE(ini.GetValue("Present", "MissingKey", b));
  EXPECT_FALSE(ini.GetValue("Present", "MissingKey", u));

  EXPECT_EQ(s, "keep");
  EXPECT_EQ(i, 123);
  EXPECT_FLOAT_EQ(f, 4.5f);
  EXPECT_TRUE(b);
  EXPECT_EQ(u, 77u);
}

TEST(IniFileTest, SetValueTypesAndRoundTrip) {
  IniFile ini;
  char mutable_buf[] = "mutable";
  ini.SetValue("Types", "Str", std::string("hello"));
  ini.SetValue("Types", "CStr", "literal");
  ini.SetValue("Types", "MutCStr", mutable_buf);
  ini.SetValue("Types", "Int", -7);
  ini.SetValue("Types", "Float", 1.25f);
  ini.SetValue("Types", "BoolT", true);
  ini.SetValue("Types", "BoolF", false);
  ini.SetValue("Types", "Uint", 4000000000u);
  ini.GetOrCreateSection("Empty");

  const std::string serialized = WriteToString(ini);

  IniFile roundtrip;
  ASSERT_TRUE(ReadFromString(roundtrip, serialized));

  std::string s;
  ASSERT_TRUE(roundtrip.GetValue("Types", "Str", s));
  EXPECT_EQ(s, "hello");
  ASSERT_TRUE(roundtrip.GetValue("Types", "CStr", s));
  EXPECT_EQ(s, "literal");
  ASSERT_TRUE(roundtrip.GetValue("Types", "MutCStr", s));
  EXPECT_EQ(s, "mutable");

  int i = 0;
  ASSERT_TRUE(roundtrip.GetValue("Types", "Int", i));
  EXPECT_EQ(i, -7);

  float f = 0.0f;
  ASSERT_TRUE(roundtrip.GetValue("Types", "Float", f));
  EXPECT_FLOAT_EQ(f, 1.25f);

  bool b = false;
  ASSERT_TRUE(roundtrip.GetValue("Types", "BoolT", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(roundtrip.GetValue("Types", "BoolF", b));
  EXPECT_FALSE(b);

  unsigned u = 0;
  ASSERT_TRUE(roundtrip.GetValue("Types", "Uint", u));
  EXPECT_EQ(u, 4000000000u);

  const IniFile::Section* empty_sec = roundtrip.GetSection("Empty");
  ASSERT_NE(empty_sec, nullptr);
  EXPECT_TRUE(empty_sec->empty());
}

TEST(IniFileTest, WriteFileFormatAndOrdering) {
  IniFile ini;
  ini.SetValue("B", "z", "1");
  ini.SetValue("B", "a", "2");
  ini.SetValue("A", "k", "v");

  EXPECT_EQ(
      WriteToString(ini),
      "[A]\r\n"
      "k=v\r\n"
      "\r\n"
      "[B]\r\n"
      "a=2\r\n"
      "z=1\r\n"
      "\r\n");
}

TEST(IniFileTest, SectionLowerBoundPrefixIteration) {
  IniFile ini;
  ini.SetValue("S", "Alpha", "1");
  ini.SetValue("S", "PrefixA", "2");
  ini.SetValue("S", "PrefixB", "3");
  ini.SetValue("S", "Zeta", "4");

  const IniFile::Section* sec = ini.GetSection("S");
  ASSERT_NE(sec, nullptr);

  const std::string prefix = "Prefix";
  std::vector<std::string> matches;
  for (auto it = sec->lower_bound(prefix); it != sec->end(); ++it) {
    if (it->first.compare(0, prefix.size(), prefix) != 0) {
      break;
    }
    matches.push_back(it->first);
  }
  EXPECT_EQ(matches, (std::vector<std::string>{"PrefixA", "PrefixB"}));
}

TEST(IniFileTest, RenameAndClear) {
  IniFile ini;
  ini.SetValue("Old", "A", "1");
  ini.SetValue("Keep", "B", "2");

  EXPECT_FALSE(ini.RenameSection("Old", "Old"));
  EXPECT_NE(ini.GetSection("Old"), nullptr);
  EXPECT_FALSE(ini.RenameSection("Old", "Keep"));
  EXPECT_NE(ini.GetSection("Old"), nullptr);
  EXPECT_TRUE(ini.RenameSection("Old", "New"));
  EXPECT_EQ(ini.GetSection("Old"), nullptr);

  std::string val;
  ASSERT_TRUE(ini.GetValue("New", "A", val));
  EXPECT_EQ(val, "1");

  EXPECT_FALSE(ini.RenameSection("DoesNotExist", "Other"));

  ini.Clear();
  EXPECT_TRUE(ini.GetSections().empty());
}

TEST(IniFileTest, MergeUnderPreservesExistingValues) {
  IniFile derived;
  derived.SetValue("Common", "Override", "derived");
  derived.SetValue("DerivedOnly", "Key", "val");
  derived.GetOrCreateSection("EmptyInDerived");
  derived.SetValue("EmptyInFallback", "Key", "keep");

  IniFile fallback;
  fallback.SetValue("Common", "Override", "fallback");
  fallback.SetValue("Common", "Inherited", "from_fallback");
  fallback.SetValue("FallbackOnly", "Key", "fb_val");
  fallback.SetValue("EmptyInDerived", "Filled", "from_fb");
  fallback.GetOrCreateSection("EmptyInFallback");

  derived.MergeUnder(std::move(fallback));
  EXPECT_TRUE(fallback.GetSections().empty());

  std::string val;
  ASSERT_TRUE(derived.GetValue("Common", "Override", val));
  EXPECT_EQ(val, "derived");
  ASSERT_TRUE(derived.GetValue("Common", "Inherited", val));
  EXPECT_EQ(val, "from_fallback");
  ASSERT_TRUE(derived.GetValue("DerivedOnly", "Key", val));
  EXPECT_EQ(val, "val");
  ASSERT_TRUE(derived.GetValue("FallbackOnly", "Key", val));
  EXPECT_EQ(val, "fb_val");
  ASSERT_TRUE(derived.GetValue("EmptyInDerived", "Filled", val));
  EXPECT_EQ(val, "from_fb");
  ASSERT_TRUE(derived.GetValue("EmptyInFallback", "Key", val));
  EXPECT_EQ(val, "keep");

  // Self-merge is a safe no-op.
  derived.MergeUnder(std::move(derived));
  ASSERT_TRUE(derived.GetValue("Common", "Override", val));
  EXPECT_EQ(val, "derived");
}

TEST(IniFileTest, ReadFileOverlaysExistingData) {
  IniFile ini;
  ASSERT_TRUE(ReadFromString(ini, "[S]\nA=1\nB=2\n"));
  ASSERT_TRUE(ReadFromString(ini, "[S]\nB=override\nC=3\n"));

  std::string val;
  ASSERT_TRUE(ini.GetValue("S", "A", val));
  EXPECT_EQ(val, "1");
  ASSERT_TRUE(ini.GetValue("S", "B", val));
  EXPECT_EQ(val, "override");
  ASSERT_TRUE(ini.GetValue("S", "C", val));
  EXPECT_EQ(val, "3");
}
