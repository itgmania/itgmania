#include "RageSurface_Load.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

#include "RageFile.h"
#include "RageLog.h"
#include "RageSurface.h"
#include "RageUtil.h"
#include "RageUtil/Endian.h"
#include "StdString.h"
#include "stb_image.h"

namespace {
enum class ImageFormat {
  BMP,
  GIF,
  JPEG,
  PNG,
};

const char* GetFormatName(ImageFormat format) {
  switch (format) {
    case ImageFormat::BMP:
      return "BMP";
    case ImageFormat::GIF:
      return "GIF";
    case ImageFormat::JPEG:
      return "JPEG";
    case ImageFormat::PNG:
      return "PNG";
  }
  return "image";
}

const char* GetFormatExtension(ImageFormat format) {
  switch (format) {
    case ImageFormat::BMP:
      return "bmp";
    case ImageFormat::GIF:
      return "gif";
    case ImageFormat::JPEG:
      return "jpg";
    case ImageFormat::PNG:
      return "png";
  }
  return "";
}

bool ExtensionMatchesFormat(const std::string& ext, ImageFormat format) {
  switch (format) {
    case ImageFormat::BMP:
      return EqualsNoCase(ext, "bmp");
    case ImageFormat::GIF:
      return EqualsNoCase(ext, "gif");
    case ImageFormat::JPEG:
      return EqualsNoCase(ext, "jpg") || EqualsNoCase(ext, "jpeg");
    case ImageFormat::PNG:
      return EqualsNoCase(ext, "png");
  }
  return false;
}

std::optional<ImageFormat> DetectFormat(
    const unsigned char* header, int bytes_read) {
  static const unsigned char kPngSignature[8] = {0x89, 'P',  'N',  'G',
                                                 0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes_read >= 8 && !std::memcmp(header, kPngSignature, 8)) {
    return ImageFormat::PNG;
  }
  if (bytes_read >= 3 && header[0] == 0xFF && header[1] == 0xD8 &&
      header[2] == 0xFF) {
    return ImageFormat::JPEG;
  }
  if (bytes_read >= 6 && (!std::memcmp(header, "GIF87a", 6) ||
                          !std::memcmp(header, "GIF89a", 6))) {
    return ImageFormat::GIF;
  }
  if (bytes_read >= 2 && header[0] == 'B' && header[1] == 'M') {
    return ImageFormat::BMP;
  }
  return std::nullopt;
}

struct StbIoState {
  RageFile* file_;
  bool io_failed_;
};

int StbRead(void* user, char* data, int size) {
  StbIoState* state = static_cast<StbIoState*>(user);
  const int got = state->file_->Read(data, static_cast<size_t>(size));
  if (got == -1) {
    state->io_failed_ = true;
    return 0;
  }
  return got;
}

void StbSkip(void* user, int size) {
  StbIoState* state = static_cast<StbIoState*>(user);
  if (size == 0) {
    return;
  }

  const int pos = state->file_->Tell();
  if (pos == -1) {
    state->io_failed_ = true;
    return;
  }

  const int target = pos + size;
  const int ret = state->file_->Seek(target);
  if (ret != target) {
    state->io_failed_ = true;
  }
}

int StbEof(void* user) {
  StbIoState* state = static_cast<StbIoState*>(user);
  return state->io_failed_ || state->file_->AtEOF();
}

const stbi_io_callbacks kStbCallbacks = {StbRead, StbSkip, StbEof};

RageSurface* CreateHeaderOnlySurface(int width, int height) {
  return CreateSurfaceFrom(width, height, 32, 0, 0, 0, 0, nullptr, width * 4);
}

void InitializeGrayscalePalette(RageSurface* img) {
  for (int i = 0; i < 256; ++i) {
    RageSurfaceColor color;
    color.r_ = static_cast<uint8_t>(i);
    color.g_ = static_cast<uint8_t>(i);
    color.b_ = static_cast<uint8_t>(i);
    color.a_ = 0xFF;
    img->fmt_.palette_->colors_[i] = color;
  }
}

RageSurface* CreateSurfaceFromStbPixels(
    const stbi_uc* pixels, int width, int height, int channels) {
  RageSurface* img = nullptr;

  switch (channels) {
    case 1:
      img = CreateSurface(width, height, 8, 0, 0, 0, 0);
      InitializeGrayscalePalette(img);
      break;
    case 2:
      img = CreateSurface(
          width, height, 32, Swap32BE(0xFF000000), Swap32BE(0x00FF0000),
          Swap32BE(0x0000FF00), Swap32BE(0x000000FF));
      break;
    case 3:
      img = CreateSurface(
          width, height, 24, Swap24BE(0xFF0000), Swap24BE(0x00FF00),
          Swap24BE(0x0000FF), 0);
      break;
    case 4:
      img = CreateSurface(
          width, height, 32, Swap32BE(0xFF000000), Swap32BE(0x00FF0000),
          Swap32BE(0x0000FF00), Swap32BE(0x000000FF));
      break;
    default:
      return nullptr;
  }

  if (channels == 2) {
    for (int y = 0; y < height; ++y) {
      const stbi_uc* src = pixels + static_cast<size_t>(y) * width * 2;
      uint8_t* dst = img->pixels_ + static_cast<size_t>(y) * img->pitch_;
      for (int x = 0; x < width; ++x) {
        const uint8_t gray = src[x * 2 + 0];
        dst[x * 4 + 0] = gray;
        dst[x * 4 + 1] = gray;
        dst[x * 4 + 2] = gray;
        dst[x * 4 + 3] = src[x * 2 + 1];
      }
    }
    return img;
  }

  const size_t row_bytes = static_cast<size_t>(width) * channels;
  for (int y = 0; y < height; ++y) {
    std::memcpy(
        img->pixels_ + static_cast<size_t>(y) * img->pitch_,
        pixels + static_cast<size_t>(y) * row_bytes, row_bytes);
  }

  return img;
}

std::string GetLoadError(
    const StbIoState& state, RageFile& file, ImageFormat format) {
  if (state.io_failed_) {
    const std::string file_error = file.GetError();
    if (!file_error.empty()) {
      return file_error;
    }
  }

  const char* reason = stbi_failure_reason();
  if (reason != nullptr && reason[0] != 0) {
    return ssprintf("Error loading %s: %s", GetFormatName(format), reason);
  }

  return ssprintf("Error loading %s", GetFormatName(format));
}
}  // namespace

RageSurface* RageSurfaceUtils::LoadFile(
    const std::string& path, std::string& error, bool header_only) {
  RageFile file;
  if (!file.Open(path)) {
    error = file.GetError();
    return nullptr;
  }

  unsigned char header[8] = {};
  const int got = file.Read(header, sizeof(header));
  if (got == -1) {
    error = file.GetError();
    return nullptr;
  }

  const std::optional<ImageFormat> format = DetectFormat(header, got);
  if (!format.has_value()) {
    error = "Unknown file format";
    return nullptr;
  }

  file.ClearError();
  const int seek_ret = file.Seek(0);
  if (seek_ret == -1) {
    error = file.GetError();
    return nullptr;
  }
  if (seek_ret != 0) {
    error = "Unexpected seek failure";
    return nullptr;
  }

  StbIoState state{&file, false};
  int width = 0;
  int height = 0;
  int channels = 0;

  RageSurface* ret = nullptr;
  if (header_only) {
    if (!stbi_info_from_callbacks(
            &kStbCallbacks, &state, &width, &height, &channels)) {
      error = GetLoadError(state, file, *format);
      return nullptr;
    }
    ret = CreateHeaderOnlySurface(width, height);
  } else {
    stbi_uc* pixels = stbi_load_from_callbacks(
        &kStbCallbacks, &state, &width, &height, &channels, 0);
    if (pixels == nullptr) {
      error = GetLoadError(state, file, *format);
      return nullptr;
    }

    ret = CreateSurfaceFromStbPixels(pixels, width, height, channels);
    stbi_image_free(pixels);

    if (ret == nullptr) {
      error = ssprintf(
          "Unsupported %s channel count %i", GetFormatName(*format), channels);
      return nullptr;
    }
  }

  const std::string ext = GetExtension(path);
  if (!ExtensionMatchesFormat(ext, *format)) {
    LOG->UserLog(
        "Graphic file", path, "is really %s", GetFormatExtension(*format));
  }

  return ret;
}

/*
 * (c) 2004 Glenn Maynard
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
