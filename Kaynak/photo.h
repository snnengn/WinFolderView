#pragma once
// Photo widget: a print with a white border, held by a strip of tape.
#include <windows.h>
#include <objidl.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"windowscodecs.lib")

struct PhotoImage {
    int width=0,height=0;
    std::vector<DWORD> pixels; // premultiplied BGRA
};

// Reads any format Windows has a codec for, turned upright and reduced in size.
// The file is closed afterwards. Runs on a worker thread.
inline std::shared_ptr<PhotoImage> decodePhoto(const std::wstring& path) {
    using Microsoft::WRL::ComPtr;
    constexpr UINT longest=1600;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame))) return nullptr;
    UINT w=0,h=0;
    if(FAILED(frame->GetSize(&w,&h)) || !w || !h) return nullptr;

    USHORT orientation=1;
    ComPtr<IWICMetadataQueryReader> metadata;
    if(SUCCEEDED(frame->GetMetadataQueryReader(&metadata))) {
        for(const wchar_t* query:{L"/app1/ifd/{ushort=274}",L"/ifd/{ushort=274}"}) {
            PROPVARIANT value;
            PropVariantInit(&value);
            if(SUCCEEDED(metadata->GetMetadataByName(query,&value)) && value.vt==VT_UI2) orientation=value.uiVal;
            PropVariantClear(&value);
        }
    }
    // WIC mirrors first and rotates afterwards.
    constexpr int transforms[]={WICBitmapTransformRotate0,WICBitmapTransformRotate0,
        WICBitmapTransformFlipHorizontal,WICBitmapTransformRotate180,WICBitmapTransformFlipVertical,
        WICBitmapTransformRotate270|WICBitmapTransformFlipHorizontal,WICBitmapTransformRotate90,
        WICBitmapTransformRotate90|WICBitmapTransformFlipHorizontal,WICBitmapTransformRotate270};

    ComPtr<IWICBitmapSource> source=frame;
    if(std::max(w,h)>longest) {
        ComPtr<IWICBitmapScaler> scaler;
        double scale=double(longest)/std::max(w,h);
        if(FAILED(factory->CreateBitmapScaler(&scaler)) ||
           FAILED(scaler->Initialize(source.Get(),std::max(1u,UINT(w*scale)),std::max(1u,UINT(h*scale)),
                                     WICBitmapInterpolationModeFant))) return nullptr;
        source=scaler;
    }
    ComPtr<IWICFormatConverter> converter;
    if(FAILED(factory->CreateFormatConverter(&converter)) ||
       FAILED(converter->Initialize(source.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
                                    nullptr,0,WICBitmapPaletteTypeCustom))) return nullptr;
    source=converter;
    if(orientation>1 && orientation<=8) {
        ComPtr<IWICBitmap> cached;
        ComPtr<IWICBitmapFlipRotator> rotator;
        if(FAILED(factory->CreateBitmapFromSource(source.Get(),WICBitmapCacheOnLoad,&cached)) ||
           FAILED(factory->CreateBitmapFlipRotator(&rotator)) ||
           FAILED(rotator->Initialize(cached.Get(),WICBitmapTransformOptions(transforms[orientation])))) return nullptr;
        source=rotator;
    }
    auto image=std::make_shared<PhotoImage>();
    if(FAILED(source->GetSize(&w,&h))) return nullptr;
    image->width=int(w);image->height=int(h);
    image->pixels.resize(size_t(w)*h);
    if(FAILED(source->CopyPixels(nullptr,w*4,w*h*4,reinterpret_cast<BYTE*>(image->pixels.data())))) return nullptr;
    return image;
}

// Upright positions. The whole card is tilted around the window's centre.
struct PhotoLayout {
    RECT paper,image,caption,menu;
    static constexpr int side=11,above=11,below=42;
    static int margin(int size,int dpi,int tilt) {
        return MulDiv(12,dpi,96)+int(std::ceil(size*std::abs(std::sin(tilt*3.14159265/1800))/2));
    }
    PhotoLayout(int w,int h,int dpi,int tilt) {
        auto u=[dpi](int n) {return MulDiv(n,dpi,96);};
        int x=margin(h,dpi,tilt),y=margin(w,dpi,tilt);
        paper={x,y+u(6),w-x,h-y};
        image={paper.left+u(side),paper.top+u(above),paper.right-u(side),paper.bottom-u(below)};
        caption={image.left,image.bottom+u(5),image.right,paper.bottom-u(5)};
        menu={image.right-u(36),image.top+u(8),image.right-u(8),image.top+u(36)};
    }
};

// Window size that shows the photo without cropping it.
inline SIZE photoWindowSize(const PhotoImage& photo,int dpi,int tilt) {
    auto u=[dpi](int n) {return MulDiv(n,dpi,96);};
    double ratio=std::clamp(double(photo.width)/photo.height,0.5,2.0);
    double w=ratio>=1?u(270):u(270)*ratio,h=w/ratio;
    int cardW=int(w)+2*u(PhotoLayout::side),cardH=int(h)+u(PhotoLayout::above+PhotoLayout::below);
    return {cardW+2*PhotoLayout::margin(cardH,dpi,tilt),cardH+2*PhotoLayout::margin(cardW,dpi,tilt)+u(6)};
}

// Draws into premultiplied pixels. Everything outside the card stays clear.
inline void drawPhotoCard(DWORD* pixels,int w,int h,int dpi,int tilt,const PhotoImage* photo,
                          const std::wstring& caption,const std::wstring& message,int menuState,bool locked=false) {
    using namespace Gdiplus;
    static const bool started=[] {
        ULONG_PTR token=0;
        GdiplusStartupInput input;
        return GdiplusStartup(&token,&input,nullptr)==Ok;
    }();
    std::fill(pixels,pixels+size_t(w)*h,0);
    if(!started) return;
    const PhotoLayout layout(w,h,dpi,tilt);
    const float unit=dpi/96.0f;
    auto rect=[](const RECT& r) {return RectF(float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top));};
    const RectF paper=rect(layout.paper),area=rect(layout.image);
    if(area.Width<4 || area.Height<4) return;

    Bitmap canvas(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels));
    Graphics g(&canvas);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    auto turn=[&g](float degrees,float x,float y) {
        g.TranslateTransform(x,y);g.RotateTransform(degrees);g.TranslateTransform(-x,-y);
    };
    turn(tilt/10.0f,w/2.0f,h/2.0f);

    // Layers of a soft shadow, a little below the paper.
    for(int i=9;i>=1;--i) {
        float spread=(i-3)*unit;
        GraphicsPath path;
        RectF r=paper;
        r.Inflate(spread,spread);r.Offset(0,3*unit);
        float d=std::max(2.0f,(i+1)*2*unit);
        path.AddArc(r.X,r.Y,d,d,180,90);path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
        path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
        path.CloseFigure();
        SolidBrush layer(Color(11,0,0,0));
        g.FillPath(&layer,&path);
    }
    LinearGradientBrush sheet(PointF(paper.X,paper.Y-1),PointF(paper.X,paper.GetBottom()+1),
                              Color(255,254,253,250),Color(255,243,241,235));
    g.FillRectangle(&sheet,paper);

    SolidBrush blank(Color(255,222,220,213));
    g.FillRectangle(&blank,area);
    StringFormat centered;
    centered.SetAlignment(StringAlignmentCenter);centered.SetLineAlignment(StringAlignmentCenter);
    if(photo) {
        // Fill the frame and crop the longer side evenly.
        Bitmap picture(photo->width,photo->height,photo->width*4,PixelFormat32bppPARGB,
            reinterpret_cast<BYTE*>(const_cast<DWORD*>(photo->pixels.data())));
        float scale=std::max(area.Width/photo->width,area.Height/photo->height);
        float sw=area.Width/scale,sh=area.Height/scale;
        ImageAttributes edges;
        edges.SetWrapMode(WrapModeTileFlipXY);
        g.DrawImage(&picture,area,(photo->width-sw)/2,(photo->height-sh)/2,sw,sh,UnitPixel,&edges);
    } else {
        FontFamily family(L"Segoe UI");
        Font font(&family,14*unit,FontStyleRegular,UnitPixel);
        SolidBrush ink(Color(255,96,94,88));
        RectF inner=area;
        inner.Inflate(-10*unit,0);
        g.DrawString(message.c_str(),int(message.size()),&font,inner,&centered,&ink);
    }
    Pen line(Color(36,0,0,0),unit);
    g.DrawRectangle(&line,area);

    if(!caption.empty()) {
        FontFamily handwriting(L"Segoe Print");
        const FontFamily* family=handwriting.IsAvailable()?&handwriting:FontFamily::GenericSansSerif();
        Font font(family,15*unit,FontStyleRegular,UnitPixel);
        SolidBrush ink(Color(255,52,50,58));
        centered.SetFormatFlags(StringFormatFlagsNoWrap);
        centered.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(caption.c_str(),int(caption.size()),&font,rect(layout.caption),&centered,&ink);
    }

    // Tape: translucent, with torn ends and faint lengthwise streaks.
    {
        GraphicsState state=g.Save();
        float length=std::min(96*unit,paper.Width*0.55f),wide=27*unit;
        float cx=paper.X+paper.Width/2,cy=paper.Y+1*unit;
        turn(tilt>0?-4.0f:3.0f,cx,cy);
        const float left=cx-length/2,upper=cy-wide/2;
        constexpr int teeth=6;
        std::vector<PointF> outline;
        for(int i=0;i<=teeth*2;++i) outline.emplace_back(left+(i%2?2.5f*unit:0),upper+wide*i/(teeth*2));
        for(int i=teeth*2;i>=0;--i) outline.emplace_back(left+length-(i%2?2.5f*unit:0),upper+wide*i/(teeth*2));
        GraphicsPath path;
        path.AddPolygon(outline.data(),int(outline.size()));
        Matrix shift(1,0,0,1,0,1.2f*unit);
        std::unique_ptr<GraphicsPath> below(path.Clone());
        below->Transform(&shift);
        SolidBrush dark(Color(34,0,0,0));
        g.FillPath(&dark,below.get());
        LinearGradientBrush tape(PointF(left,upper-1),PointF(left,upper+wide+1),Color(188,246,234,190),Color(176,232,214,158));
        g.FillPath(&tape,&path);
        SolidBrush streak(Color(46,255,255,255));
        for(float at:{0.16f,0.44f,0.78f})
            g.FillRectangle(&streak,left+4*unit,upper+wide*at,length-8*unit,1.6f*unit);
        g.Restore(state);
    }
    if(menuState) {
        const RectF r=rect(layout.menu);
        SolidBrush back(Color(menuState==2?210:150,20,20,24)),dot(Color(255,255,255,255));
        g.FillEllipse(&back,r);
        for(int i=-1;i<=1;++i)
            g.FillEllipse(&dot,r.X+r.Width/2+i*6*unit-1.5f*unit,r.Y+r.Height/2-1.5f*unit,3*unit,3*unit);
        if(locked) {
            RectF badge=r;
            badge.Offset(-34*unit,0);
            g.FillEllipse(&back,badge);
            FontFamily symbols(L"Segoe MDL2 Assets");
            Font font(&symbols,13*unit,FontStyleRegular,UnitPixel);
            StringFormat middle;
            middle.SetAlignment(StringAlignmentCenter);middle.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(L"\xE72E",1,&font,badge,&middle,&dot);
        }
    }
}

// The card draws its own edge and shadow, so turn off the ones from Windows.
inline void preparePhotoWindow(HWND h) {
    DWORD corners=1,border=0xfffffffe,rendering=DWMNCRP_DISABLED,material=1;
    DwmSetWindowAttribute(h,33,&corners,sizeof corners);
    DwmSetWindowAttribute(h,34,&border,sizeof border);
    DwmSetWindowAttribute(h,DWMWA_NCRENDERING_POLICY,&rendering,sizeof rendering);
    DwmSetWindowAttribute(h,38,&material,sizeof material);
    HRGN empty=CreateRectRgn(0,0,-1,-1);
    DWM_BLURBEHIND behind{DWM_BB_ENABLE|DWM_BB_BLURREGION,TRUE,empty,FALSE};
    DwmEnableBlurBehindWindow(h,&behind);
    DeleteObject(empty);
}
