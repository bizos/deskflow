/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/StreamChunker.h"

#include "base/Event.h"
#include "base/IEventQueue.h"
#include "base/Log.h"
#include "deskflow/ClipboardChunk.h"
#include "deskflow/ClipboardCompression.h"

static const size_t g_chunkSize = 512 * 1024; // 512kb

void StreamChunker::sendClipboard(
    const std::string_view &data, size_t size, ClipboardID id, uint32_t sequence, IEventQueue *events, void *eventTarget
)
{
  // image payloads are uncompressed DIBs tens of MiB in size, and every byte
  // they cost on the wire delays the input messages queued behind them. shrink
  // them first: the chunks below then carry the zlib stream, and the size
  // header tells the receiver what it inflates back to.
  auto compressed = deskflow::clipboard::compressForTransfer(data.substr(0, size));
  std::string compressedStorage;
  std::string_view wire = data.substr(0, size);
  if (compressed) {
    compressedStorage = std::move(compressed->data);
    wire = compressedStorage;
  }

  // send first message (data size)
  std::string dataSize = compressed ? deskflow::clipboard::encodeCompressedSizeHeader(wire.size(), size)
                                    : deskflow::clipboard::encodeSizeHeader(size);
  ClipboardChunk *sizeMessage = ClipboardChunk::start(id, sequence, dataSize);

  // [clipboard-debug] temporary instrumentation
  const size_t chunkCount = (wire.size() + g_chunkSize - 1) / g_chunkSize;
  LOG_DEBUG(
      "[clipboard-debug] send begin id=%d seq=%u total=%zu chunkSize=%zu chunkCount=%zu declaredHeader=%s", id,
      sequence, wire.size(), g_chunkSize, chunkCount, dataSize.c_str()
  );

  events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, sizeMessage));

  // send clipboard chunk with a fixed size
  size_t sentLength = 0;
  size_t chunkSize = g_chunkSize;
  size_t chunkIndex = 0;

  while (true) {
    // make sure we don't read too much from the mock data.
    if (sentLength + chunkSize > wire.size()) {
      chunkSize = wire.size() - sentLength;
    }

    std::string chunk(wire.substr(sentLength, chunkSize));
    ClipboardChunk *dataChunk = ClipboardChunk::data(id, sequence, chunk);

    // [clipboard-debug] temporary instrumentation
    LOG_DEBUG(
        "[clipboard-debug] send chunk %zu/%zu offset=%zu len=%zu", ++chunkIndex, chunkCount, sentLength, chunkSize
    );

    events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, dataChunk));

    sentLength += chunkSize;
    if (sentLength == wire.size()) {
      break;
    }
  }

  // send last message
  ClipboardChunk *end = ClipboardChunk::end(id, sequence);

  events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, end));

  // [clipboard-debug] note this only means the chunks were QUEUED as events,
  // not that they reached the wire. the queue drains later, one chunk per
  // event loop iteration.
  LOG_DEBUG(
      "[clipboard-debug] send queued id=%d seq=%u queuedBytes=%zu chunks=%zu (queued, not yet on the wire)%s", id,
      sequence, sentLength, chunkIndex, compressed ? " compressed" : ""
  );
  if (compressed) {
    LOG_DEBUG(
        "sent clipboard compressed: %zu bytes -> %zu on the wire (%d%% of original)", size, sentLength,
        static_cast<int>(sentLength * 100 / size)
    );
  }
  LOG_DEBUG("sent clipboard size=%zu", sentLength);
}
