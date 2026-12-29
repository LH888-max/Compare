#include "imagestream_win.h"

#ifdef Q_OS_WIN
#include <QDir>
#include <windows.h>
#include <wincodec.h>
#include <limits>
#include <string>
#endif

namespace imagecompare {

#ifdef Q_OS_WIN

namespace {

template <typename T>
struct ComReleaser {
    void operator()(T* ptr) const noexcept
    {
        if (ptr) {
            ptr->Release();
        }
    }
};

template <typename T>
using ComUniquePtr = std::unique_ptr<T, ComReleaser<T>>;

struct HandleCloser {
    void operator()(HANDLE h) const noexcept
    {
        if (h && h != INVALID_HANDLE_VALUE) {
            ::CloseHandle(h);
        }
    }
};

struct UniqueFileHandle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    UniqueFileHandle() = default;
    explicit UniqueFileHandle(HANDLE h) : handle(h) {}
    ~UniqueFileHandle() { reset(); }
    UniqueFileHandle(const UniqueFileHandle&) = delete;
    UniqueFileHandle& operator=(const UniqueFileHandle&) = delete;

    void reset(HANDLE h = INVALID_HANDLE_VALUE) noexcept
    {
        if (handle != INVALID_HANDLE_VALUE && handle != nullptr) {
            ::CloseHandle(handle);
        }
        handle = h;
    }

    bool valid() const noexcept
    {
        return handle != INVALID_HANDLE_VALUE && handle != nullptr;
    }
};

struct ComApartmentGuard {
    bool initialized = false;
    ComApartmentGuard() noexcept
    {
        const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        initialized = SUCCEEDED(hr);
    }
    ~ComApartmentGuard() noexcept
    {
        if (initialized) {
            ::CoUninitialize();
        }
    }
    ComApartmentGuard(const ComApartmentGuard&) = delete;
    ComApartmentGuard& operator=(const ComApartmentGuard&) = delete;
};

std::wstring toWin32ReadPath(const QString& path)
{
    QString native = QDir::toNativeSeparators(path);
    if (native.size() >= 248 && !native.startsWith(QLatin1String("\\\\?\\"))) {
        if (native.startsWith(QLatin1String("\\\\"))) {
            native = QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
        } else {
            native = QStringLiteral("\\\\?\\") + native;
        }
    }
    return native.toStdWString();
}

WICBitmapTransformOptions queryWicExifTransform(IWICBitmapFrameDecode* frame)
{
    if (!frame) return WICBitmapTransformRotate0;
    IWICMetadataQueryReader* rawReader = nullptr;
    if (FAILED(frame->GetMetadataQueryReader(&rawReader)) || !rawReader) {
        return WICBitmapTransformRotate0;
    }
    ComUniquePtr<IWICMetadataQueryReader> metaReader(rawReader);
    static const wchar_t* const kQueries[] = {
        L"/app1/ifd/{ushort=274}",
        L"/ifd/{ushort=274}",
        L"/xmp/tiff:Orientation",
        L"System.Photo.Orientation"
    };
    USHORT orient = 1;
    bool found = false;
    for (const wchar_t* query : kQueries) {
        PROPVARIANT var;
        ::PropVariantInit(&var);
        const HRESULT hr = metaReader->GetMetadataByName(query, &var);
        if (SUCCEEDED(hr)) {
            if (var.vt == VT_UI2) {
                orient = var.uiVal;
                found = true;
            } else if (var.vt == VT_UI4 && var.ulVal <= 8) {
                orient = static_cast<USHORT>(var.ulVal);
                found = true;
            } else if (var.vt == VT_I4 && var.lVal >= 1 && var.lVal <= 8) {
                orient = static_cast<USHORT>(var.lVal);
                found = true;
            }
        }
        ::PropVariantClear(&var);
        if (found) break;
    }
    switch (orient) {
    case 2: return WICBitmapTransformFlipHorizontal;
    case 3: return WICBitmapTransformRotate180;
    case 4: return WICBitmapTransformFlipVertical;
    case 5: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
    case 6: return WICBitmapTransformRotate90;
    case 7: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
    case 8: return WICBitmapTransformRotate270;
    default: return WICBitmapTransformRotate0;
    }
}

} // namespace

struct ImageStripReader::Impl {
    // Declaration order guarantees COM objects release before fileHandle and comGuard!
    ComApartmentGuard comGuard;
    UniqueFileHandle fileHandle;
    ComUniquePtr<IWICImagingFactory> factory;
    ComUniquePtr<IWICBitmapDecoder> decoder;
    ComUniquePtr<IWICBitmapFrameDecode> frame;
    ComUniquePtr<IWICFormatConverter> converter;
    ComUniquePtr<IWICBitmapFlipRotator> rotator;
    IWICBitmapSource* source = nullptr;
    int width = 0;
    int height = 0;
};

ImageStripReader::ImageStripReader() = default;
ImageStripReader::~ImageStripReader() = default;

bool ImageStripReader::open(const QString& path, int pageIndex, QString* errorOut)
{
    close();
    if (pageIndex < 0) {
        if (errorOut) *errorOut = QString::fromUtf8("无效的图像页索引。");
        return false;
    }

    auto state = std::make_unique<Impl>();

    const std::wstring wpath = toWin32ReadPath(path);
    HANDLE rawHandle = ::CreateFileW(
        wpath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (rawHandle == INVALID_HANDLE_VALUE) {
        if (errorOut) *errorOut = QString::fromUtf8("无法以只读共享方式打开图像文件。");
        return false;
    }
    state->fileHandle.reset(rawHandle);

    IWICImagingFactory* rawFactory = nullptr;
    HRESULT hr = ::CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&rawFactory));
    if (FAILED(hr) || !rawFactory) {
        if (errorOut) *errorOut = QString::fromUtf8("无法初始化系统图像流式解码器。");
        return false;
    }
    state->factory.reset(rawFactory);

    IWICBitmapDecoder* rawDecoder = nullptr;
    hr = state->factory->CreateDecoderFromFileHandle(
        reinterpret_cast<ULONG_PTR>(state->fileHandle.handle),
        nullptr,
        WICDecodeMetadataCacheOnDemand,
        &rawDecoder);
    if (FAILED(hr) || !rawDecoder) {
        if (errorOut) *errorOut = QString::fromUtf8("系统流式解码器不支持该图像格式。");
        return false;
    }
    state->decoder.reset(rawDecoder);

    UINT frameCount = 0;
    hr = state->decoder->GetFrameCount(&frameCount);
    if (FAILED(hr) || static_cast<UINT>(pageIndex) >= frameCount) {
        if (errorOut) *errorOut = QString::fromUtf8("图像页索引超出范围。");
        return false;
    }

    IWICBitmapFrameDecode* rawFrame = nullptr;
    hr = state->decoder->GetFrame(static_cast<UINT>(pageIndex), &rawFrame);
    if (FAILED(hr) || !rawFrame) {
        if (errorOut) *errorOut = QString::fromUtf8("无法读取图像帧。");
        return false;
    }
    state->frame.reset(rawFrame);

    UINT w = 0;
    UINT h = 0;
    hr = state->frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0 || h == 0
        || w > static_cast<UINT>((std::numeric_limits<int>::max)())
        || h > static_cast<UINT>((std::numeric_limits<int>::max)())) {
        if (errorOut) *errorOut = QString::fromUtf8("图像尺寸无效或超出范围。");
        return false;
    }
    state->width = static_cast<int>(w);
    state->height = static_cast<int>(h);

    WICPixelFormatGUID srcFormat{};
    hr = state->frame->GetPixelFormat(&srcFormat);
    if (FAILED(hr)) {
        if (errorOut) *errorOut = QString::fromUtf8("无法查询图像像素格式。");
        return false;
    }

    if (IsEqualGUID(srcFormat, GUID_WICPixelFormat32bppBGRA)) {
        state->source = state->frame.get();
    } else {
        IWICFormatConverter* rawConv = nullptr;
        hr = state->factory->CreateFormatConverter(&rawConv);
        if (FAILED(hr) || !rawConv) {
            if (errorOut) *errorOut = QString::fromUtf8("无法创建像素格式转换器。");
            return false;
        }
        state->converter.reset(rawConv);
        BOOL canConvert = FALSE;
        hr = state->converter->CanConvert(srcFormat, GUID_WICPixelFormat32bppBGRA, &canConvert);
        if (FAILED(hr) || !canConvert) {
            if (errorOut) *errorOut = QString::fromUtf8("不支持将该图像像素格式转换为 32 位 BGRA。");
            return false;
        }
        hr = state->converter->Initialize(
            state->frame.get(),
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom);
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QString::fromUtf8("无法初始化像素格式转换器。");
            return false;
        }
        state->source = state->converter.get();
    }

    const WICBitmapTransformOptions exifTransform = queryWicExifTransform(state->frame.get());
    if (exifTransform != WICBitmapTransformRotate0) {
        IWICBitmapFlipRotator* rawRot = nullptr;
        hr = state->factory->CreateBitmapFlipRotator(&rawRot);
        if (FAILED(hr) || !rawRot) {
            if (errorOut) *errorOut = QString::fromUtf8("无法创建图像 EXIF 方向旋转器。");
            return false;
        }
        state->rotator.reset(rawRot);
        hr = state->rotator->Initialize(state->source, exifTransform);
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QString::fromUtf8("无法应用图像 EXIF 方向校正。");
            return false;
        }
        UINT rotW = 0;
        UINT rotH = 0;
        hr = state->rotator->GetSize(&rotW, &rotH);
        if (FAILED(hr) || rotW == 0 || rotH == 0
            || rotW > static_cast<UINT>((std::numeric_limits<int>::max)())
            || rotH > static_cast<UINT>((std::numeric_limits<int>::max)())) {
            if (errorOut) *errorOut = QString::fromUtf8("EXIF 方向校正后的图像尺寸无效。");
            return false;
        }
        state->width = static_cast<int>(rotW);
        state->height = static_cast<int>(rotH);
        state->source = state->rotator.get();
    }

    impl_ = std::move(state);
    return true;
}

bool ImageStripReader::isOpen() const
{
    return impl_ && impl_->source != nullptr;
}

int ImageStripReader::width() const
{
    return impl_ ? impl_->width : 0;
}

int ImageStripReader::height() const
{
    return impl_ ? impl_->height : 0;
}

bool ImageStripReader::readStrip(int y, int stripHeight, QImage* outStrip, QString* errorOut)
{
    if (!impl_ || !impl_->source || !outStrip) {
        return false;
    }
    if (y < 0 || stripHeight <= 0 || y >= impl_->height) {
        return false;
    }
    const int clampedH = qMin(stripHeight, impl_->height - y);
    if (outStrip->format() != QImage::Format_ARGB32
        || outStrip->width() != impl_->width
        || outStrip->height() != clampedH) {
        *outStrip = QImage(impl_->width, clampedH, QImage::Format_ARGB32);
        if (outStrip->isNull()) {
            if (errorOut) *errorOut = QString::fromUtf8("无法为流式条带分配图像缓冲区。");
            return false;
        }
    }
    const qsizetype bytes = outStrip->sizeInBytes();
    if (bytes <= 0 || static_cast<quint64>(bytes) > static_cast<quint64>((std::numeric_limits<UINT>::max)())) {
        if (errorOut) *errorOut = QString::fromUtf8("图像条带缓冲区大小越界。");
        return false;
    }
    WICRect rc;
    rc.X = 0;
    rc.Y = y;
    rc.Width = impl_->width;
    rc.Height = clampedH;
    const HRESULT hr = impl_->source->CopyPixels(
        &rc,
        static_cast<UINT>(outStrip->bytesPerLine()),
        static_cast<UINT>(bytes),
        outStrip->bits());
    if (FAILED(hr)) {
        if (errorOut) *errorOut = QString::fromUtf8("流式解码图像条带失败。");
        return false;
    }
    return true;
}

void ImageStripReader::close()
{
    impl_.reset();
}

#else

struct ImageStripReader::Impl {};
ImageStripReader::ImageStripReader() = default;
ImageStripReader::~ImageStripReader() = default;
bool ImageStripReader::open(const QString&, int, QString*) { return false; }
bool ImageStripReader::isOpen() const { return false; }
int ImageStripReader::width() const { return 0; }
int ImageStripReader::height() const { return 0; }
bool ImageStripReader::readStrip(int, int, QImage*, QString*) { return false; }
void ImageStripReader::close() { impl_.reset(); }

#endif

} // namespace imagecompare
