#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

#include "GameConstantsAndTypes.h"
#include "NoteData.h"
#include "NoteTypes.h"
#include "NotesLoaderSSC.h"
#include "NotesWriterSSC.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "Song.h"
#include "Steps.h"

namespace {

const char* kTestDir = "/steps_note_data_test/";

std::string TestPath(const std::string& name) {
  return std::string(kTestDir) + name;
}

bool WriteTextFile(const std::string& path, const std::string& data) {
  RageFile file;
  if (!file.Open(path, RageFile::WRITE)) {
    return false;
  }
  const bool ok = file.Write(data) == static_cast<int>(data.size());
  file.Close();
  return ok;
}

class StepsNoteDataTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    FILEMAN->FlushDirCache(kTestDir);
    FILEMAN->DeleteRecursive(kTestDir);
    FILEMAN->CreateDir(kTestDir);
    FILEMAN->FlushDirCache(kTestDir);
  }

  static void TearDownTestSuite() {
    FILEMAN->FlushDirCache(kTestDir);
    FILEMAN->DeleteRecursive(kTestDir);
  }
};

TEST_F(StepsNoteDataTest, OverwriteSSCPreservesDiskBackedAndUnknownStyleSteps) {
  const std::string path = TestPath("overwrite.ssc");
  const std::string kKnownNotes = "1000\r\n0100\r\n0010\r\n0001";
  const std::string kUnknownNotes = "10000\r\n01000\r\n00100\r\n00010";
  const std::string ssc =
      "#VERSION:0.83;\n"
      "#TITLE:Overwrite SSC;\n"
      "#BPMS:0.000=120.000;\n"
      "#NOTEDATA:;\n"
      "#CHARTNAME:Known Name;\n"
      "#STEPSTYPE:dance-single;\n"
      "#DESCRIPTION:Known Chart;\n"
      "#DIFFICULTY:Challenge;\n"
      "#METER:10;\n"
      "#CREDIT:Author;\n"
      "#NOTES:\n" +
      kKnownNotes +
      "\n;\n"
      "#NOTEDATA:;\n"
      "#CHARTNAME:Future Name;\n"
      "#STEPSTYPE:future-single;\n"
      "#DESCRIPTION:Future Chart;\n"
      "#DIFFICULTY:Hard;\n"
      "#METER:7;\n"
      "#CREDIT:Future Author;\n"
      "#NOTES:\n" +
      kUnknownNotes + "\n;\n";
  ASSERT_TRUE(WriteTextFile(path, ssc));

  Song song;
  SSCLoader loader;
  ASSERT_TRUE(loader.LoadFromSimfile(path, song));
  ASSERT_EQ(song.GetAllSteps().size(), 1u);
  ASSERT_EQ(song.GetUnknownStyleSteps().size(), 1u);

  Steps* known = song.GetAllSteps()[0];
  Steps* unknown = song.GetUnknownStyleSteps()[0].get();
  // LoadFromSimfile() leaves note_data_sm_ populated transiently for stats
  // calculation; release it (as Song::LoadFromSongDir() does) so Write() must
  // read note data back from disk before truncating path.
  known->ReleaseDiskBackedNoteData();
  unknown->ReleaseDiskBackedNoteData();

  std::vector<Steps*> steps_to_save = {known, unknown};
  ASSERT_TRUE(NotesWriterSSC::Write(path, song, steps_to_save));

  std::string known_out;
  known->GetSMNoteData(known_out);
  EXPECT_EQ(known_out, kKnownNotes);

  std::string unknown_out;
  unknown->GetSMNoteData(unknown_out);
  EXPECT_EQ(unknown_out, kUnknownNotes);

  std::optional<std::string> reloaded_known =
      loader.LoadNoteDataFromSimfile(path, *known);
  ASSERT_TRUE(reloaded_known.has_value());
  EXPECT_EQ(*reloaded_known, kKnownNotes);

  std::optional<std::string> reloaded_unknown =
      loader.LoadNoteDataFromSimfile(path, *unknown);
  ASSERT_TRUE(reloaded_unknown.has_value());
  EXPECT_EQ(*reloaded_unknown, kUnknownNotes);
}

TEST_F(StepsNoteDataTest, EmptyNotesTagClearsNoteData) {
  const std::string path = TestPath("empty_notes.ssc");
  const std::string ssc =
      "#VERSION:0.83;\n"
      "#TITLE:Empty Notes;\n"
      "#BPMS:0.000=120.000;\n"
      "#NOTEDATA:;\n"
      "#STEPSTYPE:dance-single;\n"
      "#DESCRIPTION:Empty;\n"
      "#DIFFICULTY:Easy;\n"
      "#METER:1;\n"
      "#NOTES:;\n";
  ASSERT_TRUE(WriteTextFile(path, ssc));

  Song song;
  SSCLoader loader;
  ASSERT_TRUE(loader.LoadFromSimfile(path, song));
  ASSERT_EQ(song.GetAllSteps().size(), 1u);

  Steps* steps = song.GetAllSteps()[0];
  steps->ReleaseDiskBackedNoteData();

  std::optional<std::string> sm = loader.LoadNoteDataFromSimfile(path, *steps);
  ASSERT_TRUE(sm.has_value());
  EXPECT_TRUE(sm->empty());

  NoteData nd;
  nd.SetNumTracks(4);
  nd.SetTapNote(0, 0, tap_original_tap);
  ASSERT_FALSE(nd.IsEmpty());

  steps->GetNoteData(nd);
  EXPECT_EQ(nd.GetNumTracks(), 4);
  EXPECT_TRUE(nd.IsEmpty());
}

TEST_F(StepsNoteDataTest, ProfileEditRetainsNoteDataAfterRelease) {
  Song song;
  std::unique_ptr<Steps> owned_steps = song.CreateSteps();
  Steps* steps = owned_steps.get();
  steps->steps_type_ = StepsType_dance_single;
  steps->SetLoadedFromProfile(ProfileSlot_Player1);
  steps->SetFilename(TestPath("nonexistent.edit"));
  const std::string kEditNotes = "1000\n0000\n0000\n0001";
  steps->SetSMNoteData(kEditNotes);
  song.AddSteps(std::move(owned_steps));

  steps->ReleaseDiskBackedNoteData();

  std::string out;
  steps->GetSMNoteData(out);
  EXPECT_EQ(out, kEditNotes);
}

}  // namespace
