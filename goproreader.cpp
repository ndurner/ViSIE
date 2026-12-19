#include "goproreader.h"
#include "mediareader.h"
#include "motionmath.h"

#include <QString>
#include <QDebug>
#include <QtEndian>
#include <cmath>
#include <memory>
#include <QDateTime>

GoproReader::GoproReader(double packetFraction, ExifData *exifData) :
     begin(GPMF_stream()), packetFraction(packetFraction), exifData(exifData)
{
}

QString fourCCStr(int fourCC)
{
    char fc[5];
    fc[0] = (fourCC >> 24) & 255;
    fc[1] = (fourCC >> 16) & 255;
    fc[2] = (fourCC >> 8) & 255;
    fc[3] = (fourCC >> 0) & 255;
    fc[4] = 0;

    return QString::fromLatin1(fc, 4);
}

bool GoproReader::gpsFix()
{
    GPMF_stream strm;
    bool ret;

    GPMF_CopyState(&begin, &strm);
    // 'FSPG' = 'GPSF' in GoPro byte order
    if (GPMF_FindNext(&strm, 'FSPG', GPMF_RECURSE_LEVELS) == GPMF_OK) {
        uint32_t fixType = 0;
        GPMF_ScaledData(&strm, &fixType, sizeof(fixType), 0, 1, GPMF_TYPE_UNSIGNED_LONG);
        if (fixType == 0)
            qWarning() << "no GPS fix";

        ret = fixType != 0;
    }
    else
        ret = false;

    return ret;
}

bool GoproReader::handleGPS()
{
    GPMF_stream strm;

    GPMF_CopyState(&begin, &strm);
    // '5SPG' = 'GPS5' in GoPro byte order
    if (GPMF_FindNext(&strm, '5SPG', GPMF_RECURSE_LEVELS) == GPMF_OK) {
        GPMF_stream prev;
        GPMF_CopyState(&strm, &prev);

        // get scaling info, 'LACS' = 'SCAL' in GoPro byte order
        GPMF_FindPrev(&prev, 'LACS', GPMF_CURRENT_LEVEL);
        struct {
            int32_t lat, lon, alt, speed2, speed3;
        } scal{};
        static_assert(sizeof(scal) == 5 * sizeof(int32_t));
        if (GPMF_FormattedData(&prev, &scal, sizeof(scal), 0, 5) != GPMF_OK ||
            scal.lat <= 0 || scal.lon <= 0 || scal.alt <= 0 || scal.speed2 <= 0)
            return false;

        const auto count = GPMF_Repeat(&strm);
        if (!count)
            return false;
        const auto sample = uint32_t(packetFraction * count);

        // get GPS data
        struct {
            int32_t lat, lon, alt, speed2, speed3;
        } gps{};
        static_assert(sizeof(gps) == 5 * sizeof(int32_t));
        if (GPMF_FormattedData(&strm, &gps, sizeof(gps), sample, 1) != GPMF_OK)
            return false;

        MediaReader::gps2Exif(exifData, double(gps.lat) / scal.lat, double(gps.lon) / scal.lon);

        // GPS altitude
        if (gps.alt < 0) {
            exifData->add("Exif.GPSInfo.GPSAltitudeRef", uint16_t(1)); // below sea level
            gps.alt *= -1;
        }
        else
            exifData->add("Exif.GPSInfo.GPSAltitudeRef", uint16_t(0)); // above sea level

        exifData->add("Exif.GPSInfo.GPSAltitude", gps.alt, scal.alt);

        if (gps.speed3 >= 0 && scal.speed3 > 0)
            exifData->motion["GPSSpeed3D"] = double(gps.speed3) / scal.speed3;

        // GPS speed
        if (gps.speed2 > 0) {
            // convert m/s to km/h.
            // mulitply by 60 * 60, 1000 is shortened to 36, 10
            exifData->add("Exif.GPSInfo.GPSSpeed", gps.speed2 * 36UL, scal.speed2 * 10UL);
            exifData->add("Exif.GPSInfo.GPSSpeedRef", "K");
        }

        return true;
    }
    else
        return false;
}

void GoproReader::handleDOP()
{
    GPMF_stream strm;

    GPMF_CopyState(&begin, &strm);
    // 'PSPG' = GPSP in GoPro byte order
    if (GPMF_FindNext(&strm, 'PSPG', GPMF_RECURSE_LEVELS) == GPMF_OK) {
        // GPSP is always in hundredths of DOP, independent of GPS5's SCAL.
        uint16_t dop;
        if (GPMF_FormattedData(&strm, &dop, sizeof(dop), 0, 1) == GPMF_OK)
            exifData->add("Exif.GPSInfo.GPSDOP", dop, 100);
    }
}

void GoproReader::handleGPSTime()
{
    GPMF_stream strm;

    GPMF_CopyState(&begin, &strm);
    if (GPMF_FindNext(&strm, 'USPG', GPMF_RECURSE_LEVELS) == GPMF_OK) {
        char utc[16];
        if (GPMF_FormattedDataSize(&strm) != sizeof(utc) ||
            GPMF_FormattedData(&strm, utc, sizeof(utc), 0, 1) != GPMF_OK)
            return;

        // GPSU uses two-digit years. Qt defaults to the 1900s.
        const auto stamp = QStringLiteral("20") + QString::fromLatin1(utc, sizeof(utc));
        const auto date = QDate::fromString(stamp.left(8), "yyyyMMdd");
        const auto time = QTime::fromString(stamp.mid(8), "hhmmss.zzz");
        if (date.isValid() && time.isValid()) {
            exifData->add("Exif.GPSInfo.GPSDateStamp", date.toString("yyyy:MM:dd").toStdString());
            exifData->add("Exif.GPSInfo.GPSTimeStamp", {time.hour(), 1}, {time.minute(), 1},
                          {time.second() * 1000 + time.msec(), 1000});
        }
    }
}

void GoproReader::handleDeviceName()
{
    // 'MNVD' = 'DVNM' in GoPro byte order
    if (GPMF_FindNext(&begin, 'MNVD', GPMF_RECURSE_LEVELS) == GPMF_OK) {
        auto bufsize = GPMF_FormattedDataSize(&begin);
        auto repeats = GPMF_Repeat(&begin);
        QByteArray buf(bufsize, Qt::Uninitialized);
        GPMF_FormattedData(&begin, buf.data(), buf.capacity(), 0, repeats);
        auto model = QString::fromLatin1(buf).toStdString();

        exifData->add("Exif.Image.Make", "GoPro");
        exifData->add("Exif.Image.Model", model);
    }
}

double GoproReader::sampleValue(uint32_t key)
{
    GPMF_stream stream;
    GPMF_CopyState(&begin, &stream);
    if (GPMF_FindNext(&stream, key, GPMF_RECURSE_LEVELS) != GPMF_OK ||
        GPMF_ElementsInStruct(&stream) != 1)
        return 0;

    // Each sensor can have a different sample rate within the packet.
    const auto count = GPMF_Repeat(&stream);
    double value = 0;
    if (!count || GPMF_ScaledData(&stream, &value, sizeof(value),
                                   uint32_t(packetFraction * count), 1, GPMF_TYPE_DOUBLE) != GPMF_OK)
        return 0;
    return value;
}

void GoproReader::handleMotion()
{
    auto &motion = exifData->motion;
    auto sample = [&](uint32_t key, GPMF_stream &stream, double *v, unsigned size) {
        GPMF_CopyState(&begin, &stream);
        if (GPMF_FindNext(&stream, key, GPMF_RECURSE_LEVELS) != GPMF_OK ||
            GPMF_ElementsInStruct(&stream) != size)
            return false;
        const auto count = GPMF_Repeat(&stream);
        return count && GPMF_ScaledData(&stream, v, size * sizeof(double),
                                        uint32_t(packetFraction * count), 1, GPMF_TYPE_DOUBLE) == GPMF_OK;
    };

    auto sensor = [&](uint32_t key, const std::string &name) {
        GPMF_stream stream;
        double v[3]{};
        if (!sample(key, stream, v, 3) || !std::isfinite(std::hypot(v[0], v[1], v[2])))
            return;

        // GPMF_ScaledData applies the ORIN -> ORIO transform. Only label
        // physical axes when the packet explicitly identifies the output.
        GPMF_stream axes;
        GPMF_CopyState(&stream, &axes);
        if (GPMF_FindPrev(&axes, STR2FOURCC("ORIO"), GPMF_CURRENT_LEVEL) != GPMF_OK ||
            GPMF_RawDataSize(&axes) != 3)
            return;
        const QByteArray order(static_cast<char *>(GPMF_RawData(&axes)), 3);
        if (!order.contains('X') || !order.contains('Y') || !order.contains('Z'))
            return;

        for (int i = 0; i < 3; ++i)
            motion[name + order.at(i)] = v[i];
    };
    sensor(STR2FOURCC("ACCL"), "Acceleration");
    sensor(STR2FOURCC("GYRO"), "AngularVelocity");

    if (motion.count("AngularVelocityX"))
        motion["AngularSpeed"] = std::hypot(motion.at("AngularVelocityX"), motion.at("AngularVelocityY"),
                                             motion.at("AngularVelocityZ"));

    if (motion.count("AccelerationX")) {
        const auto x = motion.at("AccelerationX");
        const auto y = motion.at("AccelerationY");
        const auto z = motion.at("AccelerationZ");
        // Only estimate tilt when specific force is close to one g.
        if (std::abs(std::hypot(x, y, z) - 9.80665) < 0.980665) {
            const auto tilt = Motion::tilt(y, x, z);
            motion["EstimatedPitchDegrees"] = tilt.pitch;
            if (tilt.rollDefined)
                motion["EstimatedRollDegrees"] = tilt.roll;
        }
    }

    // GRAV, CORI and IORI have their own coordinate conventions. Keep
    // component order intact and skip zero-filled startup samples.
    auto unitVector = [&](uint32_t key, const std::string &name, unsigned size) {
        GPMF_stream stream;
        double v[4]{};
        if (!sample(key, stream, v, size))
            return;
        double norm = 0;
        for (unsigned i = 0; i < size; ++i)
            norm += v[i] * v[i];
        if (std::abs(norm - 1) < 0.01) {
            for (unsigned i = 0; i < size; ++i)
                motion[name + std::to_string(i)] = v[i];
        }
    };
    unitVector(STR2FOURCC("GRAV"), "Gravity", 3);
    unitVector(STR2FOURCC("CORI"), "CameraOrientation", 4);
    unitVector(STR2FOURCC("IORI"), "ImageOrientation", 4);
}

void GoproReader::handleExposure()
{
    const double seconds = sampleValue('TUHS'); // SHUT
    if (seconds >= 1e-9 && seconds <= 4) {
        Motion::estimateSweep(exifData->motion, seconds);
        exifData->add("Exif.Photo.ExposureTime", qRound64(seconds * 1e9), 1000000000);
    }

    const double iso = sampleValue('EOSI'); // ISOE
    if (iso >= 1 && iso <= 65535)
        exifData->add("Exif.Photo.ISOSpeedRatings", uint16_t(qRound(iso)));

    const double kelvin = sampleValue('LABW'); // WBAL
    if (kelvin >= 1000 && kelvin <= 50000)
        exifData->add("Exif.Photo.UserComment", "Color temperature: " + std::to_string(qRound(kelvin)) + " K");
}

void GoproReader::extractSettings(QByteArray &data, ExifData *exif)
{
    GPMF_stream root{};
    if (GPMF_Init(&root, reinterpret_cast<uint32_t *>(data.data()), data.size()) != GPMF_OK)
        return;

    auto setting = [&root](uint32_t key) -> std::string {
        GPMF_stream stream;
        GPMF_CopyState(&root, &stream);
        char value[128]{};
        if (GPMF_FindNext(&stream, key, GPMF_RECURSE_LEVELS) != GPMF_OK ||
            GPMF_Type(&stream) != GPMF_TYPE_STRING_ASCII ||
            GPMF_FormattedDataSize(&stream) >= sizeof(value) ||
            GPMF_FormattedData(&stream, value, sizeof(value), 0, GPMF_Repeat(&stream)) != GPMF_OK)
            return {};
        return value;
    };

    const auto serial = setting('NSAC'); // CASN
    const auto firmware = setting('RWMF'); // FMWR
    const auto balance = setting('BWTP'); // PTWB
    if (!serial.empty())
        exif->add("Exif.Photo.BodySerialNumber", serial);
    if (!firmware.empty())
        exif->add("Exif.Image.Software", firmware);
    if (balance == "AUTO")
        exif->add("Exif.Photo.WhiteBalance", uint16_t(0));
}

void GoproReader::extract(QByteArray &data)
{
    if (GPMF_Init(&begin, reinterpret_cast<uint32_t *>(data.data()), data.size()) != GPMF_OK)
        return;

    // The final video frames may outlast the telemetry. Only use static tags there.
    if (packetFraction < 1 && gpsFix()) {
        if (handleGPS())
            exifData->add("Exif.GPSInfo.GPSProcessingMethod", "GPS");

        handleDOP();
        handleGPSTime();
    }

    if (packetFraction < 1) {
        handleMotion();
        handleExposure();
    }
    handleDeviceName();
}
