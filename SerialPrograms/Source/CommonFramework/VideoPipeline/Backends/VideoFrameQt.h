/*  Video Frame
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#ifndef PokemonAutomation_VideoFrame_H
#define PokemonAutomation_VideoFrame_H

#include <QByteArray>
#include <QImage>
#include <QVideoFrame>
#include "Common/Cpp/Time.h"

namespace PokemonAutomation{


//  Returns true if it is safe to read the pixels of an image returned by
//  QVideoFrame::toImage().
//
//  Qt's GPU conversion path (qImageFromVideoFrame() -> QRhi texture readback)
//  can fail to map the readback staging texture. When that happens, Qt only
//  emits a qWarning() but still fires the "readback completed" callback and
//  still reports the full frame size, so it hands back a QImage that claims to
//  be (for example) 1920 x 1080 while its pixel pointer is the empty-QByteArray
//  sentinel inside QtCore. Reading such an image walks off the end of QtCore's
//  mapped image and kills the process with an access violation.
//
//  QImage cannot be asked how large its buffer actually is, so detect the
//  sentinel pointer directly.
inline bool image_has_pixels(const QImage& image){
    return !image.isNull()
        && image.constBits() != reinterpret_cast<const uchar*>(QByteArray().constData());
}


class VideoFrame{
public:
    WallClock timestamp;
    QVideoFrame frame;

    VideoFrame(VideoFrame&&) = default;
    VideoFrame& operator=(VideoFrame&&) = default;
    VideoFrame(const VideoFrame&) = delete;
    void operator=(const VideoFrame&) = delete;

    VideoFrame()
        : timestamp(WallClock::min())
    {}
    VideoFrame(WallClock p_timestamp, QVideoFrame p_frame)
        : timestamp(p_timestamp)
        , frame(std::move(p_frame))
    {}

    void clear(){
        frame = QVideoFrame();
    }
    bool is_valid() const{
        return frame.isValid();
    }
};


}
#endif
