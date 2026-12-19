#ifndef VIDEOPROCESSOR_H
#define VIDEOPROCESSOR_H

#include <QObject>
#include <QImage>
#include "exiv2wrapper/exiv2wrapper.h"
#include "colorparams.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

class VideoProcessor : public QObject
{
    Q_OBJECT
public:
    explicit VideoProcessor(QObject *parent = nullptr);
    virtual ~VideoProcessor();

    void setDimensions(int width, int height);
    void loadVideo(QString fn);

signals:
    void loadSuccess();
    void loadError(QString msg);
    void streamLength(int64_t count);
    void imgReady(QImage img);

public slots:
    void present(uint64_t pts);
    int presentPrevNext(bool prev);
    void saveFrame();

protected:
    int width, height, rotation;
    AVFormatContext* ctx;
    int videoStrm, subStrm;
    AVCodecContext *codecCtx, *subCodecCtx;
    SwsContext *cnvCtx;
    QString subTitle;

    struct Frame {
        AVFrame *frm;
        Frame *other;
    } frmBuf[2];
    Frame *curFrm = nullptr;

    bool decodeNext(AVFrame *frame);

    void cleanup();
    void processCurrentFrame();
    void acquireSubtitle(AVPacket *pkt);
    void extractMeta(ExifData &exif, QString &iccFileName, ColorParams &color);
};

#endif // VIDEOPROCESSOR_H
