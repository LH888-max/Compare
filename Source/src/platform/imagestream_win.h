#ifndef BFC_IMAGESTREAM_WIN_H
#define BFC_IMAGESTREAM_WIN_H

#include <QImage>
#include <QString>
#include <memory>

namespace imagecompare {

// Single-pass streaming horizontal-strip image decoder backed by Windows Imaging Component (WIC).
// Decodes >64 MP images (e.g. 324 MP NASA/ESA JPEGs) in bounded strip memory without
// O(tiles * W * H) repeated QImageReader::setClipRect() restarts.
class ImageStripReader final {
public:
    ImageStripReader();
    ~ImageStripReader();

    ImageStripReader(const ImageStripReader&) = delete;
    ImageStripReader& operator=(const ImageStripReader&) = delete;

    bool open(const QString& path, int pageIndex, QString* errorOut = nullptr);
    bool isOpen() const;
    int width() const;
    int height() const;

    // Decodes horizontal strip [y, y + stripHeight) into ARGB32 (BGRA little-endian),
    // reusing outStrip's buffer whenever dimensions match.
    bool readStrip(int y, int stripHeight, QImage* outStrip, QString* errorOut = nullptr);
    void close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace imagecompare

#endif // BFC_IMAGESTREAM_WIN_H
