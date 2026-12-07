#include "ViewerWindow.hpp"
#include <algorithm>
namespace stoutwall::ui {
void ViewerWindow::OnPaint(){paint.Fill(Box(0,0,width,height),Hex(0x0b0c0e));if(!bitmap_&&image)bitmap_=paint.Upload(image);
    if(bitmap_){auto size=bitmap_->GetSize();if(mode==0)paint.Bitmap(bitmap_.Get(),Box(0,0,width,height),0,false);else if(mode==1){float w=size.width/Scale(),h=size.height/Scale();target->DrawBitmap(bitmap_.Get(),Box((width-w)/2,(height-h)/2,w,h));}
        else if(mode==2){if(!tile_)target->CreateBitmapBrush(bitmap_.Get(),D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP,D2D1_EXTEND_MODE_WRAP),&tile_);if(tile_){tile_->SetTransform(D2D1::Matrix3x2F::Scale(1/Scale(),1/Scale()));target->FillRectangle(Box(0,0,width,height),tile_.Get());}}
        else target->DrawBitmap(bitmap_.Get(),Box(0,0,width,height));}
    if(opacity>.01f){float x=(width-474)/2,y=height-78;paint.Fill(Box(x,y,474,46),Hex(0x121416,.78f*opacity),12);paint.Stroke(Box(x,y,474,46),Hex(0xffffff,.12f*opacity),12);
        const wchar_t* names[]={L"适应屏幕",L"居中",L"平铺",L"拉伸"};for(int i=0;i<4;++i){auto r=Box(x+8+i*96.f,y+6,90,34);if(mode==i)paint.Fill(r,Hex(0xffffff,.13f*opacity),7);paint.Text(names[i],r,13,Hex(0xffffff,opacity),false,false,DWRITE_TEXT_ALIGNMENT_CENTER);paint.HitArea(10+i,r);}
        paint.Line(x+399,y+11,x+399,y+35,Hex(0xffffff,.2f*opacity));paint.Icon(L"Dismiss",Box(x+422,y+13,20,20),Hex(0xffffff,opacity));paint.HitArea(20,Box(x+406,y+6,60,34),true,L"关闭大图");}
}
void ViewerWindow::OnClick(int id){if(id>=10&&id<=13){mode=id-10;Invalidate();}else if(id==20)OnClose();}
void ViewerWindow::OnPointerMove(){moved_=GetTickCount64();if(opacity<1){opacity=1;Invalidate();}}
bool ViewerWindow::OnAnimate(){if(!moved_)moved_=GetTickCount64();if(GetTickCount64()-moved_>1500&&opacity>0){opacity=std::max(0.f,opacity-.12f);return true;}return false;}
bool ViewerWindow::OnMessage(UINT m,WPARAM,LPARAM l,LRESULT& result){if(m==WM_CONTEXTMENU){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(p.x==-1){p={static_cast<LONG>(width*Scale()/2),static_cast<LONG>(height*Scale()/2)};}else ScreenToClient(hwnd,&p);std::vector<MenuItem> items={{L"适应屏幕"},{L"居中"},{L"平铺"},{L"拉伸"},{L"关闭",L"Dismiss"}};ShowMenu(*this,Box(p.x/Scale(),p.y/Scale(),1,1),items,mode,[this](int i){if(i==4)OnClose();else{mode=i;Invalidate();}});result=0;return true;}return false;}
}
