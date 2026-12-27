<div dir="rtl" lang="fa">

# ساخت نشانگر شخصی از سورس

[برگشت به راهنمای فارسی](README.fa.md) · [Linux build guide](../CONTRIBUTING.md) · [Windows and macOS builds](RELEASE.md)

اگه برنامه رو به‌صورت آماده داری، مستقیم برو سراغ [راهنمای لینوکس](LINUX.fa.md) یا [راهنمای ویندوز و مک](NATIVE.fa.md). این صفحه برای وقتیه که میخوای برنامه رو از روی کد بسازی.

## 1. سورس رو بگیر

[فایل ZIP سورس](https://github.com/nimanikzad/personal-pointer/archive/refs/heads/main.zip) رو باز کن و ترمینال رو توی پوشه‌ای باز کن که فایل `CMakeLists.txt` داخلشه. اگه Git داری، به‌جای دانلود ZIP میتونی این 2 دستور رو اجرا کنی.

<div dir="ltr">

```sh
git clone https://github.com/nimanikzad/personal-pointer.git
cd personal-pointer
```

</div>

## 2. برنامه رو برای سیستم‌عامل خودت بساز

### فدورا 44

روی KDE Plasma با Wayland یا niri اجراش کن. برای نصب ابزارهای ساخت و کتابخانه‌ها این دستور رو بزن. فقط نصب بسته‌های سیستم به دسترسی مدیر نیاز داره.

<div dir="ltr">

```sh
sudo dnf install gcc gcc-c++ cmake ninja-build pkgconf-pkg-config \
  qt6-qtbase-devel qt6-qtwayland layer-shell-qt-devel kf6-kglobalaccel-devel \
  wayland-devel libxkbcommon-devel libei-devel libeis-devel dbus-daemon \
  desktop-file-utils python3 google-noto-sans-fonts google-noto-sans-mono-fonts
```

</div>

حالا به‌ترتیب ساخت، تست و پیش‌نمایش رو اجرا کن. اگه هر مرحله خطا داد، قبل از ادامه همون خطا رو بررسی کن.

<div dir="ltr">

```sh
cmake --preset desktop
cmake --build --preset desktop --parallel
ctest --preset desktop --output-on-failure
./build/desktop/personal-pointer --preview --no-shortcuts
```

</div>

با `Esc` از پیش‌نمایش خارج شو. برای بازکردن تنظیمات، `./build/desktop/personal-pointer` رو اجرا کن. برای [نصب توی حساب خودت](../CONTRIBUTING.md#fedora-44) و [تنظیم میانبرها](LINUX.fa.md) راهنمای مربوط به همون مرحله رو ببین.

### ویندوز 64 بیتی

به Visual Studio با ابزارهای ساخت <bdi dir="ltr">C++</bdi>، نسخه‌ی x64 از Qt 6.11.3 برای MSVC، ابزار CMake و Python 3 نیاز داری. اگه از Visual Studio 2026 استفاده می‌کنی، CMake باید حداقل 4.2 باشه. توی PowerShell مقدار `QT_ROOT_DIR` رو روی مسیر کیت Qt خودت بذار. مسیر خط اول فقط نمونه‌ست. دستورها رو جدا اجرا کن.

<div dir="ltr">

```powershell
$env:QT_ROOT_DIR = "C:\Qt\6.11.3\msvc2022_64"
$env:Path = "$env:QT_ROOT_DIR\bin;$env:Path"
cmake -S . -B build/native -A x64 "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR"
cmake --build build/native --config Release --parallel
ctest --test-dir build/native -C Release --output-on-failure --no-tests=error
.\build\native\Release\personal-pointer.exe
```

</div>

### مک با پردازنده‌ی اپل یا اینتل

ابزارهای Xcode، کیت Universal از Qt 6.11.3، ابزار CMake و Python 3 رو آماده کن. مسیر Qt در خط اول نمونه‌ست. در صورت نیاز مسیر نصب خودت رو بذار.

<div dir="ltr">

```sh
export QT_ROOT_DIR="$HOME/Qt/6.11.3/macos"
export PATH="$QT_ROOT_DIR/bin:$PATH"
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_ROOT_DIR" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build/native --parallel
ctest --test-dir build/native --output-on-failure --no-tests=error
open "build/native/Personal Pointer.app"
```

</div>

## 3. بدون کلیک واقعی امتحان کن

توی بخش تمرین، با چیدمان «6 نوار عمودی»، اول <kbd dir="ltr">F G L</kbd> رو به‌ترتیب بزن و بعد <kbd>J</kbd> رو بزن و رها کن. این بخش برای تمرین نیازی به مجوز کنترل ماوس نداره. برای کلیک واقعی و لغو مجوز، [راهنمای لینوکس](LINUX.fa.md) یا [راهنمای ویندوز و مک](NATIVE.fa.md) رو بخون.

برای ساخت ZIP قابل انتقال به یه کامپیوتر دیگه، [مراحل بسته‌بندی](RELEASE.md) رو دنبال کن. فایل اجرایی ویندوز به کتابخانه‌های کنارش نیاز داره.

</div>
