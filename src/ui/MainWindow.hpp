#pragma once
#include "UiApp.hpp"
namespace stoutwall::ui {
class MainWindow final:public UiWindowBase {
public:
    explicit MainWindow(Application& a):UiWindowBase(a.services,a.theme),app(a){}
    void OnPaint() override;void OnClick(int) override;void OnClose() override;
    bool OnMessage(UINT,WPARAM,LPARAM,LRESULT&) override;
    void OnScroll(float,float,float) override;bool OnAnimate() override;
    int page=0;float scroll=0,targetScroll=0;
private:
    Application& app;
    float settingsMaximumScroll_=278;
    void Home();void Settings();void About();
    void Select(int,const std::vector<std::wstring>&,int,std::function<void(int)>);
};
}
