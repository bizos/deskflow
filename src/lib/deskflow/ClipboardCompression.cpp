/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/ClipboardCompression.h"

#include "base/Log.h"

#include <limits>

#include <zlib.h>

namespace deskflow::clipboard {

namespace {

/**
 * @brief zlib level 1: a screenshot DIB still shrinks 5-15x while running
 * an order of magnitude faster than the default level, which matters because
 * the compression happens on the event loop thread.
 */
constexpr int kZlibLevel = Z_BEST_SPEED;

bool parseSizeField(std::string_view field, size_t &value)
{
  if (field.empty() || field.size() > 20) {
    return false;
  }
  size_t result = 0;
  for (const char c : field) {
    if (c < '0' || c > '9') {
      return false;
    }
    if (result > (std::numeric_limits<size_t>::max() - (c - '0')) / 10) {
      return false;
    }
    result = result * 10 + static_cast<size_t>(c - '0');
  }
  value = result;
  return true;
}

} // namespace

std::optional<Compressed> compressForTransfer(std::string_view payload)
{
  if (payload.size() < kCompressionThreshold) {
    return std::nullopt;
  }

  // zlib's bound for the worst case; usually much smaller for image data
  const auto sourceSize = static_cast<uLong>(payload.size());
  if (sourceSize > std::numeric_limits<uLong>::max() / 2) {
    return std::nullopt;
  }

  std::string buffer;
  buffer.resize(compressBound(sourceSize));

  auto destLen = static_cast<uLongf>(buffer.size());
  const int rc = compress2(
      reinterpret_cast<Bytef *>(buffer.data()), &destLen, reinterpret_cast<const Bytef *>(payload.data()), sourceSize,
      kZlibLevel
  );
  if (rc != Z_OK) {
    LOG_DEBUG("clipboard compression failed, zlib error %d; sending raw", rc);
    return std::nullopt;
  }

  buffer.resize(destLen);
  if (buffer.size() >= payload.size()) {
    // not worth it: the data does not compress (already compressed?)
    return std::nullopt;
  }

  return Compressed{std::move(buffer), payload.size()};
}

std::optional<std::string> decompressForTransfer(std::string_view compressed, size_t expectedSize)
{
  if (expectedSize == 0 || compressed.empty()) {
    return std::nullopt;
  }

  // the output buffer is fixed to the declared size, so a stream that tries
  // to inflate beyond it fails instead of allocating attacker-chosen memory
  std::string buffer;
  buffer.resize(expectedSize);

  auto destLen = static_cast<uLongf>(expectedSize);
  const int rc = uncompress(
      reinterpret_cast<Bytef *>(buffer.data()), &destLen, reinterpret_cast<const Bytef *>(compressed.data()),
      static_cast<uLong>(compressed.size())
  );
  if (rc != Z_OK) {
    LOG_DEBUG("clipboard decompression failed, zlib error %d; dropping payload", rc);
    return std::nullopt;
  }
  if (destLen != expectedSize) {
    LOG_DEBUG("clipboard decompressed to %zu bytes, header declared %zu; dropping payload",
              static_cast<size_t>(destLen), expectedSize);
    return std::nullopt;
  }

  return buffer;
}

std::string encodeSizeHeader(size_t size)
{
  return std::to_string(size);
}

std::string encodeCompressedSizeHeader(size_t compressedSize, size_t originalSize)
{
  return "z:" + std::to_string(compressedSize) + ":" + std::to_string(originalSize);
}

std::optional<SizeHeader> decodeSizeHeader(std::string_view field)
{
  SizeHeader header;
  if (field.empty()) {
    return std::nullopt;
  }

  if (field[0] != 'z') {
    // legacy format: a single decimal size, uncompressed
    if (!parseSizeField(field, header.transferSize)) {
      return std::nullopt;
    }
    header.originalSize = header.transferSize;
    header.compressed = false;
    return header;
  }

  // compressed format: "z:<compressedSize>:<originalSize>"
  constexpr std::string_view kPrefix = "z:";
  if (field.size() <= kPrefix.size() || field.substr(0, kPrefix.size()) != kPrefix) {
    return std::nullopt;
  }
  const size_t separator = field.find(':', kPrefix.size());
  if (separator == std::string_view::npos) {
    return std::nullopt;
  }

  const auto compressedField = field.substr(kPrefix.size(), separator - kPrefix.size());
  const auto originalField = field.substr(separator + 1);
  if (!parseSizeField(compressedField, header.transferSize) || !parseSizeField(originalField, header.originalSize)) {
    return std::nullopt;
  }
  header.compressed = true;
  return header;
}

} // namespace deskflow::clipboard
