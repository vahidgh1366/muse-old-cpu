<p align="center"><img src="../assets/muse-icon.svg" alt="Official Muse icon by Meta" width="96" height="96"></p>

# انتشار اولیه | Initial release

## فارسی

ساخت‌های غیررسمی و سبک Muse برای سیستم‌های قدیمی:

- Windows: پنجره مستقل WebView2، آیکن دسکتاپ و Start، حذف از Settings و پشتیبانی از پروکسی ویندوز.
- Linux/Ubuntu: پنجره مستقل GTK3/WebKitGTK، ساخت با دستورالعمل پایه x86-64 و بدون AVX.
- هدف: سیستم‌هایی که برنامه رسمی روی پردازنده قدیمی آن‌ها اجرا نمی‌شود.
- این پروژه رسمی Meta نیست و Muse/Meta علامت‌های تجاری Meta هستند.

## English

Unofficial lightweight Muse compatibility builds for old systems:

- Windows: independent WebView2 window, Desktop/Start icons, Settings uninstall, and Windows proxy support.
- Linux/Ubuntu: independent GTK3/WebKitGTK window built for baseline x86-64 without AVX.
- Purpose: systems where the official app cannot run on an older CPU.
- This is not an official Meta project; Muse and Meta are Meta trademarks.

## نصب | Install

Windows PowerShell:

```powershell
irm https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/windows/install.ps1 | iex
```

Linux / Ubuntu:

```bash
curl -fsSL https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/linux/install.sh | bash
```
