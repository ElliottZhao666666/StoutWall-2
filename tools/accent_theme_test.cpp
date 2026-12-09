#include "ui/UiTheme.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs=std::filesystem;
using namespace stoutwall::ui;
namespace {
size_t assertions=0,palettes=0;
double minimumOnAccent=21.,minimumAccentText=21.;
void Require(bool value,const char* reason){++assertions;if(!value)throw std::runtime_error(reason);}
bool Same(D2D1_COLOR_F a,D2D1_COLOR_F b){return a.r==b.r&&a.g==b.g&&a.b==b.b&&a.a==b.a;}
std::array<D2D1_COLOR_F,6> Surfaces(const Palette& c){return {c.soft,c.canvas,c.surface,c.control,c.hover,c.press};}
double TextContrast(const Palette& c,D2D1_COLOR_F ink){
    double result=21.;for(auto surface:Surfaces(c))result=std::min(result,Contrast(ink,surface));return result;
}
std::string Rgb(D2D1_COLOR_F color){
    std::ostringstream out;out<<'#'<<std::uppercase<<std::hex<<std::setfill('0');
    for(float channel:{color.r,color.g,color.b})out<<std::setw(2)<<static_cast<unsigned>(std::lround(channel*255.f));
    return out.str();
}
Palette Base(bool dark){UiTheme theme;theme.mode=dark?2:1;theme.followAccent=false;theme.Refresh();return theme.colors;}
void Verify(Palette base,D2D1_COLOR_F accent,bool dark){
    Palette c=base;ApplyAccent(c,accent,dark);++palettes;
    Require(c.accent.r==accent.r&&c.accent.g==accent.g&&c.accent.b==accent.b&&c.accent.a==1.f,
        "Accent must preserve the supplied RGB and become opaque");
    Require(Same(c.canvas,base.canvas)&&Same(c.surface,base.surface)&&Same(c.control,base.control)&&
        Same(c.hover,base.hover)&&Same(c.press,base.press)&&Same(c.border,base.border)&&
        Same(c.text,base.text)&&Same(c.secondary,base.secondary)&&Same(c.disabled,base.disabled)&&
        Same(c.danger,base.danger)&&Same(c.warning,base.warning),
        "Deriving accent roles must not change the base palette");
    Require(Same(c.onAccent,Hex(0))||Same(c.onAccent,Hex(0xffffff)),
        "Opaque accent content must be one of the two contrast candidates");
    const double on=Contrast(c.onAccent,c.accent);minimumOnAccent=std::min(minimumOnAccent,on);
    Require(on>=std::sqrt(21.)-1e-8,
        "An enabled primary label, check or thumb must retain the black/white contrast guarantee");
    Require(on>=Contrast(Hex(0),c.accent)&&on>=Contrast(Hex(0xffffff),c.accent),
        "Foreground must maximize contrast rather than follow light/dark appearance");
    for(auto surface:Surfaces(c)){
        const double text=Contrast(c.accentText,surface);minimumAccentText=std::min(minimumAccentText,text);
        Require(text>=4.5,
            "Tinted links/selected labels/menu checks must survive all six actual surfaces");
    }
    if(TextContrast(c,c.accent)>=4.5)Require(Same(c.accentText,c.accent),
        "An already readable accent must not be unnecessarily retinted");
    Palette repeated=c;ApplyAccent(repeated,accent,dark);
    Require(Same(c.accentText,repeated.accentText)&&Same(c.soft,repeated.soft)&&Same(c.onAccent,repeated.onAccent),
        "Refreshing the same accent must not accumulate tint changes");
    const auto disabledInk=ContrastForeground(c.disabled);
    Require(Contrast(disabledInk,c.disabled)>=4.5,
        "Disabled primary/check/thumb content must use the disabled fill, not the old accent");
}
void ReferenceChecks(){
    const auto black=Hex(0),white=Hex(0xffffff);
    Require(Contrast(black,white)==21.,"Black/white reference is 21:1");
    Require(Contrast(white,black)==21.&&Contrast(black,black)==1.,"Contrast must be symmetric and reflexive");
    struct Known {unsigned rgb;double luminance;bool black;};
    constexpr Known cases[]={
        {0x0078d4,.181864078157021,true},
        {0x2b7a62,.1531450043453444,false},
        {0x4aa688,.30505855807377075,true},
        {0x60cd8b,.48013519818818345,true},
        {0x97d937,.5648085322962175,true},
        {0xfadc0e,.7154209885781343,true},
        {0x757575,.17788841598362912,false},
        {0x767676,.18116424424986022,true}
    };
    for(const auto& item:cases){
        const auto c=Hex(item.rgb);
        Require(std::abs((Contrast(black,c)-1.)/20.-item.luminance)<1e-7,
            "sRGB relative luminance changed from an independently calculated reference");
        Require(Same(ContrastForeground(c),item.black?black:white),
            "Reference foreground selection changed");
    }
    const double crossover=std::sqrt(.0525)-.05;
    for(double delta:{-1e-5,1e-5}){
        const float channel=static_cast<float>(1.055*std::pow(crossover+delta,1./2.4)-.055);
        const auto grey=D2D1::ColorF(channel,channel,channel);
        Require(Same(ContrastForeground(grey),delta<0?white:black),
            "The crossover must occur at relative luminance 0.1791287847");
    }
    // Regression: the original near-black/white comparison cannot satisfy 4.5 here.
    const auto middle=Hex(0x7c7c7c);
    Require(Contrast(Hex(0x14171a),middle)<4.5&&Contrast(white,middle)<4.5,
        "Reference must expose the old near-black mid-luminance contrast gap");
    Require(Contrast(ContrastForeground(middle),middle)>=4.5,
        "Pure black must close the original contrast gap");
    Require(Contrast(white,Hex(0x4aa688))<3.&&Contrast(white,Hex(0x60cd8b))<3.,
        "Always-white thumbs/checks lose even 3:1 on these greens");
    // Regression: checking only soft overlooked selected-button hover/press surfaces.
    auto light=Base(false);ApplyAccent(light,Hex(0x0078d4),false);
    Require(Contrast(Hex(0x0078d4),light.press)<4.5&&Contrast(light.accentText,light.press)>=4.5,
        "Selected-label contrast must include its pressed background");
}
void WriteMatrix(const fs::path& output){
    std::ofstream csv(output/"accent-matrix.csv");
    Require(bool(csv),"Cannot create isolated matrix output");
    csv<<"appearance,accent,luminance,black_contrast,white_contrast,on_accent,accent_text,accent_text_min_contrast,disabled_fill,disabled_ink,disabled_contrast\n"<<std::fixed<<std::setprecision(8);
    constexpr unsigned accents[]={0x000000,0x0078d4,0x2b7a62,0x4aa688,0x60cd8b,0x97d937,0x14a600,0xfadc0e,0xff9c00,0x757575,0x767676,0x7c7c7c,0x808080,0xffffff};
    for(bool dark:{false,true})for(unsigned rgb:accents){
        Palette c=Base(dark);ApplyAccent(c,Hex(rgb),dark);const auto disabled=ContrastForeground(c.disabled);
        csv<<(dark?"dark":"light")<<','<<Rgb(c.accent)<<','<<(Contrast(Hex(0),c.accent)-1.)/20.
            <<','<<Contrast(Hex(0),c.accent)<<','<<Contrast(Hex(0xffffff),c.accent)<<','<<Rgb(c.onAccent)
            <<','<<Rgb(c.accentText)<<','<<TextContrast(c,c.accentText)<<','<<Rgb(c.disabled)
            <<','<<Rgb(disabled)<<','<<Contrast(disabled,c.disabled)<<'\n';
    }
    csv.close();Require(bool(csv),"Cannot finish isolated matrix output");
}
}
int wmain(int argc,wchar_t** argv){
    try {
        Require(argc==2,"usage: accent-theme-test ISOLATED_OUTPUT_DIR");
        const fs::path output=fs::absolute(argv[1]);Require(fs::is_directory(output),"Output root must already be isolated");
        ReferenceChecks();
        const auto light=Base(false),dark=Base(true);
        for(unsigned r=0;r<=16;++r)for(unsigned g=0;g<=16;++g)for(unsigned b=0;b<=16;++b){
            const auto accent=Hex(((r*255/16)<<16)|((g*255/16)<<8)|(b*255/16),.25f);
            Verify(light,accent,false);Verify(dark,accent,true);
            Palette a=light,c=dark;ApplyAccent(a,accent,false);ApplyAccent(c,accent,true);
            Require(Same(a.onAccent,c.onAccent),"The same RGB must choose the same foreground in both appearances");
        }
        for(unsigned gray=0;gray<=255;++gray){
            const auto accent=Hex(gray*0x010101u);Verify(light,accent,false);Verify(dark,accent,true);
        }
        WriteMatrix(output);
        // Read-only observation for screenshot comparison; no system setting is changed.
        ThemeColorProvider provider;const auto observed=provider.Get(false,true);
        std::cout<<std::fixed<<std::setprecision(8)<<"OBSERVED source="<<(provider.source==AccentSource::SystemAccent?"system":"fallback")
            <<" accent="<<Rgb(observed)<<" luminance="<<(Contrast(Hex(0),observed)-1.)/20.
            <<" foreground="<<Rgb(ContrastForeground(observed))<<"\n";
        std::ofstream summary(output/"accent-summary.json");
        summary<<std::setprecision(12)<<"{\n  \"result\": \"PASS\",\n  \"assertions\": "<<assertions
            <<",\n  \"palettes\": "<<palettes<<",\n  \"minimum_on_accent\": "<<minimumOnAccent
            <<",\n  \"minimum_accent_text\": "<<minimumAccentText<<"\n}\n";
        summary.close();if(!summary)throw std::runtime_error("Cannot finish isolated summary output");
        std::cout<<"PASS accent-theme assertions="<<assertions<<" palettes="<<palettes
            <<" minimum_on_accent="<<minimumOnAccent<<" minimum_accent_text="<<minimumAccentText<<"\n";
        return 0;
    } catch(const std::exception& error){std::cerr<<"FAIL accent-theme "<<error.what()<<"\n";return 1;}
}
