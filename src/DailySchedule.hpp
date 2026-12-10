#pragma once
#include <ctime>
#include <string>
#include <random>
#include <algorithm>
#include <cstdint>

namespace stoutwall {
// Wall-clock deadline; no polling thread. Retain the random choice until the
// next success, source change, or a clock change invalidates its local day.
class DailySchedule {
public:
    static std::tm Local(std::time_t now) {
        std::tm result{}; localtime_s(&result, &now); return result;
    }
    static std::wstring Date(std::time_t now) {
        const auto local = Local(now); wchar_t text[9]{};
        swprintf_s(text, L"%04d%02d%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
        return text;
    }
    template<class Random> void Plan(std::time_t now, unsigned source, bool complete, Random& random) {
        source_ = source; window_ = complete; plannedOn_ = Date(now);
        if (!complete) { due_ = now; return; }
        const int first = source == 3 ? 8 * 60 : 60;
        const int last = source == 3 ? 13 * 60 : 10 * 60;
        const int seconds = std::uniform_int_distribution<int>(first, last)(random);
        target_ = Local(now); ++target_.tm_mday; target_.tm_hour = 0;
        target_.tm_min = seconds / 60; target_.tm_sec = seconds % 60; target_.tm_isdst = -1;
        due_ = std::mktime(&target_);
    }
    void Retry(std::time_t now) { due_ = now + 60; window_ = false; plannedOn_ = Date(now); }
    template<class Random> void Recheck(std::time_t now, unsigned source, bool complete, Random& random) {
        if (!due_ || source != source_) { Plan(now, source, complete, random); return; }
        if (window_) {
            target_.tm_isdst = -1; const auto localDue = std::mktime(&target_);
            auto tomorrow = Local(now); ++tomorrow.tm_mday; tomorrow.tm_hour = 12;
            tomorrow.tm_min = tomorrow.tm_sec = 0; tomorrow.tm_isdst = -1;
            const auto targetDate = Date(localDue);
            if ((complete && targetDate == Date(std::mktime(&tomorrow))) ||
                (!complete && targetDate == Date(now) && localDue > now)) { due_ = localDue; return; }
        } else if (!complete && plannedOn_ == Date(now) && due_ > now && due_ <= now + 60) return;
        Plan(now, source, complete, random);
    }
    std::time_t Due() const { return due_; }
    std::uint32_t Remaining(std::time_t now) const {
        if (!due_) return 0;
        if (due_ <= now) return 1;
        return static_cast<std::uint32_t>((std::min)(static_cast<std::uint64_t>(due_ - now) * 1000,
                                                   std::uint64_t{0x7fffffff}));
    }
private:
    std::time_t due_ = 0; unsigned source_ = 0; bool window_ = false;
    std::wstring plannedOn_; std::tm target_{};
};
}
