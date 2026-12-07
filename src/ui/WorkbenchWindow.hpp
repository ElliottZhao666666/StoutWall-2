#pragma once
#include "UiApp.hpp"
#include <unordered_map>
namespace stoutwall::ui {
class WorkbenchWindow final:public UiWindowBase {
public:
    explicit WorkbenchWindow(Application& a):UiWindowBase(a.services,a.theme),app(a){}
    void OnPaint() override;void OnClick(int) override;void OnDoubleClick(int) override;
    void OnScroll(float,float,float) override;bool OnAnimate() override;
    void OnResourcesLost() override;void OnDpiChanged() override;
    void Accept(const ThumbnailResult&);void Refresh(bool invalidate=false);
    size_t CacheBytes() const{return cacheBytes_;}size_t CacheCount() const{return cache_.size();}
    bool favoritesOnly=false;float scroll=0,targetScroll=0,detailScroll=0,detailTarget=0;
private:
    struct Tile {ComPtr<ID2D1Bitmap> bitmap;std::shared_ptr<CpuImage> pending;size_t bytes=0;uint64_t used=0;bool failed=false;};
    Application& app;std::unordered_map<std::wstring,Tile> cache_;size_t cacheBytes_=0;uint64_t clock_=0;float detailTotal_=270;
    void Grid();void Details();void RequestVisible();void Trim();
};
}
