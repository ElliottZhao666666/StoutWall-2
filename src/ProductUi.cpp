#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductUi.hpp"
#include "ui/UiApp.hpp"
#include <stdexcept>
namespace stoutwall {
struct ProductUi::State {
    ui::Application app;
    State(HINSTANCE h,ProductOptions o):app(h,std::move(o)){}
};
ProductUi::ProductUi(HINSTANCE h,ProductOptions o):state_(std::make_unique<State>(h,std::move(o))){}
ProductUi::~ProductUi()=default;
int ProductUi::Run(int show){return state_->app.Run(show);}
}
#ifdef STOUTWALL_PRODUCT_UI_ENTRY
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int show){
    stoutwall::ui::InitializeDpiAwareness();
    const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int code=2;
    try {stoutwall::ProductUi app(h,stoutwall::ParseProductOptions(h));code=app.Run(show);}
    catch(const std::exception&){MessageBoxW(nullptr,L"无法启动胖哥每日壁纸，请检查程序文件与数据目录。",L"胖哥每日壁纸",MB_OK|MB_ICONERROR);}
    if(SUCCEEDED(com))CoUninitialize();return code;
}
#endif
