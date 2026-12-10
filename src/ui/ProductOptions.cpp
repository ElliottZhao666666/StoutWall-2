#include "UiSupport.hpp"
#include <shellapi.h>
#include <stdexcept>
namespace stoutwall {
using namespace ui;
namespace fs=std::filesystem;
ProductOptions ParseProductOptions(HINSTANCE instance) {
    ProductOptions options;
    options.runtime = ModuleDirectory(instance);

    int argc = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> arguments(
        CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
    if (!arguments) throw std::runtime_error("Unable to parse command line");
    const auto argv = arguments.get();
    for (int i = 1; i < argc; ++i) {
        const std::wstring argument(argv[i]);
        if (argument == L"--test-mode") {
            options.testMode = true;
            continue;
        }
        if (argument == L"--ui-test") {
            options.testMode = true;
            options.uiTest = true;
            continue;
        }
        // Older launchers may still pass this flag; explicit test flags take precedence.
        if (argument == L"--allow-wallpaper") continue;
        if (argument == L"-q") {
            options.quiet = true;
            continue;
        }
        const wchar_t* keys[] = {L"--data-root", L"--config", L"--proxy"};
        std::wstring* targets[] = {&options.dataRoot, &options.configPath, &options.proxy};
        bool consumed = false;
        for (size_t k = 0; k < _countof(keys); ++k) {
            const std::wstring prefix = std::wstring(keys[k]) + L"=";
            if (argument.compare(0, prefix.size(), prefix) == 0) *targets[k] = argument.substr(prefix.size());
            else if (argument == keys[k]) {
                if (i + 1 >= argc || argv[i + 1][0] == L'-')
                    throw std::runtime_error("Missing command-line option value");
                *targets[k] = argv[++i];
            } else {
                continue;
            }
            if (k < 2 && targets[k]->empty()) throw std::runtime_error("Data and config paths must not be empty");
            consumed = true;
            break;
        }
        if (!consumed) throw std::runtime_error("Unknown command-line option");
    }

    const auto productRoot = fs::absolute(DefaultDataRoot()).lexically_normal();
    const auto legacyRoot = fs::absolute(LegacyDataRoot()).lexically_normal();
    if (!options.testMode && (!options.dataRoot.empty() || !options.configPath.empty()))
        throw std::runtime_error("--data-root and --config require --test-mode or --ui-test");
    if (options.dataRoot.empty()) options.dataRoot = (options.testMode ? NewTestDataRoot() : productRoot).wstring();
    options.dataRoot = fs::absolute(options.dataRoot).lexically_normal().make_preferred().wstring();
    if (options.testMode && (IsWithin(productRoot, options.dataRoot) || IsWithin(options.dataRoot, productRoot) ||
                            IsWithin(legacyRoot, options.dataRoot) || IsWithin(options.dataRoot, legacyRoot)))
        throw std::runtime_error("The test data root must be separate from both product data roots");
    if (options.testMode && IsolatedDestination(options.dataRoot, options.dataRoot).empty())
        throw std::runtime_error("The isolated data root must not use a redirected directory");

    if (options.configPath.empty()) options.configPath = (fs::path(options.dataRoot) / L"StoutWall.cfg").wstring();
    options.configPath = fs::absolute(options.configPath).lexically_normal().make_preferred().wstring();
    if (!IsWithin(options.dataRoot, options.configPath) || IsWithin(options.configPath, options.dataRoot))
        throw std::runtime_error("--config must be located inside --data-root");
    if (options.testMode && IsolatedDestination(options.dataRoot, options.configPath).empty())
        throw std::runtime_error("The isolated config path must not use a redirected directory");
    return options;
}


}
