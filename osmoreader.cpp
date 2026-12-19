#include "osmoreader.h"
#include "exiv2wrapper/exiv2wrapper.h"

#include <cmath>
#include <cstring>
#include <string_view>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/intreadwrite.h>
}

namespace {
using Bytes = std::string_view;

bool varint(Bytes &bytes, uint64_t &value)
{
    value = 0;
    for (unsigned shift = 0; shift < 64 && !bytes.empty(); shift += 7) {
        const auto byte = uint8_t(bytes.front());
        bytes.remove_prefix(1);
        if (shift == 63 && byte > 1)
            return false;
        value |= uint64_t(byte & 127) << shift;
        if (!(byte & 128))
            return true;
    }
    return false;
}

// Return a view of one protobuf field. Missing or invalid fields are empty.
Bytes field(Bytes bytes, unsigned number, unsigned wire = 2)
{
    while (!bytes.empty()) {
        uint64_t tag, size;
        if (!varint(bytes, tag) || tag < 8 || tag > UINT32_MAX)
            return {};
        const auto type = tag & 7;
        Bytes payload;
        if (type == 0) {
            const auto before = bytes;
            uint64_t ignored;
            if (!varint(bytes, ignored))
                return {};
            payload = before.substr(0, before.size() - bytes.size());
        } else {
            switch (type) {
            case 1: size = 8; break;
            case 2:
                if (!varint(bytes, size))
                    return {};
                break;
            case 5: size = 4; break;
            default: return {};
            }
            if (size > bytes.size())
                return {};
            payload = bytes.substr(0, size);
            bytes.remove_prefix(size);
        }
        if ((tag >> 3) == number && type == wire)
            return payload;
    }
    return {};
}

std::string packet(AVIOContext *io, const AVIndexEntry *entry)
{
    if (!entry || entry->size <= 0 || entry->size > 1024 * 1024 ||
        entry->pos < 0 || avio_seek(io, entry->pos, SEEK_SET) != entry->pos)
        return {};
    std::string data(entry->size, '\0');
    if (avio_read(io, reinterpret_cast<uint8_t *>(data.data()), entry->size) != entry->size)
        return {};
    return data;
}

// Field meanings researched using Phil Harvey and contributors' ExifTool DJI.pm
// https://github.com/exiftool/exiftool/blob/master/lib/Image/ExifTool/DJI.pm
// and verified against Osmo Action 6 recordings. No generated DJI schema required.
void exposure(Bytes settings, ExifData &exif)
{
    auto rational = [&](unsigned id, const char *key) {
        auto pair = field(field(settings, id), 1);
        uint64_t n, d;
        if (varint(pair, n) && varint(pair, d) && pair.empty() &&
            n && d && n <= UINT32_MAX && d <= UINT32_MAX)
            exif.add(key, n, d);
    };
    rational(4, "Exif.Photo.ExposureTime");
    rational(15, "Exif.Photo.FNumber");

    const auto sensitivity = field(field(settings, 3), 1, 5);
    if (sensitivity.size() == 4) {
        const uint32_t bits = AV_RL32(sensitivity.data());
        float iso;
        std::memcpy(&iso, &bits, sizeof(iso));
        if (iso >= 1 && iso <= 65535)
            exif.add("Exif.Photo.ISOSpeedRatings", uint16_t(std::round(iso)));
    }

    auto balance = field(field(settings, 6), 1, 0);
    uint64_t kelvin;
    if (varint(balance, kelvin) && kelvin >= 1000 && kelvin <= 50000)
        exif.add("Exif.Photo.UserComment", "Color temperature: " + std::to_string(kelvin) + " K");
}
}

void extractOsmoMetadata(AVFormatContext *input, const AVStream *video, int64_t pts, ExifData &exif)
{
    for (unsigned i = 0; i < input->nb_streams; ++i) {
        auto stream = input->streams[i];
        if (stream->codecpar->codec_tag != MKTAG('d','j','m','d'))
            continue;

        // Only the first sample contains the camera and schema identifiers.
        const auto first = packet(input->pb, avformat_index_get_entry(stream, 0));
        const auto camera = field(field(first, 1), 1);
        if (field(camera, 1) != "dvtm_ac206.proto")
            continue;

        exif.add("Exif.Image.Make", "DJI");
        auto text = [&](unsigned id, const char *key) {
            const auto value = field(camera, id);
            if (!value.empty() && value.size() <= 128 && value.find('\0') == Bytes::npos)
                exif.add(key, std::string(value));
        };
        text(10, "Exif.Image.Model");
        text(5, "Exif.Photo.BodySerialNumber");
        text(6, "Exif.Image.Software");

        // AC206 has one djmd sample per frame. Never borrow a neighbouring exposure.
        if (pts == AV_NOPTS_VALUE)
            return;
        const auto timestamp = av_rescale_q(pts, video->time_base, stream->time_base);
        const auto entry = avformat_index_get_entry_from_timestamp(stream, timestamp, AVSEEK_FLAG_ANY);
        if (entry && entry->timestamp == timestamp) {
            const auto frame = packet(input->pb, entry);
            exposure(field(field(frame, 3), 2), exif);
        }
        return;
    }
}
