#include "ofgifwriter.h"

#include <QByteArray>
#include <QColor>
#include <QSaveFile>
#include <QVector>
#include <QtGlobal>

#include <algorithm>
#include <limits>

namespace {

// Background colour used to flatten transparent / semi-transparent frames.
// It matches the dark navy canvas of the Mesh Scene (#0A1626).
constexpr int kBackgroundR = 0x0A;
constexpr int kBackgroundG = 0x16;
constexpr int kBackgroundB = 0x26;

constexpr int kMaxPaletteColors = 256;
constexpr int kHistBits = 6;                                  // 6 bits per channel
constexpr int kHistSide = 1 << kHistBits;                     // 64
constexpr int kHistSize = kHistSide * kHistSide * kHistSide;  // 262144 cells
constexpr int kMaxGifDimension = 65535;
constexpr int kMinDelayCs = 2;      // 20 ms: below this many viewers substitute 100 ms
constexpr int kMaxDelayCs = 65535;  // largest value the 16-bit GCE delay field can hold

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

// ---------------------------------------------------------------------------
// Pixel preparation
// ---------------------------------------------------------------------------

// Flattens any QImage (opaque, semi-transparent or fully transparent) onto the
// opaque workbench background and returns an RGB32 image of the same size.
QImage flattenOntoBackground(const QImage &frame)
{
    const QImage src = frame.convertToFormat(QImage::Format_ARGB32);
    if (src.isNull() || src.width() <= 0 || src.height() <= 0)
        return QImage();

    const int width = src.width();
    const int height = src.height();
    QImage out(width, height, QImage::Format_RGB32);
    if (out.isNull())
        return QImage();

    const QRgb background = qRgb(kBackgroundR, kBackgroundG, kBackgroundB);
    for (int y = 0; y < height; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const QRgb pixel = s[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 255) {
                d[x] = pixel | 0xFF000000u;
            } else if (alpha == 0) {
                d[x] = background;
            } else {
                // Straight (non-premultiplied) source-over blend, rounded.
                const int inv = 255 - alpha;
                const int r = (qRed(pixel) * alpha + kBackgroundR * inv + 127) / 255;
                const int g = (qGreen(pixel) * alpha + kBackgroundG * inv + 127) / 255;
                const int b = (qBlue(pixel) * alpha + kBackgroundB * inv + 127) / 255;
                d[x] = qRgb(r, g, b);
            }
        }
    }
    return out;
}

// Scales an opaque RGB32 image to exactly targetWidth x targetHeight.  Frames
// that already have the target size are passed through untouched.
QImage scaleToTarget(const QImage &opaque, int targetWidth, int targetHeight)
{
    if (opaque.width() == targetWidth && opaque.height() == targetHeight)
        return opaque;
    QImage scaled = opaque.scaled(targetWidth, targetHeight, Qt::IgnoreAspectRatio,
                                  Qt::SmoothTransformation);
    if (scaled.isNull())
        return scaled;
    if (scaled.format() != QImage::Format_RGB32)
        scaled = scaled.convertToFormat(QImage::Format_RGB32);
    return scaled;
}

// ---------------------------------------------------------------------------
// GIF LZW encoder (variable code width 9..12 bits, LSB-first bit packing)
// ---------------------------------------------------------------------------

class GifLzwEncoder
{
public:
    GifLzwEncoder()
        : m_dictionary(4096 * 256, 0)
    {
    }

    // Encodes `pixelCount` palette indices.  Returns the raw LZW code stream
    // without GIF sub-block framing; the caller writes it in <=255 byte chunks.
    //
    // The dictionary is keyed directly by (prefixCode << 8 | suffixIndex) and
    // occupies 4096*256 entries; 0 means "not present" because real codes start
    // at clearCode+2 >= 6.  A fresh dictionary is used for every frame.  When
    // the table is full (4096 entries) the encoder emits a clear code and
    // starts over: without that reset the dictionary freezes after the first
    // few thousand pixels and the rest of the image degrades to literals
    // (measured ~1.1 bytes/pixel instead of ~0.35 bytes/pixel on a screenshot).
    const QByteArray &encode(const quint8 *pixels, int pixelCount, int minCodeSize)
    {
        m_out.clear();
        m_bitBuffer = 0;
        m_bitCount = 0;
        m_codeSize = minCodeSize + 1;
        resetDictionary();

        const int clearCode = 1 << minCodeSize;
        const int endCode = clearCode + 1;
        int nextCode = clearCode + 2;

        m_out.reserve(pixelCount / 2 + 32);
        emitCode(clearCode);
        if (pixelCount <= 0) {
            emitCode(endCode);
            flushBits();
            return m_out;
        }

        int prefix = pixels[0];
        for (int i = 1; i < pixelCount; ++i) {
            const int suffix = pixels[i];
            const int key = (prefix << 8) | suffix;
            const int existing = m_dictionary[key];
            if (existing != 0) {
                prefix = existing;
                continue;
            }

            emitCode(prefix);
            if (nextCode < 4096) {
                m_dictionary[key] = quint16(nextCode);
                m_usedKeys.append(key);
                ++nextCode;
                // The decoder adds its table entry one code behind the encoder
                // and widens its codes as soon as the next slot to fill equals
                // 2^codeSize.  The encoder is one entry ahead, so it widens when
                // nextCode exceeds 2^codeSize (after the increment), i.e. right
                // after emitting the code that created entry 2^codeSize.
                if (nextCode > (1 << m_codeSize) && m_codeSize < 12)
                    ++m_codeSize;
            } else {
                // Table full: emit a clear code (still at 12-bit width), empty
                // the dictionary and restart with the initial code width.  The
                // decoder reads the same clear code and resets in step.
                emitCode(clearCode);
                resetDictionary();
                nextCode = clearCode + 2;
                m_codeSize = minCodeSize + 1;
            }
            prefix = suffix;
        }

        emitCode(prefix);
        emitCode(endCode);
        flushBits();
        return m_out;
    }

private:
    void resetDictionary()
    {
        for (int key : m_usedKeys)
            m_dictionary[key] = 0;
        m_usedKeys.clear();
    }

    void emitCode(int code)
    {
        // GIF packs codes least-significant bit first and codes never straddle
        // a clear: m_bitCount is always < 8 before a code is added here.
        m_bitBuffer |= quint32(code) << m_bitCount;
        m_bitCount += m_codeSize;
        while (m_bitCount >= 8) {
            m_out.append(char(m_bitBuffer & 0xFFu));
            m_bitBuffer >>= 8;
            m_bitCount -= 8;
        }
    }

    void flushBits()
    {
        if (m_bitCount > 0) {
            m_out.append(char(m_bitBuffer & 0xFFu));
            m_bitBuffer = 0;
            m_bitCount = 0;
        }
    }

    QVector<quint16> m_dictionary;  // (prefixCode << 8 | suffix) -> code, 0 = empty
    QVector<int> m_usedKeys;        // keys currently set in m_dictionary, for fast resets
    QByteArray m_out;
    quint32 m_bitBuffer = 0;
    int m_bitCount = 0;
    int m_codeSize = 9;
};

// ---------------------------------------------------------------------------
// Median-cut quantiser
// ---------------------------------------------------------------------------

struct ColorEntry
{
    quint8 r = 0;
    quint8 g = 0;
    quint8 b = 0;
    quint32 count = 0;
};

struct ColorBox
{
    int begin = 0;  // first entry (inclusive) in the entries vector
    int end = 0;    // last entry (exclusive)
    quint64 count = 0;
    quint64 sumR = 0;
    quint64 sumG = 0;
    quint64 sumB = 0;
    double sse = 0.0;  // weighted sum of squared RGB deviations from the box mean
};

// Fills the aggregate fields of `box` from the entries in [begin, end).
// SSE is computed as sum(w*x^2) - (sum(w*x))^2 / sum(w), which is numerically
// safe here because all values fit comfortably in a double's 53-bit mantissa.
void computeBox(const QVector<ColorEntry> &entries, ColorBox &box)
{
    quint64 count = 0;
    quint64 sumR = 0;
    quint64 sumG = 0;
    quint64 sumB = 0;
    double sumR2 = 0.0;
    double sumG2 = 0.0;
    double sumB2 = 0.0;
    for (int i = box.begin; i < box.end; ++i) {
        const ColorEntry &e = entries.at(i);
        const double w = double(e.count);
        count += e.count;
        sumR += quint64(e.r) * e.count;
        sumG += quint64(e.g) * e.count;
        sumB += quint64(e.b) * e.count;
        sumR2 += w * double(e.r) * double(e.r);
        sumG2 += w * double(e.g) * double(e.g);
        sumB2 += w * double(e.b) * double(e.b);
    }
    box.count = count;
    box.sumR = sumR;
    box.sumG = sumG;
    box.sumB = sumB;

    double sse = 0.0;
    if (count > 0) {
        const double inv = 1.0 / double(count);
        sse = (sumR2 - double(sumR) * double(sumR) * inv)
            + (sumG2 - double(sumG) * double(sumG) * inv)
            + (sumB2 - double(sumB) * double(sumB) * inv);
    }
    // Floating-point cancellation can leave tiny values (or a tiny negative)
    // for perfectly flat boxes.  Anything below one unit of squared error is
    // visually flat and does not deserve a palette entry of its own.
    box.sse = (sse > 1.0) ? sse : 0.0;
}

class MedianCutQuantizer
{
public:
    MedianCutQuantizer()
        : m_counts(kHistSize, 0)
        , m_sumR(kHistSize, 0)
        , m_sumG(kHistSize, 0)
        , m_sumB(kHistSize, 0)
        , m_binToIndex(kHistSize, 0)
    {
    }

    // Builds a palette of at most 256 colours for `image` (opaque RGB32) and
    // maps each pixel to the index of its nearest palette colour.
    void quantize(const QImage &image, QVector<QRgb> &palette, QVector<quint8> &indices)
    {
        const int width = image.width();
        const int height = image.height();

        std::fill(m_counts.begin(), m_counts.end(), 0u);
        std::fill(m_sumR.begin(), m_sumR.end(), quint64(0));
        std::fill(m_sumG.begin(), m_sumG.end(), quint64(0));
        std::fill(m_sumB.begin(), m_sumB.end(), quint64(0));

        // Pass 1: 6-bit-per-channel colour histogram with exact channel sums.
        for (int y = 0; y < height; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < width; ++x) {
                const QRgb pixel = line[x];
                const int r = qRed(pixel);
                const int g = qGreen(pixel);
                const int b = qBlue(pixel);
                const int bin = ((r >> 2) << 12) | ((g >> 2) << 6) | (b >> 2);
                ++m_counts[bin];
                m_sumR[bin] += quint64(r);
                m_sumG[bin] += quint64(g);
                m_sumB[bin] += quint64(b);
            }
        }

        // One entry per non-empty histogram cell, holding the cell's mean colour.
        QVector<ColorEntry> entries;
        entries.reserve(kHistSize);
        for (int bin = 0; bin < kHistSize; ++bin) {
            const quint32 count = m_counts[bin];
            if (count == 0)
                continue;
            ColorEntry entry;
            entry.count = count;
            entry.r = quint8((m_sumR[bin] + count / 2) / count);
            entry.g = quint8((m_sumG[bin] + count / 2) / count);
            entry.b = quint8((m_sumB[bin] + count / 2) / count);
            entries.append(entry);
        }
        if (entries.isEmpty())
            return;

        // Median cut: start with one box holding every colour and repeatedly
        // split the box with the largest squared error at the pixel-weighted
        // median of its highest-variance channel.
        QVector<ColorBox> boxes;
        boxes.reserve(kMaxPaletteColors);
        ColorBox root;
        root.begin = 0;
        root.end = entries.size();
        computeBox(entries, root);
        boxes.append(root);

        while (boxes.size() < kMaxPaletteColors) {
            int splitIndex = -1;
            double bestSse = 0.0;
            for (int i = 0; i < boxes.size(); ++i) {
                if (boxes.at(i).end - boxes.at(i).begin > 1 && boxes.at(i).sse > bestSse) {
                    bestSse = boxes.at(i).sse;
                    splitIndex = i;
                }
            }
            if (splitIndex < 0)
                break;

            const ColorBox box = boxes.at(splitIndex);
            const double meanR = double(box.sumR) / double(box.count);
            const double meanG = double(box.sumG) / double(box.count);
            const double meanB = double(box.sumB) / double(box.count);

            double varR = 0.0;
            double varG = 0.0;
            double varB = 0.0;
            for (int i = box.begin; i < box.end; ++i) {
                const ColorEntry &e = entries.at(i);
                const double w = double(e.count);
                const double dr = double(e.r) - meanR;
                const double dg = double(e.g) - meanG;
                const double db = double(e.b) - meanB;
                varR += w * dr * dr;
                varG += w * dg * dg;
                varB += w * db * db;
            }
            int channel = 0;
            if (varG > varR && varG >= varB)
                channel = 1;
            else if (varB > varR && varB > varG)
                channel = 2;

            const auto less = [channel](const ColorEntry &a, const ColorEntry &b) {
                if (channel == 0) {
                    if (a.r != b.r)
                        return a.r < b.r;
                    if (a.g != b.g)
                        return a.g < b.g;
                    return a.b < b.b;
                }
                if (channel == 1) {
                    if (a.g != b.g)
                        return a.g < b.g;
                    if (a.r != b.r)
                        return a.r < b.r;
                    return a.b < b.b;
                }
                if (a.b != b.b)
                    return a.b < b.b;
                if (a.r != b.r)
                    return a.r < b.r;
                return a.g < b.g;
            };
            std::sort(entries.begin() + box.begin, entries.begin() + box.end, less);

            // Pixel-weighted median split; both halves are guaranteed non-empty
            // because the loop stops before the last entry.
            int mid = box.end - 1;
            quint64 accumulated = 0;
            for (int i = box.begin; i < box.end - 1; ++i) {
                accumulated += entries.at(i).count;
                if (accumulated * 2 >= box.count) {
                    mid = i + 1;
                    break;
                }
            }

            ColorBox left;
            left.begin = box.begin;
            left.end = mid;
            computeBox(entries, left);

            ColorBox right;
            right.begin = mid;
            right.end = box.end;
            computeBox(entries, right);

            boxes[splitIndex] = left;
            boxes.append(right);
        }

        // One palette colour per box: the pixel-weighted mean of its members.
        palette.resize(boxes.size());
        for (int i = 0; i < boxes.size(); ++i) {
            const ColorBox &box = boxes.at(i);
            const int r = int((box.sumR + box.count / 2) / box.count);
            const int g = int((box.sumG + box.count / 2) / box.count);
            const int b = int((box.sumB + box.count / 2) / box.count);
            palette[i] = qRgb(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
        }

        // Map each non-empty histogram cell to the nearest palette colour.  The
        // box a cell fell into is not necessarily its best match, so searching
        // the whole palette lowers the quantisation error.
        const int paletteSize = palette.size();
        for (int bin = 0; bin < kHistSize; ++bin) {
            const quint32 count = m_counts[bin];
            if (count == 0)
                continue;
            const int r = int((m_sumR[bin] + count / 2) / count);
            const int g = int((m_sumG[bin] + count / 2) / count);
            const int b = int((m_sumB[bin] + count / 2) / count);

            int bestIndex = 0;
            int bestDistance = std::numeric_limits<int>::max();
            for (int p = 0; p < paletteSize; ++p) {
                const QRgb c = palette.at(p);
                const int dr = r - qRed(c);
                const int dg = g - qGreen(c);
                const int db = b - qBlue(c);
                const int distance = dr * dr + dg * dg + db * db;
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestIndex = p;
                    if (distance == 0)
                        break;
                }
            }
            m_binToIndex[bin] = quint8(bestIndex);
        }

        // Pass 2: map every pixel to a palette index through its histogram cell.
        indices.resize(width * height);
        quint8 *out = indices.data();
        for (int y = 0; y < height; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            quint8 *row = out + qsizetype(y) * width;
            for (int x = 0; x < width; ++x) {
                const QRgb pixel = line[x];
                const int bin = ((qRed(pixel) >> 2) << 12) | ((qGreen(pixel) >> 2) << 6)
                              | (qBlue(pixel) >> 2);
                row[x] = m_binToIndex[bin];
            }
        }
    }

private:
    QVector<quint32> m_counts;
    QVector<quint64> m_sumR;
    QVector<quint64> m_sumG;
    QVector<quint64> m_sumB;
    QVector<quint8> m_binToIndex;
};

// ---------------------------------------------------------------------------
// GIF byte-stream helpers
// ---------------------------------------------------------------------------

void appendU16(QByteArray &out, int value)
{
    out.append(char(value & 0xFF));
    out.append(char((value >> 8) & 0xFF));
}

// GIF colour tables hold 2, 4, 8, 16, 32, 64, 128 or 256 entries; returns the
// number of bits (1..8) needed to address `colorCount` entries.
int colorTableBits(int colorCount)
{
    int bits = 1;
    while ((1 << bits) < colorCount && bits < 8)
        ++bits;
    return bits;
}

// Delay in centiseconds for delayMs, rounded half away from zero and clamped.
int delayInCentiseconds(int delayMs)
{
    const qint64 magnitude = qAbs(qint64(delayMs));
    qint64 cs = (magnitude + 5) / 10;
    if (delayMs < 0)
        cs = -cs;
    if (cs < kMinDelayCs)
        cs = kMinDelayCs;
    if (cs > kMaxDelayCs)
        cs = kMaxDelayCs;
    return int(cs);
}

} // namespace

// ---------------------------------------------------------------------------
// OFGifWriter
// ---------------------------------------------------------------------------

bool OFGifWriter::write(const QString &filePath, const QList<QImage> &frames, int delayMs,
                        bool loop, int maxWidth, QString *error)
{
    if (error)
        error->clear();

    if (frames.isEmpty()) {
        setError(error, QStringLiteral("No frames to encode"));
        return false;
    }
    if (filePath.isEmpty()) {
        setError(error, QStringLiteral("Output file path is empty"));
        return false;
    }
    for (int i = 0; i < frames.size(); ++i) {
        const QImage &frame = frames.at(i);
        if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0) {
            setError(error, QStringLiteral("Frame %1 is null or has zero size").arg(i));
            return false;
        }
    }

    // Output geometry: derived from the first frame, never upscaled, aspect
    // ratio preserved.  All frames are encoded at this size.
    const QImage &firstFrame = frames.first();
    int targetWidth = firstFrame.width();
    if (maxWidth > 0 && targetWidth > maxWidth)
        targetWidth = maxWidth;
    int targetHeight = int(qRound(double(firstFrame.height()) * double(targetWidth)
                                  / double(firstFrame.width())));
    if (targetHeight < 1)
        targetHeight = 1;

    if (targetWidth > kMaxGifDimension || targetHeight > kMaxGifDimension) {
        setError(error, QStringLiteral("Output size %1x%2 exceeds the GIF limit of %3 pixels; "
                                       "pass a smaller maxWidth")
                            .arg(targetWidth).arg(targetHeight).arg(kMaxGifDimension));
        return false;
    }
    if (qint64(targetWidth) * targetHeight > std::numeric_limits<int>::max() - 1) {
        setError(error, QStringLiteral("Output size %1x%2 is too large to encode")
                            .arg(targetWidth).arg(targetHeight));
        return false;
    }

    const int delayCs = delayInCentiseconds(delayMs);

    // Assemble the whole file in memory first; QSaveFile then commits it
    // atomically, so any failure leaves no partial GIF on disk.
    QByteArray gif;
    gif.reserve(1024 + frames.size() * 2048);

    gif.append("GIF89a", 6);

    // Logical Screen Descriptor: no global colour table (every frame brings its
    // own local table), 8-bit colour resolution, background index 0, aspect 0.
    appendU16(gif, targetWidth);
    appendU16(gif, targetHeight);
    gif.append(char(0x70));
    gif.append(char(0x00));
    gif.append(char(0x00));

    if (loop) {
        // NETSCAPE2.0 application extension, loop count 0 = loop forever.
        gif.append(char(0x21));
        gif.append(char(0xFF));
        gif.append(char(0x0B));
        gif.append("NETSCAPE2.0", 11);
        gif.append(char(0x03));  // sub-block length
        gif.append(char(0x01));  // sub-block id: looping
        appendU16(gif, 0);       // 0 = infinite
        gif.append(char(0x00));  // block terminator
    }

    MedianCutQuantizer quantizer;
    GifLzwEncoder lzw;
    QVector<QRgb> palette;
    QVector<quint8> indices;

    for (int i = 0; i < frames.size(); ++i) {
        QImage opaque = flattenOntoBackground(frames.at(i));
        if (opaque.isNull()) {
            setError(error, QStringLiteral("Frame %1 could not be converted to RGB").arg(i));
            return false;
        }
        QImage scaled = scaleToTarget(opaque, targetWidth, targetHeight);
        if (scaled.isNull() || scaled.width() != targetWidth || scaled.height() != targetHeight) {
            setError(error, QStringLiteral("Frame %1 could not be scaled to %2x%3")
                                .arg(i).arg(targetWidth).arg(targetHeight));
            return false;
        }

        palette.clear();
        indices.clear();
        quantizer.quantize(scaled, palette, indices);
        if (palette.isEmpty() || indices.size() != qsizetype(targetWidth) * targetHeight) {
            setError(error, QStringLiteral("Frame %1 could not be quantised").arg(i));
            return false;
        }

        const int bits = colorTableBits(palette.size());
        const int tableSize = 1 << bits;
        const int minCodeSize = qMax(2, bits);  // GIF requires 2..8

        // Graphic Control Extension: disposal method 1 (leave in place), no
        // transparency, delay in centiseconds.
        gif.append(char(0x21));
        gif.append(char(0xF9));
        gif.append(char(0x04));
        gif.append(char(0x04));
        appendU16(gif, delayCs);
        gif.append(char(0x00));  // transparent colour index (unused)
        gif.append(char(0x00));  // block terminator

        // Image Descriptor: full canvas, local colour table, non-interlaced.
        gif.append(char(0x2C));
        appendU16(gif, 0);
        appendU16(gif, 0);
        appendU16(gif, targetWidth);
        appendU16(gif, targetHeight);
        gif.append(char(0x80 | (bits - 1)));

        // Local Colour Table, padded with black to 2^bits entries.
        for (int p = 0; p < tableSize; ++p) {
            const QRgb c = (p < palette.size()) ? palette.at(p) : qRgb(0, 0, 0);
            gif.append(char(qRed(c)));
            gif.append(char(qGreen(c)));
            gif.append(char(qBlue(c)));
        }

        // LZW minimum code size, then the code stream in <=255 byte sub-blocks.
        const QByteArray &lzwData = lzw.encode(indices.constData(), int(indices.size()), minCodeSize);
        gif.append(char(minCodeSize));
        const char *data = lzwData.constData();
        const int dataSize = lzwData.size();
        for (int offset = 0; offset < dataSize; offset += 255) {
            const int chunk = qMin(255, dataSize - offset);
            gif.append(char(chunk));
            gif.append(data + offset, chunk);
        }
        gif.append(char(0x00));  // block terminator
    }

    gif.append(char(0x3B));  // GIF trailer

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Cannot open \"%1\" for writing: %2")
                            .arg(filePath, file.errorString()));
        return false;
    }
    qsizetype written = 0;
    while (written < gif.size()) {
        const qint64 n = file.write(gif.constData() + written, gif.size() - written);
        if (n <= 0) {
            setError(error, QStringLiteral("Failed to write \"%1\": %2")
                                .arg(filePath, file.errorString()));
            file.cancelWriting();
            return false;
        }
        written += n;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("Failed to finalise \"%1\": %2")
                            .arg(filePath, file.errorString()));
        return false;
    }
    return true;
}
