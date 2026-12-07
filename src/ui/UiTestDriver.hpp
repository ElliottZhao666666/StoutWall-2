#pragma once
#include <fstream>
#include <vector>
#include <string>
namespace stoutwall::ui {
class Application;
// Purpose-built in-process test API. Enabled only by --ui-test and a script
// under that run's isolated data root; no system input injection is performed.
class UiTestDriver {
public:
    explicit UiTestDriver(Application&);void Tick();
private:
    Application& app;std::vector<std::wstring> lines_;size_t index_=0;int wait_=0;bool failed_=false;
    std::ofstream log_;void Check(bool,const std::string&);
};
}
