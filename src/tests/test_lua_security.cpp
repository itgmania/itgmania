#include <gtest/gtest.h>

#include <string>

#include "LuaManager.h"
#include "RageFile.h"
#include "RageFileManager.h"

namespace {

const char* kTestDir = "/unit_test_lua_security/";

void RemoveTestDir() {
  FILEMAN->FlushDirCache(kTestDir);
  FILEMAN->DeleteRecursive(kTestDir);
}

bool RunTestScript(Lua* L, const char* script, const char* name, int rets) {
  std::string error;
  return LuaHelpers::RunScript(L, script, name, error, 0, rets, false);
}

std::string MakeBytecodeChunk() {
  Lua* L = LUA->Get();
  std::string bytecode;
  const int load_status = luaL_loadstring(L, "return 42");
  EXPECT_EQ(load_status, 0);
  lua_getglobal(L, "string");
  lua_getfield(L, -1, "dump");
  lua_remove(L, -2);
  lua_insert(L, -2);
  const int call_status = lua_pcall(L, 1, 1, 0);
  EXPECT_EQ(call_status, 0);
  if (call_status == 0) {
    size_t len = 0;
    const char* data = lua_tolstring(L, -1, &len);
    if (data != nullptr) {
      bytecode.assign(data, len);
    }
  }
  lua_pop(L, 1);
  LUA->Release(L);
  return bytecode;
}

class LuaSecurityTest : public ::testing::Test {
 protected:
  void SetUp() override { RemoveTestDir(); }
  void TearDown() override { RemoveTestDir(); }
};

TEST_F(LuaSecurityTest, LoadScriptRejectsBinaryChunks) {
  const std::string bytecode = MakeBytecodeChunk();
  ASSERT_FALSE(bytecode.empty());
  ASSERT_EQ(bytecode[0], LUA_SIGNATURE[0]);

  Lua* L = LUA->Get();
  std::string error;
  EXPECT_FALSE(LuaHelpers::LoadScript(L, bytecode, "bytecode", error));
  EXPECT_EQ(error, "cannot load binary chunk");

  error.clear();
  EXPECT_FALSE(
      LuaHelpers::LoadScript(L, std::string("\033LuaQ", 5), "raw", error));
  EXPECT_EQ(error, "cannot load binary chunk");

  error.clear();
  EXPECT_TRUE(LuaHelpers::LoadScript(L, "return 1 + 2", "text", error));
  lua_pop(L, 1);
  LUA->Release(L);
}

TEST_F(LuaSecurityTest, LoadStringRejectsBinaryChunks) {
  const std::string bytecode = MakeBytecodeChunk();
  ASSERT_FALSE(bytecode.empty());

  Lua* L = LUA->Get();
  lua_getglobal(L, "loadstring");
  ASSERT_TRUE(lua_isfunction(L, -1));
  lua_pushlstring(L, bytecode.data(), bytecode.size());
  ASSERT_EQ(lua_pcall(L, 1, 2, 0), 0);
  EXPECT_TRUE(lua_isnil(L, -2));
  EXPECT_STREQ(lua_tostring(L, -1), "cannot load binary chunk");
  lua_pop(L, 2);

  lua_getglobal(L, "loadstring");
  lua_pushstring(L, "return 2 + 2");
  ASSERT_EQ(lua_pcall(L, 1, 1, 0), 0);
  ASSERT_TRUE(lua_isfunction(L, -1));
  ASSERT_EQ(lua_pcall(L, 0, 1, 0), 0);
  EXPECT_EQ(lua_tointeger(L, -1), 4);
  lua_pop(L, 1);
  LUA->Release(L);
}

TEST_F(LuaSecurityTest, LoadRejectsBinaryChunksAndSupportsTextReaders) {
  const std::string bytecode = MakeBytecodeChunk();
  ASSERT_FALSE(bytecode.empty());

  Lua* L = LUA->Get();

  // Binary chunk returned directly from reader.
  lua_pushlstring(L, bytecode.data(), bytecode.size());
  lua_setglobal(L, "__test_bin_chunk");
  const char* binary_script =
      "local done = false\n"
      "return load(function()\n"
      "  if done then return nil end\n"
      "  done = true\n"
      "  return __test_bin_chunk\n"
      "end)";
  ASSERT_TRUE(RunTestScript(L, binary_script, "load_binary_test", 2));
  EXPECT_TRUE(lua_isnil(L, -2));
  EXPECT_STREQ(lua_tostring(L, -1), "cannot load binary chunk");
  lua_pop(L, 2);

  // Empty chunk followed by binary chunk must still be rejected.
  const char* empty_then_binary =
      "local step = 0\n"
      "return load(function()\n"
      "  step = step + 1\n"
      "  if step == 1 then return '' end\n"
      "  if step == 2 then return __test_bin_chunk end\n"
      "  return nil\n"
      "end)";
  ASSERT_TRUE(RunTestScript(L, empty_then_binary, "load_empty_then_bin", 2));
  EXPECT_TRUE(lua_isnil(L, -2));
  EXPECT_STREQ(lua_tostring(L, -1), "cannot load binary chunk");
  lua_pop(L, 2);
  lua_pushnil(L);
  lua_setglobal(L, "__test_bin_chunk");

  // Multi-chunk text reader.
  const char* text_script =
      "local parts = {'ret', 'urn 6 ', '* 7'}\n"
      "local i = 0\n"
      "local fn, err = load(function()\n"
      "  i = i + 1\n"
      "  return parts[i]\n"
      "end)\n"
      "if not fn then return nil, err end\n"
      "return fn()";
  ASSERT_TRUE(RunTestScript(L, text_script, "load_text_test", 1));
  EXPECT_EQ(lua_tointeger(L, -1), 42);
  lua_pop(L, 1);

  // Empty reader succeeds and returns a no-op function.
  const char* empty_script =
      "local fn, err = load(function() return nil end)\n"
      "return type(fn), err";
  ASSERT_TRUE(RunTestScript(L, empty_script, "load_empty_test", 2));
  EXPECT_STREQ(lua_tostring(L, -2), "function");
  EXPECT_TRUE(lua_isnil(L, -1));
  lua_pop(L, 2);

  // Non-string reader value fails cleanly with an error message.
  const char* bad_reader = "return load(function() return {} end)";
  ASSERT_TRUE(RunTestScript(L, bad_reader, "load_bad_reader_test", 2));
  EXPECT_TRUE(lua_isnil(L, -2));
  EXPECT_NE(
      std::string(lua_tostring(L, -1)).find("reader function must return"),
      std::string::npos);
  lua_pop(L, 2);

  LUA->Release(L);
}

TEST_F(LuaSecurityTest, LoadFileRejectsBinaryChunksAndUsesLuaWrapper) {
  const std::string bytecode = MakeBytecodeChunk();
  ASSERT_FALSE(bytecode.empty());

  const std::string bytecode_path = std::string(kTestDir) + "bytecode.lua";
  const std::string text_path = std::string(kTestDir) + "ok.lua";
  {
    RageFile out;
    ASSERT_TRUE(out.Open(bytecode_path, RageFile::WRITE));
    ASSERT_EQ(
        out.Write(bytecode.data(), bytecode.size()),
        static_cast<int>(bytecode.size()));
    out.Close();
  }
  {
    RageFile out;
    ASSERT_TRUE(out.Open(text_path, RageFile::WRITE));
    const std::string src = "return 99";
    ASSERT_EQ(out.Write(src), static_cast<int>(src.size()));
    out.Close();
  }

  // Flush the directory cache before loadfile calls IsAFile: RageFile::Close
  // calls CacheFile before ~RageFileObjDirect renames the temp file into place.
  FILEMAN->FlushDirCache(kTestDir);

  Lua* L = LUA->Get();

  // Binary file rejected by VFS loadfile.
  lua_pushstring(L, bytecode_path.c_str());
  lua_setglobal(L, "__test_path");
  const char* load_bin = "return loadfile(__test_path)";
  ASSERT_TRUE(RunTestScript(L, load_bin, "loadfile_binary_test", 2));
  EXPECT_TRUE(lua_isnil(L, -2));
  EXPECT_STREQ(lua_tostring(L, -1), "cannot load binary chunk");
  lua_pop(L, 2);

  // Normal text file still loads and executes.
  lua_pushstring(L, text_path.c_str());
  lua_setglobal(L, "__test_path");
  const char* run_text = "return assert(loadfile(__test_path))()";
  ASSERT_TRUE(RunTestScript(L, run_text, "loadfile_text_test", 1));
  EXPECT_EQ(lua_tointeger(L, -1), 99);
  lua_pop(L, 1);

  lua_pushnil(L);
  lua_setglobal(L, "__test_path");

  // Confirm _fallback's Lua wrappers replaced the raw C fopen-based loaders.
  lua_getglobal(L, "loadfile");
  EXPECT_TRUE(lua_isfunction(L, -1));
  EXPECT_FALSE(lua_iscfunction(L, -1));
  lua_pop(L, 1);

  lua_getglobal(L, "dofile");
  EXPECT_TRUE(lua_isfunction(L, -1));
  EXPECT_FALSE(lua_iscfunction(L, -1));
  lua_pop(L, 1);

  LUA->Release(L);
}

}  // namespace
