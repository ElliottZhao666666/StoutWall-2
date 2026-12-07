#include "UiIcons.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>
namespace stoutwall::ui {
void RenderServices::Initialize(const std::wstring& runtime) {
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED,d2d.GetAddressOf()))||
       FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write.GetAddressOf())))||
       FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(wic.GetAddressOf()))))throw std::runtime_error("Cannot initialize Direct2D / DirectWrite / WIC");
    if(!assets.Open((std::filesystem::path(runtime)/L"assets.dll").wstring()))throw std::runtime_error("Cannot open assets.dll");
    icon=assets.LoadIcon(L"IMG/icon",32,32);
    ComPtr<IDWriteFontCollection> fonts;write->GetSystemFontCollection(&fonts);
    for(auto name:{L"Microsoft YaHei UI",L"Microsoft YaHei",L"Segoe UI"}) {
        UINT32 index=0;BOOL exists=FALSE;
        if(fonts&&SUCCEEDED(fonts->FindFamilyName(name,&index,&exists))&&exists){font_=name;break;}
    }
}
RenderServices::~RenderServices(){if(icon)DestroyIcon(icon);}
std::shared_ptr<CpuImage> RenderServices::Decode(const std::vector<BYTE>& bytes,UINT maxWidth,UINT maxHeight) {
    if(bytes.empty()||bytes.size()>MAXDWORD||!maxWidth||!maxHeight)return {};
    ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;
    if(FAILED(wic->CreateStream(&stream))||FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()),static_cast<DWORD>(bytes.size())))||
       FAILED(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder))||FAILED(decoder->GetFrame(0,&frame)))return {};
    UINT width=0,height=0;if(FAILED(frame->GetSize(&width,&height))||!width||!height)return {};
    const double scale=std::min({1.,static_cast<double>(maxWidth)/width,static_cast<double>(maxHeight)/height});
    UINT w=std::max(1u,static_cast<UINT>(width*scale)),h=std::max(1u,static_cast<UINT>(height*scale));
    if(static_cast<uint64_t>(w)*h>48ull*1024*1024/4)return {};
    ComPtr<IWICBitmapSource> source;
    if(w!=width||h!=height){
        ComPtr<IWICBitmapScaler> scaler;
        if(FAILED(wic->CreateBitmapScaler(&scaler))||FAILED(scaler->Initialize(frame.Get(),w,h,WICBitmapInterpolationModeFant)))return {};
        scaler.As(&source);
    }else frame.As(&source);
    ComPtr<IWICFormatConverter> converter;
    if(FAILED(wic->CreateFormatConverter(&converter))||FAILED(converter->Initialize(source.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return {};
    auto out=std::make_shared<CpuImage>();out->width=w;out->height=h;out->pixels.resize(static_cast<size_t>(w)*h*4);
    if(FAILED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(out->pixels.size()),out->pixels.data())))return {};return out;
}
std::shared_ptr<CpuImage> RenderServices::Resource(const std::wstring& name) {
    auto it=resources_.find(name);if(it!=resources_.end())return it->second;
    const BYTE* data=nullptr;DWORD size=0;if(!assets.Bytes(name,&data,&size))return {};
    auto decoded=Decode(std::vector<BYTE>(data,data+size),2048,2048);resources_[name]=decoded;return decoded;
}
void UiIcons::Draw(RenderServices& services,ID2D1RenderTarget* target,const std::wstring& name,ID2D1Brush* brush,D2D1_RECT_F rect) {
    auto& bitmap=bitmaps_[name];
    if(!bitmap){auto cpu=services.Resource(L"ICON/"+name);if(!cpu)return;
        target->CreateBitmap(D2D1::SizeU(cpu->width,cpu->height),cpu->pixels.data(),cpu->width*4,
            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&bitmap);}
    if(!bitmap)return;const auto mode=target->GetAntialiasMode();target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    target->FillOpacityMask(bitmap.Get(),brush,D2D1_OPACITY_MASK_CONTENT_GRAPHICS,&rect);target->SetAntialiasMode(mode);
}
}
