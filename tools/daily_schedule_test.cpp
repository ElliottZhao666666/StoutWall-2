#include "../src/DailySchedule.hpp"
#include <cassert>
#include <iostream>
#include <cstdlib>
using stoutwall::DailySchedule;
std::time_t At(int y,int m,int d,int h=12,int minute=0,int second=0) {
    std::tm t{};t.tm_year=y-1900;t.tm_mon=m-1;t.tm_mday=d;
    t.tm_hour=h;t.tm_min=minute;t.tm_sec=second;t.tm_isdst=-1;return std::mktime(&t);
}
int main(){
    _putenv_s("TZ","CST-8");_tzset();std::mt19937 random(4242);
    for(unsigned source=1;source<=3;++source)for(int i=0;i<1000;++i){
        DailySchedule s;auto now=At(2026,12,9);s.Plan(now,source,true,random);
        auto t=DailySchedule::Local(s.Due());int seconds=t.tm_hour*3600+t.tm_min*60+t.tm_sec;
        assert(DailySchedule::Date(s.Due())==L"20261210");
        assert(seconds>=(source==3?480:60)&&seconds<=(source==3?780:600));
        auto due=s.Due();s.Recheck(now,source,true,random);assert(due==s.Due());
        s.Recheck(At(2026,12,10,0),source,false,random);assert(due==s.Due());
        s.Recheck(due+3600,source,false,random);assert(s.Remaining(due+3600)==1);
        s.Retry(due+3600);assert(s.Remaining(due+3600)==60000);
    }
    for(const auto& now:{At(2026,12,31),At(2028,2,28),At(2028,2,29),At(2026,2,28)}){
        DailySchedule s;s.Plan(now,2,true,random);auto next=DailySchedule::Local(now);++next.tm_mday;
        assert(DailySchedule::Date(s.Due())==DailySchedule::Date(std::mktime(&next)));
    }
    DailySchedule s;auto now=At(2026,12,9);s.Plan(now,2,false,random);assert(s.Due()==now);
    s.Plan(now,3,true,random);s.Recheck(At(2026,12,7),3,false,random);assert(s.Due()==At(2026,12,7));
    s.Plan(now,2,true,random);s.Recheck(now,3,true,random);auto t=DailySchedule::Local(s.Due());
    assert(t.tm_min>=8&&t.tm_min<=13);
    _putenv_s("TZ","EST5EDT");_tzset();
    for(auto before:{At(2027,3,13),At(2027,11,6)}){
        s.Plan(before,3,true,random);auto due=s.Due();s.Recheck(before,3,true,random);
        assert(s.Due()==due);assert(DailySchedule::Local(due).tm_hour==0);
    }
    std::cout<<"PASS: daily windows, fixed deadline, stale/retry, resume, clock changes, month/year/leap and DST boundaries.\n";
}
