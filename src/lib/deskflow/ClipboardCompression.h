/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace deskflow::clipboard {

/**
 * @brief Payloads smaller than this are sent as-is
 *
 * Below this size the transfer already fits in one chunk, so the header
 * parsing and the zlib call cost more than the bytes they save.
 */
constexpr size_t kCompressionThreshold = 64 * 1024;

/**
 * @brief A payload compressed for transfer, plus its original size
 *
 * The wire size header for a compressed transfer is
 * `z:<data.size()>:<originalSize>`, which lets the receiver size-check the
 * real content before inflating it.
 */
struct Compressed
{
  std::string data;
  size_t originalSize = 0;
};

/**
 * @brief Compress a clipboard payload for transfer
 *
 * Uses zlib at best-speed level: a screenshot DIB still compresses around
 * 5-15x while staying fast enough to run on the event loop thread without
 * freezing input forwarding for long.
 *
 * @return nullopt when the payload is below the compression threshold or
 * zlib did not actually shrink it (e.g. already compressed data)
 */
std::optional<Compressed> compressForTransfer(std::string_view payload);

/**
 * @brief Decompress a clipboard payload received over the wire
 *
 * The output buffer is sized to @p expectedSize, so a stream that inflates
 * past it (a lying header) fails instead of exhausting memory.
 *
 * @return nullopt when the stream is corrupt or does not inflate to exactly
 * @p expectedSize bytes
 */
std::optional<std::string> decompressForTransfer(std::string_view compressed, size_t expectedSize);

//! Plain (uncompressed) size header: just the decimal size
std::string encodeSizeHeader(size_t size);

//! Compressed size header: "z:<compressedSize>:<originalSize>"
std::string encodeCompressedSizeHeader(size_t compressedSize, size_t originalSize);

//! A parsed size header, which may describe a compressed transfer
struct SizeHeader
{
  size_t transferSize = 0;
  size_t originalSize = 0;
  bool compressed = false;
};

//! Parse a size header; nullopt when it is neither format
std::optional<SizeHeader> decodeSizeHeader(std::string_view field);

} // namespace deskflow::clipboard
