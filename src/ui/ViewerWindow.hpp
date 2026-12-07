#pragma once
#include "UiApp.hpp"
namespace stoutwall::ui {
class ViewerWindow final:public UiWindowBase {
public:
    explicit ViewerWindow(Application& a):UiWindowBase(a.services,a.theme){}
    std::shared_ptr<CpuImage> image;
    void OnPaint() override;void OnClick(int) override;void OnDoubleClick(int) override{OnClose();}
    void OnPointerMove() override;bool OnAnimate() override;bool OnMessage(UINT,WPARAM,LPARAM,LRESULT&) override;
    void OnResourcesLost() override{bitmap_.Reset();tile_.Reset();}
    int mode=0;float opacity=1;
    const void* BitmapIdentity() const{return bitmap_.Get();}
private:
    ComPtr<ID2D1Bitmap> bitmap_;ComPtr<ID2D1BitmapBrush> tile_;ULONGLONG moved_=0;
};
}
