#pragma once
#include "UiApp.hpp"
namespace stoutwall::ui {
enum class DialogKind { Confirm,Info,Theme,Location,Ios };
class ModalDialog final:public UiWindowBase {
public:
    ModalDialog(Application& a,DialogKind k):UiWindowBase(a.services,a.theme),app(a),kind(k){}
    ~ModalDialog() override;
    int Run(UiWindowBase&,const std::wstring&,const std::wstring& body=L"",const std::wstring& action=L"继续",bool danger=false);
    void OnPaint() override;void OnClick(int) override;void OnClose() override;
    bool OnMessage(UINT,WPARAM,LPARAM,LRESULT&) override;bool OnAnimate() override{return busy;}
    void OnDpiChanged() override;void Complete(bool ok,const std::wstring& message);void LibraryValidationComplete(bool,const std::wstring&);
    void OnFocusChanged() override;
    void OnThemeChanged() override{PositionEdits();}
    SWP_ThemeOptions options{};
private:
    Application& app;DialogKind kind;std::wstring body_,action_,path_,libraryStatus_;bool danger_=false;int result_=0;
    int libraryMode_=0;bool libraryValidated_=false,deleteOldLibrary_=false,startupSelection_=false;
    HWND owner_=nullptr,edit1_=nullptr,edit2_=nullptr;HBRUSH editBrush_=nullptr;HFONT editFont_=nullptr;
    void CreateEdits();void PositionEdits();void Combo(int,const std::vector<std::wstring>&,int,std::function<void(int)>);
    void ThemeForm();void LocationForm();void IosForm();std::wstring EditText(HWND);
};
}
