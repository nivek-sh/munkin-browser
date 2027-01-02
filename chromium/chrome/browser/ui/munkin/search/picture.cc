// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/picture.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/containers/flat_set.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/thread_pool.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkSurfaceProps.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/clipboard/clipboard_buffer.h"
#include "ui/base/clipboard/clipboard_format_type.h"
#include "ui/base/clipboard/file_info.h"
#include "ui/base/data_transfer_policy/data_transfer_endpoint.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/size_f.h"

namespace munkin {

namespace {

using Callback = base::OnceCallback<void(PasteKind, std::optional<Picture>)>;

constexpr int kMaxSide = 1600;
constexpr int kMaxThumbnailSide = 320;
constexpr int kQuality = 90;
constexpr size_t kMaxFileSize = 50 * 1024 * 1024;

// Returns `bitmap` with its longest side no longer than `max_side`, and over
// white if it's transparent, because a JPEG can't be.
SkBitmap Shrink(const SkBitmap& bitmap, int max_side) {
  const int side = std::max(bitmap.width(), bitmap.height());
  SkBitmap small = bitmap;
  if (side > max_side) {
    gfx::SizeF size(bitmap.width(), bitmap.height());
    size.Scale(static_cast<float>(max_side) / side);
    gfx::Size rounded = gfx::ToRoundedSize(size);
    rounded.SetToMax(gfx::Size(1, 1));
    small = skia::ImageOperations::Resize(
        bitmap, skia::ImageOperations::RESIZE_LANCZOS3, rounded.width(),
        rounded.height());
  }
  SkBitmap result;
  if (small.drawsNothing() ||
      !result.tryAllocN32Pixels(small.width(), small.height(),
                                /*isOpaque=*/true)) {
    return SkBitmap();
  }
  SkCanvas canvas(result, SkSurfaceProps{});
  canvas.clear(SK_ColorWHITE);
  canvas.drawImage(small.asImage(), 0, 0);
  return result;
}

std::optional<Picture> Encode(const SkBitmap& bitmap) {
  const SkBitmap shrunk = Shrink(bitmap, kMaxSide);
  if (shrunk.drawsNothing()) {
    return std::nullopt;
  }
  const SkBitmap thumbnail = Shrink(shrunk, kMaxThumbnailSide);
  std::optional<std::vector<uint8_t>> jpeg =
      gfx::JPEGCodec::Encode(shrunk, kQuality);
  std::optional<std::vector<uint8_t>> thumbnail_jpeg =
      gfx::JPEGCodec::Encode(thumbnail, kQuality);
  if (!jpeg || !thumbnail_jpeg) {
    return std::nullopt;
  }
  Picture picture;
  picture.jpeg = *std::move(jpeg);
  picture.size = gfx::Size(shrunk.width(), shrunk.height());
  picture.thumbnail_jpeg = *std::move(thumbnail_jpeg);
  picture.thumbnail = gfx::ImageSkia::CreateFrom1xBitmap(thumbnail);
  // It was made in another thread.
  picture.thumbnail.MakeThreadSafe();
  return picture;
}

void OnEncoded(Callback callback, std::optional<Picture> picture) {
  const PasteKind kind = picture ? PasteKind::kPicture : PasteKind::kBroken;
  std::move(callback).Run(kind, std::move(picture));
}

void OnDecoded(Callback callback, const SkBitmap& bitmap) {
  if (bitmap.drawsNothing()) {
    std::move(callback).Run(PasteKind::kBroken, std::nullopt);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::TaskPriority::USER_BLOCKING},
      base::BindOnce(&Encode, bitmap),
      base::BindOnce(&OnEncoded, std::move(callback)));
}

// It may come from anywhere, so it's decoded in a process of its own.
void Decode(Callback callback, const std::vector<uint8_t>& bytes) {
  if (bytes.empty()) {
    std::move(callback).Run(PasteKind::kBroken, std::nullopt);
    return;
  }
  data_decoder::DecodeImageIsolated(
      bytes, data_decoder::mojom::ImageCodec::kDefault, /*shrink_to_fit=*/true,
      data_decoder::kDefaultMaxSizeInBytes,
      /*desired_image_frame_size=*/gfx::Size(),
      base::BindOnce(&OnDecoded, std::move(callback)));
}

void OnFilenames(Callback callback, std::vector<ui::FileInfo> files) {
  if (files.size() != 1) {
    std::move(callback).Run(PasteKind::kOther, std::nullopt);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
      base::BindOnce(
          [](const base::FilePath& path) {
            std::string content;
            return base::ReadFileToStringWithMaxSize(path, &content,
                                                     kMaxFileSize)
                       ? std::vector<uint8_t>(content.begin(), content.end())
                       : std::vector<uint8_t>();
          },
          files.front().path),
      base::BindOnce(&Decode, std::move(callback)));
}

void OnFormats(Callback callback,
               base::flat_set<ui::ClipboardFormatType> formats) {
  const ui::DataTransferEndpoint reader(ui::EndpointType::kDefault);
  ui::Clipboard* const clipboard = ui::Clipboard::GetForCurrentThread();
  if (formats.contains(ui::ClipboardFormatType::PlainTextType())) {
    std::move(callback).Run(PasteKind::kOther, std::nullopt);
  } else if (formats.contains(ui::ClipboardFormatType::PngType()) ||
             formats.contains(ui::ClipboardFormatType::BitmapType())) {
    clipboard->ReadPng(ui::ClipboardBuffer::kCopyPaste, reader,
                       base::BindOnce(&Decode, std::move(callback)));
  } else if (formats.contains(ui::ClipboardFormatType::FilenamesType())) {
    clipboard->ReadFilenames(ui::ClipboardBuffer::kCopyPaste, reader,
                             base::BindOnce(&OnFilenames, std::move(callback)));
  } else {
    std::move(callback).Run(PasteKind::kOther, std::nullopt);
  }
}

}  // namespace

Picture::Picture() = default;
Picture::Picture(Picture&&) = default;
Picture& Picture::operator=(Picture&&) = default;
Picture::~Picture() = default;

void ReadPictureToPaste(Callback callback) {
  ui::Clipboard::GetForCurrentThread()->GetAllAvailableFormats(
      ui::ClipboardBuffer::kCopyPaste,
      ui::DataTransferEndpoint(ui::EndpointType::kDefault),
      base::BindOnce(&OnFormats, std::move(callback)));
}

}  // namespace munkin
