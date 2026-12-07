#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductBackend.hpp"
#include "ui/UiApp.hpp"
#include "ui/MainWindow.hpp"
#include "ui/WorkbenchWindow.hpp"
#include "ui/ViewerWindow.hpp"
#include "Assets.hpp"
#ifndef STOUTWALL_PREVIEW_BASELINE
#include "GalleryImage.hpp"
#endif
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <set>
#include <psapi.h>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
void Need(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class F> double Measure(F&& f) {
    const auto start = Clock::now(); f();
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
template<class F> void Samples(const char* name, int count, F&& f) {
    std::vector<double> values;
    for (int i = 0; i < count; ++i) values.push_back(Measure(f));
    std::sort(values.begin(), values.end());
    std::cout << name << ",n=" << count << ",p50_ms=" << values[count / 2]
              << ",p95_ms=" << values[(count - 1) * 95 / 100] << '\n';
}
std::vector<unsigned char> Read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
stoutwall::ProductSnapshot Run(stoutwall::ProductBackend& backend, stoutwall::ProductAction action,
                              int value = 0, const std::wstring& text = {}) {
    stoutwall::ProductRequest r{}; r.action = action; r.value = value; r.text = text;
    return backend.Execute(r);
}

#ifndef STOUTWALL_PREVIEW_BASELINE
void CheckLargeGalleryRead(const fs::path& runtime, const fs::path& root, const std::wstring& sourceDate) {
    Need(Library_OpenW(runtime.c_str(), (root / L"Gallery").c_str(), 0) == 0, "cannot reopen large-image fixture");
    struct Close { ~Close() { Library_Close(); } } close;
    std::vector<unsigned char> large;
    Need(stoutwall::ReadGalleryImage(sourceDate.c_str(), 1, large) > 0, "cannot read large-image source");
    Need(large.size() > 2 && large[large.size()-2] == 0xff && large.back() == 0xd9, "source JPEG lacks EOI");
    large.resize(large.size()-2);
    // Valid JPEG COM segments exercise the capacity retry without a new image dependency.
    while (large.size() <= 4 * 1024 * 1024) {
        large.insert(large.end(), {0xff, 0xfe, 0xff, 0xff});
        large.insert(large.end(), 65533, 0x41);
    }
    large.insert(large.end(), {0xff, 0xd9});
    std::wstring paths[5]; const wchar_t* inputs[5]{};
    for (int i=0; i<5; ++i) {
        std::vector<unsigned char> bytes = large;
        if (i) Need(stoutwall::ReadGalleryImage(sourceDate.c_str(), i+1, bytes)>0, "cannot read fixture size");
        paths[i]=(root/(L"import-size-"+std::to_wstring(i)+L".jpg")).wstring();
        std::ofstream file(paths[i], std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        Need(static_cast<bool>(file), "cannot write import fixture");
        inputs[i]=paths[i].c_str();
    }
    SWL_Record record{};
    Need(Library_Find(sourceDate.c_str(), &record)>=0, "cannot find fixture metadata");
    wcscpy_s(record.date,L"20990101");
    const auto imported = Library_ImportW(&record,inputs);
    if (imported<0) {
        wchar_t reason[2048]{}; Library_LastErrorW(reason,2048);
        std::wcerr << L"Large-image import error: " << imported << L" " << reason << L'\n';
    }
    Need(imported>=0, "cannot import large-image fixture");
    std::vector<unsigned char> actual;
    Need(stoutwall::ReadGalleryImage(record.date,1,actual)==static_cast<int32_t>(large.size()) && actual==large,
         "large-image capacity retry changed bytes");
    Need(Library_Delete(record.date)>=0, "cannot remove large-image fixture record");
    std::cout << "PASS: gallery read above 4 MiB preserves all " << large.size() << " bytes\n";
}
#endif

namespace stoutwall {
struct PreviewProbe {
    static void Check(const fs::path& runtime,const std::vector<unsigned char>& original,
                      const std::vector<unsigned char>& preview,const ProductSnapshot& snapshot) {
        using namespace ui;
        ProductOptions options;options.runtime=runtime.wstring();options.testMode=options.uiTest=true;
        Application app(GetModuleHandleW(nullptr),options);app.services.Initialize(options.runtime);
        app.theme.Load((runtime/L"benchmark-interface.ini").wstring());app.theme.mode=2;app.theme.Refresh();
        std::shared_ptr<CpuImage> image;
        Samples("viewer_decode_original_UHD",15,[&]{image=app.services.Decode(original,1920,1080);Need(static_cast<bool>(image),"original decode failed");});
        Samples("viewer_decode_display_source",15,[&]{image=app.services.Decode(preview,1920,1080);Need(static_cast<bool>(image),"preview decode failed");});
        Need(image->width==1920&&image->height==1080,"preview exceeds 1080p policy");
        std::cout<<"decoded_width="<<image->width<<",decoded_height="<<image->height<<",pixel_bytes="<<image->pixels.size()<<'\n';
        Need(!app.services.Decode({1,2,3},1920,1080),"corrupt image accepted");
        ProductSnapshot frameInput;frameInput.previewImage=preview;frameInput.selectedPreviewImage=preview;
        auto goodFrame=std::static_pointer_cast<FrameResult>(app.Frame(2,frameInput).payload);
        Need(goodFrame->current&&goodFrame->selected,"valid frame was not decoded");
        frameInput.previewImage={1,2,3};frameInput.selectedPreviewImage={1,2,3};
        auto badFrame=std::static_pointer_cast<FrameResult>(app.Frame(2,frameInput).payload);
        Need(!badFrame->current&&!badFrame->selected,"bad frame retained an unrelated old image");
        std::cout<<"PASS: invalid image clears the old decoded frame\n";
        auto thumb=app.services.Decode(preview,264,149);Need(thumb&&thumb->width<=264&&thumb->height<=149,"thumbnail decode was not scaled");
        std::cout<<"thumbnail_pixel_bytes="<<thumb->pixels.size()<<'\n';
        app.snapshot=snapshot;app.ready=true;app.busy=true;
        MainWindow main(app);
        // Keep the product's real order: its main window has already presented
        // before the user opens the workbench. Report the cold first frame too.
        std::cout<<"main_cold_create_and_first_paint_ms="<<Measure([&]{Need(main.Create(L"Benchmark main",560,620),"main create failed");ShowWindow(main.hwnd,SW_SHOWNOACTIVATE);UpdateWindow(main.hwnd);})<<'\n';
        WorkbenchWindow gallery(app);
        std::cout<<"workbench_create_and_skeleton_ms="<<Measure([&]{Need(gallery.Create(L"Benchmark workbench",1040,660,main.hwnd),"workbench create failed");ShowWindow(gallery.hwnd,SW_SHOWNOACTIVATE);UpdateWindow(gallery.hwnd);})<<'\n';
        Need(!GetWindow(gallery.hwnd,GW_CHILD),"native workbench children remain");
        ViewerWindow viewer(app);viewer.image=image;
        Need(viewer.Create(L"Benchmark viewer",1920,1080,nullptr,true),"viewer create failed");
        std::cout<<"viewer_first_paint_ms="<<Measure([&]{ShowWindow(viewer.hwnd,SW_SHOWNOACTIVATE);UpdateWindow(viewer.hwnd);})<<'\n';
        auto identity=viewer.BitmapIdentity();Need(identity,"viewer bitmap missing");
        Samples("viewer_mode_repaint",40,[&]{viewer.mode=(viewer.mode+1)%4;viewer.Invalidate();UpdateWindow(viewer.hwnd);});
        Need(viewer.BitmapIdentity()==identity,"mode changes recreated D2D bitmap");
        SendMessageW(viewer.hwnd,WM_DISPLAYCHANGE,0,0);viewer.Invalidate();UpdateWindow(viewer.hwnd);
        Need(viewer.BitmapIdentity(),"target recreation failed");
        Need(Contrast(app.theme.colors.accentText,app.theme.colors.soft)>=4.5,"accent text contrast too low");
        Need(Contrast(app.theme.colors.onAccent,app.theme.colors.accent)>=4.5,"button contrast too low");
        using MemoryFn=BOOL(WINAPI*)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
        auto memory=reinterpret_cast<MemoryFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));
        PROCESS_MEMORY_COUNTERS_EX counters{};counters.cb=sizeof(counters);
        if(memory&&memory(GetCurrentProcess(),reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&counters),sizeof(counters)))
            std::cout<<"probe_peak_working_set_bytes="<<counters.PeakWorkingSetSize<<",probe_current_private_bytes="<<counters.PrivateUsage<<'\n';
        viewer.Destroy();gallery.Destroy();main.Destroy();
        std::cout<<"PASS: D2D1 HWND renderer, DWrite, scaled thumbnail, retained bitmap, device recreation, contrast\n";
    }
};
}

int wmain(int argc, wchar_t** argv) {
    try {
        Need(argc == 4, "usage: preview-benchmark runtime fixture new-root");
        std::cout << std::fixed << std::setprecision(3) << std::unitbuf;
        const fs::path runtime = fs::absolute(argv[1]), fixture = fs::absolute(argv[2]), root = fs::absolute(argv[3]);
        Need(!fs::exists(root), "benchmark root must be new");
        fs::create_directories(root / L"Gallery");
        for (const auto& file : fs::directory_iterator(fixture))
            if (file.is_regular_file()) fs::copy_file(file.path(), root / L"Gallery" / file.path().filename());
        Need(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)), "COM initialization failed");
        {
            stoutwall::ProductBackend backend;
            stoutwall::ProductSnapshot snapshot;
            std::cout << "initialize_ms=" << Measure([&] {
                snapshot = backend.Initialize(runtime.wstring(), root.wstring(), (root / L"test.cfg").wstring(), true, nullptr, L"");
            }) << '\n';
            std::cout << "first_gallery_mode_ms=" << Measure([&] { snapshot = Run(backend, stoutwall::ProductAction::ChangeMode, SWP_GALLERY); }) << '\n';
            Need(snapshot.config.currentWall.size == SWN_UHD, "benchmark not using UHD");
            const auto records = snapshot.records;
            size_t nextRecord = 1;
            Samples("uncached_record_select_UHD", 8, [&] {
                const std::wstring nextDate = records[nextRecord++ % records.size()].date;
                snapshot = Run(backend, stoutwall::ProductAction::BrowseSelect, 0, nextDate);
            });
            snapshot = Run(backend, stoutwall::ProductAction::ChangeMode, SWP_GALLERY);
            const std::wstring date = snapshot.current.date;
            Run(backend, stoutwall::ProductAction::BrowseSelect, 0, date);
            Samples("warm_browse_select_UHD", 25, [&] { snapshot = Run(backend, stoutwall::ProductAction::BrowseSelect, 0, date); });
            Samples("warm_gallery_mode_UHD", 15, [&] { snapshot = Run(backend, stoutwall::ProductAction::ChangeMode, SWP_GALLERY); });
            const auto original = snapshot.image;
            std::vector<unsigned char> preview = original;
#ifndef STOUTWALL_PREVIEW_BASELINE
            preview = snapshot.previewImage;
            Need(!preview.empty() && preview != original, "UHD snapshot did not separate preview");
            const auto selected = Run(backend, stoutwall::ProductAction::BrowseSelect, 0, date);
            Need(selected.selectedPreviewImage == preview, "selected and current preview differ");
#endif
            Run(backend, stoutwall::ProductAction::SaveCurrent, 0, (root / L"saved-UHD.jpg").wstring());
            Run(backend, stoutwall::ProductAction::ExportBrowse, 1, (root / L"exported-UHD.jpg").wstring());
            Need(Read(root / L"saved-UHD.jpg") == original && Read(root / L"exported-UHD.jpg") == original,
                 "UHD save or export changed original bytes");
            std::ofstream previewFile(root / L"preview.jpg", std::ios::binary);
            previewFile.write(reinterpret_cast<const char*>(preview.data()), static_cast<std::streamsize>(preview.size())); previewFile.close();
            stoutwall::PreviewProbe::Check(runtime,original,preview,snapshot);
            Run(backend, stoutwall::ProductAction::Shutdown);
#ifndef STOUTWALL_PREVIEW_BASELINE
            CheckLargeGalleryRead(runtime, root, date);
#endif
            std::cout << "PASS: isolated preview benchmark and original-size save/export\n";
        }
        CoUninitialize(); return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}
