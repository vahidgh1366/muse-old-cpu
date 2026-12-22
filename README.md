<p align="center"><img src="assets/muse-icon.svg" alt="Official Muse icon by Meta" width="96" height="96"></p>

# دانلود Muse برای سیستم قدیمی | Muse Download for Old CPU — Windows & Linux

**Muse for old computers:** دانلود و نصب Muse روی Windows و Linux/Ubuntu برای پردازنده‌های قدیمی بدون AVX؛ نسخه سبک و متن‌باز برای سیستم‌هایی که برنامه رسمی روی آن‌ها اجرا نمی‌شود. Download the unofficial Muse old-CPU build for Windows or Linux, install with PowerShell or Bash, and use Muse on older x86-64 processors without AVX.

> **ساخت غیررسمی سازگاری برای سیستم‌های قدیمی**  
> این پروژه برنامه رسمی Meta نیست، به Meta وابسته نیست و Meta آن را تأیید یا پشتیبانی نمی‌کند. **Muse** و **Meta** نام‌ها و علامت‌های تجاری متعلق به Meta هستند. این ریپو فقط پوسته‌های سبک و متن‌باز مستقلی ارائه می‌کند که وب‌سایت Muse را در پنجره‌ای جدا باز می‌کنند تا روی پردازنده‌های قدیمی که برنامه رسمی روی آن‌ها اجرا نمی‌شود یا بسته می‌شود، قابل استفاده باشد.

> **Unofficial old-system compatibility builds**  
> This is not an official Meta application, is not affiliated with Meta, and is not endorsed or supported by Meta. **Muse** and **Meta** are trademarks belonging to Meta. This repository only provides independent lightweight open-source shells that open the Muse website in a separate window for older CPUs where the official app may not run.

## چرا ساخته شد؟ | Why?

برنامه رسمی روی بعضی پردازنده‌های قدیمی، از جمله AMD Phenom X3 8450، به دلیل نبود دستورالعمل‌های جدیدتر پردازنده بسته می‌شود. این نسخه‌ها از موتور نمایش سبک خود سیستم‌عامل استفاده می‌کنند و برای دستورالعمل‌های پایه x86-64 ساخته شده‌اند؛ Electron سنگین و وابستگی به AVX ندارند.

The official app can close on some older processors, including the AMD Phenom X3 8450, because newer CPU instructions are unavailable. These builds use the operating system's lightweight web engine, target baseline x86-64 instructions, and avoid heavy Electron and AVX requirements.

## دانلود و نصب Muse در Windows | Download Muse for Windows (Old CPU)

- نسخه سبک مستقل با WebView2 خود ویندوز؛ میان‌بر مرورگر نیست.
- آیکن دسکتاپ و Start، حذف از Windows Settings و پیروی از Windows Proxy Settings.
- دانلود از GitHub Releases: [Muse-Setup.exe](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/Muse-Setup.exe) یا [muse-windows-old-cpu.zip](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/muse-windows-old-cpu.zip)
- نصب با PowerShell:

```powershell
irm https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/windows/install.ps1 | iex
```

- چون نصب‌کننده امضای تجاری ندارد، SmartScreen ممکن است هشدار بدهد: **More info ← Run anyway**.
- سورس: [`windows/`](windows/) و راهنمای فارسی: [`windows/guide-fa.txt`](windows/guide-fa.txt)

- Independent lightweight WebView2 window, not a browser shortcut.
- Desktop/Start icons, uninstall through Windows Settings, and Windows system-proxy support.
- Downloads: [Muse-Setup.exe](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/Muse-Setup.exe) and [muse-windows-old-cpu.zip](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/muse-windows-old-cpu.zip)

## دانلود و نصب Muse در Linux/Ubuntu | Download Muse for Linux (Old CPU)

نسخه GTK3 + WebKitGTK با دستورالعمل پایه x86-64 و بدون AVX. دانلود مستقیم از GitHub Releases: [muse-ubuntu-1.1.4-x86_64](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/muse-ubuntu-1.1.4-x86_64) یا [muse-linux-old-cpu.tar.gz](https://github.com/vahidgh1366/muse-old-cpu/releases/latest/download/muse-linux-old-cpu.tar.gz)

نصب یک‌خطی در Ubuntu/Debian:

```bash
curl -fsSL https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/linux/install.sh | bash
```

حذف:

```bash
curl -fsSL https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/linux/uninstall.sh | bash
```

سورس و نصب‌کننده در [`linux/`](linux/) هستند. نسخه فعلی لینوکس روی سخت‌افزار قدیمی هدف در حال آزمون نهایی تایپ و اسکرول است؛ اگر صفحه سفید یا کرش دیدید، مدل CPU، نسخه Ubuntu و خروجی ترمینال را در Issue بنویسید.

GTK3 + WebKitGTK build using baseline x86-64 instructions without AVX. The current Linux build is still receiving final typing/scrolling validation on the target old hardware.

## حریم خصوصی و امنیت | Privacy and security

- ورود فقط در وب‌سایت Muse انجام می‌شود؛ این پوسته‌ها رمز عبور را جمع‌آوری نمی‌کنند.
- داده نشست در پوشه کاربری همان سیستم می‌ماند.
- قبل از اجرای نصب‌کننده، سورس و checksum را بررسی کنید.
- هیچ فایل یا قابلیت Vahid VPN Bridge در این ریپو نیست؛ این پروژه کاملاً جدا است.

- Sign-in happens only on the Muse website; these shells do not collect passwords.
- Session data stays in the user's local profile.
- Review the source and checksums before installing.
- No Vahid VPN Bridge files or features are included; this is a completely separate project.

## مجوز و مالکیت | License and ownership

سورس پوسته‌های این ریپو تحت مجوز MIT در [`LICENSE`](LICENSE) منتشر شده است. این مجوز هیچ حقی نسبت به نام، علامت تجاری، سرویس یا محتوای Muse و Meta ایجاد نمی‌کند. جزئیات در [`NOTICE.md`](NOTICE.md).

The shell source in this repository is released under the MIT License in [`LICENSE`](LICENSE). That license grants no rights to the Muse or Meta names, trademarks, service, or content. See [`NOTICE.md`](NOTICE.md).


## پروژه و سازنده | Project

- [Muse برای سیستم‌های قدیمی در نمونه‌کارهای وحید غیبی](https://vahidgheiby.ir/portfolio/muse-old-cpu/)
- [GitHub Releases — دانلود آخرین نسخه](https://github.com/vahidgh1366/muse-old-cpu/releases/latest)
