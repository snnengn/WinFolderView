# WinFolderView

**Klasörleriniz, notlarınız ve fotoğraflarınız Windows masaüstünde, elinizin altında.**

[English](README.md) · Türkçe

![Masaüstünde klasör widget'ları, post-it'ler ve bantlı fotoğraflar](docs/screenshot.png)

WinFolderView, dağınık masaüstü simgelerinin yerine widget'lar koyar. Her widget bir klasörün güncel içeriğini gösterir, kısa bir not tutar veya bantla yapıştırılmış bir fotoğraf sergiler. Küçük bir Windows programıdır; kurulum ve yönetici yetkisi gerektirmez.

## Widget'lar

**Klasörler**
- Masaüstünden ayrılmadan dosyalara göz atın ve açın. Klasördeki değişiklikler kendiliğinden görünür.
- İçine bakmak için fareyi bir alt klasörün üzerinde bekletin.
- Simge ızgarası veya kompakt liste, 16–96 piksel arası simgeler.
- Dosyaları Gezgin'deki gibi içeri ve dışarı sürükleyin veya bir alt klasörün üzerine bırakın.
- Bir dosyaya sağ tıklayınca Windows'un klasik menüsü açılır.

**Post-it'ler**
- Kâğıda tıklayıp yazın. Yazılar siz yazarken kaydedilir.
- Beş kâğıt rengi.

**Fotoğraflar**
- Beyaz kenarlı, bantla tutturulmuş, hafif eğik kartlar ve el yazısı tarzında alt yazı.
- Kameranın yön bilgisine göre kendiliğinden düz çevrilir.

## Kendinize göre ayarlayın

- Beş klasör teması: Klasik, Mika, Akrilik, Liquid Glass ve Glassmorphism
- Klasör ve notlarda ayarlanabilir şeffaflık, isteğe bağlı arka plan bulanıklığı
- Her widget'a kendi başlığınız: üzerine tıklamanız yeterli
- Taşırken birbirine hizalanan, yerine sabitlenebilen widget'lar
- Konum, boyut ve düzenleme için ayrı kilitler, tek widget veya hepsi için
- Masaüstünde duran, normal pencere gibi davranan veya hep üstte kalan widget'lar
- İsteğe bağlı olarak Windows ile birlikte başlama
- 11 dil: Türkçe, İngilizce, Çince (basitleştirilmiş), Hintçe, İspanyolca, Arapça, Fransızca, Bengalce, Portekizce, Endonezce ve Urduca

## Başlangıç

Henüz hazır bir indirme yok, programı kaynak koddan derlemeniz gerekir. 64 bit Windows ile C++ araçlarını ve Windows SDK'yı içeren [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) gerekir. Program Windows 11'de geliştirilip denenmiştir.

```bat
git clone https://github.com/snnengn/WinFolderView.git
cd WinFolderView
Kaynak\build.cmd
Kaynak\bin\WinFolderView.exe
```

İlk widget Masaüstü klasörünüzü gösterir. Diğer her şey **⋯** menüsündedir.

Program çalışırken normal masaüstü simgelerini gizler. Kapattığınızda simgeler geri gelir. Bunu Ayarlar'dan kapatabilirsiniz.

Ayrıntılı kullanım için [OKU.txt](OKU.txt) dosyasına bakın.

## Kısayollar

| Tuşlar | İşlem |
| --- | --- |
| `Ctrl+N` | Klasör widget'ı ekle |
| `Ctrl+Shift+N` | Post-it ekle |
| `Ctrl+Shift+P` | Fotoğraf ekle |
| `F2` | Başlığı veya alt yazıyı değiştir |
| `Ctrl+L` | Widget'ı sabitle veya çöz |
| `Ctrl+Shift+L` | Tüm widget'ları sabitle veya çöz |
| `Ctrl+E` | Klasörü Dosya Gezgini'nde aç |
| `Ctrl` + fare tekerleği | Simge boyutunu değiştir |
| Bırakırken `Shift` | Widget'ı hizalamadan yerleştir |
| `Ctrl+,` | Ayarlar |
| `Alt+F4` | Tüm widget'ları kapat |

## Bilmeniz gerekenler

- Bırakılan dosya aynı sürücüde taşınır, başka sürücüye kopyalanır. Kopyalamak için `Ctrl`, taşımak için `Shift` tuşunu basılı tutun.
- Aynı anda tek bir öğe seçilip sürüklenebilir. Gizli dosyalar ve sistem dosyaları gösterilmez.
- Fotoğraflar kopyalanmaz. Dosyayı taşırsanız yeniden seçin.
- Bir not widget'ını kaldırmak yazısını siler. Klasör veya fotoğraf widget'ını kaldırmak dosyalarınıza dokunmaz.
- Ayarlar ve notlar `%LOCALAPPDATA%\WinFolderView\panel.ini` dosyasında saklanır.

## Geliştirme

Program C++17 ve Win32 API ile yazılmıştır, üçüncü taraf bağımlılığı yoktur. Kaynak kod [`Kaynak`](Kaynak) klasöründedir. Derleyip testleri çalıştırmak için:

```bat
Kaynak\build.cmd test
```

Bir commit kancası her commit'te sürüm numarasını artırır. Kendi kopyanızda bir kez etkinleştirin:

```bat
git config core.hooksPath .githooks
```

Çeviriler henüz ana dili konuşanlarca denetlenmedi, düzeltmelere açığız. Tüm metinler [`Kaynak/languages.h`](Kaynak/languages.h) dosyasındadır.
