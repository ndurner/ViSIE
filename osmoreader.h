#pragma once

#include <cstdint>

struct AVFormatContext;
struct AVStream;
class ExifData;

// Reads indexed packets using the caller's AVIO cursor. Restore it after the metadata scan.
void extractOsmoMetadata(AVFormatContext *input, const AVStream *video, int64_t pts, ExifData &exif);
