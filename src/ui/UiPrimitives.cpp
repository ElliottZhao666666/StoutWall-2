#include "UiPrimitives.hpp"
#include "UiWindowBase.hpp"
#include <algorithm>
#include <cmath>
namespace stoutwall::ui {
D2D1_SIZE_F MeasureText(RenderServices& services,const std::wstring& text,float size,bool bold,float width){
    if(text.empty()||!services.write)return D2D1::SizeF(0,0);
    ComPtr<IDWriteTextFormat> format;ComPtr<IDWriteTextLayout> layout;
    if(FAILED(services.write->CreateTextFormat(services.Font().c_str(),nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",&format)))return D2D1::SizeF(0,size*1.3f);
    format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,size*1.3f,size*1.05f);
    if(FAILED(services.write->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),format.Get(),width,32768,&layout)))return D2D1::SizeF(0,size*1.3f);
    DWRITE_TEXT_METRICS m{};if(FAILED(layout->GetMetrics(&m)))return D2D1::SizeF(0,size*1.3f);
    return D2D1::SizeF(std::ceil(m.widthIncludingTrailingWhitespace),std::ceil(m.height));
}
bool Painter::Begin(ID2D1HwndRenderTarget* t,int h,int p,int f){target=t;hover_=h;press_=p;focus_=f;hits.clear();scrollTracks.clear();clips_.clear();if(!brush_)target->CreateSolidColorBrush(theme.colors.text,&brush_);return brush_!=nullptr;}
void Painter::Reset(){brush_.Reset();icons_.Reset();images_.clear();target=nullptr;}
void Painter::Fill(D2D1_RECT_F r,D2D1_COLOR_F c,float radius){if(!brush_)return;brush_->SetColor(c);if(radius)target->FillRoundedRectangle(D2D1::RoundedRect(r,radius,radius),brush_.Get());else target->FillRectangle(r,brush_.Get());}
void Painter::Stroke(D2D1_RECT_F r,D2D1_COLOR_F c,float radius,float width){brush_->SetColor(c);if(radius)target->DrawRoundedRectangle(D2D1::RoundedRect(r,radius,radius),brush_.Get(),width);else target->DrawRectangle(r,brush_.Get(),width);}
void Painter::Line(float x,float y,float xx,float yy,D2D1_COLOR_F c,float width){brush_->SetColor(c);target->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(xx,yy),brush_.Get(),width);}
void Painter::Text(const std::wstring& text,D2D1_RECT_F r,float size,D2D1_COLOR_F color,bool bold,bool wrap,DWRITE_TEXT_ALIGNMENT align,bool path){
    if(text.empty())return;const int key=static_cast<int>(size*10)*100+(bold?50:0)+(wrap?10:0)+static_cast<int>(align)+(path?1000000:0);
    auto& format=formats_[key];if(!format){
        services.write->CreateTextFormat(services.Font().c_str(),nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",&format);
        if(!format)return;format->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);format->SetTextAlignment(align);
        format->SetParagraphAlignment(wrap?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,size*1.3f,size*1.05f);
        ComPtr<IDWriteInlineObject> ellipsis;services.write->CreateEllipsisTrimmingSign(format.Get(),&ellipsis);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,path?static_cast<UINT32>(L'\\'):0u,path?1u:0u};format->SetTrimming(&trim,ellipsis.Get());}
    brush_->SetColor(color);target->DrawTextW(text.c_str(),static_cast<UINT32>(text.size()),format.Get(),r,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Painter::Icon(const std::wstring& icon,D2D1_RECT_F r,D2D1_COLOR_F c){brush_->SetColor(c);icons_.Draw(services,target,icon,brush_.Get(),r);}
void Painter::HitArea(int id,D2D1_RECT_F r,bool enabled,const std::wstring& tooltip){for(auto clip:clips_){r.left=std::max(r.left,clip.left);r.top=std::max(r.top,clip.top);r.right=std::min(r.right,clip.right);r.bottom=std::min(r.bottom,clip.bottom);}if(r.right>r.left&&r.bottom>r.top)hits.push_back({id,r,enabled,tooltip});}
void Painter::Button(int id,D2D1_RECT_F r,const std::wstring& label,const std::wstring& icon,ButtonStyle style,bool enabled,const std::wstring& tip,bool leading){
    auto& c=theme.colors;D2D1_COLOR_F bg=c.control,fg=enabled?c.text:c.disabled;
    if(style==ButtonStyle::Plain)bg=D2D1::ColorF(0,0.f);
    if(style==ButtonStyle::Primary){bg=enabled?c.accent:c.disabled;fg=enabled?c.onAccent:ContrastForeground(bg);}
    if(style==ButtonStyle::Selected){bg=c.soft;fg=c.accentText;}
    if(style==ButtonStyle::Danger){bg=c.danger;fg=Hex(0xffffff);}
    if(style==ButtonStyle::DangerPlain){bg=D2D1::ColorF(0,0.f);fg=enabled?c.danger:c.disabled;}
    if(style==ButtonStyle::DangerOutline){bg=c.surface;fg=enabled?c.danger:c.disabled;}
    if(style==ButtonStyle::Warning){bg=c.soft;fg=c.warning;}
    if(enabled&&id==hover_&&style!=ButtonStyle::Danger&&style!=ButtonStyle::Primary){if(style==ButtonStyle::DangerOutline){bg=id==press_?c.danger:c.danger;fg=Hex(0xffffff);}else bg=id==press_?c.press:c.hover;}
    Fill(r,bg,7);if(style==ButtonStyle::Normal)Stroke(r,c.border,7);if(style==ButtonStyle::DangerOutline)Stroke(r,enabled&&id==hover_?c.danger:Hex(theme.Dark()?0x74434b:0xe7aeb5),7);
    if(id==focus_&&enabled)Stroke(Box(r.left+2,r.top+2,r.right-r.left-4,r.bottom-r.top-4),c.accent,6,1);
    float ih=18,iw=18,x=r.left+(r.right-r.left-iw)/2,y=(r.top+r.bottom-ih)/2;
    float labelWidth=0;
    if(!label.empty())labelWidth=std::min(MeasureText(services,label).width,std::max(0.f,r.right-r.left-(icon.empty()?16.f:42.f)));
    if(!icon.empty()&&!label.empty())x=leading?r.left+12:(r.left+r.right-(iw+6+labelWidth))/2;
    if(!icon.empty())Icon(icon,Box(x,y,iw,ih),fg);
    if(!label.empty())Text(label,Box(icon.empty()?(leading?r.left+12:(r.left+r.right-labelWidth)/2):x+iw+6,r.top,labelWidth+1,r.bottom-r.top),13,fg);
    HitArea(id,r,enabled,tip);
}
void Painter::Toggle(int id,D2D1_RECT_F r,bool on,bool enabled,const std::wstring& tip){
    // Keep thumb contrast tied to its actual track; disabled tracks are not accent-colored.
    auto& c=theme.colors;Fill(r,on?(enabled?c.accent:c.disabled):c.control,11);if(!on)Stroke(r,c.border,11);
    Fill(Box(on?r.right-19:r.left+3,r.top+3,16,16),on?(enabled?c.onAccent:ContrastForeground(c.disabled)):(enabled?c.secondary:c.disabled),8);HitArea(id,r,enabled,tip);
}
void Painter::Check(int id,D2D1_RECT_F r,const std::wstring& label,bool on,bool enabled){
    auto& c=theme.colors;auto square=Box(r.left,r.top+(r.bottom-r.top-16)/2,16,16);const auto fill=on?(enabled?c.accent:c.disabled):c.control;Fill(square,fill,4);Stroke(square,on?fill:(theme.Dark()?Hex(0x505863):Hex(0xb5bcc4)),4);
    if(on)Icon(L"Checkmark",square,enabled?c.onAccent:ContrastForeground(fill));Text(label,Box(r.left+24,r.top,r.right-r.left-24,r.bottom-r.top),13,enabled?c.text:c.disabled);HitArea(id,r,enabled);
}
void Painter::Combo(int id,D2D1_RECT_F r,const std::wstring& value,bool enabled){
    auto& c=theme.colors;Fill(r,id==hover_?c.hover:c.control,7);Stroke(r,c.border,7);Text(value,Box(r.left+10,r.top,r.right-r.left-34,r.bottom-r.top),12.5f,enabled?c.text:c.disabled);Icon(L"ChevronDown",Box(r.right-23,(r.top+r.bottom-12)/2,12,12),enabled?c.secondary:c.disabled);HitArea(id,r,enabled);
}
void Painter::Scrollbar(D2D1_RECT_F r,float offset,float total){float view=r.bottom-r.top;if(total<=view)return;float h=std::max(24.f,view*view/total);Fill(Box(r.right-4,r.top+(view-h)*offset/(total-view),4,h),theme.colors.border,2);scrollTracks.push_back({Box(r.right-10,r.top,12,view),offset,total});}
void Painter::Progress(D2D1_RECT_F r,float value){Fill(r,theme.colors.control,3);float w=(r.right-r.left)*(value<0?.28f:std::clamp(value,0.f,1.f));float x=value<0?static_cast<float>(GetTickCount64()%1600)/1600.f*(r.right-r.left-w):0;Fill(Box(r.left+x,r.top,w,r.bottom-r.top),theme.colors.accent,3);}
ComPtr<ID2D1Bitmap> Painter::Upload(const std::shared_ptr<CpuImage>& image){ComPtr<ID2D1Bitmap> out;if(image&&!image->pixels.empty())target->CreateBitmap(D2D1::SizeU(image->width,image->height),image->pixels.data(),image->width*4,D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&out);return out;}
void Painter::Bitmap(ID2D1Bitmap* bitmap,D2D1_RECT_F r,float radius,bool cover,float opacity){
    if(!bitmap)return;const auto s=bitmap->GetSize();float scale=cover?std::max((r.right-r.left)/s.width,(r.bottom-r.top)/s.height):std::min((r.right-r.left)/s.width,(r.bottom-r.top)/s.height);
    if(!cover){float w=s.width*scale,h=s.height*scale;r=Box((r.left+r.right-w)/2,(r.top+r.bottom-h)/2,w,h);}
    ComPtr<ID2D1BitmapBrush> brush;target->CreateBitmapBrush(bitmap,D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP,D2D1_EXTEND_MODE_CLAMP,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),&brush);
    if(!brush)return;brush->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale)*D2D1::Matrix3x2F::Translation((r.left+r.right-s.width*scale)/2,(r.top+r.bottom-s.height*scale)/2));brush->SetOpacity(opacity);
    target->FillRoundedRectangle(D2D1::RoundedRect(r,radius,radius),brush.Get());
}
void Painter::Image(const std::shared_ptr<CpuImage>& image,D2D1_RECT_F r,float radius,bool cover){if(!image)return;for(auto it=images_.begin();it!=images_.end();){if(it->first!=image.get()&&it->second.cpu.use_count()==1)it=images_.erase(it);else ++it;}auto& cached=images_[image.get()];if(!cached.bitmap){cached.cpu=image;cached.bitmap=Upload(image);}Bitmap(cached.bitmap.Get(),r,radius,cover);if(images_.size()>12){for(auto it=images_.begin();it!=images_.end();){if(it->first!=image.get()&&it->second.cpu.use_count()==1)it=images_.erase(it);else ++it;}}}
void Painter::Clip(D2D1_RECT_F r){clips_.push_back(r);target->PushAxisAlignedClip(r,D2D1_ANTIALIAS_MODE_ALIASED);}
void Painter::Unclip(){if(!clips_.empty())clips_.pop_back();target->PopAxisAlignedClip();}

}
