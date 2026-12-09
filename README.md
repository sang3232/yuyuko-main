# Yuyuko Desktop Assistant (Core / `yuyuko-main`)

Desktop Shimeji / AI companion bằng C++ (Win32 + SFML 2.6.2). Repository này chứa **phần nhân chính (`yuyuko-main`)** cùng bộ sprite gốc, thiết kế dạng module để chạy độc lập mà **không báo lỗi** khi thiếu các phần mở rộng ngoài như Review Comic, Zalo Bot hay Doc Agent.

## Cấu trúc thư mục

- `Projectsfmlclone.sln` — Visual Studio solution (`Release|x64` khuyến nghị).
- `Projectsfmlclone/` — Mã nguồn chính (`FileName.cpp`, `YuyukoAssistant.hpp`, `YuyukoModules.h`, `SmartOrganizer.*`, `yuyuko.ico`, resource).
- `Projectsfmlclone/tests/` — Unit test (`YuyukoTests.vcxproj`, `YuyukoSoi.vcxproj`, `chay_test.ps1`).
- `assets/Yuyuko/` — Bộ ảnh nhân vật và hiệu ứng Tu Tiên (tự động copy sang thư mục build khi biên dịch `Release|x64`).
- `config.example.json` & `secrets.example.json` — Mẫu cấu hình và file tách API key riêng.

## Tách mã key (`secrets.json` / `config.json` / Env)

Không có API key hay token nào được gắn cứng trong mã nguồn. Khi chạy ứng dụng (`shimeji.exe`), các khóa được nạp theo thứ tự ưu tiên an toàn:

1. `secrets.json` cạnh `shimeji.exe` (khuyến nghị để tách riêng key khỏi cài đặt app; copy từ `secrets.example.json`):
   - `openrouter_key`, `google_key`, `tavily_key`, `telegram_bot_token`, `telegram_chat_id`
2. `config.json` cạnh `shimeji.exe` (copy từ `config.example.json` hoặc nhập trực tiếp từ Launcher UI). Nếu đã có `secrets.json`, khi lưu cấu hình từ UI (`SaveConfig`), secret được giữ trong `secrets.json` và không ghi lộ ra `config.json`.
3. Biến môi trường dự phòng (nếu key vẫn trống):
   - `YUYUKO_OPENROUTER_API_KEY` / `OPENROUTER_API_KEY`
   - `YUYUKO_GOOGLE_API_KEY` / `GOOGLE_API_KEY`
   - `YUYUKO_TAVILY_API_KEY` / `TAVILY_API_KEY`
   - `YUYUKO_TELEGRAM_BOT_TOKEN`, `YUYUKO_TELEGRAM_CHAT_ID`

## Kiến trúc module (`YuyukoModules.h`)

Các tích hợp phụ (`comic_review`, `zalo_bot`, `doc_agent`) hỗ trợ cả 2 lớp:

- **Runtime (`config.json`)**: đặt `"auto"` (mặc định — tự bật nếu phát hiện đủ script/công cụ đi kèm, tự ẩn/bỏ qua an toàn khi thiếu), `"on"`, hoặc `"off"`.
- **Compile-time (Core-only build)**: thêm macro tiền xử lý khi biên dịch để loại bỏ hẳn phần phụ thuộc lúc build:
  - `YUYUKO_NO_COMIC_REVIEW`
  - `YUYUKO_NO_ZALO_BOT`
  - `YUYUKO_NO_DOC_AGENT`

## Hướng dẫn build (Windows / Visual Studio 2022+)

1. Tải **SFML 2.6.2 (VC++ 17, 64-bit)** và giải nén vào `deps/SFML-2.6.2/` (hoặc đặt biến môi trường / MSBuild property `/p:SFMLRoot=C:\duong\dan\SFML-2.6.2`).
2. Mở `Projectsfmlclone.sln` và build cấu hình `Release | x64`, hoặc chạy lệnh MSBuild:
   ```powershell
   MSBuild.exe Projectsfmlclone.sln /p:Configuration=Release /p:Platform=x64 /p:SFMLRoot=C:\path\to\SFML-2.6.2 /m
   ```
3. Kết quả nằm tại `x64\Release\shimeji.exe` kèm thư mục `Yuyuko\`, `yuyuko.ico` và SFML DLLs.
4. Tạo `secrets.json` (từ `secrets.example.json`) hoặc cấu hình key trong app trước khi bật các tính năng AI/Telegram.

## Chạy Unit Test

```powershell
.\Projectsfmlclone\tests\chay_test.ps1
```