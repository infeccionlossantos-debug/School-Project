#pragma once

#include <map>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace gallimon {

struct Color {
    float r = 1;
    float g = 1;
    float b = 1;
    float a = 1;
};

struct GfxImage {
    Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    Microsoft::WRL::ComPtr<ID2D1BitmapBrush> brush;
    std::string path;
    int source = -1;
    int cropX = 0;
    int cropY = 0;
    int cropW = 0;
    int cropH = 0;
    int outW = 0;
    int outH = 0;
    bool failed = false;
};

// Dibujo 2D reutilizable. No conoce el combate.
class Renderer {
public:
    bool create(HWND window);
    void shutdown();
    bool resize(unsigned width, unsigned height);
    bool begin();
    void end();
    // Suelta el objetivo. El siguiente begin lo crea otra vez y recupera las imágenes ya cargadas.
    void discardDevice();
    void setView(float scale, float originX, float originY);
    void resetView();

    void clear(Color color);
    void fillRect(float x, float y, float w, float h, Color color, float radius = 0);
    void strokeRect(float x, float y, float w, float h, Color color, float thickness = 1, float radius = 0);
    void fillEllipse(float x, float y, float rx, float ry, Color color);
    void fillGradient(float x, float y, float w, float h, Color top, Color bottom, float radius = 0);
    void drawText(const std::string& text, float x, float y, float w, float h, Color color, float size, bool center = false, bool bold = false, bool wrap = false);
    void drawTextEmoji(const std::string& text, float x, float y, float w, float h, Color color, float size, bool center = false);

    // La misma ruta devuelve el mismo índice. No vuelve a leer el disco si ya está en memoria.
    int loadImage(const std::string& path);
    // Recorta un fotograma a su propio bitmap. Hay que llamarlo fuera de begin/end.
    int crop(int image, int x, int y, int w, int h, int outW, int outH);
    // srcW <= 0 dibuja el bitmap entero. El escalado de sprites es nearest-neighbor.
    void drawImage(int image, float x, float y, float w, float h, float opacity = 1, float srcX = 0, float srcY = 0, float srcW = 0, float srcH = 0, bool flipX = false);

    unsigned width() const { return width_; }
    unsigned height() const { return height_; }
    bool alive() const { return target_ != nullptr; }

private:
    IDWriteTextFormat* format(float size, bool bold, bool emoji, bool center, bool wrap);
    ID2D1SolidColorBrush* brush(Color color);
    ID2D1GradientStopCollection* gradientStops(Color top, Color bottom);
    void releaseDeviceResources();
    void restoreImages();
    std::wstring& scratch();

    HWND window_ = nullptr;
    unsigned width_ = 1;
    unsigned height_ = 1;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;
    std::vector<GfxImage> images_;
    std::map<std::string, int> imageCache_;
    bool decodeImage(GfxImage& image);
    struct FormatCache {
        int size10 = 0;
        bool bold = false;
        bool emoji = false;
        bool center = false;
        bool wrap = false;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    };
    struct GradientCache {
        unsigned top = 0;
        unsigned bottom = 0;
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> stops;
    };
    std::vector<FormatCache> formats_;
    std::vector<GradientCache> gradients_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid_;
    std::vector<std::wstring> texts_;
    std::size_t textCursor_ = 0;
    bool drawing_ = false;
    bool minimized_ = false;
    bool imagesDirty_ = false;
};

void fitView(float clientW, float clientH, float designW, float designH, float& scale, float& originX, float& originY);
Color colorHex(const std::string& hex, Color fallback = Color{1, 1, 1, 1});

}
