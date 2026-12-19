#include "osmoreader.h"
#include "exiv2wrapper/exiv2wrapper.h"

#include "motionmath.h"
#include <algorithm>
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

bool floatField(Bytes message, unsigned id, float &value)
{
    const auto bytes = field(message, id, 5);
    if (bytes.size() != 4)
        return false;
    const uint32_t bits = AV_RL32(bytes.data());
    std::memcpy(&value, &bits, sizeof(value));
    return std::isfinite(value);
}

using Motion::Quaternion;

bool attitude(Bytes settings, Quaternion &q)
{
    const auto message = field(settings, 9);
    double norm = 0;
    for (unsigned i = 0; i < q.size(); ++i) {
        float value;
        if (!floatField(message, i + 1, value))
            return false;
        q[i] = value;
        norm += q[i] * q[i];
    }
    return std::abs(norm - 1) < 0.01;
}

void estimateRate(AVIOContext *io, AVStream *stream, int index, const Quaternion &q, ExifData &exif)
{
    const int count = avformat_index_get_entries_count(stream);
    if (count < 2)
        return;

    // 60 fps AC206 recordings repeat each attitude twice. Span two frame
    // intervals to avoid alternating zero and double-speed estimates.
    const int left = std::clamp(index - 1, 0, std::max(0, count - 3));
    const int right = std::min(left + 2, count - 1);
    const auto first = avformat_index_get_entry(stream, left);
    const auto last = avformat_index_get_entry(stream, right);
    if (!first || !last)
        return;
    const double dt = (double(last->timestamp) - first->timestamp) * av_q2d(stream->time_base);
    if (!(dt > 0 && dt <= 0.1))
        return;

    auto read = [&](int position, const AVIndexEntry *entry, Quaternion &out) {
        if (position == index) {
            out = q;
            return true;
        }
        const auto bytes = packet(io, entry);
        return attitude(field(field(bytes, 3), 2), out);
    };
    Quaternion a, b;
    if (!read(left, first, a) || !read(right, last, b))
        return;
    const auto rate = Motion::angularVelocity(a, b, dt);
    for (unsigned i = 0; i < rate.size(); ++i)
        exif.motion[std::string("EstimatedAngularVelocity") + "XYZ"[i]] = rate[i];
    exif.motion["AngularSpeed"] = std::hypot(rate[0], rate[1], rate[2]);
}

void sensors(Bytes settings, ExifData &exif, AVIOContext *io, AVStream *stream, int index)
{
    const auto acceleration = field(settings, 10);
    float x, y, z;
    if (floatField(acceleration, 2, x) && floatField(acceleration, 3, y) &&
        floatField(acceleration, 4, z)) {
        // AC206 reports acceleration in g. Keep DJI's native axis convention.
        exif.motion["AccelerationX"] = x * 9.80665;
        exif.motion["AccelerationY"] = y * 9.80665;
        exif.motion["AccelerationZ"] = z * 9.80665;
    }

    Quaternion q;
    if (attitude(settings, q)) {
        estimateRate(io, stream, index, q, exif);
        const auto tilt = Motion::attitudeTilt(q);
        exif.motion["PitchDegrees"] = tilt.pitch;
        if (tilt.rollDefined)
            exif.motion["RollDegrees"] = tilt.roll;
        for (unsigned i = 0; i < q.size(); ++i)
            exif.motion[std::string("Attitude") + "WXYZ"[i]] = q[i];
    }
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
            n && d && n <= UINT32_MAX && d <= UINT32_MAX) {
            exif.add(key, n, d);
            if (id == 4)
                Motion::estimateSweep(exif.motion, double(n) / d);
        }
    };
    rational(4, "Exif.Photo.ExposureTime");
    rational(15, "Exif.Photo.FNumber");

    float iso;
    if (floatField(field(settings, 3), 1, iso) && iso >= 1 && iso <= 65535)
        exif.add("Exif.Photo.ISOSpeedRatings", uint16_t(std::round(iso)));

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
        const int index = av_index_search_timestamp(stream, timestamp, AVSEEK_FLAG_ANY);
        if (index < 0)
            return;
        const auto entry = avformat_index_get_entry(stream, index);
        if (entry && entry->timestamp == timestamp) {
            const auto frame = packet(input->pb, entry);
            const auto settings = field(field(frame, 3), 2);
            sensors(settings, exif, input->pb, stream, index);
            exposure(settings, exif);
        }
        return;
    }
}
