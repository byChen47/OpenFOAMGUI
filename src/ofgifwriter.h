#ifndef OFGIFWRITER_H
#define OFGIFWRITER_H

#include <QImage>
#include <QList>
#include <QString>

// Built-in animated GIF89a encoder for the Mesh Scene field-animation export.
//
// The writer is self-contained: it depends only on QtCore/QtGui and the C++17
// standard library (no QtWidgets, no ffmpeg, and no GIF-writing image plugin).
// It implements GIF89a, 256-colour median-cut quantisation, variable-width LZW
// and the NETSCAPE2.0 looping extension itself.
//
// write() behaviour:
//  * Every frame is flattened onto the opaque workbench background #0A1626
//    (so transparent or semi-transparent frames never leak a previous frame
//    or an undefined backdrop) and then scaled proportionally with
//    QImage::SmoothTransformation so that the output width is <= maxWidth.
//    Width is never upscaled.  maxWidth <= 0 means "do not downscale".
//  * Output dimensions are derived from the first frame.  Frames whose size
//    differs from the first frame are stretched to those output dimensions.
//  * Each frame is encoded with its own local palette of up to 256 colours
//    (median-cut over a 6-bit RGB histogram, variance-based box selection,
//    nearest-palette mapping of every histogram cell).  Frames are opaque
//    full-canvas images; no transparency or dithering is used.  The palette
//    is padded to a power of two with black entries as required by GIF.
//  * Frame delay is rounded to GIF centiseconds (10 ms units, half away from
//    zero) and clamped to at least 20 ms (2 cs, so viewers never apply their
//    "too short, use 100 ms" fallback) and at most 655350 ms (65535 cs).
//  * loop == true writes a NETSCAPE2.0 application extension with loop count
//    0, i.e. the animation loops forever.  loop == false omits the extension,
//    so the animation plays once.
//  * The GIF is assembled in memory and written through QSaveFile, so a
//    failure never leaves a truncated file behind.
//
// Returns true on success.  On failure returns false and, when error is not
// null, stores a human-readable reason in *error.  *error is cleared at the
// start of every call.  Failure cases include an empty frame list, a null or
// zero-sized frame, an output size beyond the GIF limit of 65535 pixels, and
// an output file that cannot be opened, written or finalised.
class OFGifWriter
{
public:
    static bool write(const QString &filePath, const QList<QImage> &frames, int delayMs,
                      bool loop, int maxWidth, QString *error = nullptr);
};

#endif // OFGIFWRITER_H
