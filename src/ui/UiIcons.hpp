#pragma once
#include "../Assets.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
namespace stoutwall::ui {
using Microsoft::WRL::ComPtr;
struct CpuImage {UINT width=0,height=0;std::vector<BYTE> pixels;};
class RenderServices {
public:
    void Initialize(const std::wstring& runtime);
    std::shared_ptr<CpuImage> Decode(const std::vector<BYTE>& bytes,UINT maxWidth,UINT maxHeight);
    std::shared_ptr<CpuImage> Resource(const std::wstring& name);
    const std::wstring& Font() const noexcept {return font_;}
    ComPtr<ID2D1Factory> d2d;ComPtr<IDWriteFactory> write;ComPtr<IWICImagingFactory> wic;
    v6::AssetModule assets;HICON icon=nullptr;
    ~RenderServices();
private:
    std::wstring font_=L"Segoe UI";
    std::unordered_map<std::wstring,std::shared_ptr<CpuImage>> resources_;
};
class UiIcons {
public:
    void Draw(RenderServices&,ID2D1RenderTarget*,const std::wstring&,ID2D1Brush*,D2D1_RECT_F);
    void Reset(){bitmaps_.clear();}
private:
    std::unordered_map<std::wstring,ComPtr<ID2D1Bitmap>> bitmaps_;
};
}
