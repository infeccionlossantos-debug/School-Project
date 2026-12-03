#include "gfx/Renderer.hpp"

#include <algorithm>
#include <cmath>

namespace gallimon {
namespace {

std::wstring widen(const std::string& text) {
    if (text.empty()) return L"";
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(size > 0 ? static_cast<std::size_t>(size) : 0, L'\0');
    if (size > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

D2D1_COLOR_F toD2d(Color color) {
    return D2D1::ColorF(color.r, color.g, color.b, color.a);
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

}  // namespace

Color colorHex(const std::string& hex, Color fallback) {
    std::string text = hex;
    if (!text.empty() && text[0] == '#') text.erase(text.begin());
    if (text.size() != 6) return fallback;
    Color color;
    color.r = static_cast<float>((hexDigit(text[0]) << 4) + hexDigit(text[1])) / 255.f;
    color.g = static_cast<float>((hexDigit(text[2]) << 4) + hexDigit(text[3])) / 255.f;
    color.b = static_cast<float>((hexDigit(text[4]) << 4) + hexDigit(text[5])) / 255.f;
    color.a = 1;
    return color;
}

void fitView(float clientW, float clientH, float designW, float designH, float& scale, float& originX, float& originY) {
    scale = 1;
    originX = 0;
    originY = 0;
    if (clientW <= 1 || clientH <= 1 || designW <= 1 || designH <= 1) return;
    scale = std::min(clientW / designW, clientH / designH);
    originX = (clientW - designW * scale) * 0.5f;
    originY = (clientH - designH * scale) * 0.5f;
}

bool Renderer::create(HWND window) {
    shutdown();
    window_ = window;
    RECT rect{};
    GetClientRect(window, &rect);
    width_ = std::max(1u, static_cast<unsigned>(rect.right - rect.left));
    height_ = std::max(1u, static_cast<unsigned>(rect.bottom - rect.top));
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                    reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) {
        return false;
    }
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic_.GetAddressOf()));
    return resize(width_, height_);
}

void Renderer::releaseDeviceResources() {
    solid_.Reset();
    gradients_.clear();
    for (GfxImage& image : images_) {
        image.brush.Reset();
        image.bitmap.Reset();
        image.failed = false;
    }
    imagesDirty_ = true;
}

void Renderer::restoreImages() {
    for (GfxImage& image : images_) {
        if (image.source < 0 && !image.bitmap && !image.path.empty()) decodeImage(image);
    }
    for (GfxImage& image : images_) {
        if (image.source >= 0 && !image.bitmap) decodeImage(image);
    }
    imagesDirty_ = false;
}

std::wstring& Renderer::scratch() {
    if (textCursor_ >= texts_.size()) texts_.emplace_back();
    std::wstring& slot = texts_[textCursor_++];
    if (slot.capacity() < 64) slot.reserve(64);
    slot.clear();
    return slot;
}

void Renderer::shutdown() {
    formats_.clear();
    releaseDeviceResources();
    images_.clear();
    imageCache_.clear();
    target_.Reset();
    wic_.Reset();
    write_.Reset();
    factory_.Reset();
    window_ = nullptr;
}

bool Renderer::resize(unsigned width, unsigned height) {
    if (width == 0 || height == 0) {
        minimized_ = true;
        return true;
    }
    minimized_ = false;
    width_ = width;
    height_ = height;
    if (!factory_) return false;
    if (target_) {
        if (SUCCEEDED(target_->Resize(D2D1::SizeU(width_, height_)))) return true;
        releaseDeviceResources();
        target_.Reset();
    }
    const auto props = D2D1::HwndRenderTargetProperties(window_, D2D1::SizeU(width_, height_), D2D1_PRESENT_OPTIONS_IMMEDIATELY);
    if (!SUCCEEDED(factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), props, target_.GetAddressOf()))) return false;
    releaseDeviceResources();
    return true;
}

void Renderer::discardDevice() {
    drawing_ = false;
    releaseDeviceResources();
    target_.Reset();
}

bool Renderer::begin() {
    if (!window_ || minimized_ || IsIconic(window_)) return false;
    if (!target_ && !resize(width_, height_)) return false;
    if (!target_) return false;
    if (imagesDirty_) restoreImages();
    textCursor_ = 0;
    target_->BeginDraw();
    drawing_ = true;
    return true;
}

void Renderer::end() {
    if (!drawing_ || !target_) {
        drawing_ = false;
        return;
    }
    drawing_ = false;
    const HRESULT result = target_->EndDraw();
    if (FAILED(result)) {
        releaseDeviceResources();
        target_.Reset();
    }
}

void Renderer::setView(float scale, float originX, float originY) {
    if (!target_) return;
    target_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(originX, originY));
}

void Renderer::resetView() {
    if (target_) target_->SetTransform(D2D1::Matrix3x2F::Identity());
}

ID2D1SolidColorBrush* Renderer::brush(Color color) {
    if (!target_) return nullptr;
    if (!solid_ && FAILED(target_->CreateSolidColorBrush(toD2d(color), solid_.GetAddressOf()))) return nullptr;
    solid_->SetColor(toD2d(color));
    return solid_.Get();
}

unsigned packColor(Color color) {
    auto channel = [](float value) {
        const int byte = static_cast<int>(value * 255.f + 0.5f);
        return static_cast<unsigned>(std::clamp(byte, 0, 255));
    };
    return (channel(color.r) << 24) | (channel(color.g) << 16) | (channel(color.b) << 8) | channel(color.a);
}

ID2D1GradientStopCollection* Renderer::gradientStops(Color top, Color bottom) {
    if (!target_) return nullptr;
    const unsigned keyTop = packColor(top);
    const unsigned keyBottom = packColor(bottom);
    for (GradientCache& cached : gradients_) {
        if (cached.top == keyTop && cached.bottom == keyBottom) return cached.stops.Get();
    }
    D2D1_GRADIENT_STOP stops[2] = {{0.f, toD2d(top)}, {1.f, toD2d(bottom)}};
    GradientCache created;
    created.top = keyTop;
    created.bottom = keyBottom;
    if (FAILED(target_->CreateGradientStopCollection(stops, 2, created.stops.GetAddressOf()))) return nullptr;
    gradients_.push_back(std::move(created));
    return gradients_.back().stops.Get();
}

void Renderer::clear(Color color) {
    if (target_) target_->Clear(toD2d(color));
}

void Renderer::fillRect(float x, float y, float w, float h, Color color, float radius) {
    ID2D1SolidColorBrush* solid = brush(color);
    if (!solid) return;
    const D2D1_RECT_F rect = D2D1::RectF(x, y, x + w, y + h);
    if (radius > 0) target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), solid);
    else target_->FillRectangle(rect, solid);
}

void Renderer::strokeRect(float x, float y, float w, float h, Color color, float thickness, float radius) {
    ID2D1SolidColorBrush* solid = brush(color);
    if (!solid) return;
    const D2D1_RECT_F rect = D2D1::RectF(x, y, x + w, y + h);
    if (radius > 0) target_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), solid, thickness);
    else target_->DrawRectangle(rect, solid, thickness);
}

void Renderer::fillEllipse(float x, float y, float rx, float ry, Color color) {
    ID2D1SolidColorBrush* solid = brush(color);
    if (!solid) return;
    target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), rx, ry), solid);
}

void Renderer::fillGradient(float x, float y, float w, float h, Color top, Color bottom, float radius) {
    ID2D1GradientStopCollection* stops = gradientStops(top, bottom);
    if (!stops) return;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gradient;
    if (FAILED(target_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(x, y), D2D1::Point2F(x, y + h)), stops,
            gradient.GetAddressOf()))) {
        return;
    }
    const D2D1_RECT_F rect = D2D1::RectF(x, y, x + w, y + h);
    if (radius > 0) target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), gradient.Get());
    else target_->FillRectangle(rect, gradient.Get());
}

IDWriteTextFormat* Renderer::format(float size, bool bold, bool emoji, bool center, bool wrap) {
    if (!write_) return nullptr;
    const int size10 = static_cast<int>(size * 10.f + 0.5f);
    for (FormatCache& cached : formats_) {
        if (cached.size10 == size10 && cached.bold == bold && cached.emoji == emoji && cached.center == center && cached.wrap == wrap) {
            return cached.format.Get();
        }
    }
    const wchar_t* family = emoji ? L"Segoe UI Emoji" : L"Segoe UI";
    FormatCache created;
    created.size10 = size10;
    created.bold = bold;
    created.emoji = emoji;
    created.center = center;
    created.wrap = wrap;
    if (FAILED(write_->CreateTextFormat(family, nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_REGULAR,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"es-ES",
                                         created.format.GetAddressOf()))) {
        return nullptr;
    }
    created.format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    created.format->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
    created.format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    formats_.push_back(std::move(created));
    return formats_.back().format.Get();
}

void Renderer::drawText(const std::string& text, float x, float y, float w, float h, Color color, float size, bool center, bool bold, bool wrap) {
    ID2D1SolidColorBrush* solid = brush(color);
    IDWriteTextFormat* face = format(size, bold, false, center, wrap);
    if (!solid || !face || w <= 0 || h <= 0) return;
    std::wstring& wide = scratch();
    const int wideCount = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (wideCount > 0) {
        wide.resize(static_cast<std::size_t>(wideCount));
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), wideCount);
    }
    target_->DrawText(wide.c_str(), static_cast<UINT32>(wide.size()), face, D2D1::RectF(x, y, x + w, y + h), solid);
}

void Renderer::drawTextEmoji(const std::string& text, float x, float y, float w, float h, Color color, float size, bool center) {
    ID2D1SolidColorBrush* solid = brush(color);
    IDWriteTextFormat* face = format(size, false, true, center, false);
    if (!solid || !face || w <= 0 || h <= 0) return;
    std::wstring& wide = scratch();
    const int bytes = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (bytes > 0) {
        wide.resize(static_cast<std::size_t>(bytes));
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), bytes);
    }
    target_->DrawText(wide.c_str(), static_cast<UINT32>(wide.size()), face, D2D1::RectF(x, y, x + w, y + h), solid);
}

bool Renderer::decodeImage(GfxImage& image) {
    if (!target_) return false;
    if (image.source >= 0) {
        if (image.source >= static_cast<int>(images_.size())) return false;
        GfxImage& parent = images_[static_cast<std::size_t>(image.source)];
        if (!parent.bitmap && !decodeImage(parent)) return false;
        const D2D1_SIZE_F parentSize = parent.bitmap->GetSize();
        Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget> surface;
        if (FAILED(target_->CreateCompatibleRenderTarget(D2D1::SizeF(static_cast<float>(image.cropW), static_cast<float>(image.cropH)), surface.GetAddressOf()))) return false;
        surface->BeginDraw();
        surface->Clear(D2D1::ColorF(0, 0));
        surface->DrawBitmap(parent.bitmap.Get(), D2D1::RectF(-static_cast<float>(image.cropX), -static_cast<float>(image.cropY), -static_cast<float>(image.cropX) + parentSize.width, -static_cast<float>(image.cropY) + parentSize.height), 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr);
        if (FAILED(surface->EndDraw())) return false;
        image.bitmap.Reset();
        return SUCCEEDED(surface->GetBitmap(image.bitmap.GetAddressOf()));
    }
    if (!wic_ || image.path.empty()) return false;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    const std::wstring wide = widen(image.path);
    if (FAILED(wic_->CreateDecoderFromFilename(wide.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()))) return false;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return false;
    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic_->CreateFormatConverter(converter.GetAddressOf()))) return false;
    if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) return false;
    image.bitmap.Reset();
    // 96 ppp: un píxel del PNG es una unidad. Así el recorte del fotograma no depende del DPI del archivo.
    const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
    return SUCCEEDED(target_->CreateBitmapFromWicBitmap(converter.Get(), props, image.bitmap.GetAddressOf()));
}

int Renderer::loadImage(const std::string& path) {
    const auto found = imageCache_.find(path);
    if (found != imageCache_.end()) {
        if (found->second < 0) return -1;
        GfxImage& image = images_[static_cast<std::size_t>(found->second)];
        if (!image.bitmap) decodeImage(image);
        return image.bitmap ? found->second : -1;
    }
    GfxImage image;
    image.path = path;
    if (!decodeImage(image)) {
        imageCache_[path] = -1;
        return -1;
    }
    images_.push_back(std::move(image));
    const int id = static_cast<int>(images_.size()) - 1;
    imageCache_[path] = id;
    return id;
}

int Renderer::crop(int image, int x, int y, int w, int h, int outW, int outH) {
    if (!target_ || image < 0 || image >= static_cast<int>(images_.size()) || w <= 0 || h <= 0) return -1;
    if (outW <= 0) outW = w;
    if (outH <= 0) outH = h;
    GfxImage& source = images_[static_cast<std::size_t>(image)];
    if (!source.bitmap && !decodeImage(source)) return -1;
    const std::string key = source.path + "#" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "@" +
                             std::to_string(outW) + "x" + std::to_string(outH);
    const auto found = imageCache_.find(key);
    if (found != imageCache_.end()) return found->second;
    GfxImage piece;
    piece.path = key;
    piece.source = image;
    piece.cropX = x;
    piece.cropY = y;
    piece.cropW = w;
    piece.cropH = h;
    piece.outW = outW;
    piece.outH = outH;
    if (!decodeImage(piece)) return -1;
    images_.push_back(std::move(piece));
    const int id = static_cast<int>(images_.size()) - 1;
    imageCache_[key] = id;
    return id;
}

void Renderer::drawImage(int image, float x, float y, float w, float h, float opacity, float srcX, float srcY, float srcW, float srcH, bool flipX) {
    if (!target_ || image < 0 || image >= static_cast<int>(images_.size()) || w <= 0 || h <= 0) return;
    GfxImage& sprite = images_[static_cast<std::size_t>(image)];
    if (!sprite.bitmap) {
        if (sprite.failed || !decodeImage(sprite)) {
            sprite.failed = true;
            return;
        }
    }
    const D2D1_SIZE_F dips = sprite.bitmap->GetSize();
    const D2D1_SIZE_U pixels = sprite.bitmap->GetPixelSize();
    const float unitX = pixels.width > 0 ? dips.width / static_cast<float>(pixels.width) : 1.f;
    const float unitY = pixels.height > 0 ? dips.height / static_cast<float>(pixels.height) : 1.f;
    const bool partial = srcW > 0 && srcH > 0;
    const D2D1_RECT_F source = partial ? D2D1::RectF(srcX * unitX, srcY * unitY, (srcX + srcW) * unitX, (srcY + srcH) * unitY)
                                       : D2D1::RectF(0, 0, dips.width, dips.height);
    if (dips.width <= 0 || dips.height <= 0) return;
    D2D1::Matrix3x2F previous = D2D1::Matrix3x2F::Identity();
    target_->GetTransform(&previous);
    const float left = x * previous._11 + y * previous._21 + previous._31;
    const float top = x * previous._12 + y * previous._22 + previous._32;
    const float right = (x + w) * previous._11 + (y + h) * previous._21 + previous._31;
    const float bottom = (x + w) * previous._12 + (y + h) * previous._22 + previous._32;
    // El rectángulo de origen se resuelve en espacio de dispositivo. Con la
    // transformación de la vista activa, Direct2D no muestra el fotograma.
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    D2D1_RECT_F dest = D2D1::RectF(left, top, right, bottom);
    if (flipX) {
        const float center = (dest.left + dest.right) * 0.5f;
        target_->SetTransform(D2D1::Matrix3x2F::Scale(-1.f, 1.f, D2D1::Point2F(center, (dest.top + dest.bottom) * 0.5f)));
    }
    if (!partial) {
        target_->DrawBitmap(sprite.bitmap.Get(), dest, opacity, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr);
        target_->SetTransform(previous);
        return;
    }
    target_->DrawBitmap(sprite.bitmap.Get(), dest, opacity, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &source);
    target_->SetTransform(previous);
}

}  // namespace gallimon
