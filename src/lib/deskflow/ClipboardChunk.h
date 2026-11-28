/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/Chunk.h"
#include "deskflow/ClipboardTypes.h"
#include "deskflow/ProtocolTypes.h"

#include <cstddef>
#include <string>

constexpr static auto s_clipboardChunkMetaSize = 7;

namespace deskflow {
class IStream;
}

struct ClipboardChunkAssemblyState
{
  size_t expectedSize = 0;
  bool active = false;
  /**
   * @brief The transfer is compressed and inflates to originalSize bytes
   *
   * Set from the "z:<compressedSize>:<originalSize>" form of the size
   * header. expectedSize stays the wire (compressed) size because that is
   * what the chunks accumulate; originalSize is what the payload must
   * inflate to, and what the size limit applies to.
   */
  bool compressed = false;
  size_t originalSize = 0;
  /**
   * @brief This transfer was refused and its remaining chunks are being eaten
   *
   * Set when the declared size is over the local limit. The sender has already
   * queued every chunk, so they still arrive; swallowing them keeps the stream
   * in sync without buffering a payload we have no intention of keeping.
   */
  bool discarding = false;
};

class ClipboardChunk : public Chunk
{
public:
  explicit ClipboardChunk(size_t size);

  static ClipboardChunk *start(ClipboardID id, uint32_t sequence, const std::string &size);
  static ClipboardChunk *data(ClipboardID id, uint32_t sequence, const std::string &data);
  static ClipboardChunk *end(ClipboardID id, uint32_t sequence);

  static TransferState assemble(
      deskflow::IStream *stream, std::string &dataCached, ClipboardID &id, uint32_t &sequence,
      ClipboardChunkAssemblyState &state, size_t maxDataSize
  );

  static void send(deskflow::IStream *stream, void *data);

  static size_t getExpectedSize(const ClipboardChunkAssemblyState &state)
  {
    return state.expectedSize;
  }
};
