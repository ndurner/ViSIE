#ifndef GOPROREADER_H
#define GOPROREADER_H

#include "exiv2wrapper/exiv2wrapper.h"
#include <QByteArray>
#include "gpmf-parser/GPMF_parser.h"

class GoproReader
{
public:
    GoproReader() = delete;
    GoproReader(double packetFraction, ExifData *exifData);

    static void extractSettings(QByteArray &data, ExifData *exif);
    void extract(QByteArray &data);

private:
    GPMF_stream begin;
    double packetFraction;
    ExifData *exifData;

    double sampleValue(uint32_t key);
    void handleExposure();
    void handleMotion();
    bool gpsFix();
    bool handleGPS();
    void handleDOP();
    void handleGPSTime();
    void handleDeviceName();
};

#endif // GOPROREADER_H
