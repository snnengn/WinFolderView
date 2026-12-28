<div align="center">

<img src="docs/icon.png" width="96" alt="">

# WinFolderView

**Klasörleriniz, notlarınız ve fotoğraflarınız Windows masaüstünde, elinizin altında.**

[![Son sürüm](https://img.shields.io/github/v/release/snnengn/WinFolderView?label=s%C3%BCr%C3%BCm)](https://github.com/snnengn/WinFolderView/releases/latest)
[![Derleme](https://github.com/snnengn/WinFolderView/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/snnengn/WinFolderView/actions/workflows/build.yml)

**[İndir](https://github.com/snnengn/WinFolderView/releases/latest)** · [Özellikler](#özellikler) · [Kısayollar](#kısayollar) · [Derleme](#derleme) · [English](README.md)

</div>

![Masaüstünde klasör widget'ları, post-it'ler ve bantlı fotoğraflar](docs/screenshot.png)

WinFolderView, dağınık masaüstü simgelerinin yerine widget'lar koyar. Her widget bir klasörün güncel içeriğini gösterir, kısa bir not tutar veya bantla yapıştırılmış bir fotoğraf sergiler. Kurulum ve yönetici yetkisi gerektirmeyen küçük bir Windows programıdır.

## Başlangıç

1. [Son sürümü indirin](https://github.com/snnengn/WinFolderView/releases/latest) ve zip dosyasını bir klasöre çıkarın.
2. `WinFolderView.exe` dosyasını çalıştırın. İlk widget Masaüstü klasörünüzü gösterir.
3. Widget eklemek, görünümü değiştirmek veya Ayarlar'ı açmak için widget'ın **⋯** menüsünü kullanın.

**Gereksinim:** 64 bit Windows. Program Windows 11'de geliştirilip denenmiştir.

> [!NOTE]
> Program dijital olarak imzalı değildir. Bu yüzden Windows “bilinmeyen yayıncı” uyarısı gösterebilir.

WinFolderView çalışırken normal masaüstü simgelerini gizler. Kapattığınızda simgeler geri gelir. Bunu Ayarlar'dan kapatabilirsiniz.

## Özellikler

### Klasörler

- **Güncel içerik.** Masaüstünden ayrılmadan dosyalara göz atın ve açın. Bir alt klasörün içine bakmak için fareyi üzerinde bekletin.
- **Kolay geri dönüş.** Widget içinde alt klasörlere girdikten sonra ev düğmesi, eklediğiniz klasöre geri döndürür.
- **İki görünüm.** Simge ızgarası veya tarih ve boyut gösteren liste. Simgeler 16 ile 96 piksel arasında ayarlanır.
- **Klasör boyutları.** Arka planda hesaplanır, her görünüm için ayrı açılıp kapatılır.
- **Sıralama.** Ada, tarihe, boyuta veya türe göre. Her widget kendi sıralamasını hatırlar.
- **Çoklu seçim.** Onay kutuları, `Ctrl`, `Shift` veya seçim çerçevesiyle seçin; öğeleri birlikte sürükleyin, açın veya sağ tıklayın.
- **Gezgin gibi çalışır.** Dosyaları içeri ve dışarı sürükleyin, bir alt klasöre bırakın veya sağ tıklayıp Windows'un klasik menüsünü açın.

### Post-it'ler

Kâğıda tıklayıp yazın. Yazılar siz yazarken kaydedilir. Beş kâğıt rengi vardır.

### Fotoğraflar

Beyaz kenarlı, bantla tutturulmuş, hafif eğik kartlar ve el yazısı tarzında alt yazı. Fotoğraflar kameranın yön bilgisine göre kendiliğinden düz çevrilir.

### Görünüm ve yerleşim

- Beş klasör teması: Klasik, Mika, Akrilik, Liquid Glass ve Glassmorphism
- Klasör ve notlarda ayarlanabilir şeffaflık ve arka plan bulanıklığı
- Her widget'a kendi başlığınız
- Taşırken hizalama; konum, boyut ve düzenleme için ayrı kilitler
- Her monitörde ayrı düzen veya ana monitörün düzenini diğerlerine yansıtma
- Masaüstünde duran, normal pencere gibi davranan veya hep üstte kalan widget'lar

### Diller

WinFolderView Windows'un dilini kullanır. İsterseniz Ayarlar'dan 21 dilden birini seçebilirsiniz:

Almanca, Arapça, Bengalce, Çince (basitleştirilmiş), Endonezce, Farsça, Felemenkçe, Fransızca, Hintçe, İngilizce, İspanyolca, İtalyanca, Japonca, Korece, Lehçe, Portekizce, Rusça, Türkçe, Ukraynaca, Urduca ve Vietnamca.

## Kısayollar

| Tuşlar | İşlem |
| --- | --- |
| `Ctrl+N` | Klasör widget'ı ekle |
| `Ctrl+Shift+N` | Post-it ekle |
| `Ctrl+Shift+P` | Fotoğraf ekle |
| `Ctrl+O` | Widget'ın klasörünü veya fotoğrafını değiştir |
| `F2` | Başlığı veya alt yazıyı değiştir |
| `Backspace` | Geri dön |
| `Alt+↑` | Üst klasöre çık |
| `Alt+Home` | Widget'ın kendi klasörüne dön |
| `F5` | Yenile ve klasör boyutlarını yeniden hesapla |
| `Ctrl+A` | Tümünü seç |
| `Ctrl+C` | Seçili öğelerin yollarını kopyala |
| `Ctrl+E` | Klasörü Dosya Gezgini'nde aç |
| `Ctrl` + fare tekerleği | Simge boyutunu değiştir |
| `Ctrl+L` | Widget'ı sabitle veya çöz |
| `Ctrl+Shift+L` | Tüm widget'ları sabitle veya çöz |
| Widget'ı bırakırken `Shift` | Hizalamadan yerleştir |
| `Ctrl+,` | Ayarlar |
| `Alt+F4` | Uygulamadan çık |

## Bilmeniz gerekenler

- **Taşıma ve kopyalama.** Bırakılan dosya aynı sürücüde taşınır, başka sürücüye kopyalanır. Kopyalamak için `Ctrl`, taşımak için `Shift` tuşunu basılı tutun.
- **Widget kaldırma.** Bir notu kaldırmak yazısını siler. Klasör veya fotoğraf widget'ını kaldırmak dosyalarınıza dokunmaz.
- **Fotoğraflar kopyalanmaz.** Dosyayı taşırsanız yeniden seçin.
- **Klasör boyutları gecikebilir.** Klasörün derinindeki değişiklikler hemen görünmeyebilir. Ağ klasörlerinin boyutu hesaplanmaz.
- **Gizli dosyalar ve sistem dosyaları** gösterilmez.
- **Birden çok monitör.** Widget'ları istediğiniz monitöre sürükleyin. Monitörü çıkarırsanız widget'ları ana monitöre gelir, yeniden takınca yerlerine döner. Aynı widget'ları her monitörde görmek için Ayarlar'dan yansıtmayı açın. Kopyada yaptığınız değişiklik asıl widget'a da uygulanır; diğer monitörlerin kendi widget'ları yansıtma kapanana kadar gizlenir.
- **Üzerinde bekleyince açılan listeler** dosya ve klasör açar, çoklu seçimi desteklemez.
- **Verileriniz bilgisayarınızda kalır.** Ayarlar ve notlar `%LOCALAPPDATA%\WinFolderView\panel.ini` dosyasında saklanır.

Klasörleri ayar kaydetmeyen geçici widget'larda açmak için yollarını komut satırından verin:

```bat
WinFolderView.exe "C:\Projeler" "D:\Fotoğraflar"
```

## Derleme

WinFolderView C++17 ve Win32 API ile yazılmıştır, üçüncü taraf bağımlılığı yoktur. Derlemek için C++ araçlarını ve Windows SDK'yı içeren [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) gerekir.

```bat
git clone https://github.com/snnengn/WinFolderView.git
cd WinFolderView
Kaynak\build.cmd
```

Program `Kaynak\bin` klasörüne yazılır. Derleyip testleri de çalıştırmak için `Kaynak\build.cmd test` kullanın. Kaynak kod [`Kaynak`](Kaynak) klasöründedir.

Bir commit kancası her commit'te sürüm numarasını artırır. Kendi kopyanızda bir kez etkinleştirin:

```bat
git config core.hooksPath .githooks
```

## Katkı

Hata bildirimleri ve öneriler için [Issues](https://github.com/snnengn/WinFolderView/issues) sayfasını kullanabilirsiniz. Çeviriler henüz ana dili konuşanlarca denetlenmedi, bu yüzden düzeltmeler çok işe yarar. Tüm metinler [`Kaynak/languages.h`](Kaynak/languages.h) dosyasındadır.
