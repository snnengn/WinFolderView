#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

enum Theme { Classic, Mica, Acrylic, LiquidGlass, Glassmorphism, ThemeCount };

struct Palette {
    const wchar_t* name;
    COLORREF base,line,text,dim,accent,hover,selection,border;
    int radius;
};

constexpr Palette palettes[ThemeCount]={
    {L"Klasik",RGB(24,29,39),RGB(48,56,70),RGB(236,241,249),RGB(162,176,196),
        RGB(100,211,203),RGB(41,51,66),RGB(37,73,80),DWMWA_COLOR_DEFAULT,12},
    {L"Fluent · Mika",RGB(34,34,37),RGB(66,66,71),RGB(251,251,251),RGB(200,200,207),
        RGB(136,211,255),RGB(60,60,65),RGB(41,66,87),DWMWA_COLOR_NONE,8},
    {L"Fluent · Akrilik",RGB(13,46,57),RGB(75,114,124),RGB(247,253,255),RGB(195,227,233),
        RGB(132,247,229),RGB(47,84,95),RGB(28,90,91),RGB(100,151,162),12},
    {L"Liquid Glass",RGB(30,32,38),RGB(92,95,104),RGB(255,255,255),RGB(226,228,234),
        RGB(120,196,255),RGB(255,255,255),RGB(10,132,255),DWMWA_COLOR_NONE,32},
    {L"Glassmorphism",RGB(40,32,78),RGB(122,112,169),RGB(253,250,255),RGB(221,217,246),
        RGB(242,221,255),RGB(82,73,130),RGB(95,73,154),RGB(162,149,205),20}
};

// Paper colours of sticky notes. They are drawn like the Classic theme.
constexpr int NoteColorCount=5;
constexpr Palette notePalettes[NoteColorCount]={
    {L"Yellow",RGB(255,235,130),RGB(226,200,84),RGB(58,48,12),RGB(112,94,34),RGB(132,96,0),RGB(246,220,100),RGB(238,208,80),RGB(226,200,84),8},
    {L"Pink",RGB(255,200,216),RGB(232,160,182),RGB(70,24,40),RGB(124,66,86),RGB(166,34,84),RGB(248,182,202),RGB(242,166,190),RGB(232,160,182),8},
    {L"Green",RGB(204,238,184),RGB(164,208,140),RGB(26,54,20),RGB(68,102,58),RGB(38,112,30),RGB(186,226,164),RGB(172,216,148),RGB(164,208,140),8},
    {L"Blue",RGB(190,226,252),RGB(146,192,226),RGB(14,44,72),RGB(54,90,120),RGB(8,92,154),RGB(170,212,242),RGB(154,200,234),RGB(146,192,226),8},
    {L"Purple",RGB(224,208,250),RGB(186,164,224),RGB(48,28,80),RGB(92,70,128),RGB(104,54,170),RGB(210,190,242),RGB(198,176,234),RGB(186,164,224),8}
};

// Used while editing the caption on a photo's white border.
constexpr Palette photoPalette{L"Photo",RGB(250,249,245),RGB(210,208,200),RGB(52,50,58),RGB(100,98,104),
    RGB(100,180,240),RGB(236,234,228),RGB(224,222,214),RGB(210,208,200),0};

// Typical background alpha of each theme, before its highlights are added.
constexpr int themeAlpha[ThemeCount]={255,72,104,145,176};
constexpr int ThemeDefault=-1;

// Closest step in the transparency menu to the theme's own appearance.
constexpr int themeTransparency(Theme theme) {
    return theme==Classic?30:((255-themeAlpha[theme])*10+127)/255*10;
}

// The documented system materials turn opaque when a window is inactive, which
// is the normal state of a desktop widget. This user32 call has no public
// header, but keeps the blur live. It returns false where it is unavailable.
inline bool setLiveBlur(HWND h,bool enabled) {
    struct AccentPolicy {int state;int flags;DWORD color;int animation;};
    struct AttributeData {int attribute;void* data;SIZE_T size;};
    using SetAttribute=BOOL(WINAPI*)(HWND,AttributeData*);
    static const auto set=reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowCompositionAttribute")));
    if(!set) return false;
    AccentPolicy policy{enabled?3:0,0,0,0}; // ACCENT_ENABLE_BLURBEHIND
    AttributeData data{19,&policy,sizeof policy}; // WCA_ACCENT_POLICY
    return set(h,&data)!=FALSE;
}

// DWM supplies the live material. The cached tint also serves as the full
// background in print previews and on systems without backdrop support.
class ThemeSurface {
    Theme theme=Mica;
    const Palette* palette=&palettes[Mica];
    bool backdrop=false;
    int width=0,height=0,dpi=0;
    int transparency=ThemeDefault;
    std::vector<DWORD> tint;
    // This frame's background: the tint with the glass shapes on it. Pixels
    // that still match it when the frame is done stay translucent.
    std::vector<DWORD> plain;
    // What those pixels show over the live backdrop, with their own alpha.
    std::vector<DWORD> seen;
    // Text is kept apart from the background so its edges stay smooth over
    // any backdrop: colour with coverage, and a soft contrasting shadow.
    std::vector<DWORD> ink;
    std::vector<BYTE> shadow;

    static double glow(double x,double y) {
        double amount=std::max(0.0,1.0-x*x-y*y);
        return amount*amount;
    }
    // Distance inwards from a rounded rectangle's edge, and the edge's direction.
    struct Edge {double depth,x,y;};
    static Edge edgeAt(double px,double py,double w,double ht,double radius) {
        const double cx=px-w/2,cy=py-ht/2;
        const double qx=std::abs(cx)-(w/2-radius),qy=std::abs(cy)-(ht/2-radius);
        const double sx=cx<0?-1:1,sy=cy<0?-1:1;
        if(qx>0 && qy>0) {
            const double length=std::hypot(qx,qy);
            return {radius-length,sx*qx/length,sy*qy/length};
        }
        return qx>qy?Edge{radius-qx,sx,0}:Edge{radius-qy,0,sy};
    }
    static DWORD color(double red,double green,double blue,double alpha) {
        auto byte=[](double value){return DWORD(std::clamp(value,0.0,255.0));};
        return byte(alpha)<<24 | byte(red)<<16 | byte(green)<<8 | byte(blue);
    }
    void build(int w,int ht,int scale) {
        width=w;height=ht;dpi=scale;
        tint.resize(size_t(w)*ht);
        const auto base=palette->base;
        const double unit=96.0/dpi;
        DWORD seed=39217;
        for(int y=0;y<ht;++y) {
            double v=double(y)/ht;
            for(int x=0;x<w;++x) {
                double u=double(x)/w;
                double r=GetRValue(base),g=GetGValue(base),b=GetBValue(base),alpha=255;
                double edge=std::min({x,w-1-x,y,ht-1-y})*unit;
                seed=1664525u*seed+1013904223u;
                double noise=double(seed>>24)/255.0-0.5;
                switch(theme) {
                case Mica: {
                    double light=8*(1-v)+4*u;
                    // Windows can only draw a solid border, so a faint line is
                    // part of the background instead.
                    const double rim=std::clamp(1.5-edgeAt(x+0.5,y+0.5,w,ht,8/unit).depth*unit,0.0,1.0);
                    r+=light+40*rim;g+=light+40*rim;b+=light+2+40*rim;
                    alpha=themeAlpha[Mica]+22*rim;
                    break;
                }
                case Acrylic: {
                    double light=glow(u-0.1,v+0.2)*26+noise*7;
                    r+=light*0.6;g+=light;b+=light+10*u;
                    alpha=104+noise*9;
                    break;
                }
                case LiquidGlass: {
                    // Smoked, neutral glass that keeps white text readable. Light catches the two corners that
                    // face it and its opposite, as on a thick polished edge.
                    const Edge e=edgeAt(x+0.5,y+0.5,w,ht,8/unit);
                    const double depth=e.depth*unit;
                    const double facing=std::abs(e.x*0.55+e.y*0.835);
                    const double rim=std::clamp(1.6-depth,0.0,1.0)*(0.4+0.6*facing);
                    const double bend=std::exp(-depth*depth/40)*(0.1+0.25*facing);
                    const double shade=std::exp(-(depth-11)*(depth-11)/30);
                    const double light=10*(1-v)-9*shade;
                    r+=light;g+=light;b+=light;
                    r+=(255-r)*std::max(rim,bend);g+=(255-g)*std::max(rim,bend);b+=(255-b)*std::max(rim,bend);
                    alpha=themeAlpha[LiquidGlass]+(255-themeAlpha[LiquidGlass])*std::max(rim*0.95,bend*0.55);
                    break;
                }
                case Glassmorphism: {
                    double lilac=glow((u-0.1)*1.45,(v+0.1)*1.55);
                    double teal=glow((u-1.03)*1.55,(v-0.87)*1.5);
                    double rose=glow((u-0.02)*1.9,(v-1.0)*2.5);
                    r+=78*lilac+61*rose+noise*4;
                    g+=42*lilac+87*teal+noise*4;
                    b+=94*lilac+68*teal+34*rose+noise*4;
                    alpha=176+32*(lilac+teal);
                    if(edge<1) {r+=95;g+=100;b+=100;}
                    break;
                }
                default:break;
                }
                if(transparency!=ThemeDefault) {
                    // Keep rims and reflections more opaque than the background.
                    double target=255*(100-transparency)/100.0;
                    double detail=theme==Classic?0:(alpha-themeAlpha[theme])/(255-themeAlpha[theme]);
                    alpha=target+(255-target)*detail;
                }
                tint[size_t(y)*w+x]=color(r,g,b,alpha);
            }
        }
    }
public:
    void apply(HWND h,Theme value,int transparencyValue,bool blur,const Palette& look) {
        theme=value;palette=&look;transparency=transparencyValue;
        // The system materials turn solid behind an inactive window, so Liquid
        // Glass always uses the live blur.
        const bool custom=transparency!=ThemeDefault || theme==LiquidGlass;
        tint.clear();
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof dark);
        COLORREF border=palette->border;
        DwmSetWindowAttribute(h,DWMWA_BORDER_COLOR,&border,sizeof border);
        auto type=custom || theme==Classic?DWMSBT_NONE:theme==Mica?DWMSBT_MAINWINDOW:DWMSBT_TRANSIENTWINDOW;
        HRESULT result=DwmSetWindowAttribute(h,DWMWA_SYSTEMBACKDROP_TYPE,&type,sizeof type);
        MARGINS margins{};
        if(!custom && theme!=Classic && SUCCEEDED(result)) margins={-1,-1,-1,-1};
        backdrop=SUCCEEDED(DwmExtendFrameIntoClientArea(h,&margins)) && margins.cxLeftWidth<0;
        bool blurred=setLiveBlur(h,custom && blur) && custom && blur;
        // An empty blur region gives per-pixel transparency without any blur.
        bool clear=custom && !blurred;
        HRGN empty=clear?CreateRectRgn(0,0,-1,-1):nullptr;
        DWM_BLURBEHIND behind{DWM_BB_ENABLE|(clear?DWM_BB_BLURREGION:0u),clear,empty,FALSE};
        HRESULT cleared=DwmEnableBlurBehindWindow(h,&behind);
        if(empty) DeleteObject(empty);
        if(custom) backdrop=blurred || SUCCEEDED(cleared);
    }
    void background(DWORD* pixels,int w,int ht,int scale) {
        if(tint.empty() || width!=w || height!=ht || dpi!=scale) build(w,ht,scale);
        std::copy(tint.begin(),tint.end(),pixels);
        plain=seen=tint;
        ink.assign(transparency==ThemeDefault && theme!=LiquidGlass?0:tint.size(),0);
        shadow.assign(ink.size(),0);
    }
    bool text(HDC dc,HFONT font,const std::wstring& value,RECT r,COLORREF front,UINT format) {
        if(ink.empty()) return false;
        const int reach=std::max(1,MulDiv(2,dpi,96)),pad=2*reach;
        RECT area=r,clip{};
        InflateRect(&area,pad,pad);
        if(GetClipBox(dc,&clip)==ERROR) return false;
        RECT window{0,0,width,height};
        if(!IntersectRect(&clip,&clip,&window) || !IntersectRect(&clip,&clip,&area)) return true;
        const int w=area.right-area.left,ht=area.bottom-area.top;
        BITMAPINFO info{};
        auto& header=info.bmiHeader;
        header.biSize=sizeof header;header.biWidth=w;header.biHeight=-ht;
        header.biPlanes=1;header.biBitCount=32;
        void* bits=nullptr;
        HDC mask=CreateCompatibleDC(dc);
        HBITMAP bitmap=mask?CreateDIBSection(mask,&info,DIB_RGB_COLORS,&bits,nullptr,0):nullptr;
        if(!bitmap) {if(mask) DeleteDC(mask);return false;}
        auto oldBitmap=SelectObject(mask,bitmap);
        auto oldFont=SelectObject(mask,font);
        SetBkMode(mask,TRANSPARENT);SetTextColor(mask,RGB(255,255,255));
        OffsetRect(&r,-area.left,-area.top);
        DrawTextW(mask,value.c_str(),int(value.size()),&r,format|DT_NOPREFIX);
        GdiFlush();
        const size_t size=size_t(w)*ht;
        std::vector<int> cover(size),blurred,pass(size);
        for(size_t i=0;i<size;++i) {
            DWORD pixel=static_cast<DWORD*>(bits)[i];
            // Average ClearType's subpixels: they need an opaque background.
            cover[i]=int(((pixel>>16)&255)+((pixel>>8)&255)+(pixel&255))/3;
        }
        SelectObject(mask,oldFont);SelectObject(mask,oldBitmap);
        DeleteObject(bitmap);DeleteDC(mask);
        blurred=cover;
        auto box=[&](int step,int count,int lineStep,int lines) {
            for(int line=0;line<lines;++line) {
                const size_t start=size_t(line)*lineStep;
                int sum=0;
                for(int i=-reach;i<count;++i) {
                    if(i+reach<count) sum+=blurred[start+size_t(i+reach)*step];
                    if(i>reach) sum-=blurred[start+size_t(i-reach-1)*step];
                    if(i>=0) pass[start+size_t(i)*step]=sum/(2*reach+1);
                }
            }
            blurred.swap(pass);
        };
        for(int i=0;i<2;++i) {box(1,w,w,ht);box(w,ht,1,w);}
        const double strength=transparency==ThemeDefault?0.5:std::min(1.0,transparency/40.0);
        for(int y=clip.top;y<clip.bottom;++y) for(int x=clip.left;x<clip.right;++x) {
            const size_t from=size_t(y-area.top)*w+(x-area.left),to=size_t(y)*width+x;
            auto dark=BYTE(std::min(105.0,blurred[from]*1.2)*strength);
            shadow[to]=std::max(shadow[to],dark);
            if(DWORD(cover[from])>ink[to]>>24)
                ink[to]=color(GetRValue(front),GetGValue(front),GetBValue(front),cover[from]);
        }
        return true;
    }
    // A square premultiplied picture. Its soft edges stay translucent, so no
    // dark outline appears around it over the live backdrop.
    bool image(HDC dc,int left,int top,int size,const std::vector<DWORD>& source) {
        DIBSECTION dib{};
        if(plain.empty() || source.size()!=size_t(size)*size ||
           GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof dib,&dib)!=sizeof dib ||
           !dib.dsBm.bmBits || dib.dsBm.bmHeight!=height || dib.dsBm.bmWidth!=width || dib.dsBm.bmBitsPixel!=32)
            return false;
        RECT clip{},area{left,top,left+size,top+size};
        const RECT window{0,0,width,height};
        GetClipBox(dc,&clip);
        if(!IntersectRect(&clip,&clip,&window) || !IntersectRect(&clip,&clip,&area)) return true;
        GdiFlush();
        auto pixels=static_cast<DWORD*>(dib.dsBm.bmBits);
        for(int y=clip.top;y<clip.bottom;++y) for(int x=clip.left;x<clip.right;++x) {
            const DWORD from=source[size_t(y-top)*size+(x-left)];
            const double cover=(from>>24)/255.0;
            if(!(from>>24)) continue;
            const size_t at=size_t(y)*width+x;
            const DWORD back=pixels[at],under=seen[at];
            const bool untouched=back==plain[at];
            const double behind=(under>>24)/255.0*(1-cover),alpha=cover+behind;
            auto solid=[&](int shift) {return ((from>>shift)&255)+((back>>shift)&255)*(1-cover);};
            auto live=[&](int shift) {return (((from>>shift)&255)+((under>>shift)&255)*behind)/alpha;};
            pixels[at]=color(solid(16),solid(8),solid(0),untouched?255*alpha:255);
            if(!untouched) {
                // Whatever was drawn here before is opaque.
                plain[at]=~pixels[at];
                continue;
            }
            plain[at]=pixels[at];
            seen[at]=color(live(16),live(8),live(0),255*alpha);
        }
        return true;
    }
    // A translucent white area, used for faint lines in the Mica theme.
    bool veil(HDC dc,RECT r,double strength) {
        DIBSECTION dib{};
        if(theme!=Mica || GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof dib,&dib)!=sizeof dib ||
           !dib.dsBm.bmBits || dib.dsBm.bmHeight!=height || dib.dsBm.bmWidth!=width || dib.dsBm.bmBitsPixel!=32)
            return false;
        RECT clip{};
        GetClipBox(dc,&clip);
        if(!IntersectRect(&clip,&clip,&r)) return true;
        GdiFlush();
        auto pixels=static_cast<DWORD*>(dib.dsBm.bmBits);
        for(int y=clip.top;y<clip.bottom;++y) for(int x=clip.left;x<clip.right;++x) {
            auto& pixel=pixels[size_t(y)*width+x];
            auto& behind=plain[size_t(y)*width+x];
            auto mix=[&](int shift) {const double value=(pixel>>shift)&255;return value+(255-value)*strength;};
            const DWORD result=color(mix(16),mix(8),mix(0),mix(24));
            if(pixel==behind) behind=seen[size_t(y)*width+x]=result;
            pixel=result;
        }
        return true;
    }
    // A smooth shape of coloured glass over the background, for Liquid Glass.
    bool liquid(HDC dc,RECT r,double radius,COLORREF front,double strength,double shine=0,bool raised=false) {
        if(theme!=LiquidGlass) return false;
        DIBSECTION dib{};
        if(GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof dib,&dib)!=sizeof dib ||
           !dib.dsBm.bmBits || dib.dsBm.bmHeight!=height || dib.dsBm.bmWidth!=width || dib.dsBm.bmBitsPixel!=32)
            return false;
        const double scale=dpi/96.0;
        const int w=r.right-r.left,ht=r.bottom-r.top,reach=raised?int(7*scale):1;
        radius=std::min(radius,std::min(w,ht)*0.5);
        RECT clip{},area=r;
        InflateRect(&area,reach,reach);
        GetClipBox(dc,&clip);
        if(!IntersectRect(&clip,&clip,&area)) return true;
        GdiFlush();
        auto pixels=static_cast<DWORD*>(dib.dsBm.bmBits);
        for(int y=clip.top;y<clip.bottom;++y) for(int x=clip.left;x<clip.right;++x) {
            const Edge e=edgeAt(x-r.left+0.5,y-r.top+0.5,w,ht,radius);
            const double cover=std::clamp(e.depth+0.5,0.0,1.0);
            auto& pixel=pixels[size_t(y)*width+x];
            double red=(pixel>>16)&255,green=(pixel>>8)&255,blue=pixel&255,alpha=pixel>>24;
            auto mix=[&](double tr,double tg,double tb,double amount) {
                red+=(tr-red)*amount;green+=(tg-green)*amount;blue+=(tb-blue)*amount;
                alpha+=(255-alpha)*amount;
            };
            if(raised && cover<1) {
                const double fade=std::max(0.0,1+(e.depth-e.y*scale*-1.5)/(6*scale));
                mix(30,34,48,0.16*fade*fade*(1-cover));
            }
            if(cover<=0 && !raised) continue;
            mix(GetRValue(front),GetGValue(front),GetBValue(front),strength*cover);
            if(shine>0) {
                const double facing=std::abs(e.x*0.55+e.y*0.835);
                const double rim=std::clamp(1.5-e.depth/scale,0.0,1.0);
                mix(255,255,255,cover*shine*rim*(0.3+0.7*facing));
            }
            const DWORD result=color(red,green,blue,alpha);
            auto& behind=plain[size_t(y)*width+x];
            if(pixel==behind) behind=seen[size_t(y)*width+x]=result;
            pixel=result;
        }
        return true;
    }
    bool glassTile(HDC dc,RECT r,bool active) {
        if(theme==LiquidGlass)
            return liquid(dc,r,palette->radius*dpi/192.0,active?palette->selection:palette->hover,active?0.45:0.13,active?0.7:0);
        if(theme!=Glassmorphism) return false;
        DIBSECTION dib{};
        if(GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof dib,&dib)!=sizeof dib ||
           !dib.dsBm.bmBits || dib.dsBm.bmHeight!=height || dib.dsBm.bmWidth!=width || dib.dsBm.bmBitsPixel!=32)
            return false;
        RECT clip{};
        GetClipBox(dc,&clip);
        if(!IntersectRect(&clip,&clip,&r)) return true;
        GdiFlush();
        auto pixels=static_cast<DWORD*>(dib.dsBm.bmBits);
        const auto& c=*palette;
        COLORREF base=active?c.selection:c.hover;
        double scale=dpi/96.0;
        double radius=std::min((r.bottom-r.top)*0.5,c.radius*scale*0.5);
        for(int y=clip.top;y<clip.bottom;++y) {
            double v=(y-r.top+0.5)/(r.bottom-r.top);
            double dy=std::min(y-r.top,r.bottom-y-1)+0.5;
            for(int x=clip.left;x<clip.right;++x) {
                double dx=std::min(x-r.left,r.right-x-1)+0.5;
                double depth=std::min(dx,dy);
                if(dx<radius && dy<radius) depth=radius-std::hypot(radius-dx,radius-dy);
                if(depth<=-0.5) continue;
                auto& pixel=pixels[size_t(y)*width+x];
                double coverage=std::clamp(depth+0.5,0.0,1.0);
                double rim=std::clamp(1.5-depth/scale,0.0,1.0);
                double shine=0.08*(1-v);
                shine+=rim*(0.75-0.4*v);
                shine=std::min(shine,1.0);
                auto channel=[&](int back,int front) {
                    double tintValue=front*0.75+back*0.25;
                    return back+coverage*(tintValue+(255-tintValue)*shine-back);
                };
                pixel=color(channel((pixel>>16)&255,GetRValue(base)),
                            channel((pixel>>8)&255,GetGValue(base)),
                            channel(pixel&255,GetBValue(base)),255);
            }
        }
        return true;
    }
    void composite(DWORD* pixels,bool live) const {
        // GDI writes RGB but does not reliably preserve alpha. Only untouched
        // background pixels should reveal the material behind the window.
        for(size_t i=0;i<tint.size();++i) {
            DWORD pixel=pixels[i];
            if(!live || !backdrop || pixel!=plain[i]) {
                pixels[i]=pixel|0xff000000;
                continue;
            }
            pixel=seen[i];
            DWORD a=pixel>>24;
            DWORD red=((pixel>>16)&255)*a/255;
            DWORD green=((pixel>>8)&255)*a/255;
            DWORD blue=(pixel&255)*a/255;
            pixels[i]=(a<<24)|(red<<16)|(green<<8)|blue;
        }
        const DWORD halo=GetGValue(palette->text)<128?0xffffff:0x08080c;
        auto over=[](DWORD& pixel,DWORD front,DWORD amount) {
            DWORD result=0;
            for(int shift=0;shift<32;shift+=8) {
                DWORD value=shift==24?255:(front>>shift)&255;
                result|=((value*amount+((pixel>>shift)&255)*(255-amount)+127)/255)<<shift;
            }
            pixel=result;
        };
        for(size_t i=0;i<ink.size();++i) {
            if(shadow[i]) over(pixels[i],halo,shadow[i]);
            if(ink[i]>>24) over(pixels[i],ink[i],ink[i]>>24);
        }
    }
};
