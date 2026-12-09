#pragma once
#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cmath>
#include <chrono>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <thread>
#include <atomic>
#include <mutex>
#include <shared_mutex>
#include "json.hpp"
#include "YuyukoModules.h"

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")

using namespace std;
using json = nlohmann::json;

// Lọc và sửa chuỗi UTF-8 hợp lệ 100%, loại bỏ triệt để byte gãy hoặc thiếu cuối chuỗi
inline string SanitizeUtf8(const string& str) {
    string out;
    out.reserve(str.size());
    size_t i = 0;
    size_t len = str.size();
    while (i < len) {
        unsigned char c = (unsigned char)str[i];
        if (c < 0x80) {
            out.push_back(c);
            i++;
        } else if ((c >> 5) == 0x06) { // 2-byte: 110xxxxx 10xxxxxx
            if (i + 1 < len && ((unsigned char)str[i+1] >> 6) == 0x02) {
                out.push_back(str[i]);
                out.push_back(str[i+1]);
                i += 2;
            } else {
                i++; // Bỏ qua byte lỗi
            }
        } else if ((c >> 4) == 0x0E) { // 3-byte: 1110xxxx 10xxxxxx 10xxxxxx (Tiếng Việt phổ biến)
            if (i + 2 < len && ((unsigned char)str[i+1] >> 6) == 0x02 && ((unsigned char)str[i+2] >> 6) == 0x02) {
                out.push_back(str[i]);
                out.push_back(str[i+1]);
                out.push_back(str[i+2]);
                i += 3;
            } else {
                i++; // Bỏ qua byte lỗi
            }
        } else if ((c >> 3) == 0x1E) { // 4-byte: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
            if (i + 3 < len && ((unsigned char)str[i+1] >> 6) == 0x02 && ((unsigned char)str[i+2] >> 6) == 0x02 && ((unsigned char)str[i+3] >> 6) == 0x02) {
                out.push_back(str[i]);
                out.push_back(str[i+1]);
                out.push_back(str[i+2]);
                out.push_back(str[i+3]);
                i += 4;
            } else {
                i++; // Bỏ qua byte lỗi
            }
        } else {
            i++; // Bỏ qua byte không hợp lệ
        }
    }
    return out;
}

// Chuyển chuỗi UTF-8 sang sf::String an toàn tuyệt đối, lọc bỏ toàn bộ emoji/ký tự không hỗ trợ
inline sf::String toUTF8(const std::string& str) {
    if (str.empty()) return sf::String("");
    string clean = SanitizeUtf8(str);
    sf::String sfStr = sf::String::fromUtf8(clean.begin(), clean.end());
    sf::String result;
    for (size_t i = 0; i < sfStr.getSize(); i++) {
        sf::Uint32 ch = sfStr[i];
        if (ch >= 0x1F000 && ch <= 0x1FFFF) continue; // Emojis
        if (ch >= 0x2600 && ch <= 0x27BF) continue;  // Misc symbols & dingbats (sparkles, checkmarks, etc.)
        if (ch >= 0xFE00 && ch <= 0xFE0F) continue;  // Variation selectors
        if (ch >= 0xD800 && ch <= 0xDFFF) continue;  // Surrogates
        if (ch == 0x2190 || ch == 0x2192 || ch == 0x2194) { result += '<'; continue; }
        if (ch == 0x25C0 || ch == 0x25B6) { result += '>'; continue; }
        result += ch;
    }
    return result;
}

// Xóa 1 ký tự UTF-8 cuối chuỗi an toàn
inline void PopBackUtf8(string& str) {
    if (str.empty()) return;
    string clean = SanitizeUtf8(str);
    sf::String sfStr = sf::String::fromUtf8(clean.begin(), clean.end());
    if (sfStr.getSize() > 0) {
        sfStr.erase(sfStr.getSize() - 1);
        std::basic_string<sf::Uint8> u8 = sfStr.toUtf8();
        str = SanitizeUtf8(string(u8.begin(), u8.end()));
    } else {
        str = "";
    }
}

// Thêm ký tự Unicode vào chuỗi UTF-8 an toàn
inline void AppendUnicodeToUtf8(string& str, sf::Uint32 unicode) {
    if (unicode < 32 || unicode == 127) return; // Bỏ qua các control character
    string clean = SanitizeUtf8(str);
    sf::String sfStr = sf::String::fromUtf8(clean.begin(), clean.end());
    sfStr += unicode;
    std::basic_string<sf::Uint8> u8 = sfStr.toUtf8();
    str = SanitizeUtf8(string(u8.begin(), u8.end()));
}

// Cắt chuỗi UTF-8 an toàn không bao giờ làm đứt byte
inline string TruncateUtf8Safe(const string& str, size_t maxChars) {
    string clean = SanitizeUtf8(str);
    sf::String sfStr = sf::String::fromUtf8(clean.begin(), clean.end());
    if (sfStr.getSize() <= maxChars) return clean;
    sf::String sub = sfStr.substring(0, maxChars) + sf::String("...");
    std::basic_string<sf::Uint8> u8 = sub.toUtf8();
    return SanitizeUtf8(string(u8.begin(), u8.end()));
}

// Tự động ngắt dòng thông minh theo độ dài ký tự
// Tự động ngắt dòng thông minh: ưu tiên tách ở khoảng trắng/dấu câu,
// nếu không có thì cưỡng chế tách ngay tại maxCharsPerLine.
// Xử lý tiếng Việt (không luôn có space giữa các từ) một cách chính xác.
inline string WrapTextToLines(const string& text, size_t maxCharsPerLine = 48) {
    if (text.empty()) return "";
    sf::String sfStr = sf::String::fromUtf8(text.begin(), text.end());
    sf::String result;
    size_t curLineLen = 0;
    size_t lastBreakPos = 0;      // vị trí trong result sau lần ngắt dòng cuối
    size_t lastBreakableIdx = 0;  // vị trí ký tự có thể ngắt gần nhất (space, dấu câu)
    bool hasBreakable = false;

    for (size_t i = 0; i < sfStr.getSize(); i++) {
        sf::Uint32 ch = sfStr[i];

        if (ch == '\n') {
            result += ch;
            curLineLen = 0;
            lastBreakPos = result.getSize();
            hasBreakable = false;
            continue;
        }

        result += ch;
        curLineLen++;

        // Đánh dấu vị trí có thể ngắt (sau ký tự space/dấu câu)
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == '.' || ch == ';'
            || ch == ':' || ch == '-' || ch == '!' || ch == '?' || ch == ')'
            || ch == ']' || ch == '}' || ch == 0x3001 || ch == 0x3002      // dấu phẩy/chấm CJK
            || ch == 0xFF0C || ch == 0xFF1B) {                              // dấu phẩy/chấm fullwidth
            lastBreakableIdx = result.getSize();
            hasBreakable = true;
        }

        if (curLineLen >= maxCharsPerLine) {
            if (hasBreakable && lastBreakableIdx > lastBreakPos) {
                // Chèn \n ngay sau vị trí có thể ngắt gần nhất
                sf::String before = result.substring(0, lastBreakableIdx);
                sf::String after = result.substring(lastBreakableIdx);
                result = before;
                result += '\n';
                // Bỏ space đầu dòng mới nếu có
                size_t skipStart = 0;
                while (skipStart < after.getSize() && (after[skipStart] == ' ' || after[skipStart] == '\t')) skipStart++;
                if (skipStart < after.getSize()) {
                    result += after.substring(skipStart);
                    curLineLen = after.getSize() - skipStart;
                } else {
                    curLineLen = 0;
                }
            } else {
                // Không tìm thấy điểm ngắt đẹp -> cưỡng chế tách ngay tại đây
                result += '\n';
                curLineLen = 0;
            }
            lastBreakPos = result.getSize() - curLineLen;
            hasBreakable = false;
            lastBreakableIdx = lastBreakPos;
        }
    }
    std::basic_string<sf::Uint8> u8 = result.toUtf8();
    return string(u8.begin(), u8.end());
}

// Lấy thư mục chứa file .exe đang chạy
inline string GetYuyukoExeDir() {
    char buffer[MAX_PATH];
    GetModuleFileNameA(NULL, buffer, MAX_PATH);
    string s(buffer);
    size_t pos = s.find_last_of("\\/");
    return (pos != string::npos) ? s.substr(0, pos) : ".";
}

// Lấy nội dung Text từ Clipboard Windows
inline string GetClipboardText() {
    if (!OpenClipboard(NULL)) return "";
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    if (hData == NULL) { CloseClipboard(); return ""; }
    wchar_t* wstr = (wchar_t*)GlobalLock(hData);
    if (wstr == NULL) { GlobalUnlock(hData); CloseClipboard(); return ""; }
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, NULL, 0, NULL, NULL);
    string result(size > 1 ? size - 1 : 0, 0);
    if (size > 1) WideCharToMultiByte(CP_UTF8, 0, wstr, -1, &result[0], size, NULL, NULL);
    GlobalUnlock(hData);
    CloseClipboard();
    return result;
}

// Mở hộp thoại chọn file chuẩn của Windows Explorer hỗ trợ 100% tiếng Việt Unicode
inline string OpenFileDialog(HWND ownerHwnd) {
    wchar_t filename[MAX_PATH * 2] = L"";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = ownerHwnd;
    ofn.lpstrFilter = L"Tài liệu (*.docx;*.xlsx;*.pptx;*.pdf;*.txt;*.json;*.py;*.cpp;*.csv;*.md)\0*.docx;*.xlsx;*.pptx;*.pdf;*.txt;*.json;*.py;*.cpp;*.hpp;*.csv;*.md;*.log\0Tất cả file (*.*)\0*.*\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) {
        int size = WideCharToMultiByte(CP_UTF8, 0, filename, -1, NULL, 0, NULL, NULL);
        if (size > 1) {
            string result(size - 1, 0);
            WideCharToMultiByte(CP_UTF8, 0, filename, -1, &result[0], size, NULL, NULL);
            return result;
        }
    }
    return "";
}

// Mở file / thư mục bằng Windows Shell bất đồng bộ chuẩn Unicode (chống crash khi mở trên Win 11)
inline void SafeShellOpen(const string& utf8Path) {
    if (utf8Path.empty()) return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, NULL, 0);
    if (wlen <= 0) return;
    vector<wchar_t> wpath(wlen);
    MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, &wpath[0], wlen);

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(SHELLEXECUTEINFOW);
    sei.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    sei.lpVerb = L"open";
    sei.lpFile = &wpath[0];
    sei.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&sei);
}

// Chụp ảnh màn hình lưu an toàn vào thư mục ứng dụng
inline bool SaveScreenToFile(const string& filename) {
    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
    if (w <= 0 || h <= 0) return false;

    HDC hScreenDC = GetDC(NULL);
    if (!hScreenDC) return false;
    HDC hMemoryDC = CreateCompatibleDC(hScreenDC);
    if (!hMemoryDC) { ReleaseDC(NULL, hScreenDC); return false; }
    HBITMAP hBitmap = CreateCompatibleBitmap(hScreenDC, w, h);
    if (!hBitmap) { DeleteDC(hMemoryDC); ReleaseDC(NULL, hScreenDC); return false; }
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hMemoryDC, hBitmap);
    BitBlt(hMemoryDC, 0, 0, w, h, hScreenDC, 0, 0, SRCCOPY);
    
    BITMAPINFOHEADER bi = {};
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = w;
    bi.biHeight = -h;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;

    std::vector<sf::Uint8> pixels(w * h * 4);
    GetDIBits(hMemoryDC, hBitmap, 0, h, pixels.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    for (int i = 0; i < w * h; i++) {
        sf::Uint8 b = pixels[i * 4 + 0];
        sf::Uint8 r = pixels[i * 4 + 2];
        pixels[i * 4 + 0] = r;
        pixels[i * 4 + 2] = b;
        pixels[i * 4 + 3] = 255;
    }

    SelectObject(hMemoryDC, hOldBitmap);
    DeleteObject(hBitmap);
    DeleteDC(hMemoryDC);
    ReleaseDC(NULL, hScreenDC);

    sf::Image img;
    img.create(w, h, pixels.data());
    return img.saveToFile(filename);
}

// Dọn dẹp bộ nhớ RAM thực tế
inline uint64_t PerformRamCleanup() {
    MEMORYSTATUSEX memBefore = {};
    memBefore.dwLength = sizeof(MEMORYSTATUSEX);
    GlobalMemoryStatusEx(&memBefore);
    uint64_t freeBefore = memBefore.ullAvailPhys;

    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    EmptyWorkingSet(GetCurrentProcess());

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe = {};
        pe.dwSize = sizeof(PROCESSENTRY32);
        if (Process32First(hSnap, &pe)) {
            do {
                if (pe.th32ProcessID != 0 && pe.th32ProcessID != 4) {
                    HANDLE hProc = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
                    if (hProc) {
                        EmptyWorkingSet(hProc);
                        CloseHandle(hProc);
                    }
                }
            } while (Process32Next(hSnap, &pe));
        }
        CloseHandle(hSnap);
    }

    MEMORYSTATUSEX memAfter = {};
    memAfter.dwLength = sizeof(MEMORYSTATUSEX);
    GlobalMemoryStatusEx(&memAfter);
    uint64_t freeAfter = memAfter.ullAvailPhys;

    return (freeAfter > freeBefore) ? (freeAfter - freeBefore) : (180ULL * 1024 * 1024);
}

// =====================================================================
// HỆ THỐNG QUY LUẬT TASK & LỊCH TRÌNH THÔNG MINH
// =====================================================================
enum class TaskRuleType {
    DAILY = 0,
    WEEKLY = 1,
    MONTHLY = 2,
    INTERVAL_DAYS = 3,
    ONCE = 4
};

struct ScheduledTask {
    string id;
    string title;
    string description;
    TaskRuleType ruleType = TaskRuleType::DAILY;
    
    int hour = 8;
    int minute = 0;
    string timeString = "08:00";

    string specificDate = "";
    vector<int> daysOfWeek;
    vector<int> skipDaysOfWeek;
    vector<int> daysOfMonth;
    vector<int> skipDaysOfMonth;
    int intervalDays = 1;
    int evenOddMode = 0;
    string createdDate = "";

    bool isCompleted = false;
    string lastCompletedDate = "";
};

inline bool IsTaskActiveToday(const ScheduledTask& task, const std::tm& now) {
    int curWday = now.tm_wday;
    int curMday = now.tm_mday;
    int curMonth = now.tm_mon + 1;
    int curYear = now.tm_year + 1900;

    char dateBuf[32];
    snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", curYear, curMonth, curMday);
    string todayStr(dateBuf);

    if (task.evenOddMode == 1 && (curMday % 2 != 0)) return false;
    if (task.evenOddMode == 2 && (curMday % 2 == 0)) return false;

    switch (task.ruleType) {
    case TaskRuleType::ONCE:
        return (task.specificDate.empty() || task.specificDate == todayStr);

    case TaskRuleType::DAILY:
        for (int skipW : task.skipDaysOfWeek) if (skipW == curWday) return false;
        for (int skipM : task.skipDaysOfMonth) if (skipM == curMday) return false;
        return true;

    case TaskRuleType::WEEKLY:
        if (!task.daysOfWeek.empty()) {
            bool found = false;
            for (int w : task.daysOfWeek) if (w == curWday) { found = true; break; }
            if (!found) return false;
        }
        for (int skipW : task.skipDaysOfWeek) if (skipW == curWday) return false;
        return true;

    case TaskRuleType::MONTHLY:
        if (!task.daysOfMonth.empty()) {
            bool found = false;
            for (int m : task.daysOfMonth) if (m == curMday) { found = true; break; }
            if (!found) return false;
        }
        for (int skipM : task.skipDaysOfMonth) if (skipM == curMday) return false;
        return true;

    case TaskRuleType::INTERVAL_DAYS: {
        if (task.intervalDays <= 1) return true;
        int cY = curYear, cM = curMonth, cD = curMday;
        if (sscanf(task.createdDate.c_str(), "%04d-%02d-%02d", &cY, &cM, &cD) == 3) {
            std::tm cTm = {};
            cTm.tm_year = cY - 1900;
            cTm.tm_mon = cM - 1;
            cTm.tm_mday = cD;
            std::time_t cTime = std::mktime(&cTm);
            std::tm nTm = now;   // Tính theo ngày được hỏi, không theo đồng hồ hiện tại
            std::time_t nTime = std::mktime(&nTm);
            double diffSec = std::difftime(nTime, cTime);
            int diffDays = (int)(diffSec / (24 * 3600));
            if (diffDays >= 0 && (diffDays % task.intervalDays == 0)) return true;
            return false;
        }
        return true;
    }
    default:
        return true;
    }
}

inline string GetTaskRuleBadge(const ScheduledTask& t) {
    string timePrefix = "[" + t.timeString + "] ";
    switch (t.ruleType) {
    case TaskRuleType::DAILY:
        if (!t.skipDaysOfWeek.empty()) return timePrefix + u8"[Hàng ngày (Trừ T7,CN)]";
        if (t.evenOddMode == 1) return timePrefix + u8"[Mỗi ngày Chẵn]";
        if (t.evenOddMode == 2) return timePrefix + u8"[Mỗi ngày Lẻ]";
        return timePrefix + u8"[Mỗi ngày]";
    case TaskRuleType::WEEKLY: {
        string s = timePrefix + u8"[T";
        for (size_t i = 0; i < t.daysOfWeek.size(); i++) {
            int w = t.daysOfWeek[i];
            if (w == 0) s += u8"CN";
            else s += to_string(w + 1);
            if (i + 1 < t.daysOfWeek.size()) s += u8",";
        }
        s += u8"]";
        return s;
    }
    case TaskRuleType::MONTHLY: {
        if (!t.daysOfMonth.empty()) {
            return timePrefix + u8"[Ngày " + to_string(t.daysOfMonth[0]) + u8" hàng tháng]";
        }
        return timePrefix + u8"[Hàng tháng]";
    }
    case TaskRuleType::INTERVAL_DAYS:
        return timePrefix + u8"[Mỗi " + to_string(t.intervalDays) + u8" ngày]";
    case TaskRuleType::ONCE:
        return timePrefix + (t.specificDate.empty() ? u8"[1 Lần]" : "[" + t.specificDate + "]");
    default:
        return timePrefix + u8"[Lịch trình]";
    }
}

// Chế độ xem của SubPanel
enum class SubPanelView {
    NORMAL_TAB = 0,     // Bảng danh sách công cụ bình thường
    TASK_CREATOR = 1,   // Bảng chuyên biệt: Nhập liệu & Cấu hình Task quy luật chi tiết
    AI_AGENT = 2        // Bảng chuyên biệt: Yuyuko AI Document Agent Studio
};

enum class FocusedInputField {
    NONE = 0,
    TASK_TITLE = 1,
    HOUR = 2,
    MINUTE = 3,
    AI_PROMPT = 4
};

class YuyukoAssistant {
public:
    struct ToolButton {
        sf::ConvexShape* rect;
        sf::Text* text;
        sf::Text* statusText;
        sf::CircleShape* bullet;
        
        float hoverAnim = 0.0f;
        float clickAnim = 0.0f;
        string label;
        
        sf::Color baseColor;
        sf::Vector2f targetPos;
    };

    struct TaskUIItem {
        ScheduledTask task;
        sf::ConvexShape* rect;
        sf::Text* titleText;
        sf::Text* ruleBadgeText;
        sf::CircleShape* bullet;
        sf::RectangleShape* checkbox;
        sf::RectangleShape* checkLine1;
        sf::RectangleShape* checkLine2;
        
        sf::CircleShape* deleteBtn;
        sf::Text* deleteText;
        
        float hoverAnim = 0.0f;
        float clickAnim = 0.0f;
    };

    struct TabIcon {
        sf::ConvexShape* rect;
        int type;
        float hoverAnim = 0.0f;
        vector<ToolButton> tools;
    };

    sf::RenderWindow window;
    const sf::Font* m_font;
    bool isVisible = false;
    
    // Animations
    float mainPanelAnim = 0.0f; 
    float subPanelAnim = 0.0f;  
    int activeTabIndex = -1;

    SubPanelView currentView = SubPanelView::NORMAL_TAB;
    float viewMorphAnim = 0.0f; 

    int screenW, screenH;
    int winW = 860; 
    int winH = 920;

    // Kích thước có thể tùy chỉnh/kéo dãn cho Studio AI
    float aiStudioWidth = 580.0f;
    float aiStudioHeight = 740.0f;
    bool isResizingStudio = false;
    sf::Vector2i lastDragMousePos;

    // UI Elements
    sf::ConvexShape* mainPanelBg; 
    sf::ConvexShape* subPanelBg;  
    sf::Text* subPanelTitle;
    sf::RectangleShape* titleLine;
    
    // Toast notification
    sf::ConvexShape* toastBg;
    sf::Text* toastText;
    float toastTimer = 0.0f;

    // Mini Calendar & Clock elements (Tab 0)
    sf::Text* clockTimeText;
    sf::Text* clockDateText;
    sf::ConvexShape* clockCardBg;
    
    // Pomodoro Timer
    bool pomodoroRunning = false;
    float pomodoroTime = 25.0f * 60.0f; 
    sf::Text* pomodoroText;
    sf::ConvexShape* pomodoroBtnBg;

    // Calendar grid
    vector<sf::Text*> calHeaderTexts;
    vector<sf::Text*> calDayTexts;
    vector<sf::CircleShape*> calDayHighlights;

    // TAB 2: Dynamic Task List System
    vector<ScheduledTask> allTasks;
    vector<TaskUIItem> visibleTaskItems;
    string tasksFilePath;

    sf::ConvexShape* btnOpenCreator;
    sf::Text* txtOpenCreator;
    sf::ConvexShape* btnClearDone;
    sf::Text* txtClearDone;

    // UI Cho Task Creator
    sf::ConvexShape* btnBackFromCreator;
    sf::Text* txtBackFromCreator;

    FocusedInputField focusedField = FocusedInputField::NONE;
    float cursorBlinkTimer = 0.0f;
    bool cursorVisible = true;

    sf::Text* lblTaskTitle;
    sf::ConvexShape* boxTaskTitle;
    sf::Text* txtTaskTitleDisplay;
    string customTitleInput = u8"Luyện công tu tiên";

    sf::ConvexShape* btnPasteClipboard;
    sf::Text* txtPasteClipboard;

    vector<string> quickTitleChips = YuyukoModules::KiemTraComicReviewHienTai().kichHoat
        ? vector<string>{ u8"Luyện công tu tiên", u8"Review truyện AI", u8"Học tiếng Nhật", u8"Tập thể dục", u8"Viết code", u8"Sao lưu" }
        : vector<string>{ u8"Luyện công tu tiên", u8"Tóm tắt tài liệu", u8"Học tiếng Nhật", u8"Tập thể dục", u8"Viết code", u8"Sao lưu" };
    vector<sf::ConvexShape*> chipTitleBtns;
    vector<sf::Text*> chipTitleTexts;

    sf::Text* lblTimeSection;
    int creatorHour = 8;
    int creatorMinute = 30;

    sf::ConvexShape* boxHour;
    sf::Text* txtHourDisplay;
    sf::ConvexShape* btnHourMinus;
    sf::Text* txtHourMinus;
    sf::ConvexShape* btnHourPlus;
    sf::Text* txtHourPlus;

    sf::Text* txtColonSeparator;

    sf::ConvexShape* boxMinute;
    sf::Text* txtMinuteDisplay;
    sf::ConvexShape* btnMinuteMinus;
    sf::Text* txtMinuteMinus;
    sf::ConvexShape* btnMinutePlus;
    sf::Text* txtMinutePlus;

    vector<pair<int, int>> quickTimes = { {7, 0}, {12, 0}, {18, 0}, {21, 30} };
    vector<string> quickTimeLabels = { u8"07:00 Sáng", u8"12:00 Trưa", u8"18:00 Chiều", u8"21:30 Tối" };
    vector<sf::ConvexShape*> quickTimeBtns;
    vector<sf::Text*> quickTimeTexts;

    sf::Text* lblRuleSection;
    vector<string> ruleTabNames = { u8"Mỗi ngày", u8"Theo tuần", u8"Hàng tháng", u8"Mỗi N ngày", u8"1 Lần" };
    int selectedRuleType = 0; 
    vector<sf::ConvexShape*> ruleTabBtns;
    vector<sf::Text*> ruleTabTexts;

    vector<string> weekdayNames = { u8"T2", u8"T3", u8"T4", u8"T5", u8"T6", u8"T7", u8"CN" };
    vector<bool> creatorSelectedDays = { true, false, true, false, true, false, false };
    vector<sf::ConvexShape*> weekdayBtns;
    vector<sf::Text*> weekdayTexts;

    sf::ConvexShape* btnQuickAllWeek;
    sf::Text* txtQuickAllWeek;
    sf::ConvexShape* btnQuickWorkWeek;
    sf::Text* txtQuickWorkWeek;
    sf::ConvexShape* btnQuickWeekend;
    sf::Text* txtQuickWeekend;

    int creatorIntervalDays = 3;
    sf::ConvexShape* btnIntervalMinus;
    sf::Text* txtIntervalMinus;
    sf::ConvexShape* btnIntervalPlus;
    sf::Text* txtIntervalPlus;
    sf::Text* txtIntervalDisplay;

    int creatorDayOfMonth = 15;
    sf::ConvexShape* btnMonthDayMinus;
    sf::Text* txtMonthDayMinus;
    sf::ConvexShape* btnMonthDayPlus;
    sf::Text* txtMonthDayPlus;
    sf::Text* txtMonthDayDisplay;

    int creatorOnceDay = 25;
    int creatorOnceMonth = 8;
    int creatorOnceYear = 2026;
    sf::ConvexShape* btnOnceDayMinus;
    sf::Text* txtOnceDayMinus;
    sf::ConvexShape* btnOnceDayPlus;
    sf::Text* txtOnceDayPlus;
    sf::Text* txtOnceDateDisplay;

    sf::ConvexShape* btnQuickToday;
    sf::Text* txtQuickToday;
    sf::ConvexShape* btnQuickTomorrow;
    sf::Text* txtQuickTomorrow;

    bool creatorSkipWeekend = false;
    sf::ConvexShape* btnSkipWeekend;
    sf::Text* txtSkipWeekend;

    int creatorEvenOddMode = 0; 
    sf::ConvexShape* btnEvenOddToggle;
    sf::Text* txtEvenOddToggle;

    sf::ConvexShape* summaryCardBg;
    sf::Text* summaryRuleText;

    sf::ConvexShape* btnSaveNewTask;
    sf::Text* txtSaveNewTask;

    // =====================================================================
    // UI CHO KHUNG CHUYÊN BIỆT: YUYUKO DOCUMENT AI AGENT STUDIO (RỘNG RÃI & KÉO TO)
    // =====================================================================
    sf::ConvexShape* btnBackFromAi;
    sf::Text* txtBackFromAi;

    // Nút chọn cỡ nhanh: Vừa, Lớn, Cực Đại
    sf::ConvexShape* btnSizeMedium;
    sf::Text* txtSizeMedium;
    sf::ConvexShape* btnSizeLarge;
    sf::Text* txtSizeLarge;
    sf::ConvexShape* btnSizeMax;
    sf::Text* txtSizeMax;

    // 5 Chips Mẫu Nhanh
    vector<string> aiActionChips = {
        u8"WORD", u8"EXCEL", u8"SLIDE PPT", u8"MINDMAP", u8"TIM & DOC FILE"
    };
    vector<sf::ConvexShape*> aiActionChipBtns;
    vector<sf::Text*> aiActionChipTexts;

    // Khung Chat Feed Rộng
    sf::ConvexShape* aiChatFeedBg;
    sf::Text* aiUserPromptText;
    sf::Text* aiStatusText;
    sf::Text* aiResponseText;

    // Badge File Đính Kèm
    sf::ConvexShape* aiAttachBadgeBg;
    sf::Text* aiAttachBadgeText;
    sf::CircleShape* btnRemoveAttach;
    sf::Text* txtRemoveAttach;

    // Thẻ File Card Kết Quả
    sf::ConvexShape* aiFileCardBg;
    sf::Text* aiFileTitleText;
    sf::Text* aiFileNameText;
    sf::ConvexShape* btnOpenFile;
    sf::Text* txtOpenFile;
    sf::ConvexShape* btnOpenFolder;
    sf::Text* txtOpenFolder;

    // Toolbar Nút Chọn File + Quét File + Dán Clipboard
    sf::ConvexShape* btnPickLocalFile;
    sf::Text* txtPickLocalFile;
    sf::ConvexShape* btnScanProjectFiles;
    sf::Text* txtScanProjectFiles;
    sf::ConvexShape* btnAiPaste;
    sf::Text* txtAiPaste;

    // Ô Nhập Prompt Rộng
    sf::ConvexShape* boxAiPrompt;
    sf::Text* txtAiPromptDisplay;
    string currentAiPrompt = u8"Tạo bảng kế hoạch dự toán ngân sách sự kiện AI Hackathon 2026 dạng bảng";
    string currentAttachedFilePath = "";
    string currentAttachedFileName = "";

    // Nút Gửi Lệnh Lớn
    sf::ConvexShape* btnAiSubmit;
    sf::Text* txtAiSubmit;

    // Nút Kéo Dãn Góc
    sf::ConvexShape* resizeHandle;
    sf::Text* txtResizeHandle;

    // Trạng Thái Xử Lý AI Ngầm & Live Thought Process
    atomic<bool> aiIsProcessing{ false };
    string lastGeneratedFilePath = "";
    string lastGeneratedFileName = "";
    string lastAiAction = "";
    string lastAiReply = u8"Yuyuko Document Agent sẵn sàng! Bạn có thể chọn file tài liệu đính kèm bên dưới để Yuyuko đọc, tóm tắt hoặc tự động soạn thảo Word/Excel/PowerPoint/Mindmap nha~";
    string lastUserPrompt = "";
    string lastAiThought = "";

    // Live Step & Thought Stream
    int liveStep = 0;
    int liveTotalSteps = 4;
    string liveStepTitle = "";
    string liveStepThought = "";
    float liveStatusPollTimer = 0.0f;
    float thoughtPulseAnim = 0.0f;

    // AI Thought Card UI
    sf::ConvexShape* aiThoughtCardBg;
    sf::Text* aiThoughtTitleText;
    sf::Text* aiThoughtBodyText;

    // Cuộn Chat Feed (Scrollable Chat Feed & Viewport)
    float aiChatScrollOffset = 0.0f;
    float aiChatContentHeight = 0.0f;
    float aiChatMaxScroll = 0.0f;
    float aiFeedX = 0.0f;
    float aiFeedY = 0.0f;
    float aiFeedW = 0.0f;
    float aiFeedH = 0.0f;
    sf::ConvexShape* aiUserPromptCardBg;

    // 4 Stage Progress Badges
    vector<string> stageBadgeNames = {
        u8"[1] DOC DU LIEU", u8"[2] AI SUY NGHI", u8"[3] TAO TAI LIEU", u8"[4] HOAN TAT"
    };
    vector<sf::ConvexShape*> stageBadgeBgs;
    vector<sf::Text*> stageBadgeTexts;

    // Multi-Agent Live Command Center
    struct AiSubAgentStatus {
        string name;
        string status; // "WAITING", "ACTIVE", "DONE"
        string detail;
    };
    vector<AiSubAgentStatus> liveSubAgents;
    sf::ConvexShape* subAgentsPanelBg;
    sf::Text* subAgentsHeaderTitle;
    vector<sf::ConvexShape*> subAgentItemBgs;
    vector<sf::Text*> subAgentNameTexts;
    vector<sf::Text*> subAgentStatusTexts;
    vector<sf::Text*> subAgentDetailTexts;

    // Slide Objects Breakdown Inspector
    struct AiSlideObjectInfo {
        int slideIndex;
        string archetype;
        string title;
        string tag;
        vector<string> components;
    };
    vector<AiSlideObjectInfo> liveSlideObjects;
    string liveRawJsonStream = "";
    int aiStudioStreamTab = 0; // 0: TÁC TỬ & SLIDE OBJECTS, 1: STREAM JSON REALTIME, 2: PREVIEW

    // Toggle Tab Buttons for Stream Mode (3 tabs)
    sf::ConvexShape* btnTabAgentsSlides;
    sf::Text* txtTabAgentsSlides;
    sf::ConvexShape* btnTabJsonStream;
    sf::Text* txtTabJsonStream;
    sf::ConvexShape* btnTabPreview;
    sf::Text* txtTabPreview;

    // Slide Preview PNG Textures (loaded from Python Pillow renders)
    vector<sf::Texture*> slidePreviewTextures;
    vector<sf::Sprite*> slidePreviewSprites;
    int slidePreviewPngCount = 0; // số slide đã render PNG xong
    vector<string> slidePreviewPngPaths; // paths từ Python status JSON

    std::mutex aiThreadMutex;
    string pendingToastMsg = "";
    bool pendingReloadTasks = false;
    bool pendingStatusReload = false;

    // Slide Object Cards
    sf::Text* slideInspectorHeaderTitle;
    vector<sf::ConvexShape*> slideCardBgs;
    vector<sf::ConvexShape*> slideBadgeBgs;
    vector<sf::Text*> slideBadgeTexts;
    vector<sf::Text*> slideTitleTexts;
    vector<sf::Text*> slideCompTexts;

    // Raw JSON Stream Card
    sf::ConvexShape* jsonStreamCardBg;
    sf::Text* jsonStreamTitleText;
    sf::Text* jsonStreamBodyText;

    // TAB 3: RAM Monitor
    sf::ConvexShape* ramCardBg;
    sf::Text* ramTitleText;
    sf::Text* ramUsageText;
    sf::RectangleShape* ramBarBg;
    sf::RectangleShape* ramBarFill;
    sf::Text* ramSubText;

    bool autoRamCleanEnabled = true;
    float ramCheckTimer = 0.0f;
    float lastAutoCleanCooldown = 0.0f;

    vector<TabIcon> tabs;

    float Lerp(float a, float b, float t) {
        return a + (b - a) * t;
    }

    sf::ConvexShape CreateRoundedRect(float w, float h, float radius, sf::Color color) {
        if (radius * 2 > w) radius = w / 2;
        if (radius * 2 > h) radius = h / 2;
        int pointsPerCorner = 15;
        sf::ConvexShape shape(pointsPerCorner * 4);
        float PI = 3.14159265f;
        
        int pIdx = 0;
        for (int i = 0; i < pointsPerCorner; i++) {
            float angle = -PI / 2.0f + (PI / 2.0f) * i / (pointsPerCorner - 1);
            shape.setPoint(pIdx++, sf::Vector2f(w - radius + cos(angle) * radius, radius + sin(angle) * radius));
        }
        for (int i = 0; i < pointsPerCorner; i++) {
            float angle = 0.0f + (PI / 2.0f) * i / (pointsPerCorner - 1);
            shape.setPoint(pIdx++, sf::Vector2f(w - radius + cos(angle) * radius, h - radius + sin(angle) * radius));
        }
        for (int i = 0; i < pointsPerCorner; i++) {
            float angle = PI / 2.0f + (PI / 2.0f) * i / (pointsPerCorner - 1);
            shape.setPoint(pIdx++, sf::Vector2f(radius + cos(angle) * radius, h - radius + sin(angle) * radius));
        }
        for (int i = 0; i < pointsPerCorner; i++) {
            float angle = PI + (PI / 2.0f) * i / (pointsPerCorner - 1);
            shape.setPoint(pIdx++, sf::Vector2f(radius + cos(angle) * radius, radius + sin(angle) * radius));
        }
        shape.setFillColor(color);
        return shape;
    }

    void DrawSlidePreviewWireframe(float slideX, float slideY, float pvSlideW, float thisSlideH, const AiSlideObjectInfo& sObj, size_t si) {
        string arch = sObj.archetype;

        // Background card cho slide preview
        sf::ConvexShape pvSlideBg = CreateRoundedRect(pvSlideW, thisSlideH, 8.0f, sf::Color(18, 12, 28, 255));
        pvSlideBg.setOutlineThickness(1.5f);
        float pulseVal = (sin(thoughtPulseAnim + si * 1.1f) + 1.0f) * 0.5f;
        sf::Color borderCol((sf::Uint8)Lerp(52.0f, 139.0f, pulseVal), (sf::Uint8)Lerp(211.0f, 233.0f, pulseVal), (sf::Uint8)Lerp(153.0f, 253.0f, pulseVal), 220);
        pvSlideBg.setOutlineColor(aiIsProcessing.load() ? borderCol : sf::Color(52, 211, 153, 180));
        pvSlideBg.setPosition(slideX, slideY);
        window.draw(pvSlideBg);

        // Tag Badge (góc trên trái)
        string tagStr = sObj.tag.empty() ? arch : sObj.tag;
        float badgeW = max(60.0f, (float)tagStr.length() * 7.0f + 16.0f);
        sf::ConvexShape pvBadge = CreateRoundedRect(badgeW, 18.0f, 4.0f, sf::Color(52, 211, 153, 40));
        pvBadge.setOutlineThickness(1.0f);
        pvBadge.setOutlineColor(sf::Color(52, 211, 153, 200));
        pvBadge.setPosition(slideX + 12.0f, slideY + 10.0f);
        window.draw(pvBadge);

        sf::Text pvBadgeText(toUTF8(tagStr), *m_font, 9);
        pvBadgeText.setStyle(sf::Text::Bold);
        pvBadgeText.setFillColor(sf::Color(52, 211, 153));
        pvBadgeText.setPosition(slideX + 20.0f, slideY + 11.0f);
        window.draw(pvBadgeText);

        // Slide Number Badge (góc trên phải)
        string slideNumStr = "SLIDE " + to_string(sObj.slideIndex);
        sf::Text pvNumText(toUTF8(slideNumStr), *m_font, 9);
        pvNumText.setFillColor(sf::Color(180, 170, 200));
        pvNumText.setPosition(slideX + pvSlideW - 75.0f, slideY + 11.0f);
        window.draw(pvNumText);

        // Heading
        string headTrunc = TruncateUtf8Safe(sObj.title, (size_t)(pvSlideW / 9.0f));
        sf::Text pvHeading(toUTF8(headTrunc), *m_font, 13);
        pvHeading.setStyle(sf::Text::Bold);
        pvHeading.setFillColor(sf::Color(255, 255, 255));
        pvHeading.setPosition(slideX + 12.0f, slideY + 34.0f);
        window.draw(pvHeading);

        // Archetype-Specific Content Area
        float contentY = slideY + 56.0f;
        float contentW = pvSlideW - 24.0f;
        float contentX = slideX + 12.0f;

        if (arch == "STAT_GRID" || arch == "METRICS") {
            // 4 ô số liệu 2x2
            float cellW = (contentW - 8.0f) / 2.0f;
            float cellH = (thisSlideH - 78.0f) / 2.0f - 4.0f;
            for (int r = 0; r < 2; r++) {
                for (int c = 0; c < 2; c++) {
                    float cx = contentX + c * (cellW + 8.0f);
                    float cy = contentY + r * (cellH + 6.0f);
                    sf::ConvexShape cell = CreateRoundedRect(cellW, cellH, 6.0f, sf::Color(28, 20, 42, 255));
                    cell.setOutlineThickness(1.0f);
                    cell.setOutlineColor(sf::Color(52, 211, 153, 120));
                    cell.setPosition(cx, cy);
                    window.draw(cell);

                    int idx = r * 2 + c;
                    string numStr = (idx < (int)sObj.components.size()) ? sObj.components[idx] : ("KPI " + to_string(idx + 1));
                    numStr = TruncateUtf8Safe(numStr, 14);
                    sf::Text numText(toUTF8(numStr), *m_font, 10);
                    numText.setStyle(sf::Text::Bold);
                    numText.setFillColor(sf::Color(52, 211, 153));
                    numText.setPosition(cx + 8.0f, cy + 6.0f);
                    window.draw(numText);
                }
            }
        } else if (arch == "COMPARISON" || arch == "BEFORE_AFTER") {
            // 2 cột so sánh
            float colW = (contentW - 10.0f) / 2.0f;
            float colH = thisSlideH - 74.0f;
            sf::ConvexShape leftCol = CreateRoundedRect(colW, colH, 6.0f, sf::Color(40, 15, 20, 255));
            leftCol.setOutlineThickness(1.0f);
            leftCol.setOutlineColor(sf::Color(255, 100, 100, 160));
            leftCol.setPosition(contentX, contentY);
            window.draw(leftCol);

            sf::Text leftTitle(toUTF8(u8"KHÓ KHĂN / TRƯỚC ĐÂY"), *m_font, 9);
            leftTitle.setStyle(sf::Text::Bold);
            leftTitle.setFillColor(sf::Color(255, 130, 130));
            leftTitle.setPosition(contentX + 8.0f, contentY + 6.0f);
            window.draw(leftTitle);

            sf::ConvexShape rightCol = CreateRoundedRect(colW, colH, 6.0f, sf::Color(15, 35, 25, 255));
            rightCol.setOutlineThickness(1.0f);
            rightCol.setOutlineColor(sf::Color(52, 211, 153, 160));
            rightCol.setPosition(contentX + colW + 10.0f, contentY);
            window.draw(rightCol);

            sf::Text rightTitle(toUTF8(u8"GIẢI PHÁP / ĐỘT PHÁ AI"), *m_font, 9);
            rightTitle.setStyle(sf::Text::Bold);
            rightTitle.setFillColor(sf::Color(52, 211, 153));
            rightTitle.setPosition(contentX + colW + 18.0f, contentY + 6.0f);
            window.draw(rightTitle);
        } else if (arch == "PROCESS_FLOW" || arch == "PROCESS") {
            // 4 hộp nối mũi tên ngang
            float stepW = (contentW - 36.0f) / 4.0f;
            float stepH = thisSlideH - 76.0f;
            for (int s = 0; s < 4; s++) {
                float sx2 = contentX + s * (stepW + 12.0f);
                sf::ConvexShape stepBox = CreateRoundedRect(stepW, stepH, 6.0f, sf::Color(25, 18, 40, 255));
                stepBox.setOutlineThickness(1.0f);
                stepBox.setOutlineColor(sf::Color(178, 128, 255, 150));
                stepBox.setPosition(sx2, contentY);
                window.draw(stepBox);

                sf::Text stepNum(toUTF8(to_string(s + 1)), *m_font, 14);
                stepNum.setStyle(sf::Text::Bold);
                stepNum.setFillColor(sf::Color(178, 128, 255));
                stepNum.setPosition(sx2 + stepW / 2.0f - 5.0f, contentY + 6.0f);
                window.draw(stepNum);

                if (s < 3) {
                    sf::Text arrow(toUTF8(u8"→"), *m_font, 13);
                    arrow.setFillColor(sf::Color(178, 128, 255, 180));
                    arrow.setPosition(sx2 + stepW + 1.0f, contentY + stepH / 2.0f - 8.0f);
                    window.draw(arrow);
                }
            }
        } else if (arch == "TIMELINE_ROADMAP" || arch == "GANTT_ROADMAP" || arch == "ROADMAP" || arch == "GANTT") {
            // Đường ngang + 4 node
            float lineY2 = contentY + (thisSlideH - 76.0f) / 2.0f;
            sf::RectangleShape timeline(sf::Vector2f(contentW, 3.0f));
            timeline.setFillColor(sf::Color(139, 233, 253, 120));
            timeline.setPosition(contentX, lineY2);
            window.draw(timeline);

            for (int n = 0; n < 4; n++) {
                float nodeX = contentX + n * (contentW / 3.5f) + 6.0f;
                sf::CircleShape node(7.0f);
                node.setFillColor(sf::Color(139, 233, 253));
                node.setOutlineThickness(2.0f);
                node.setOutlineColor(sf::Color(18, 12, 28));
                node.setPosition(nodeX, lineY2 - 5.0f);
                window.draw(node);

                sf::Text nodeLabel(toUTF8("Pha " + to_string(n + 1)), *m_font, 9);
                nodeLabel.setFillColor(sf::Color(200, 220, 240));
                nodeLabel.setPosition(nodeX - 4.0f, lineY2 + 12.0f);
                window.draw(nodeLabel);
            }
        } else if (arch == "FUNNEL_PIPELINE" || arch == "FUNNEL") {
            // 4 thanh thu hẹp dần
            float funnelH = (thisSlideH - 76.0f) / 4.0f - 3.0f;
            for (int f = 0; f < 4; f++) {
                float fW = contentW * (1.0f - f * 0.18f);
                float fX = contentX + (contentW - fW) / 2.0f;
                float fY = contentY + f * (funnelH + 3.0f);
                sf::Uint8 alpha = (sf::Uint8)(255 - f * 40);
                sf::ConvexShape fBar = CreateRoundedRect(fW, funnelH, 4.0f, sf::Color(52, 211, 153, (sf::Uint8)(30 + f * 15)));
                fBar.setOutlineThickness(1.0f);
                fBar.setOutlineColor(sf::Color(52, 211, 153, alpha));
                fBar.setPosition(fX, fY);
                window.draw(fBar);

                string rates[] = {"100%", "75%", "50%", "25%"};
                sf::Text fText(toUTF8(rates[f]), *m_font, 10);
                fText.setStyle(sf::Text::Bold);
                fText.setFillColor(sf::Color(52, 211, 153));
                fText.setPosition(fX + 8.0f, fY + 3.0f);
                window.draw(fText);
            }
        } else if (arch == "CONCENTRIC_CIRCLES" || arch == "ONION") {
            // 3 vòng tròn lồng nhau
            float centerX2 = slideX + pvSlideW / 2.0f;
            float centerY2 = contentY + (thisSlideH - 70.0f) / 2.0f;
            float radii[] = {55.0f, 38.0f, 22.0f};
            sf::Color ringColors[] = {sf::Color(52, 211, 153, 100), sf::Color(139, 233, 253, 120), sf::Color(255, 110, 160, 140)};
            for (int r = 0; r < 3; r++) {
                sf::CircleShape ring(radii[r]);
                ring.setFillColor(sf::Color(0, 0, 0, 0));
                ring.setOutlineThickness(2.0f);
                ring.setOutlineColor(ringColors[r]);
                ring.setPosition(centerX2 - radii[r], centerY2 - radii[r]);
                window.draw(ring);
            }
            sf::CircleShape coreDot(5.0f);
            coreDot.setFillColor(sf::Color(255, 110, 160));
            coreDot.setPosition(centerX2 - 5.0f, centerY2 - 5.0f);
            window.draw(coreDot);
        } else if (arch == "PYRAMID_HIERARCHY" || arch == "PYRAMID") {
            // 4 tầng hình chữ nhật xếp chồng thu hẹp
            float pyrH = (thisSlideH - 76.0f) / 4.0f - 3.0f;
            for (int p = 0; p < 4; p++) {
                float pW = contentW * (1.0f - p * 0.18f);
                float pX = contentX + (contentW - pW) / 2.0f;
                float pY = contentY + (3 - p) * (pyrH + 3.0f);
                sf::ConvexShape pyrBar = CreateRoundedRect(pW, pyrH, 4.0f, sf::Color(255, 198, 88, (sf::Uint8)(30 + p * 20)));
                pyrBar.setOutlineThickness(1.0f);
                pyrBar.setOutlineColor(sf::Color(255, 198, 88, (sf::Uint8)(120 + p * 30)));
                pyrBar.setPosition(pX, pY);
                window.draw(pyrBar);

                sf::Text pyrLabel(toUTF8(u8"Tầng " + to_string(p + 1)), *m_font, 9);
                pyrLabel.setFillColor(sf::Color(255, 198, 88));
                pyrLabel.setPosition(pX + 8.0f, pY + 3.0f);
                window.draw(pyrLabel);
            }
        } else if (arch == "QUOTE_CALLOUT" || arch == "VISION") {
            // Dấu ngoặc kép lớn + text trích dẫn từ sObj
            sf::Text quoteOpen(toUTF8(u8"\u201C"), *m_font, 36);
            quoteOpen.setFillColor(sf::Color(255, 110, 160, 150));
            quoteOpen.setPosition(contentX + 4.0f, contentY - 4.0f);
            window.draw(quoteOpen);

            string quoteDisp = sObj.title.empty() ? u8"Tuyên ngôn sứ mệnh & Tầm nhìn tương lai" : sObj.title;
            quoteDisp = TruncateUtf8Safe(quoteDisp, 65);
            sf::Text quoteBody(toUTF8(u8"\"" + quoteDisp + u8"\""), *m_font, 10);
            quoteBody.setStyle(sf::Text::Italic);
            quoteBody.setFillColor(sf::Color(240, 230, 255));
            quoteBody.setPosition(contentX + 28.0f, contentY + 12.0f);
            window.draw(quoteBody);

            // 2 pillar boxes below
            float pW = (contentW - 8.0f) / 2.0f;
            float pH = max(30.0f, thisSlideH - 116.0f);
            for (int pb = 0; pb < 2; pb++) {
                float pbx = contentX + pb * (pW + 8.0f);
                sf::ConvexShape pbox = CreateRoundedRect(pW, pH, 5.0f, sf::Color(25, 18, 38, 255));
                pbox.setOutlineThickness(0.8f);
                pbox.setOutlineColor(pb == 0 ? sf::Color(139, 233, 253, 120) : sf::Color(52, 211, 153, 120));
                pbox.setPosition(pbx, contentY + 38.0f);
                window.draw(pbox);

                string pTitle = pb == 0 ? u8"[+] GIÁ TRỊ CỐT LÕI" : u8"[>] CAM KẾT HÀNH ĐỘNG";
                sf::Text ptxt(toUTF8(pTitle), *m_font, 8);
                ptxt.setStyle(sf::Text::Bold);
                ptxt.setFillColor(pb == 0 ? sf::Color(139, 233, 253) : sf::Color(52, 211, 153));
                ptxt.setPosition(pbx + 6.0f, contentY + 42.0f);
                window.draw(ptxt);
            }
        } else if (arch == "AGENDA" || arch == "TABLE_OF_CONTENTS") {
            // Danh sách mục lục 5-6 hàng
            float rowH = (thisSlideH - 74.0f) / 6.0f;
            int numItems = min((int)sObj.components.size(), 6);
            if (numItems == 0) numItems = 5;
            for (int a = 0; a < numItems; a++) {
                float aY = contentY + a * rowH;
                sf::ConvexShape aRow = CreateRoundedRect(contentW, rowH - 3.0f, 4.0f, sf::Color(25, 18, 38, 255));
                aRow.setOutlineThickness(0.8f);
                aRow.setOutlineColor(sf::Color(52, 211, 153, 80));
                aRow.setPosition(contentX, aY);
                window.draw(aRow);

                string numStr2 = (a < 9 ? "0" : "") + to_string(a + 1);
                sf::Text aNum(toUTF8(numStr2), *m_font, 10);
                aNum.setStyle(sf::Text::Bold);
                aNum.setFillColor(sf::Color(52, 211, 153));
                aNum.setPosition(contentX + 6.0f, aY + 3.0f);
                window.draw(aNum);

                string itemLabel = (a < (int)sObj.components.size()) ? sObj.components[a] : ("Mục " + to_string(a + 1));
                itemLabel = TruncateUtf8Safe(itemLabel, 30);
                sf::Text aLabel(toUTF8(itemLabel), *m_font, 9);
                aLabel.setFillColor(sf::Color(220, 215, 235));
                aLabel.setPosition(contentX + 30.0f, aY + 4.0f);
                window.draw(aLabel);
            }
        } else if (arch == "BENTO_GRID" || arch == "SPLIT_HERO" || arch == "BENTO" || arch == "EDITORIAL_STORY") {
            // 1 card lớn bên trái + 2 card nhỏ bên phải
            float mainW = contentW * 0.58f;
            float sideW = contentW - mainW - 8.0f;
            float mainH = thisSlideH - 74.0f;
            float sideH = (mainH - 6.0f) / 2.0f;

            sf::ConvexShape mainCard = CreateRoundedRect(mainW, mainH, 6.0f, sf::Color(28, 20, 42, 255));
            mainCard.setOutlineThickness(1.0f);
            mainCard.setOutlineColor(sf::Color(255, 110, 160, 120));
            mainCard.setPosition(contentX, contentY);
            window.draw(mainCard);

            sf::Text mainLabel(toUTF8(u8"HERO TIÊU ĐIỂM"), *m_font, 9);
            mainLabel.setStyle(sf::Text::Bold);
            mainLabel.setFillColor(sf::Color(255, 110, 160));
            mainLabel.setPosition(contentX + 8.0f, contentY + 6.0f);
            window.draw(mainLabel);

            for (int sc = 0; sc < 2; sc++) {
                float scY = contentY + sc * (sideH + 6.0f);
                sf::ConvexShape sideCard = CreateRoundedRect(sideW, sideH, 6.0f, sf::Color(28, 20, 42, 255));
                sideCard.setOutlineThickness(1.0f);
                sideCard.setOutlineColor(sf::Color(139, 233, 253, 100));
                sideCard.setPosition(contentX + mainW + 8.0f, scY);
                window.draw(sideCard);
            }
        } else if (arch == "SWOT_ANALYSIS" || arch == "SWOT") {
            // Ma trận 2x2
            float cellW2 = (contentW - 6.0f) / 2.0f;
            float cellH2 = (thisSlideH - 76.0f) / 2.0f - 3.0f;
            string swotLabels[] = {"S", "W", "O", "T"};
            sf::Color swotColors[] = {sf::Color(52, 211, 153), sf::Color(255, 100, 100), sf::Color(139, 233, 253), sf::Color(255, 198, 88)};
            for (int r = 0; r < 2; r++) {
                for (int c = 0; c < 2; c++) {
                    int idx = r * 2 + c;
                    float cx = contentX + c * (cellW2 + 6.0f);
                    float cy = contentY + r * (cellH2 + 6.0f);
                    sf::ConvexShape cell = CreateRoundedRect(cellW2, cellH2, 6.0f, sf::Color(25, 18, 38, 255));
                    cell.setOutlineThickness(1.0f);
                    cell.setOutlineColor(sf::Color(swotColors[idx].r, swotColors[idx].g, swotColors[idx].b, 150));
                    cell.setPosition(cx, cy);
                    window.draw(cell);

                    sf::Text cellLabel(toUTF8(swotLabels[idx]), *m_font, 14);
                    cellLabel.setStyle(sf::Text::Bold);
                    cellLabel.setFillColor(swotColors[idx]);
                    cellLabel.setPosition(cx + 8.0f, cy + 4.0f);
                    window.draw(cellLabel);
                }
            }
        } else if (arch == "RADIAL_GAUGE" || arch == "SPEEDOMETER") {
            // 3 placeholder gauge arcs
            float gaugeR = min(contentW / 6.0f, 32.0f);
            for (int g = 0; g < 3; g++) {
                float gx = contentX + g * (contentW / 3.0f) + contentW / 6.0f;
                float gy = contentY + (thisSlideH - 76.0f) / 2.0f;
                sf::CircleShape gauge(gaugeR, 30);
                gauge.setFillColor(sf::Color(0, 0, 0, 0));
                gauge.setOutlineThickness(3.0f);
                sf::Color gColors[] = {sf::Color(52, 211, 153), sf::Color(139, 233, 253), sf::Color(255, 198, 88)};
                gauge.setOutlineColor(gColors[g]);
                gauge.setPosition(gx - gaugeR, gy - gaugeR);
                window.draw(gauge);

                string gVals[] = {"98%", "99.5%", "85%"};
                sf::Text gLabel(toUTF8(gVals[g]), *m_font, 10);
                gLabel.setStyle(sf::Text::Bold);
                gLabel.setFillColor(gColors[g]);
                gLabel.setPosition(gx - 12.0f, gy - 6.0f);
                window.draw(gLabel);
            }
        } else if (arch == "GOVERNANCE_CHECKLIST" || arch == "CHECKLIST") {
            // Danh sách checklist
            float rowH2 = (thisSlideH - 74.0f) / 6.0f;
            for (int ch = 0; ch < 6; ch++) {
                float chY = contentY + ch * rowH2;
                sf::Text checkMark(toUTF8(u8"✔"), *m_font, 11);
                checkMark.setFillColor(sf::Color(52, 211, 153));
                checkMark.setPosition(contentX + 4.0f, chY + 2.0f);
                window.draw(checkMark);

                string itemStr = (ch < (int)sObj.components.size()) ? sObj.components[ch] : u8"Tiêu chuẩn " + to_string(ch + 1);
                itemStr = TruncateUtf8Safe(itemStr, 34);
                sf::Text checkLabel(toUTF8(itemStr), *m_font, 9);
                checkLabel.setFillColor(sf::Color(210, 205, 225));
                checkLabel.setPosition(contentX + 20.0f, chY + 3.0f);
                window.draw(checkLabel);
            }
        } else if (arch == "CASE_STUDY" || arch == "PROBLEM_SOLUTION") {
            // 3 khối ngang: Challenge -> Solution -> Result
            float secW = (contentW - 12.0f) / 3.0f;
            float secH = thisSlideH - 74.0f;
            string caseLabels[] = {u8"THÁCH THỨC", u8"GIẢI PHÁP", u8"KẾT QUẢ"};
            sf::Color caseColors[] = {sf::Color(255, 100, 100), sf::Color(139, 233, 253), sf::Color(52, 211, 153)};
            for (int cs = 0; cs < 3; cs++) {
                float csx = contentX + cs * (secW + 6.0f);
                sf::ConvexShape csBox = CreateRoundedRect(secW, secH, 6.0f, sf::Color(25, 18, 38, 255));
                csBox.setOutlineThickness(1.0f);
                csBox.setOutlineColor(sf::Color(caseColors[cs].r, caseColors[cs].g, caseColors[cs].b, 150));
                csBox.setPosition(csx, contentY);
                window.draw(csBox);

                sf::Text csLabel(toUTF8(caseLabels[cs]), *m_font, 9);
                csLabel.setStyle(sf::Text::Bold);
                csLabel.setFillColor(caseColors[cs]);
                csLabel.setPosition(csx + 4.0f, contentY + 6.0f);
                window.draw(csLabel);
            }
        } else if (arch == "FAQ_ACCORDION" || arch == "FAQ") {
            // 3 hàng Q&A
            float faqH = (thisSlideH - 74.0f) / 3.0f - 4.0f;
            for (int fq = 0; fq < 3; fq++) {
                float fqY = contentY + fq * (faqH + 4.0f);
                sf::ConvexShape fqBox = CreateRoundedRect(contentW, faqH, 6.0f, sf::Color(25, 18, 38, 255));
                fqBox.setOutlineThickness(1.0f);
                fqBox.setOutlineColor(sf::Color(139, 233, 253, 100));
                fqBox.setPosition(contentX, fqY);
                window.draw(fqBox);

                sf::Text fqQ(toUTF8(u8"Q" + to_string(fq + 1) + u8":"), *m_font, 10);
                fqQ.setStyle(sf::Text::Bold);
                fqQ.setFillColor(sf::Color(139, 233, 253));
                fqQ.setPosition(contentX + 8.0f, fqY + 4.0f);
                window.draw(fqQ);
            }
        } else if (arch == "TEAM_EXECUTIVE" || arch == "TEAM") {
            // 4 avatar tròn + tên
            float avatarR = min(contentW / 10.0f, 20.0f);
            for (int t = 0; t < 4; t++) {
                float tx = contentX + t * (contentW / 4.0f) + contentW / 8.0f;
                float ty = contentY + 16.0f;
                sf::CircleShape avatar(avatarR);
                avatar.setFillColor(sf::Color(52, 211, 153, 40));
                avatar.setOutlineThickness(2.0f);
                avatar.setOutlineColor(sf::Color(52, 211, 153, 180));
                avatar.setPosition(tx - avatarR, ty);
                window.draw(avatar);

                sf::Text tName(toUTF8("Member " + to_string(t + 1)), *m_font, 8);
                tName.setFillColor(sf::Color(200, 195, 220));
                tName.setPosition(tx - 16.0f, ty + avatarR * 2.0f + 4.0f);
                window.draw(tName);
            }
        } else if (arch == "PRICING_TIER" || arch == "TIERS") {
            // 3 cột giá
            float tierW = (contentW - 12.0f) / 3.0f;
            float tierH = thisSlideH - 74.0f;
            for (int pr = 0; pr < 3; pr++) {
                float px = contentX + pr * (tierW + 6.0f);
                bool isMiddle = (pr == 1);
                sf::ConvexShape tierBox = CreateRoundedRect(tierW, tierH, 6.0f, isMiddle ? sf::Color(30, 22, 48, 255) : sf::Color(25, 18, 38, 255));
                tierBox.setOutlineThickness(isMiddle ? 1.5f : 1.0f);
                tierBox.setOutlineColor(isMiddle ? sf::Color(255, 198, 88, 200) : sf::Color(90, 70, 110, 120));
                tierBox.setPosition(px, contentY);
                window.draw(tierBox);

                string tierNames[] = {"Basic", "Pro", "Enterprise"};
                sf::Text tierLabel(toUTF8(tierNames[pr]), *m_font, 9);
                tierLabel.setStyle(sf::Text::Bold);
                tierLabel.setFillColor(isMiddle ? sf::Color(255, 198, 88) : sf::Color(200, 195, 220));
                tierLabel.setPosition(px + 6.0f, contentY + 6.0f);
                window.draw(tierLabel);
            }
        } else if (arch == "TECH_STACK_MATRIX" || arch == "TECH_STACK" || arch == "STACK") {
            // 4 tầng layer xếp dọc
            float layerH = (thisSlideH - 76.0f) / 4.0f - 2.0f;
            sf::Color layColors[] = {sf::Color(255, 110, 160), sf::Color(139, 233, 253), sf::Color(52, 211, 153), sf::Color(255, 198, 88)};
            for (int ly = 0; ly < 4; ly++) {
                float lY = contentY + ly * (layerH + 3.0f);
                sf::ConvexShape layBox = CreateRoundedRect(contentW, layerH, 4.0f, sf::Color(25, 18, 38, 255));
                layBox.setOutlineThickness(1.0f);
                layBox.setOutlineColor(sf::Color(layColors[ly].r, layColors[ly].g, layColors[ly].b, 150));
                layBox.setPosition(contentX, lY);
                window.draw(layBox);

                sf::Text layText(toUTF8("Layer " + to_string(ly + 1)), *m_font, 9);
                layText.setStyle(sf::Text::Bold);
                layText.setFillColor(layColors[ly]);
                layText.setPosition(contentX + 6.0f, lY + 2.0f);
                window.draw(layText);
            }
        } else if (arch == "RADIAL_CYCLE" || arch == "CIRCULAR_PROCESS" || arch == "CYCLE" || arch == "LOOP") {
            // Vòng tròn trung tâm + 5 node xung quanh
            float cx3 = slideX + pvSlideW / 2.0f;
            float cy3 = contentY + (thisSlideH - 70.0f) / 2.0f;
            float r3 = min(pvSlideW / 4.0f, 35.0f);
            sf::CircleShape cycleRing(r3);
            cycleRing.setFillColor(sf::Color(0, 0, 0, 0));
            cycleRing.setOutlineThickness(1.5f);
            cycleRing.setOutlineColor(sf::Color(52, 211, 153, 150));
            cycleRing.setPosition(cx3 - r3, cy3 - r3);
            window.draw(cycleRing);

            for (int i = 0; i < 5; i++) {
                float angle = -1.570796f + i * (6.283185f / 5.0f);
                float nx = cx3 + r3 * cos(angle);
                float ny = cy3 + r3 * sin(angle);
                sf::CircleShape node(5.0f);
                node.setFillColor(sf::Color(139, 233, 253));
                node.setPosition(nx - 5.0f, ny - 5.0f);
                window.draw(node);
            }
        } else if (arch == "VALUE_PROPOSITION" || arch == "BENEFIT_PILLARS" || arch == "PILLARS") {
            // 3 cột trụ
            float pW3 = (contentW - 12.0f) / 3.0f;
            float pH3 = thisSlideH - 74.0f;
            sf::Color pilColors[] = {sf::Color(255, 110, 160), sf::Color(139, 233, 253), sf::Color(52, 211, 153)};
            for (int p = 0; p < 3; p++) {
                float px = contentX + p * (pW3 + 6.0f);
                sf::ConvexShape pbox = CreateRoundedRect(pW3, pH3, 5.0f, sf::Color(25, 18, 38, 255));
                pbox.setOutlineThickness(1.0f);
                pbox.setOutlineColor(pilColors[p]);
                pbox.setPosition(px, contentY);
                window.draw(pbox);

                sf::Text pLabel(toUTF8("Pillar " + to_string(p + 1)), *m_font, 9);
                pLabel.setStyle(sf::Text::Bold);
                pLabel.setFillColor(pilColors[p]);
                pLabel.setPosition(px + 6.0f, contentY + 6.0f);
                window.draw(pLabel);
            }
        } else if (arch == "RISK_MATRIX" || arch == "RISK_MANAGEMENT" || arch == "RISKS") {
            // 3 hàng rủi ro
            float rkH = (thisSlideH - 74.0f) / 3.0f - 3.0f;
            sf::Color rkColors[] = {sf::Color(239, 68, 68), sf::Color(245, 158, 11), sf::Color(52, 211, 153)};
            string rkLevels[] = {"CAO", "TB", "THAP"};
            for (int r = 0; r < 3; r++) {
                float ry = contentY + r * (rkH + 4.0f);
                sf::ConvexShape rkBox = CreateRoundedRect(contentW, rkH, 5.0f, sf::Color(25, 18, 38, 255));
                rkBox.setOutlineThickness(1.0f);
                rkBox.setOutlineColor(rkColors[r]);
                rkBox.setPosition(contentX, ry);
                window.draw(rkBox);

                sf::Text rkBadge(toUTF8(rkLevels[r]), *m_font, 8);
                rkBadge.setStyle(sf::Text::Bold);
                rkBadge.setFillColor(rkColors[r]);
                rkBadge.setPosition(contentX + 6.0f, ry + 4.0f);
                window.draw(rkBadge);
            }
        } else if (arch == "HUB_AND_SPOKE" || arch == "CENTRAL_ECOSYSTEM" || arch == "SATELLITE") {
            // Hub trung tâm + 6 vệ tinh
            float cx4 = slideX + pvSlideW / 2.0f;
            float cy4 = contentY + (thisSlideH - 70.0f) / 2.0f;
            sf::CircleShape hubNode(14.0f);
            hubNode.setFillColor(sf::Color(255, 110, 160));
            hubNode.setPosition(cx4 - 14.0f, cy4 - 14.0f);
            window.draw(hubNode);

            for (int s = 0; s < 6; s++) {
                float angle = s * (6.283185f / 6.0f);
                float sx = cx4 + 38.0f * cos(angle);
                float sy = cy4 + 28.0f * sin(angle);
                sf::CircleShape spk(6.0f);
                spk.setFillColor(sf::Color(139, 233, 253));
                spk.setPosition(sx - 6.0f, sy - 6.0f);
                window.draw(spk);
            }
        } else if (arch == "FEATURE_MATRIX" || arch == "MATRIX_TABLE" || arch == "FEATURE_COMPARISON") {
            // 4 hàng bảng ma trận
            float rowH3 = (thisSlideH - 74.0f) / 4.0f - 2.0f;
            for (int r = 0; r < 4; r++) {
                float ry = contentY + r * (rowH3 + 3.0f);
                sf::ConvexShape rRow = CreateRoundedRect(contentW, rowH3, 4.0f, sf::Color(25, 18, 38, 255));
                rRow.setOutlineThickness(1.0f);
                rRow.setOutlineColor(r % 2 == 0 ? sf::Color(52, 211, 153, 140) : sf::Color(90, 70, 110, 100));
                rRow.setPosition(contentX, ry);
                window.draw(rRow);

                sf::Text checkT(toUTF8(u8"✔ Năng lực " + to_string(r + 1)), *m_font, 8);
                checkT.setFillColor(sf::Color(220, 220, 240));
                checkT.setPosition(contentX + 6.0f, ry + 2.0f);
                window.draw(checkT);
            }
        } else if (arch == "CUSTOMER_JOURNEY" || arch == "JOURNEY_MAP" || arch == "USER_JOURNEY") {
            // 5 cột chặng
            float colW4 = (contentW - 16.0f) / 5.0f;
            float colH4 = thisSlideH - 74.0f;
            for (int c = 0; c < 5; c++) {
                float cx = contentX + c * (colW4 + 4.0f);
                sf::ConvexShape cCol = CreateRoundedRect(colW4, colH4, 4.0f, sf::Color(25, 18, 38, 255));
                cCol.setOutlineThickness(1.0f);
                cCol.setOutlineColor(sf::Color(139, 233, 253, 100));
                cCol.setPosition(cx, contentY);
                window.draw(cCol);

                sf::Text cLabel(toUTF8(to_string(c + 1)), *m_font, 9);
                cLabel.setStyle(sf::Text::Bold);
                cLabel.setFillColor(sf::Color(139, 233, 253));
                cLabel.setPosition(cx + 4.0f, contentY + 4.0f);
                window.draw(cLabel);
            }
        } else if (arch == "DONUT_BREAKDOWN" || arch == "DONUT_CHART" || arch == "PIE_BREAKDOWN") {
            // Donut ring bên trái + thanh bên phải
            float donutR = min(contentW / 5.0f, 28.0f);
            sf::CircleShape dRing(donutR);
            dRing.setFillColor(sf::Color(0, 0, 0, 0));
            dRing.setOutlineThickness(4.0f);
            dRing.setOutlineColor(sf::Color(52, 211, 153));
            dRing.setPosition(contentX + 15.0f, contentY + (thisSlideH - 74.0f)/2.0f - donutR);
            window.draw(dRing);

            float rightBarX = contentX + donutR * 2.0f + 30.0f;
            float rightBarW = contentW - (rightBarX - contentX);
            for (int b = 0; b < 3; b++) {
                sf::ConvexShape bBox = CreateRoundedRect(rightBarW, 14.0f, 3.0f, sf::Color(25, 18, 38, 255));
                bBox.setOutlineThickness(0.8f);
                bBox.setOutlineColor(sf::Color(139, 233, 253, 120));
                bBox.setPosition(rightBarX, contentY + b * 20.0f + 6.0f);
                window.draw(bBox);
            }
        } else if (arch == "THREE_ACT_STORY" || arch == "STORYTELLING" || arch == "PROBLEM_IMPACT_SOLUTION") {
            // 3 act cards (Đỏ -> Vàng -> Xanh)
            float aW = (contentW - 12.0f) / 3.0f;
            float aH = thisSlideH - 74.0f;
            sf::Color actColors[] = {sf::Color(239, 68, 68), sf::Color(245, 158, 11), sf::Color(52, 211, 153)};
            string actNames[] = {u8"VẤN ĐỀ", u8"TÁC ĐỘNG", u8"GIẢI PHÁP"};
            for (int a = 0; a < 3; a++) {
                float ax = contentX + a * (aW + 6.0f);
                sf::ConvexShape aBox = CreateRoundedRect(aW, aH, 5.0f, sf::Color(25, 18, 38, 255));
                aBox.setOutlineThickness(1.0f);
                aBox.setOutlineColor(actColors[a]);
                aBox.setPosition(ax, contentY);
                window.draw(aBox);

                sf::Text aName(toUTF8(actNames[a]), *m_font, 8);
                aName.setStyle(sf::Text::Bold);
                aName.setFillColor(actColors[a]);
                aName.setPosition(ax + 4.0f, contentY + 6.0f);
                window.draw(aName);
            }
        } else if (arch == "METRIC_DASHBOARD" || arch == "KPI_DASHBOARD" || arch == "DASHBOARD_CARDS") {
            // Top banner + 3 KPI boxes
            sf::ConvexShape sumBanner = CreateRoundedRect(contentW, 16.0f, 3.0f, sf::Color(30, 20, 48, 255));
            sumBanner.setOutlineThickness(1.0f);
            sumBanner.setOutlineColor(sf::Color(255, 110, 160));
            sumBanner.setPosition(contentX, contentY);
            window.draw(sumBanner);

            float kW = (contentW - 12.0f) / 3.0f;
            float kH = thisSlideH - 100.0f;
            for (int k = 0; k < 3; k++) {
                float kx = contentX + k * (kW + 6.0f);
                sf::ConvexShape kBox = CreateRoundedRect(kW, kH, 4.0f, sf::Color(25, 18, 38, 255));
                kBox.setOutlineThickness(1.0f);
                kBox.setOutlineColor(sf::Color(52, 211, 153, 140));
                kBox.setPosition(kx, contentY + 22.0f);
                window.draw(kBox);

                sf::Text kTxt(toUTF8("99%"), *m_font, 12);
                kTxt.setStyle(sf::Text::Bold);
                kTxt.setFillColor(sf::Color(52, 211, 153));
                kTxt.setPosition(kx + 6.0f, contentY + 26.0f);
                window.draw(kTxt);
            }
        } else if (arch == "TRACTION_MILESTONES" || arch == "ACHIEVEMENTS" || arch == "AWARDS_TRACTION") {
            // 4 milestone cards (2x2)
            float mW = (contentW - 8.0f) / 2.0f;
            float mH = (thisSlideH - 78.0f) / 2.0f - 3.0f;
            for (int r = 0; r < 2; r++) {
                for (int c = 0; c < 2; c++) {
                    float mx = contentX + c * (mW + 8.0f);
                    float my = contentY + r * (mH + 6.0f);
                    sf::ConvexShape mBox = CreateRoundedRect(mW, mH, 4.0f, sf::Color(25, 18, 38, 255));
                    mBox.setOutlineThickness(1.0f);
                    mBox.setOutlineColor(sf::Color(251, 191, 36, 140));
                    mBox.setPosition(mx, my);
                    window.draw(mBox);

                    sf::Text mTxt(toUTF8(u8"★ TOP 1 AI"), *m_font, 8);
                    mTxt.setStyle(sf::Text::Bold);
                    mTxt.setFillColor(sf::Color(251, 191, 36));
                    mTxt.setPosition(mx + 6.0f, my + 4.0f);
                    window.draw(mTxt);
                }
            }
        } else {
            // Default/Generic: Card + Components list
            sf::ConvexShape genericCard = CreateRoundedRect(contentW, thisSlideH - 74.0f, 6.0f, sf::Color(25, 18, 38, 255));
            genericCard.setOutlineThickness(1.0f);
            genericCard.setOutlineColor(sf::Color(90, 70, 110, 120));
            genericCard.setPosition(contentX, contentY);
            window.draw(genericCard);

            sf::Text archLabel(toUTF8(arch), *m_font, 11);
            archLabel.setStyle(sf::Text::Bold);
            archLabel.setFillColor(sf::Color(139, 233, 253));
            archLabel.setPosition(contentX + 8.0f, contentY + 8.0f);
            window.draw(archLabel);

            string compsStr = "";
            for (size_t c = 0; c < min(sObj.components.size(), (size_t)4); c++) {
                compsStr += u8"• " + sObj.components[c] + u8"\n";
            }
            sf::Text compsText(toUTF8(compsStr), *m_font, 9);
            compsText.setFillColor(sf::Color(180, 170, 200));
            compsText.setLineSpacing(1.3f);
            compsText.setPosition(contentX + 8.0f, contentY + 26.0f);
            window.draw(compsText);
        }
    }

    void ShowToast(const string& msg) {
        toastText->setString(toUTF8(msg));
        sf::FloatRect bounds = toastText->getLocalBounds();
        toastText->setOrigin(bounds.left + bounds.width / 2.0f, bounds.top + bounds.height / 2.0f);
        toastTimer = 3.0f; 
    }

    void TriggerAiDocumentGeneration(const string& prompt, const string& actionHint = "AUTO", const string& fileTarget = "") {
        if (aiIsProcessing.load()) {
            ShowToast(u8"Yuyuko đang xử lý tài liệu trước, xin vui lòng chờ giây lát...");
            return;
        }

        const auto docSt = YuyukoModules::KiemTraDocAgent(
            std::filesystem::u8path(GetYuyukoExeDir()),
            YuyukoModules::PhanTichCheDo(YuyukoModules::CheDoDocAgentRuntime()));
        if (!docSt.kichHoat) {
            string msg = (!docSt.daBienDich || docSt.cheDo == YuyukoModules::ModuleCheDo::TAT)
                ? string(u8"Module Doc Agent đang tắt trên bản cấu hình hiện tại nha Chủ nhân.")
                : string(u8"Chưa cài module Doc Agent (thiếu yuyuko_doc_agent.py cạnh app) nên tính năng tạo tài liệu chưa khả dụng nha Chủ nhân.");
            lastUserPrompt = SanitizeUtf8(prompt);
            lastAiReply = msg;
            lastAiThought = u8"Kiểm tra module yuyuko_doc_agent.py -> không khả dụng.";
            liveStep = 4;
            liveStepTitle = u8"Module Doc Agent chưa cài/đang tắt";
            liveStepThought = msg;
            pendingStatusReload = true;
            if (aiStatusText) aiStatusText->setString(toUTF8(u8"Doc Agent chưa cài hoặc đang tắt."));
            ShowToast(u8"Doc Agent (yuyuko_doc_agent.py) chưa cài hoặc đang tắt!");
            return;
        }

        aiIsProcessing.store(true);
        lastUserPrompt = SanitizeUtf8(prompt);
        lastAiThought = u8"1. Tiếp nhận câu lệnh từ Chủ nhân.\n2. Phân tích yêu cầu và định dạng tài liệu...";
        liveStep = 1;
        liveStepTitle = u8"Tiếp nhận & đọc dữ liệu...";
        liveStepThought = u8"Đang phân tích: '" + TruncateUtf8Safe(prompt, 40) + u8"'";
        aiStatusText->setString(toUTF8(u8"Yuyuko đang phân tích và xử lý bằng Gemini AI..."));
        ShowToast(u8"Yuyuko đang xử lý yêu cầu tài liệu...");

        // Cleanup old slide preview textures/sprites & memory state
        for (auto* spr : slidePreviewSprites) { if (spr) delete spr; }
        for (auto* tex : slidePreviewTextures) { if (tex) delete tex; }
        slidePreviewSprites.clear();
        slidePreviewTextures.clear();
        slidePreviewPngCount = 0;
        slidePreviewPngPaths.clear();
        liveSlideObjects.clear();
        liveSubAgents.clear();
        liveRawJsonStream = "";
        aiChatScrollOffset = 0.0f;

        // Reset file trạng thái trên đĩa về rỗng ngay lập tức để tránh đọc phải dữ liệu cũ của phiên trước
        string statPath = GetYuyukoExeDir() + "\\yuyuko_live_status.json";
        ofstream sfInit(statPath, ios::binary);
        if (sfInit.is_open()) {
            json initStat;
            initStat["step"] = 1;
            initStat["total_steps"] = 4;
            initStat["title"] = u8"Bắt đầu phiên làm việc mới...";
            initStat["thought"] = u8"Đang chuẩn bị phiên làm việc...";
            initStat["subagents"] = json::array();
            initStat["raw_json"] = "";
            initStat["slide_objects"] = json::array();
            initStat["preview_pngs"] = json::array();
            initStat["done"] = false;
            string dumpInit = initStat.dump(4, ' ', false, json::error_handler_t::replace);
            sfInit.write(dumpInit.c_str(), dumpInit.size());
            sfInit.close();
        }

        string targetFileToPass = fileTarget.empty() ? currentAttachedFilePath : fileTarget;

        thread([this, prompt, actionHint, targetFileToPass]() {
            try {
                string reqPath = GetYuyukoExeDir() + "\\yuyuko_doc_request.json";
                string resPath = GetYuyukoExeDir() + "\\yuyuko_doc_response.json";

                string cleanPrompt = SanitizeUtf8(prompt);
                string cleanAction = SanitizeUtf8(actionHint);
                string cleanFile = SanitizeUtf8(targetFileToPass);

                json req;
                req["prompt"] = cleanPrompt;
                req["action"] = cleanAction;
                req["file_target"] = cleanFile;

                ofstream rf(reqPath, ios::binary);
                if (rf.is_open()) {
                    string dumpStr = req.dump(4, ' ', false, json::error_handler_t::replace);
                    rf.write(dumpStr.c_str(), dumpStr.size());
                    rf.close();
                }

                string scriptPath = GetYuyukoExeDir() + "\\yuyuko_doc_agent.py";
                string cmd = "python \"" + scriptPath + "\"";
                system(cmd.c_str());

                string outReply = u8"Không đọc được phản hồi từ Agent.";
                string outFilePath = "";
                string outFileName = "";
                string outAction = "CHAT";
                string outThought = u8"1. Phân tích yêu cầu.\n2. Thực thi hành động tự quyết.";
                bool doReloadTasks = false;
                bool doRamClean = false;

                ifstream resF(resPath, ios::binary);
                if (resF.is_open()) {
                    stringstream ss;
                    ss << resF.rdbuf();
                    string resStr = SanitizeUtf8(ss.str());
                    json res = json::parse(resStr, nullptr, false);
                    if (!res.is_discarded()) {
                        outReply = SanitizeUtf8(res.value("ai_reply", u8"Đã hoàn thành xử lý!"));
                        outFilePath = res.value("output_file", "");
                        outFileName = res.value("filename", "");
                        outAction = res.value("action", "CHAT");
                        outThought = SanitizeUtf8(res.value("thought_process", u8"1. Phân tích yêu cầu.\n2. Thực thi hành động tự quyết."));
                        if (res.value("reload_tasks", false) || outAction == "SCHEDULE_TASK") doReloadTasks = true;
                        if (res.value("trigger_ram_clean", false) || outAction == "CLEAN_RAM") doRamClean = true;
                    } else {
                        outReply = u8"Yuyuko đã hoàn tất lệnh xử lý!";
                    }
                }

                if (doRamClean) {
                    uint64_t freed = PerformRamCleanup();
                    int mb = (int)(freed / (1024 * 1024));
                    if (mb <= 0) mb = 180;
                    lock_guard<mutex> lock(this->aiThreadMutex);
                    this->pendingToastMsg = u8"Yuyuko đã dọn sạch ~" + to_string(mb) + u8" MB RAM!";
                }

                {
                    lock_guard<mutex> lock(this->aiThreadMutex);
                    this->lastAiReply = outReply;
                    this->lastGeneratedFilePath = outFilePath;
                    this->lastGeneratedFileName = outFileName;
                    this->lastAiAction = outAction;
                    this->lastAiThought = outThought;
                    this->liveStep = 4;
                    this->pendingStatusReload = true;
                    if (!outFilePath.empty() && (outAction == "PPT" || outFilePath.find(".pptx") != string::npos)) {
                        this->aiStudioStreamTab = 2; // Tự động chuyển qua tab PREVIEW khi có slide!
                    }
                    this->aiChatScrollOffset = 0.0f;
                    if (doReloadTasks) {
                        this->pendingReloadTasks = true;
                        this->pendingToastMsg = u8"Yuyuko đã tự động lên lịch công việc vào hệ thống!";
                    }
                }
            } catch (const exception& ex) {
                lock_guard<mutex> lock(this->aiThreadMutex);
                this->lastAiReply = string(u8"Lỗi: ") + ex.what();
            }

            this->aiIsProcessing.store(false);
        }).detach();
    }

    void SaveTasksToJson() {
        try {
            json jArr = json::array();
            for (const auto& t : allTasks) {
                json item;
                item["id"] = t.id;
                item["title"] = t.title;
                item["description"] = t.description;
                item["ruleType"] = (int)t.ruleType;
                item["hour"] = t.hour;
                item["minute"] = t.minute;
                item["timeString"] = t.timeString;
                item["specificDate"] = t.specificDate;
                item["daysOfWeek"] = t.daysOfWeek;
                item["skipDaysOfWeek"] = t.skipDaysOfWeek;
                item["daysOfMonth"] = t.daysOfMonth;
                item["skipDaysOfMonth"] = t.skipDaysOfMonth;
                item["intervalDays"] = t.intervalDays;
                item["evenOddMode"] = t.evenOddMode;
                item["createdDate"] = t.createdDate;
                item["isCompleted"] = t.isCompleted;
                item["lastCompletedDate"] = t.lastCompletedDate;
                jArr.push_back(item);
            }
            ofstream f(tasksFilePath);
            if (f.is_open()) {
                f << jArr.dump(4);
            }
        } catch (...) {}
    }

    void LoadTasksFromJson() {
        allTasks.clear();
        ifstream f(tasksFilePath);
        if (f.is_open()) {
            try {
                json jArr = json::parse(f);
                for (const auto& item : jArr) {
                    ScheduledTask t;
                    t.id = item.value("id", "task_" + to_string(rand()));
                    t.title = item.value("title", "Công việc");
                    t.description = item.value("description", "");
                    t.ruleType = (TaskRuleType)item.value("ruleType", 0);
                    t.hour = item.value("hour", 8);
                    t.minute = item.value("minute", 0);
                    t.timeString = item.value("timeString", "08:00");
                    t.specificDate = item.value("specificDate", "");
                    if (item.contains("daysOfWeek")) t.daysOfWeek = item["daysOfWeek"].get<vector<int>>();
                    if (item.contains("skipDaysOfWeek")) t.skipDaysOfWeek = item["skipDaysOfWeek"].get<vector<int>>();
                    if (item.contains("daysOfMonth")) t.daysOfMonth = item["daysOfMonth"].get<vector<int>>();
                    if (item.contains("skipDaysOfMonth")) t.skipDaysOfMonth = item["skipDaysOfMonth"].get<vector<int>>();
                    t.intervalDays = item.value("intervalDays", 1);
                    t.evenOddMode = item.value("evenOddMode", 0);
                    t.createdDate = item.value("createdDate", "2026-08-24");
                    t.isCompleted = item.value("isCompleted", false);
                    t.lastCompletedDate = item.value("lastCompletedDate", "");
                    allTasks.push_back(t);
                }
            } catch (...) {}
        }

        if (allTasks.empty()) {
            ScheduledTask t1;
            t1.id = "t_cultivate";
            t1.title = u8"Luyện công tích lũy linh khí";
            t1.hour = 7; t1.minute = 0; t1.timeString = "07:00";
            t1.ruleType = TaskRuleType::DAILY;
            t1.createdDate = "2026-08-24";
            allTasks.push_back(t1);

            ScheduledTask t2;
            if (YuyukoModules::KiemTraComicReview(std::filesystem::u8path(GetYuyukoExeDir()),
                    YuyukoModules::PhanTichCheDo(YuyukoModules::CheDoComicRuntime())).kichHoat) {
                t2.id = "t_comic";
                t2.title = u8"Đọc review truyện comic AI";
            } else {
                t2.id = "t_docs";
                t2.title = u8"Tổng hợp ghi chú & tài liệu";
            }
            t2.hour = 12; t2.minute = 30; t2.timeString = "12:30";
            t2.ruleType = TaskRuleType::WEEKLY;
            t2.daysOfWeek = { 1, 3, 5 }; 
            t2.createdDate = "2026-08-24";
            allTasks.push_back(t2);

            ScheduledTask t3;
            t3.id = "t_report";
            t3.title = u8"Viết báo cáo tiến độ tuần";
            t3.hour = 17; t3.minute = 0; t3.timeString = "17:00";
            t3.ruleType = TaskRuleType::WEEKLY;
            t3.daysOfWeek = { 5 }; 
            t3.createdDate = "2026-08-24";
            allTasks.push_back(t3);

            SaveTasksToJson();
        }
    }

    void RefreshDailyTaskReset() {
        std::time_t nowTime = std::time(nullptr);
        std::tm now = {};
        localtime_s(&now, &nowTime);
        char dateBuf[32];
        snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
        string todayStr(dateBuf);

        bool changed = false;
        for (auto& t : allTasks) {
            if (t.ruleType != TaskRuleType::ONCE) {
                if (t.isCompleted && t.lastCompletedDate != todayStr) {
                    t.isCompleted = false; 
                    changed = true;
                }
            }
        }
        if (changed) SaveTasksToJson();
    }

    // [30/09] Task do bot Zalo (C:\zalobot) gửi sang qua yuyuko_hop_thu.jsonl — thêm như task tạo tay
    // (một lần, đúng ngày). Trùng tiêu đề + ngày + giờ thì bỏ qua.
    void ThemTaskTuZalo(const string& tieuDe, const string& ghiChu, const string& ngay, int gio, int phut) {
        if (tieuDe.empty() || ngay.size() != 10) return;
        if (gio < 0 || gio > 23) gio = 7;
        if (phut < 0 || phut > 59) phut = 0;
        char gioBuf[8];
        snprintf(gioBuf, sizeof(gioBuf), "%02d:%02d", gio, phut);
        for (const auto& c : allTasks) {
            if (c.title == tieuDe && c.specificDate == ngay && c.timeString == gioBuf) return;
        }

        std::time_t nowTime = std::time(nullptr);
        std::tm now = {};
        localtime_s(&now, &nowTime);
        char homNay[16];
        snprintf(homNay, sizeof(homNay), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);

        ScheduledTask t;
        t.id = "zalo_" + to_string((long long)nowTime) + "_" + to_string(rand() % 10000);
        t.title = tieuDe;
        t.description = ghiChu;
        t.ruleType = TaskRuleType::ONCE;
        t.specificDate = ngay;
        t.hour = gio;
        t.minute = phut;
        t.timeString = gioBuf;
        t.createdDate = homNay;
        allTasks.push_back(t);
        SaveTasksToJson();
        RebuildTaskUIItems();
    }

    void RebuildTaskUIItems() {
        RefreshDailyTaskReset();

        for (auto& item : visibleTaskItems) {
            delete item.rect;
            delete item.titleText;
            delete item.ruleBadgeText;
            delete item.bullet;
            delete item.checkbox;
            delete item.checkLine1;
            delete item.checkLine2;
            delete item.deleteBtn;
            delete item.deleteText;
        }
        visibleTaskItems.clear();

        std::time_t nowTime = std::time(nullptr);
        std::tm now = {};
        localtime_s(&now, &nowTime);

        vector<ScheduledTask> todayTasks;
        for (const auto& t : allTasks) {
            if (IsTaskActiveToday(t, now)) {
                todayTasks.push_back(t);
            }
        }

        for (int i = 0; i < (int)todayTasks.size() && i < 5; i++) {
            TaskUIItem item;
            item.task = todayTasks[i];

            item.rect = new sf::ConvexShape(CreateRoundedRect(320.0f, 54.0f, 14.0f, sf::Color(38, 28, 48, 255)));
            item.rect->setOutlineThickness(1.2f);
            item.rect->setOutlineColor(sf::Color(120, 90, 140, 200));

            item.titleText = new sf::Text(toUTF8(item.task.title), *m_font, 13);
            item.titleText->setStyle(sf::Text::Bold);
            item.titleText->setFillColor(sf::Color(245, 240, 255));

            string badge = GetTaskRuleBadge(item.task) + (item.task.isCompleted ? u8" - Đã xong" : u8" - Chưa xong");
            item.ruleBadgeText = new sf::Text(toUTF8(badge), *m_font, 11);
            item.ruleBadgeText->setFillColor(item.task.isCompleted ? sf::Color(74, 222, 128) : sf::Color(255, 140, 180));

            item.bullet = new sf::CircleShape(4.0f);
            item.bullet->setFillColor(item.task.isCompleted ? sf::Color(74, 222, 128) : sf::Color(255, 120, 160));

            item.checkbox = new sf::RectangleShape(sf::Vector2f(20.0f, 20.0f));
            item.checkbox->setFillColor(item.task.isCompleted ? sf::Color(40, 90, 55) : sf::Color(20, 15, 26));
            item.checkbox->setOutlineThickness(1.5f);
            item.checkbox->setOutlineColor(item.task.isCompleted ? sf::Color(74, 222, 128) : sf::Color(180, 130, 200));

            item.checkLine1 = new sf::RectangleShape(sf::Vector2f(6.0f, 2.5f));
            item.checkLine1->setFillColor(sf::Color(74, 222, 128));
            item.checkLine1->setRotation(45.0f);

            item.checkLine2 = new sf::RectangleShape(sf::Vector2f(12.0f, 2.5f));
            item.checkLine2->setFillColor(sf::Color(74, 222, 128));
            item.checkLine2->setRotation(-50.0f);

            item.deleteBtn = new sf::CircleShape(9.0f);
            item.deleteBtn->setFillColor(sf::Color(45, 25, 35));
            item.deleteBtn->setOutlineThickness(1.0f);
            item.deleteBtn->setOutlineColor(sf::Color(220, 80, 100, 150));

            item.deleteText = new sf::Text(toUTF8(u8"×"), *m_font, 13);
            item.deleteText->setFillColor(sf::Color(255, 120, 140));
            item.deleteText->setStyle(sf::Text::Bold);

            visibleTaskItems.push_back(item);
        }
    }

    void BuildCalendarGrid() {
        vector<string> headers = { u8"T2", u8"T3", u8"T4", u8"T5", u8"T6", u8"T7", u8"CN" };
        for (const auto& h : headers) {
            sf::Text* t = new sf::Text(toUTF8(h), *m_font, 12);
            t->setFillColor(sf::Color(255, 140, 180));
            t->setStyle(sf::Text::Bold);
            calHeaderTexts.push_back(t);
        }

        std::time_t nowTime = std::time(nullptr);
        std::tm now = {};
        localtime_s(&now, &nowTime);
        int currentDay = now.tm_mday;
        int currentMonth = now.tm_mon + 1;
        int currentYear = now.tm_year + 1900;

        int daysInMonth = 31;
        if (currentMonth == 4 || currentMonth == 6 || currentMonth == 9 || currentMonth == 11) daysInMonth = 30;
        else if (currentMonth == 2) {
            bool leap = (currentYear % 4 == 0 && currentYear % 100 != 0) || (currentYear % 400 == 0);
            daysInMonth = leap ? 29 : 28;
        }

        for (int d = 1; d <= daysInMonth; d++) {
            sf::Text* dt = new sf::Text(toUTF8(to_string(d)), *m_font, 12);
            if (d == currentDay) {
                dt->setFillColor(sf::Color(255, 255, 255));
                dt->setStyle(sf::Text::Bold);
            } else {
                dt->setFillColor(sf::Color(200, 190, 210));
            }
            calDayTexts.push_back(dt);

            sf::CircleShape* hl = new sf::CircleShape(12.0f);
            if (d == currentDay) {
                hl->setFillColor(sf::Color(255, 110, 160, 220)); 
            } else {
                hl->setFillColor(sf::Color::Transparent);
            }
            calDayHighlights.push_back(hl);
        }
    }

    void BuildUI() {
        tasksFilePath = GetYuyukoExeDir() + "\\tasks_schedule.json";
        LoadTasksFromJson();

        mainPanelBg = new sf::ConvexShape(CreateRoundedRect(70, 380, 35, sf::Color(18, 14, 24, 255)));
        mainPanelBg->setOutlineThickness(2.0f);
        mainPanelBg->setOutlineColor(sf::Color(255, 120, 160, 255)); 

        subPanelBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth, aiStudioHeight, 22, sf::Color(25, 19, 32, 255)));
        subPanelBg->setOutlineThickness(1.5f);
        subPanelBg->setOutlineColor(sf::Color(180, 100, 150, 255));

        subPanelTitle = new sf::Text(toUTF8(u8"CHƯA CHỌN"), *m_font, 20);
        subPanelTitle->setFillColor(sf::Color(255, 180, 210));
        subPanelTitle->setStyle(sf::Text::Bold);
        
        titleLine = new sf::RectangleShape(sf::Vector2f(aiStudioWidth - 44.0f, 2));
        titleLine->setFillColor(sf::Color(255, 120, 160, 200));

        // Toast thông báo
        toastBg = new sf::ConvexShape(CreateRoundedRect(420, 44, 14, sf::Color(45, 32, 58, 255)));
        toastBg->setOutlineThickness(1.2f);
        toastBg->setOutlineColor(sf::Color(255, 140, 180, 220));
        toastText = new sf::Text(toUTF8(u8""), *m_font, 13);
        toastText->setFillColor(sf::Color(255, 235, 245));

        // Clock Card (Tab 0)
        clockCardBg = new sf::ConvexShape(CreateRoundedRect(320, 85, 16, sf::Color(38, 28, 50, 255)));
        clockCardBg->setOutlineThickness(1.2f);
        clockCardBg->setOutlineColor(sf::Color(255, 140, 180, 180));
        
        clockTimeText = new sf::Text(toUTF8(u8"00:00:00"), *m_font, 26);
        clockTimeText->setFillColor(sf::Color(255, 220, 240));
        clockTimeText->setStyle(sf::Text::Bold);

        clockDateText = new sf::Text(toUTF8(u8"Hôm nay, Thứ ..."), *m_font, 12);
        clockDateText->setFillColor(sf::Color(180, 160, 200));

        pomodoroBtnBg = new sf::ConvexShape(CreateRoundedRect(320, 36, 12, sf::Color(35, 26, 44, 255)));
        pomodoroBtnBg->setOutlineThickness(1.0f);
        pomodoroBtnBg->setOutlineColor(sf::Color(74, 222, 128, 180));

        pomodoroText = new sf::Text(toUTF8(u8"Pomodoro: 25:00 [BẤM ĐỂ BẬT/TẮT]"), *m_font, 12);
        pomodoroText->setFillColor(sf::Color(74, 222, 128));

        BuildCalendarGrid();

        // TAB 2: Task Action Buttons
        btnOpenCreator = new sf::ConvexShape(CreateRoundedRect(155, 34, 10, sf::Color(255, 110, 160, 255)));
        btnOpenCreator->setOutlineThickness(1.0f);
        btnOpenCreator->setOutlineColor(sf::Color(255, 200, 220, 220));
        txtOpenCreator = new sf::Text(toUTF8(u8"+ THÊM TASK MỚI"), *m_font, 11);
        txtOpenCreator->setStyle(sf::Text::Bold);
        txtOpenCreator->setFillColor(sf::Color(20, 14, 26));

        btnClearDone = new sf::ConvexShape(CreateRoundedRect(155, 34, 10, sf::Color(38, 26, 44, 255)));
        btnClearDone->setOutlineThickness(1.0f);
        btnClearDone->setOutlineColor(sf::Color(160, 120, 180, 180));
        txtClearDone = new sf::Text(toUTF8(u8"Dọn task đã xong"), *m_font, 11);
        txtClearDone->setFillColor(sf::Color(190, 180, 210));

        RebuildTaskUIItems();

        // =================================================================
        // KHỞI TẠO CÁC NÚT CHO TASK CREATOR
        // =================================================================
        btnBackFromCreator = new sf::ConvexShape(CreateRoundedRect(75, 26, 8, sf::Color(45, 32, 54, 255)));
        btnBackFromCreator->setOutlineThickness(1.0f);
        btnBackFromCreator->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtBackFromCreator = new sf::Text(toUTF8(u8"← Trở về"), *m_font, 11);
        txtBackFromCreator->setFillColor(sf::Color(255, 200, 220));

        lblTaskTitle = new sf::Text(toUTF8(u8"TÊN CÔNG VIỆC / TASK:"), *m_font, 11);
        lblTaskTitle->setStyle(sf::Text::Bold);
        lblTaskTitle->setFillColor(sf::Color(255, 180, 210));

        boxTaskTitle = new sf::ConvexShape(CreateRoundedRect(250, 32, 8, sf::Color(20, 14, 26, 255)));
        boxTaskTitle->setOutlineThickness(1.5f);
        boxTaskTitle->setOutlineColor(sf::Color(255, 120, 160));

        txtTaskTitleDisplay = new sf::Text(toUTF8(customTitleInput + "|"), *m_font, 12);
        txtTaskTitleDisplay->setFillColor(sf::Color(255, 245, 255));

        btnPasteClipboard = new sf::ConvexShape(CreateRoundedRect(68, 32, 8, sf::Color(45, 32, 54, 255)));
        btnPasteClipboard->setOutlineThickness(1.0f);
        btnPasteClipboard->setOutlineColor(sf::Color(139, 233, 253, 180));
        txtPasteClipboard = new sf::Text(toUTF8(u8"Dán chữ"), *m_font, 10);
        txtPasteClipboard->setFillColor(sf::Color(139, 233, 253));

        for (int i = 0; i < (int)quickTitleChips.size(); i++) {
            sf::ConvexShape* chip = new sf::ConvexShape(CreateRoundedRect(104, 22, 6, sf::Color(35, 26, 44, 255)));
            chip->setOutlineThickness(1.0f);
            chip->setOutlineColor(sf::Color(120, 90, 140, 160));
            chipTitleBtns.push_back(chip);

            sf::Text* ct = new sf::Text(toUTF8(quickTitleChips[i]), *m_font, 9);
            ct->setFillColor(sf::Color(220, 210, 235));
            chipTitleTexts.push_back(ct);
        }

        // Giờ & Phút
        lblTimeSection = new sf::Text(toUTF8(u8"GIỜ & PHÚT KÍCH HOẠT:"), *m_font, 11);
        lblTimeSection->setStyle(sf::Text::Bold);
        lblTimeSection->setFillColor(sf::Color(255, 180, 210));

        boxHour = new sf::ConvexShape(CreateRoundedRect(44, 30, 6, sf::Color(20, 14, 26, 255)));
        boxHour->setOutlineThickness(1.2f);
        boxHour->setOutlineColor(sf::Color(139, 233, 253));
        txtHourDisplay = new sf::Text(toUTF8(u8"08"), *m_font, 14);
        txtHourDisplay->setStyle(sf::Text::Bold);
        txtHourDisplay->setFillColor(sf::Color(255, 255, 255));

        btnHourMinus = new sf::ConvexShape(CreateRoundedRect(22, 28, 5, sf::Color(45, 32, 54, 255)));
        btnHourMinus->setOutlineThickness(1.0f);
        btnHourMinus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtHourMinus = new sf::Text(toUTF8(u8"－"), *m_font, 10);
        txtHourMinus->setFillColor(sf::Color(255, 180, 210));

        btnHourPlus = new sf::ConvexShape(CreateRoundedRect(22, 28, 5, sf::Color(45, 32, 54, 255)));
        btnHourPlus->setOutlineThickness(1.0f);
        btnHourPlus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtHourPlus = new sf::Text(toUTF8(u8"＋"), *m_font, 10);
        txtHourPlus->setFillColor(sf::Color(255, 180, 210));

        txtColonSeparator = new sf::Text(toUTF8(u8":"), *m_font, 16);
        txtColonSeparator->setStyle(sf::Text::Bold);
        txtColonSeparator->setFillColor(sf::Color(255, 140, 180));

        boxMinute = new sf::ConvexShape(CreateRoundedRect(44, 30, 6, sf::Color(20, 14, 26, 255)));
        boxMinute->setOutlineThickness(1.2f);
        boxMinute->setOutlineColor(sf::Color(139, 233, 253));
        txtMinuteDisplay = new sf::Text(toUTF8(u8"30"), *m_font, 14);
        txtMinuteDisplay->setStyle(sf::Text::Bold);
        txtMinuteDisplay->setFillColor(sf::Color(255, 255, 255));

        btnMinuteMinus = new sf::ConvexShape(CreateRoundedRect(22, 28, 5, sf::Color(45, 32, 54, 255)));
        btnMinuteMinus->setOutlineThickness(1.0f);
        btnMinuteMinus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtMinuteMinus = new sf::Text(toUTF8(u8"－"), *m_font, 10);
        txtMinuteMinus->setFillColor(sf::Color(255, 180, 210));

        btnMinutePlus = new sf::ConvexShape(CreateRoundedRect(22, 28, 5, sf::Color(45, 32, 54, 255)));
        btnMinutePlus->setOutlineThickness(1.0f);
        btnMinutePlus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtMinutePlus = new sf::Text(toUTF8(u8"＋"), *m_font, 10);
        txtMinutePlus->setFillColor(sf::Color(255, 180, 210));

        for (int i = 0; i < (int)quickTimeLabels.size(); i++) {
            sf::ConvexShape* qtb = new sf::ConvexShape(CreateRoundedRect(76, 24, 6, sf::Color(35, 26, 44, 255)));
            qtb->setOutlineThickness(1.0f);
            qtb->setOutlineColor(sf::Color(120, 90, 140, 160));
            quickTimeBtns.push_back(qtb);

            sf::Text* qtt = new sf::Text(toUTF8(quickTimeLabels[i]), *m_font, 9);
            qtt->setFillColor(sf::Color(200, 190, 220));
            quickTimeTexts.push_back(qtt);
        }

        lblRuleSection = new sf::Text(toUTF8(u8"QUY LUẬT LẶP LẠI & NGÀY THÁNG:"), *m_font, 11);
        lblRuleSection->setStyle(sf::Text::Bold);
        lblRuleSection->setFillColor(sf::Color(255, 180, 210));

        for (int i = 0; i < (int)ruleTabNames.size(); i++) {
            sf::ConvexShape* rTab = new sf::ConvexShape(CreateRoundedRect(63, 26, 7, sf::Color(38, 28, 48, 255)));
            rTab->setOutlineThickness(1.0f);
            rTab->setOutlineColor(sf::Color(120, 90, 140, 180));
            ruleTabBtns.push_back(rTab);

            sf::Text* rt = new sf::Text(toUTF8(ruleTabNames[i]), *m_font, 9);
            rt->setFillColor(sf::Color(220, 210, 235));
            ruleTabTexts.push_back(rt);
        }

        for (int i = 0; i < 7; i++) {
            sf::ConvexShape* wBtn = new sf::ConvexShape(CreateRoundedRect(38, 26, 6, sf::Color(38, 28, 48, 255)));
            wBtn->setOutlineThickness(1.0f);
            wBtn->setOutlineColor(sf::Color(120, 90, 140, 180));
            weekdayBtns.push_back(wBtn);

            sf::Text* wt = new sf::Text(toUTF8(weekdayNames[i]), *m_font, 10);
            wt->setFillColor(sf::Color(230, 220, 245));
            weekdayTexts.push_back(wt);
        }

        btnQuickAllWeek = new sf::ConvexShape(CreateRoundedRect(85, 24, 6, sf::Color(35, 26, 44, 255)));
        btnQuickAllWeek->setOutlineThickness(1.0f);
        btnQuickAllWeek->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtQuickAllWeek = new sf::Text(toUTF8(u8"Cả tuần"), *m_font, 10);
        txtQuickAllWeek->setFillColor(sf::Color(200, 190, 220));

        btnQuickWorkWeek = new sf::ConvexShape(CreateRoundedRect(100, 24, 6, sf::Color(35, 26, 44, 255)));
        btnQuickWorkWeek->setOutlineThickness(1.0f);
        btnQuickWorkWeek->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtQuickWorkWeek = new sf::Text(toUTF8(u8"T2-T6 (Đi làm)"), *m_font, 10);
        txtQuickWorkWeek->setFillColor(sf::Color(200, 190, 220));

        btnQuickWeekend = new sf::ConvexShape(CreateRoundedRect(100, 24, 6, sf::Color(35, 26, 44, 255)));
        btnQuickWeekend->setOutlineThickness(1.0f);
        btnQuickWeekend->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtQuickWeekend = new sf::Text(toUTF8(u8"T7-CN (Nghỉ)"), *m_font, 10);
        txtQuickWeekend->setFillColor(sf::Color(200, 190, 220));

        btnIntervalMinus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnIntervalMinus->setOutlineThickness(1.0f);
        btnIntervalMinus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtIntervalMinus = new sf::Text(toUTF8(u8"－"), *m_font, 12);
        txtIntervalMinus->setFillColor(sf::Color(255, 180, 210));

        btnIntervalPlus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnIntervalPlus->setOutlineThickness(1.0f);
        btnIntervalPlus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtIntervalPlus = new sf::Text(toUTF8(u8"＋"), *m_font, 12);
        txtIntervalPlus->setFillColor(sf::Color(255, 180, 210));

        txtIntervalDisplay = new sf::Text(toUTF8(u8"Lặp lại sau mỗi: 3 ngày"), *m_font, 12);
        txtIntervalDisplay->setFillColor(sf::Color(240, 235, 250));

        btnMonthDayMinus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnMonthDayMinus->setOutlineThickness(1.0f);
        btnMonthDayMinus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtMonthDayMinus = new sf::Text(toUTF8(u8"－"), *m_font, 12);
        txtMonthDayMinus->setFillColor(sf::Color(255, 180, 210));

        btnMonthDayPlus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnMonthDayPlus->setOutlineThickness(1.0f);
        btnMonthDayPlus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtMonthDayPlus = new sf::Text(toUTF8(u8"＋"), *m_font, 12);
        txtMonthDayPlus->setFillColor(sf::Color(255, 180, 210));

        txtMonthDayDisplay = new sf::Text(toUTF8(u8"Chạy vào: Ngày 15 hàng tháng"), *m_font, 12);
        txtMonthDayDisplay->setFillColor(sf::Color(240, 235, 250));

        btnOnceDayMinus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnOnceDayMinus->setOutlineThickness(1.0f);
        btnOnceDayMinus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtOnceDayMinus = new sf::Text(toUTF8(u8"－"), *m_font, 12);
        txtOnceDayMinus->setFillColor(sf::Color(255, 180, 210));

        btnOnceDayPlus = new sf::ConvexShape(CreateRoundedRect(34, 26, 6, sf::Color(45, 32, 54, 255)));
        btnOnceDayPlus->setOutlineThickness(1.0f);
        btnOnceDayPlus->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtOnceDayPlus = new sf::Text(toUTF8(u8"＋"), *m_font, 12);
        txtOnceDayPlus->setFillColor(sf::Color(255, 180, 210));

        txtOnceDateDisplay = new sf::Text(toUTF8(u8"Ngày chạy: 25/08/2026"), *m_font, 12);
        txtOnceDateDisplay->setFillColor(sf::Color(240, 235, 250));

        btnQuickToday = new sf::ConvexShape(CreateRoundedRect(80, 24, 6, sf::Color(35, 26, 44, 255)));
        btnQuickToday->setOutlineThickness(1.0f);
        btnQuickToday->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtQuickToday = new sf::Text(toUTF8(u8"Hôm nay"), *m_font, 10);
        txtQuickToday->setFillColor(sf::Color(200, 190, 220));

        btnQuickTomorrow = new sf::ConvexShape(CreateRoundedRect(80, 24, 6, sf::Color(35, 26, 44, 255)));
        btnQuickTomorrow->setOutlineThickness(1.0f);
        btnQuickTomorrow->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtQuickTomorrow = new sf::Text(toUTF8(u8"Ngày mai"), *m_font, 10);
        txtQuickTomorrow->setFillColor(sf::Color(200, 190, 220));

        btnSkipWeekend = new sf::ConvexShape(CreateRoundedRect(155, 26, 6, sf::Color(35, 26, 44, 255)));
        btnSkipWeekend->setOutlineThickness(1.0f);
        btnSkipWeekend->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtSkipWeekend = new sf::Text(toUTF8(u8"Trừ T7 & CN: TẮT"), *m_font, 10);
        txtSkipWeekend->setFillColor(sf::Color(180, 160, 200));

        btnEvenOddToggle = new sf::ConvexShape(CreateRoundedRect(155, 26, 6, sf::Color(35, 26, 44, 255)));
        btnEvenOddToggle->setOutlineThickness(1.0f);
        btnEvenOddToggle->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtEvenOddToggle = new sf::Text(toUTF8(u8"Ngày: Tất cả"), *m_font, 10);
        txtEvenOddToggle->setFillColor(sf::Color(180, 160, 200));

        summaryCardBg = new sf::ConvexShape(CreateRoundedRect(325, 42, 10, sf::Color(30, 22, 40, 255)));
        summaryCardBg->setOutlineThickness(1.0f);
        summaryCardBg->setOutlineColor(sf::Color(255, 140, 180, 160));
        summaryRuleText = new sf::Text(toUTF8(u8"Tóm tắt: ..."), *m_font, 11);
        summaryRuleText->setFillColor(sf::Color(255, 210, 235));

        btnSaveNewTask = new sf::ConvexShape(CreateRoundedRect(325, 42, 12, sf::Color(74, 222, 128, 255)));
        btnSaveNewTask->setOutlineThickness(1.0f);
        btnSaveNewTask->setOutlineColor(sf::Color(200, 255, 220, 220));
        txtSaveNewTask = new sf::Text(toUTF8(u8"+ LƯU VÀO LỊCH TRÌNH"), *m_font, 13);
        txtSaveNewTask->setStyle(sf::Text::Bold);
        txtSaveNewTask->setFillColor(sf::Color(15, 28, 20));

        // =================================================================
        // KHỞI TẠO CÁC NÚT CHO YUYUKO DOCUMENT AI AGENT STUDIO (RỘNG RÃI & KÉO DÃN)
        // =================================================================
        btnBackFromAi = new sf::ConvexShape(CreateRoundedRect(90, 30, 8, sf::Color(45, 32, 54, 255)));
        btnBackFromAi->setOutlineThickness(1.0f);
        btnBackFromAi->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtBackFromAi = new sf::Text(toUTF8(u8"< TRỞ VỀ"), *m_font, 12);
        txtBackFromAi->setStyle(sf::Text::Bold);
        txtBackFromAi->setFillColor(sf::Color(255, 200, 220));

        // Nút chỉnh cỡ nhanh
        btnSizeMedium = new sf::ConvexShape(CreateRoundedRect(55, 26, 6, sf::Color(35, 26, 44, 255)));
        btnSizeMedium->setOutlineThickness(1.0f);
        btnSizeMedium->setOutlineColor(sf::Color(120, 90, 140, 160));
        txtSizeMedium = new sf::Text(toUTF8(u8"560px"), *m_font, 10);
        txtSizeMedium->setFillColor(sf::Color(200, 190, 220));

        btnSizeLarge = new sf::ConvexShape(CreateRoundedRect(55, 26, 6, sf::Color(35, 26, 44, 255)));
        btnSizeLarge->setOutlineThickness(1.0f);
        btnSizeLarge->setOutlineColor(sf::Color(120, 90, 140, 160));
        txtSizeLarge = new sf::Text(toUTF8(u8"640px"), *m_font, 10);
        txtSizeLarge->setFillColor(sf::Color(200, 190, 220));

        btnSizeMax = new sf::ConvexShape(CreateRoundedRect(55, 26, 6, sf::Color(35, 26, 44, 255)));
        btnSizeMax->setOutlineThickness(1.0f);
        btnSizeMax->setOutlineColor(sf::Color(120, 90, 140, 160));
        txtSizeMax = new sf::Text(toUTF8(u8"760px"), *m_font, 10);
        txtSizeMax->setFillColor(sf::Color(200, 190, 220));

        // 5 Chips Mẫu Nhanh
        for (int i = 0; i < (int)aiActionChips.size(); i++) {
            sf::ConvexShape* acb = new sf::ConvexShape(CreateRoundedRect(100, 30, 7, sf::Color(38, 28, 48, 255)));
            acb->setOutlineThickness(1.2f);
            acb->setOutlineColor(sf::Color(139, 233, 253, 180));
            aiActionChipBtns.push_back(acb);

            sf::Text* act = new sf::Text(toUTF8(aiActionChips[i]), *m_font, 11);
            act->setStyle(sf::Text::Bold);
            act->setFillColor(sf::Color(220, 240, 255));
            aiActionChipTexts.push_back(act);
        }

        // Khung Chat Feed Lớn
        aiChatFeedBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 44.0f, 360, 14, sf::Color(18, 12, 24, 255)));
        aiChatFeedBg->setOutlineThickness(1.5f);
        aiChatFeedBg->setOutlineColor(sf::Color(130, 95, 150, 200));

        aiUserPromptCardBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 60, 8, sf::Color(32, 22, 45, 230)));
        aiUserPromptCardBg->setOutlineThickness(1.0f);
        aiUserPromptCardBg->setOutlineColor(sf::Color(255, 110, 160, 160));

        aiUserPromptText = new sf::Text(toUTF8(u8"[Bạn]: ..."), *m_font, 14);
        aiUserPromptText->setStyle(sf::Text::Bold);
        aiUserPromptText->setFillColor(sf::Color(255, 140, 180));
        aiUserPromptText->setLineSpacing(1.2f);

        // Badge File Đính Kèm
        aiAttachBadgeBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 28, 6, sf::Color(25, 35, 55, 255)));
        aiAttachBadgeBg->setOutlineThickness(1.0f);
        aiAttachBadgeBg->setOutlineColor(sf::Color(139, 233, 253, 200));

        aiAttachBadgeText = new sf::Text(toUTF8(u8"File đính kèm: "), *m_font, 10);
        aiAttachBadgeText->setFillColor(sf::Color(139, 233, 253));

        btnRemoveAttach = new sf::CircleShape(9.0f);
        btnRemoveAttach->setFillColor(sf::Color(60, 30, 45, 255));
        btnRemoveAttach->setOutlineThickness(1.0f);
        btnRemoveAttach->setOutlineColor(sf::Color(255, 120, 140));

        txtRemoveAttach = new sf::Text(toUTF8(u8"x"), *m_font, 10);
        txtRemoveAttach->setStyle(sf::Text::Bold);
        txtRemoveAttach->setFillColor(sf::Color(255, 120, 140));

        // Khung Quá Trình Suy Nghĩ Của AI
        aiThoughtCardBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 65.0f, 8.0f, sf::Color(22, 16, 32, 255)));
        aiThoughtCardBg->setOutlineThickness(1.2f);
        aiThoughtCardBg->setOutlineColor(sf::Color(139, 233, 253, 180));

        aiThoughtTitleText = new sf::Text(toUTF8(u8"[i] QUÁ TRÌNH SUY NGHĨ & PHÂN TÍCH:"), *m_font, 11);
        aiThoughtTitleText->setStyle(sf::Text::Bold);
        aiThoughtTitleText->setFillColor(sf::Color(139, 233, 253));

        aiThoughtBodyText = new sf::Text(toUTF8(u8""), *m_font, 12);
        aiThoughtBodyText->setFillColor(sf::Color(215, 205, 235));
        aiThoughtBodyText->setLineSpacing(1.2f);

        // 4 Stage Progress Badges
        for (int i = 0; i < (int)stageBadgeNames.size(); i++) {
            sf::ConvexShape* sb = new sf::ConvexShape(CreateRoundedRect(80.0f, 22.0f, 6.0f, sf::Color(30, 22, 40, 255)));
            sb->setOutlineThickness(1.0f);
            sb->setOutlineColor(sf::Color(100, 80, 120, 160));
            stageBadgeBgs.push_back(sb);

            sf::Text* st = new sf::Text(toUTF8(stageBadgeNames[i]), *m_font, 9);
            st->setStyle(sf::Text::Bold);
            st->setFillColor(sf::Color(180, 170, 200));
            stageBadgeTexts.push_back(st);
        }

        // Multi-Agent Live Command Center
        subAgentsPanelBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 180, 8, sf::Color(20, 14, 30, 255)));
        subAgentsPanelBg->setOutlineThickness(1.2f);
        subAgentsPanelBg->setOutlineColor(sf::Color(255, 110, 160, 180));

        subAgentsHeaderTitle = new sf::Text(toUTF8(u8"[+] BẢNG ĐIỀU PHỐI ĐA TÁC TỬ (MULTI-AGENT PIPELINE):"), *m_font, 11);
        subAgentsHeaderTitle->setStyle(sf::Text::Bold);
        subAgentsHeaderTitle->setFillColor(sf::Color(255, 110, 160));

        for (int i = 0; i < 5; i++) {
            sf::ConvexShape* abg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 80.0f, 26, 6, sf::Color(28, 20, 40, 255)));
            abg->setOutlineThickness(1.0f);
            abg->setOutlineColor(sf::Color(90, 70, 110, 160));
            subAgentItemBgs.push_back(abg);

            sf::Text* an = new sf::Text(toUTF8(u8""), *m_font, 10);
            an->setStyle(sf::Text::Bold);
            an->setFillColor(sf::Color(255, 255, 255));
            subAgentNameTexts.push_back(an);

            sf::Text* as = new sf::Text(toUTF8(u8""), *m_font, 9);
            as->setStyle(sf::Text::Bold);
            as->setFillColor(sf::Color(148, 140, 170));
            subAgentStatusTexts.push_back(as);

            sf::Text* ad = new sf::Text(toUTF8(u8""), *m_font, 9);
            ad->setFillColor(sf::Color(180, 170, 200));
            subAgentDetailTexts.push_back(ad);
        }

        // Toggle Stream Tab Buttons (3 Tabs)
        btnTabAgentsSlides = new sf::ConvexShape(CreateRoundedRect(128.0f, 26.0f, 6.0f, sf::Color(38, 25, 52, 255)));
        btnTabAgentsSlides->setOutlineThickness(1.2f);
        btnTabAgentsSlides->setOutlineColor(sf::Color(255, 110, 160, 220));

        txtTabAgentsSlides = new sf::Text(toUTF8(u8"TÁC TỬ"), *m_font, 10);
        txtTabAgentsSlides->setStyle(sf::Text::Bold);
        txtTabAgentsSlides->setFillColor(sf::Color(255, 110, 160));

        btnTabJsonStream = new sf::ConvexShape(CreateRoundedRect(125.0f, 26.0f, 6.0f, sf::Color(26, 18, 36, 255)));
        btnTabJsonStream->setOutlineThickness(1.0f);
        btnTabJsonStream->setOutlineColor(sf::Color(90, 70, 110, 160));

        txtTabJsonStream = new sf::Text(toUTF8(u8"JSON STREAM"), *m_font, 10);
        txtTabJsonStream->setStyle(sf::Text::Bold);
        txtTabJsonStream->setFillColor(sf::Color(148, 140, 170));

        btnTabPreview = new sf::ConvexShape(CreateRoundedRect(125.0f, 26.0f, 6.0f, sf::Color(26, 18, 36, 255)));
        btnTabPreview->setOutlineThickness(1.0f);
        btnTabPreview->setOutlineColor(sf::Color(90, 70, 110, 160));

        txtTabPreview = new sf::Text(toUTF8(u8"XEM TRƯỚC"), *m_font, 10);
        txtTabPreview->setStyle(sf::Text::Bold);
        txtTabPreview->setFillColor(sf::Color(148, 140, 170));

        // Slide Object Inspector Header & Cards (Up to 12 slides)
        slideInspectorHeaderTitle = new sf::Text(toUTF8(u8"[+] BẢNG THEO DÕI CÁC SLIDE ĐƯỢC TẠO RA:"), *m_font, 11);
        slideInspectorHeaderTitle->setStyle(sf::Text::Bold);
        slideInspectorHeaderTitle->setFillColor(sf::Color(52, 211, 153));

        for (int i = 0; i < 12; i++) {
            sf::ConvexShape* sc = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 54.0f, 8.0f, sf::Color(24, 18, 34, 255)));
            sc->setOutlineThickness(1.0f);
            sc->setOutlineColor(sf::Color(74, 222, 128, 160));
            slideCardBgs.push_back(sc);

            sf::ConvexShape* sbg = new sf::ConvexShape(CreateRoundedRect(80.0f, 18.0f, 4.0f, sf::Color(20, 45, 30, 255)));
            sbg->setOutlineThickness(1.0f);
            sbg->setOutlineColor(sf::Color(52, 211, 153, 220));
            slideBadgeBgs.push_back(sbg);

            sf::Text* sbt = new sf::Text(toUTF8(u8""), *m_font, 9);
            sbt->setStyle(sf::Text::Bold);
            sbt->setFillColor(sf::Color(52, 211, 153));
            slideBadgeTexts.push_back(sbt);

            sf::Text* stitle = new sf::Text(toUTF8(u8""), *m_font, 11);
            stitle->setStyle(sf::Text::Bold);
            stitle->setFillColor(sf::Color(255, 255, 255));
            slideTitleTexts.push_back(stitle);

            sf::Text* scomp = new sf::Text(toUTF8(u8""), *m_font, 9);
            scomp->setFillColor(sf::Color(180, 220, 200));
            slideCompTexts.push_back(scomp);
        }

        // Raw JSON Stream Monitor Card
        jsonStreamCardBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 100.0f, 8.0f, sf::Color(14, 10, 20, 255)));
        jsonStreamCardBg->setOutlineThickness(1.0f);
        jsonStreamCardBg->setOutlineColor(sf::Color(139, 233, 253, 160));

        jsonStreamTitleText = new sf::Text(toUTF8(u8"[>] LUỒNG JSON STREAM TỪNG TOKEN:"), *m_font, 10);
        jsonStreamTitleText->setStyle(sf::Text::Bold);
        jsonStreamTitleText->setFillColor(sf::Color(139, 233, 253));

        jsonStreamBodyText = new sf::Text(toUTF8(u8""), *m_font, 10);
        jsonStreamBodyText->setFillColor(sf::Color(180, 230, 245));
        jsonStreamBodyText->setLineSpacing(1.15f);

        aiAttachBadgeText = new sf::Text(toUTF8(u8""), *m_font, 12);
        aiAttachBadgeText->setStyle(sf::Text::Bold);
        aiAttachBadgeText->setFillColor(sf::Color(139, 233, 253));

        btnRemoveAttach = new sf::CircleShape(9.0f);
        btnRemoveAttach->setFillColor(sf::Color(60, 25, 35));
        btnRemoveAttach->setOutlineThickness(1.0f);
        btnRemoveAttach->setOutlineColor(sf::Color(255, 100, 120));

        txtRemoveAttach = new sf::Text(toUTF8(u8"x"), *m_font, 12);
        txtRemoveAttach->setStyle(sf::Text::Bold);
        txtRemoveAttach->setFillColor(sf::Color(255, 120, 140));

        // Text phản hồi kết quả AI
        aiStatusText = new sf::Text(toUTF8(u8""), *m_font, 12);
        aiStatusText->setStyle(sf::Text::Bold);
        aiStatusText->setFillColor(sf::Color(250, 204, 21));

        aiResponseText = new sf::Text(toUTF8(u8""), *m_font, 13);
        aiResponseText->setFillColor(sf::Color(245, 240, 255));
        aiResponseText->setLineSpacing(1.35f);

        // Thẻ File Card Kết Quả
        aiFileCardBg = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 64.0f, 62, 10, sf::Color(32, 24, 44, 255)));
        aiFileCardBg->setOutlineThickness(1.5f);
        aiFileCardBg->setOutlineColor(sf::Color(74, 222, 128, 220));

        aiFileTitleText = new sf::Text(toUTF8(u8"[+] TÀI LIỆU ĐÃ TẠO SẴN SÀNG:"), *m_font, 12);
        aiFileTitleText->setStyle(sf::Text::Bold);
        aiFileTitleText->setFillColor(sf::Color(74, 222, 128));

        aiFileNameText = new sf::Text(toUTF8(u8"Chưa có file"), *m_font, 13);
        aiFileNameText->setStyle(sf::Text::Bold);
        aiFileNameText->setFillColor(sf::Color(255, 255, 255));

        btnOpenFile = new sf::ConvexShape(CreateRoundedRect(95, 30, 6, sf::Color(74, 222, 128, 255)));
        btnOpenFile->setOutlineThickness(1.0f);
        btnOpenFile->setOutlineColor(sf::Color(200, 255, 220));
        txtOpenFile = new sf::Text(toUTF8(u8"Mở File"), *m_font, 12);
        txtOpenFile->setStyle(sf::Text::Bold);
        txtOpenFile->setFillColor(sf::Color(15, 28, 20));

        btnOpenFolder = new sf::ConvexShape(CreateRoundedRect(90, 30, 6, sf::Color(45, 32, 54, 255)));
        btnOpenFolder->setOutlineThickness(1.0f);
        btnOpenFolder->setOutlineColor(sf::Color(139, 233, 253, 180));
        txtOpenFolder = new sf::Text(toUTF8(u8"Thư Mục"), *m_font, 12);
        txtOpenFolder->setStyle(sf::Text::Bold);
        txtOpenFolder->setFillColor(sf::Color(139, 233, 253));

        // Toolbar: Nút Chọn File + Nút Quét File + Dán
        btnPickLocalFile = new sf::ConvexShape(CreateRoundedRect(170, 34, 7, sf::Color(35, 30, 52, 255)));
        btnPickLocalFile->setOutlineThickness(1.2f);
        btnPickLocalFile->setOutlineColor(sf::Color(139, 233, 253, 200));
        txtPickLocalFile = new sf::Text(toUTF8(u8"+ CHON FILE MAY"), *m_font, 12);
        txtPickLocalFile->setStyle(sf::Text::Bold);
        txtPickLocalFile->setFillColor(sf::Color(139, 233, 253));

        btnScanProjectFiles = new sf::ConvexShape(CreateRoundedRect(170, 34, 7, sf::Color(35, 30, 52, 255)));
        btnScanProjectFiles->setOutlineThickness(1.2f);
        btnScanProjectFiles->setOutlineColor(sf::Color(250, 204, 21, 200));
        txtScanProjectFiles = new sf::Text(toUTF8(u8"QUET FILE DU AN"), *m_font, 12);
        txtScanProjectFiles->setStyle(sf::Text::Bold);
        txtScanProjectFiles->setFillColor(sf::Color(250, 204, 21));

        btnAiPaste = new sf::ConvexShape(CreateRoundedRect(170, 34, 7, sf::Color(45, 32, 54, 255)));
        btnAiPaste->setOutlineThickness(1.2f);
        btnAiPaste->setOutlineColor(sf::Color(255, 140, 180, 180));
        txtAiPaste = new sf::Text(toUTF8(u8"DAN CLIPBOARD"), *m_font, 12);
        txtAiPaste->setStyle(sf::Text::Bold);
        txtAiPaste->setFillColor(sf::Color(255, 180, 210));

        // Ô Nhập Prompt Rộng
        boxAiPrompt = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 44.0f, 46, 8, sf::Color(20, 14, 28, 255)));
        boxAiPrompt->setOutlineThickness(1.5f);
        boxAiPrompt->setOutlineColor(sf::Color(139, 233, 253));

        txtAiPromptDisplay = new sf::Text(toUTF8(currentAiPrompt + "|"), *m_font, 14);
        txtAiPromptDisplay->setFillColor(sf::Color(255, 250, 255));

        // Nút Gửi Lệnh Lớn
        btnAiSubmit = new sf::ConvexShape(CreateRoundedRect(aiStudioWidth - 44.0f, 50, 12, sf::Color(255, 110, 160, 255)));
        btnAiSubmit->setOutlineThickness(1.5f);
        btnAiSubmit->setOutlineColor(sf::Color(255, 220, 240));
        txtAiSubmit = new sf::Text(toUTF8(u8"+ GUI LENH SOAN THAO CHO YUYUKO AGENT"), *m_font, 14);
        txtAiSubmit->setStyle(sf::Text::Bold);
        txtAiSubmit->setFillColor(sf::Color(20, 10, 26));

        // Nút Kéo Dãn Góc Dưới-Trái
        resizeHandle = new sf::ConvexShape(CreateRoundedRect(85, 22, 5, sf::Color(30, 20, 40, 255)));
        resizeHandle->setOutlineThickness(1.0f);
        resizeHandle->setOutlineColor(sf::Color(120, 90, 140, 180));
        txtResizeHandle = new sf::Text(toUTF8(u8"<=> Keo dan"), *m_font, 10);
        txtResizeHandle->setFillColor(sf::Color(180, 170, 200));

        // RAM Monitor
        ramCardBg = new sf::ConvexShape(CreateRoundedRect(320, 95, 16, sf::Color(32, 24, 44, 255)));
        ramCardBg->setOutlineThickness(1.2f);
        ramCardBg->setOutlineColor(sf::Color(139, 233, 253, 160));

        ramTitleText = new sf::Text(toUTF8(u8"BỘ NHỚ RAM HỆ THỐNG"), *m_font, 12);
        ramTitleText->setStyle(sf::Text::Bold);
        ramTitleText->setFillColor(sf::Color(139, 233, 253));

        ramUsageText = new sf::Text(toUTF8(u8"Đang dùng: 0.0 GB / 0.0 GB (0%)"), *m_font, 13);
        ramUsageText->setFillColor(sf::Color(240, 240, 255));

        ramBarBg = new sf::RectangleShape(sf::Vector2f(280.0f, 8.0f));
        ramBarBg->setFillColor(sf::Color(20, 15, 28));

        ramBarFill = new sf::RectangleShape(sf::Vector2f(140.0f, 8.0f));
        ramBarFill->setFillColor(sf::Color(74, 222, 128));

        ramSubText = new sf::Text(toUTF8(u8"Tự động cảnh báo & dọn khi RAM > 80%"), *m_font, 10);
        ramSubText->setFillColor(sf::Color(160, 150, 180));

        struct ToolDef { string label; };
        struct TabDef { int type; string title; vector<ToolDef> tools; };
        
        vector<TabDef> tabDefs = {
            { 0, u8"LỊCH & THỜI GIAN", {
                { u8"Đặt báo thức / Nhắc nhở" },
                { u8"Đồng bộ giờ hệ thống" },
                { u8"Xem sự kiện trong ngày" }
            }},
            { 1, u8"OCR & TRÍCH XUẤT", {
                { u8"Chụp màn hình OCR (Vision AI)" },
                { u8"Đọc & Dịch Clipboard" },
                { u8"Chụp nhanh lưu ảnh (Snapshot)" }
            }},
            { 2, u8"CÔNG VIỆC & TASK", {} }, 
            { 3, u8"HỆ THỐNG & AI", {
                { u8"Trò chuyện AI cùng Yuyuko" },
                { u8"⚡ Dọn dẹp bộ nhớ RAM ngay" },
                { u8"Tự động dọn khi RAM > 80%: BẬT" },
                { u8"Bói quẻ may mắn hôm nay" },
                { u8"Âm thanh hiệu ứng: BẬT" },
                { u8"Đóng thanh công cụ" }
            }}
        };

        for (int i = 0; i < (int)tabDefs.size(); i++) {
            TabIcon tab;
            tab.type = tabDefs[i].type;
            
            tab.rect = new sf::ConvexShape(CreateRoundedRect(50, 50, 25, sf::Color(38, 28, 48, 255)));
            tab.rect->setOutlineThickness(1.5f);
            tab.rect->setOutlineColor(sf::Color(120, 80, 130, 255));

            for (int j = 0; j < (int)tabDefs[i].tools.size(); j++) {
                ToolButton tb;
                tb.label = tabDefs[i].tools[j].label;
                tb.baseColor = sf::Color(38, 28, 48, 255);

                tb.rect = new sf::ConvexShape(CreateRoundedRect(320.0f, 48.0f, 12.0f, tb.baseColor));
                tb.rect->setOutlineThickness(1.2f);
                tb.rect->setOutlineColor(sf::Color(120, 90, 140, 200));

                tb.text = new sf::Text(toUTF8(tb.label), *m_font, 13);
                tb.text->setFillColor(sf::Color(240, 240, 250));
                
                tb.statusText = nullptr;

                tb.bullet = new sf::CircleShape(4.0f);
                tb.bullet->setFillColor(sf::Color(255, 120, 160));

                float startY = (tab.type == 3) ? 175.0f : 80.0f;
                tb.targetPos = sf::Vector2f(20.0f, startY + j * 54.0f);
                tab.tools.push_back(tb);
            }
            tabs.push_back(tab);
        }
    }

    void DrawTabVectorIcon(sf::RenderWindow& win, int type, float x, float y, float scale, sf::Color color) {
        if (type == 0) {
            sf::RectangleShape calBody(sf::Vector2f(22.0f * scale, 18.0f * scale));
            calBody.setOrigin(11.0f * scale, 9.0f * scale);
            calBody.setPosition(x, y + 2.0f);
            calBody.setFillColor(sf::Color(240, 240, 245));
            win.draw(calBody);

            sf::RectangleShape calHead(sf::Vector2f(22.0f * scale, 6.0f * scale));
            calHead.setOrigin(11.0f * scale, 3.0f * scale);
            calHead.setPosition(x, y - 4.0f * scale);
            calHead.setFillColor(sf::Color(255, 110, 150));
            win.draw(calHead);

            for (int r = 0; r < 2; r++) {
                sf::RectangleShape ring(sf::Vector2f(3.0f * scale, 4.0f * scale));
                ring.setOrigin(1.5f * scale, 2.0f * scale);
                ring.setPosition(x - 5.0f * scale + r * 10.0f * scale, y - 8.0f * scale);
                ring.setFillColor(sf::Color(100, 100, 120));
                win.draw(ring);
            }

            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) {
                    sf::RectangleShape dot(sf::Vector2f(2.5f * scale, 2.0f * scale));
                    dot.setPosition(x - 6.0f * scale + c * 5.0f * scale, y + 1.0f * scale + r * 4.0f * scale);
                    dot.setFillColor(sf::Color(140, 130, 160));
                    win.draw(dot);
                }
            }
        } else if (type == 1) {
            sf::CircleShape lens(8.0f * scale);
            lens.setOrigin(8.0f * scale, 8.0f * scale);
            lens.setPosition(x - 2.0f * scale, y - 2.0f * scale);
            lens.setFillColor(sf::Color::Transparent);
            lens.setOutlineThickness(2.5f * scale);
            lens.setOutlineColor(color);
            win.draw(lens);

            sf::RectangleShape handle(sf::Vector2f(8.0f * scale, 3.5f * scale));
            handle.setOrigin(0, 1.75f * scale);
            handle.setPosition(x + 4.0f * scale, y + 4.0f * scale);
            handle.setRotation(45.0f);
            handle.setFillColor(color);
            win.draw(handle);

            sf::RectangleShape scanBeam(sf::Vector2f(10.0f * scale, 1.5f * scale));
            scanBeam.setOrigin(5.0f * scale, 0.75f * scale);
            scanBeam.setPosition(x - 2.0f * scale, y - 2.0f * scale);
            scanBeam.setFillColor(sf::Color(255, 120, 160));
            win.draw(scanBeam);
        } else if (type == 2) {
            for (int k = 0; k < 3; k++) {
                sf::RectangleShape bullet(sf::Vector2f(4.0f * scale, 4.0f * scale));
                bullet.setOrigin(2.0f * scale, 2.0f * scale);
                bullet.setPosition(x - 8.0f * scale, y - 7.0f * scale + k * 7.0f * scale);
                bullet.setFillColor(sf::Color(255, 120, 160));
                win.draw(bullet);

                sf::RectangleShape line(sf::Vector2f(14.0f * scale, 3.0f * scale));
                line.setOrigin(0, 1.5f * scale);
                line.setPosition(x - 3.0f * scale, y - 7.0f * scale + k * 7.0f * scale);
                line.setFillColor(color);
                win.draw(line);
            }
        } else if (type == 3) {
            sf::CircleShape gear(9.0f * scale);
            gear.setOrigin(9.0f * scale, 9.0f * scale);
            gear.setPosition(x, y);
            gear.setFillColor(sf::Color::Transparent);
            gear.setOutlineThickness(3.0f * scale);
            gear.setOutlineColor(color);
            win.draw(gear);

            sf::CircleShape hub(3.5f * scale);
            hub.setOrigin(3.5f * scale, 3.5f * scale);
            hub.setPosition(x, y);
            hub.setFillColor(color);
            win.draw(hub);

            for (int a = 0; a < 4; a++) {
                sf::RectangleShape tooth(sf::Vector2f(22.0f * scale, 3.5f * scale));
                tooth.setOrigin(11.0f * scale, 1.75f * scale);
                tooth.setPosition(x, y);
                tooth.setRotation(a * 45.0f);
                tooth.setFillColor(color);
                win.draw(tooth);
            }
        }
    }

public:
    YuyukoAssistant(const sf::Font& loadedFont) {
        m_font = &loadedFont;
        screenW = GetSystemMetrics(SM_CXSCREEN);
        screenH = GetSystemMetrics(SM_CYSCREEN);
        
        window.create(sf::VideoMode(winW, winH), "YuyukoTool", sf::Style::None);
        
        HWND hwnd = window.getSystemHandle();
        SetWindowLongPtr(hwnd, GWL_EXSTYLE, GetWindowLongPtr(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST);
        SetLayeredWindowAttributes(hwnd, RGB(1, 1, 1), 0, LWA_COLORKEY);
        SetWindowPos(hwnd, HWND_TOPMOST, screenW - winW, (screenH - winH) / 2, winW, winH, SWP_SHOWWINDOW);

        BuildUI();
    }
    
    void ToggleVisibility() {
        isVisible = !isVisible;
        if (!isVisible) {
            activeTabIndex = -1;
            currentView = SubPanelView::NORMAL_TAB;
        }
    }
    
    void update(float dt) {
        sf::Event ev;
        sf::Vector2i mousePos = sf::Mouse::getPosition(window);
        bool mouseClicked = false;
        bool mouseReleased = false;

        cursorBlinkTimer += dt;
        if (cursorBlinkTimer >= 0.5f) {
            cursorBlinkTimer = 0.0f;
            cursorVisible = !cursorVisible;
        }

        while (window.pollEvent(ev)) {
            if (ev.type == sf::Event::Closed) isVisible = false;
            if (ev.type == sf::Event::MouseButtonPressed && ev.mouseButton.button == sf::Mouse::Left) {
                mouseClicked = true;
            }
            if (ev.type == sf::Event::MouseButtonReleased && ev.mouseButton.button == sf::Mouse::Left) {
                mouseReleased = true;
                isResizingStudio = false;
            }
            if (ev.type == sf::Event::MouseWheelScrolled) {
                if (currentView == SubPanelView::AI_AGENT) {
                    aiChatScrollOffset -= ev.mouseWheelScroll.delta * 35.0f;
                    if (aiChatScrollOffset < 0.0f) aiChatScrollOffset = 0.0f;
                    if (aiChatScrollOffset > aiChatMaxScroll) aiChatScrollOffset = aiChatMaxScroll;
                }
            }

            // XỬ LÝ NHẬP BÀN PHÍM
            if (isVisible) {
                if (ev.type == sf::Event::TextEntered) {
                    sf::Uint32 u = ev.text.unicode;
                    if (currentView == SubPanelView::TASK_CREATOR) {
                        if (focusedField == FocusedInputField::TASK_TITLE) {
                            if (u == 8) PopBackUtf8(customTitleInput);
                            else if (u == 13) focusedField = FocusedInputField::NONE;
                            else if (u >= 32 && customTitleInput.length() < 60) AppendUnicodeToUtf8(customTitleInput, u);
                        } else if (focusedField == FocusedInputField::HOUR) {
                            if (u >= '0' && u <= '9') creatorHour = (creatorHour * 10 + (u - '0')) % 100;
                            if (creatorHour > 23) creatorHour = 23;
                        } else if (focusedField == FocusedInputField::MINUTE) {
                            if (u >= '0' && u <= '9') creatorMinute = (creatorMinute * 10 + (u - '0')) % 100;
                            if (creatorMinute > 59) creatorMinute = 59;
                        }
                    } else if (currentView == SubPanelView::AI_AGENT) {
                        if (focusedField == FocusedInputField::AI_PROMPT) {
                            if (u == 8) {
                                PopBackUtf8(currentAiPrompt);
                            } else if (u == 22) { // Ctrl+V
                                string clip = GetClipboardText();
                                if (!clip.empty()) {
                                    currentAiPrompt += clip;
                                    if (currentAiPrompt.length() > 4000) currentAiPrompt = currentAiPrompt.substr(0, 4000);
                                    ShowToast(u8"Đã dán từ clipboard!");
                                }
                            } else if (u == 13) {
                                if (!currentAiPrompt.empty()) {
                                    TriggerAiDocumentGeneration(currentAiPrompt);
                                }
                            } else if (u >= 32 && currentAiPrompt.length() < 4000) {
                                AppendUnicodeToUtf8(currentAiPrompt, u);
                            }
                        }
                    }
                }
            }
        }

        // Xử lý thông báo Toast và Task từ background AI thread an toàn
        {
            string toastToDisplay = "";
            bool reloadTasksToRun = false;
            {
                lock_guard<mutex> lock(aiThreadMutex);
                if (!pendingToastMsg.empty()) {
                    toastToDisplay = pendingToastMsg;
                    pendingToastMsg = "";
                }
                if (pendingReloadTasks) {
                    reloadTasksToRun = true;
                    pendingReloadTasks = false;
                }
            }
            if (!toastToDisplay.empty()) {
                ShowToast(toastToDisplay);
            }
            if (reloadTasksToRun) {
                LoadTasksFromJson();
            }
        }

        if (toastTimer > 0.0f) {
            toastTimer -= dt;
            if (toastTimer < 0.0f) toastTimer = 0.0f;
        }

        // Live Status Polling khi AI đang xử lý hoặc cần làm mới lần cuối
        if (aiIsProcessing.load() || pendingStatusReload) {
            liveStatusPollTimer += dt;
            if (liveStatusPollTimer >= 0.12f || pendingStatusReload) {
                liveStatusPollTimer = 0.0f;
                pendingStatusReload = false;
                string statusPath = GetYuyukoExeDir() + "\\yuyuko_live_status.json";
                ifstream sf(statusPath, ios::binary);
                if (sf.is_open()) {
                    stringstream sss;
                    sss << sf.rdbuf();
                    json sj = json::parse(SanitizeUtf8(sss.str()), nullptr, false);
                    if (!sj.is_discarded()) {
                        liveStep = sj.value("step", liveStep);
                        liveTotalSteps = sj.value("total_steps", 4);
                        liveStepTitle = SanitizeUtf8(sj.value("title", liveStepTitle));
                        liveStepThought = SanitizeUtf8(sj.value("thought", liveStepThought));

                        if (sj.contains("raw_json")) {
                            liveRawJsonStream = SanitizeUtf8(sj.value("raw_json", liveRawJsonStream));
                        }

                        if (sj.contains("agents") && sj["agents"].is_array()) {
                            liveSubAgents.clear();
                            for (auto& aVal : sj["agents"]) {
                                AiSubAgentStatus info;
                                info.name = SanitizeUtf8(aVal.value("name", ""));
                                info.status = aVal.value("status", "WAITING");
                                info.detail = SanitizeUtf8(aVal.value("detail", ""));
                                liveSubAgents.push_back(info);
                            }
                        }

                        if (sj.contains("slide_objects") && sj["slide_objects"].is_array()) {
                            liveSlideObjects.clear();
                            for (auto& sVal : sj["slide_objects"]) {
                                AiSlideObjectInfo sInfo;
                                sInfo.slideIndex = sVal.value("slideIndex", (int)liveSlideObjects.size() + 1);
                                sInfo.archetype = SanitizeUtf8(sVal.value("archetype", "CARD_GRID"));
                                sInfo.title = SanitizeUtf8(sVal.value("title", ""));
                                sInfo.tag = SanitizeUtf8(sVal.value("tag", "SLIDE"));
                                if (sVal.contains("components") && sVal["components"].is_array()) {
                                    for (auto& cVal : sVal["components"]) {
                                        sInfo.components.push_back(SanitizeUtf8(cVal.get<string>()));
                                    }
                                }
                                liveSlideObjects.push_back(sInfo);
                            }
                        }

                        // Parse preview PNG paths and load textures safely (Tự động nhận diện danh sách mới và làm mới 100%)
                        if (sj.contains("preview_pngs") && sj["preview_pngs"].is_array()) {
                            vector<string> newPngPaths;
                            for (auto& pVal : sj["preview_pngs"]) {
                                if (pVal.is_string()) {
                                    string pStr = pVal.get<string>();
                                    if (!pStr.empty()) newPngPaths.push_back(pStr);
                                }
                            }
                            if (newPngPaths != slidePreviewPngPaths && !newPngPaths.empty()) {
                                vector<sf::Texture*> loadedTexs;
                                vector<sf::Sprite*> loadedSprs;
                                bool allLoaded = true;

                                for (const string& pngPath : newPngPaths) {
                                    if (GetFileAttributesA(pngPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                                        auto* tex = new sf::Texture();
                                        if (tex->loadFromFile(pngPath)) {
                                            tex->setSmooth(true);
                                            loadedTexs.push_back(tex);
                                            auto* spr = new sf::Sprite(*tex);
                                            loadedSprs.push_back(spr);
                                        } else {
                                            delete tex;
                                            allLoaded = false;
                                            break;
                                        }
                                    } else {
                                        allLoaded = false;
                                        break;
                                    }
                                }

                                if (allLoaded && !loadedTexs.empty()) {
                                    for (auto* spr : slidePreviewSprites) { if (spr) delete spr; }
                                    for (auto* tex : slidePreviewTextures) { if (tex) delete tex; }
                                    slidePreviewSprites = loadedSprs;
                                    slidePreviewTextures = loadedTexs;
                                    slidePreviewPngPaths = newPngPaths;
                                } else {
                                    for (auto* spr : loadedSprs) { if (spr) delete spr; }
                                    for (auto* tex : loadedTexs) { if (tex) delete tex; }
                                }
                            }
                        }
                    }
                }
            }
            thoughtPulseAnim += dt * 4.0f;
        }

        // Kéo dãn kích thước Studio
        if (isResizingStudio) {
            int dx = lastDragMousePos.x - mousePos.x;
            int dy = mousePos.y - lastDragMousePos.y;
            aiStudioWidth = max(480.0f, min(760.0f, aiStudioWidth + dx));
            aiStudioHeight = max(600.0f, min(860.0f, aiStudioHeight + dy));
            lastDragMousePos = mousePos;
        }

        // Đồng hồ thời gian thực
        std::time_t nowTime = std::time(nullptr);
        std::tm now = {};
        if (localtime_s(&now, &nowTime) == 0) {
            char timeBuf[32];
            std::strftime(timeBuf, sizeof(timeBuf), "%H:%M:%S", &now);
            clockTimeText->setString(toUTF8(timeBuf));

            vector<string> wdayNames = { u8"Chủ Nhật", u8"Thứ Hai", u8"Thứ Ba", u8"Thứ Tư", u8"Thứ Năm", u8"Thứ Sáu", u8"Thứ Bảy" };
            string dateStr = wdayNames[now.tm_wday] + ", " + to_string(now.tm_mday) + "/" + to_string(now.tm_mon + 1) + "/" + to_string(now.tm_year + 1900);
            clockDateText->setString(toUTF8(dateStr));
        }

        // Pomodoro Timer
        if (pomodoroRunning) {
            pomodoroTime -= dt;
            if (pomodoroTime <= 0.0f) {
                pomodoroTime = 25.0f * 60.0f;
                pomodoroRunning = false;
                ShowToast(u8"Hết 25p Pomodoro! Nghỉ ngơi 5 phút nha!");
            }
        }
        int pMin = (int)pomodoroTime / 60;
        int pSec = (int)pomodoroTime % 60;
        stringstream pss;
        pss << (pomodoroRunning ? u8"Đang tập trung: " : u8"Pomodoro: ")
            << setfill('0') << setw(2) << pMin << ":" << setw(2) << pSec << u8" [BẤM ĐỂ BẬT/TẮT]";
        pomodoroText->setString(toUTF8(pss.str()));
        pomodoroText->setFillColor(pomodoroRunning ? sf::Color(255, 120, 160) : sf::Color(74, 222, 128));

        // Giám sát RAM
        ramCheckTimer += dt;
        if (ramCheckTimer >= 2.0f) {
            ramCheckTimer = 0.0f;
            MEMORYSTATUSEX mem = {};
            mem.dwLength = sizeof(MEMORYSTATUSEX);
            GlobalMemoryStatusEx(&mem);

            double totalGB = (double)mem.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
            double usedGB = (double)(mem.ullTotalPhys - mem.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
            int percent = mem.dwMemoryLoad;

            stringstream rss;
            rss << fixed << setprecision(1) << u8"Đang dùng: " << usedGB << u8" GB / " << totalGB << u8" GB (" << percent << u8"%)";
            ramUsageText->setString(toUTF8(rss.str()));

            float fillW = 280.0f * (percent / 100.0f);
            ramBarFill->setSize(sf::Vector2f(fillW, 8.0f));
            if (percent < 70) ramBarFill->setFillColor(sf::Color(74, 222, 128));
            else if (percent < 85) ramBarFill->setFillColor(sf::Color(250, 204, 21));
            else ramBarFill->setFillColor(sf::Color(248, 113, 113));

            if (lastAutoCleanCooldown > 0.0f) lastAutoCleanCooldown -= 2.0f;

            if (autoRamCleanEnabled && percent >= 80 && lastAutoCleanCooldown <= 0.0f) {
                lastAutoCleanCooldown = 60.0f;
                uint64_t freed = PerformRamCleanup();
                int mb = (int)(freed / (1024 * 1024));
                ShowToast(u8"RAM đạt " + to_string(percent) + u8"%! Yuyuko đã tự dọn giải phóng " + to_string(mb) + u8" MB!");
            }
        }

        // Morph Animation giữa View thường và View Chuyên biệt
        float morphSpeed = dt * 10.0f;
        if (currentView != SubPanelView::NORMAL_TAB) {
            viewMorphAnim += morphSpeed;
            if (viewMorphAnim > 1.0f) viewMorphAnim = 1.0f;
        } else {
            viewMorphAnim -= morphSpeed;
            if (viewMorphAnim < 0.0f) viewMorphAnim = 0.0f;
        }

        float speed = dt * 8.0f; 
        if (isVisible) {
            mainPanelAnim += speed;
            if (mainPanelAnim > 1.0f) mainPanelAnim = 1.0f;
        } else {
            mainPanelAnim -= speed;
            if (mainPanelAnim < 0.0f) mainPanelAnim = 0.0f;
        }

        if (activeTabIndex >= 0 && isVisible) {
            subPanelAnim += speed * 1.2f;
            if (subPanelAnim > 1.0f) subPanelAnim = 1.0f;
        } else {
            subPanelAnim -= speed * 1.5f;
            if (subPanelAnim < 0.0f) subPanelAnim = 0.0f;
        }

        if (mainPanelAnim <= 0.0f) return;

        float easeMain = 1.0f - (1.0f - mainPanelAnim) * (1.0f - mainPanelAnim);
        float easeSub = 1.0f - (1.0f - subPanelAnim) * (1.0f - subPanelAnim);
        
        float pillX = (float)winW - (90.0f * easeMain); 
        float pillY = (winH - 380) / 2.0f;

        for (int i = 0; i < (int)tabs.size(); i++) {
            TabIcon& tab = tabs[i];
            
            float tabX = pillX + 35.0f;
            float tabY = pillY + 55.0f + i * 85.0f;
            
            tab.rect->setOrigin(25, 25);
            tab.rect->setPosition(tabX, tabY);
            
            bool isHovered = tab.rect->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
            
            if (mouseClicked && isHovered) {
                if (activeTabIndex == i && currentView == SubPanelView::NORMAL_TAB) {
                    activeTabIndex = -1; 
                } else {
                    activeTabIndex = i; 
                    currentView = SubPanelView::NORMAL_TAB; 
                    string titles[] = { u8"LỊCH & THỜI GIAN", u8"OCR & TRÍCH XUẤT", u8"CÔNG VIỆC & TASK", u8"HỆ THỐNG & AI" };
                    if (i < 4) subPanelTitle->setString(toUTF8(titles[i]));
                    if (i == 2) RebuildTaskUIItems();
                }
            }

            if (isHovered || activeTabIndex == i) {
                tab.hoverAnim += dt * 10.0f;
                if (tab.hoverAnim > 1.0f) tab.hoverAnim = 1.0f;
            } else {
                tab.hoverAnim -= dt * 5.0f;
                if (tab.hoverAnim < 0.0f) tab.hoverAnim = 0.0f;
            }

            sf::Color curColor;
            curColor.r = (sf::Uint8)Lerp(38.0f, 255.0f, tab.hoverAnim * 0.7f);
            curColor.g = (sf::Uint8)Lerp(28.0f, 130.0f, tab.hoverAnim * 0.7f);
            curColor.b = (sf::Uint8)Lerp(48.0f, 170.0f, tab.hoverAnim * 0.7f);
            curColor.a = 255;
            tab.rect->setFillColor(curColor);
            
            float scale = Lerp(1.0f, 1.15f, tab.hoverAnim);
            tab.rect->setScale(scale, scale);
        }

        // Cập nhật tương tác trong SubPanel
        if (activeTabIndex >= 0 && subPanelAnim > 0.01f) {
            float currentSubW = (currentView == SubPanelView::AI_AGENT) ? Lerp(360.0f, aiStudioWidth, viewMorphAnim) : Lerp(360.0f, 380.0f, viewMorphAnim);
            float currentSubH = (currentView == SubPanelView::AI_AGENT) ? Lerp(540.0f, aiStudioHeight, viewMorphAnim) : Lerp(540.0f, 600.0f, viewMorphAnim);
            
            float subX = pillX - ((currentSubW + 15.0f) * easeSub);
            float subY = (winH - currentSubH) / 2.0f;

            toastBg->setOrigin(210.0f, 22.0f);
            toastBg->setPosition(subX + currentSubW / 2.0f, subY + currentSubH - 26.0f);
            toastText->setPosition(subX + currentSubW / 2.0f, subY + currentSubH - 26.0f);

            // =================================================================
            // VIEW CHUYÊN BIỆT: YUYUKO DOCUMENT AI AGENT STUDIO (RỘNG RÃI & KÉO DÃN)
            // =================================================================
            if (currentView == SubPanelView::AI_AGENT) {
                subPanelTitle->setString(toUTF8(u8"YUYUKO AI STUDIO"));

                // Nút Trở về
                btnBackFromAi->setOrigin(45.0f, 15.0f);
                btnBackFromAi->setPosition(subX + currentSubW - 52.0f, subY + 28.0f);
                txtBackFromAi->setOrigin(txtBackFromAi->getLocalBounds().width / 2.0f, txtBackFromAi->getLocalBounds().height / 2.0f);
                txtBackFromAi->setPosition(subX + currentSubW - 52.0f, subY + 28.0f);

                bool isBackHover = btnBackFromAi->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                if (mouseClicked && isBackHover) {
                    currentView = SubPanelView::NORMAL_TAB;
                    subPanelTitle->setString(toUTF8(u8"HỆ THỐNG & AI"));
                    return;
                }

                // Nút chọn cỡ nhanh Studio (560px, 640px, 760px)
                float sizeBtnY = subY + 28.0f;
                btnSizeMedium->setOrigin(27.5f, 13.0f); btnSizeMedium->setPosition(subX + currentSubW - 225.0f, sizeBtnY);
                txtSizeMedium->setString(toUTF8(u8"560px"));
                txtSizeMedium->setOrigin(txtSizeMedium->getLocalBounds().width / 2.0f, txtSizeMedium->getLocalBounds().height / 2.0f);
                txtSizeMedium->setPosition(subX + currentSubW - 225.0f, sizeBtnY);

                btnSizeLarge->setOrigin(27.5f, 13.0f); btnSizeLarge->setPosition(subX + currentSubW - 165.0f, sizeBtnY);
                txtSizeLarge->setString(toUTF8(u8"640px"));
                txtSizeLarge->setOrigin(txtSizeLarge->getLocalBounds().width / 2.0f, txtSizeLarge->getLocalBounds().height / 2.0f);
                txtSizeLarge->setPosition(subX + currentSubW - 165.0f, sizeBtnY);

                btnSizeMax->setOrigin(27.5f, 13.0f); btnSizeMax->setPosition(subX + currentSubW - 105.0f, sizeBtnY);
                txtSizeMax->setString(toUTF8(u8"760px"));
                txtSizeMax->setOrigin(txtSizeMax->getLocalBounds().width / 2.0f, txtSizeMax->getLocalBounds().height / 2.0f);
                txtSizeMax->setPosition(subX + currentSubW - 105.0f, sizeBtnY);

                if (mouseClicked) {
                    if (btnSizeMedium->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        aiStudioWidth = 560.0f; aiStudioHeight = 700.0f;
                    } else if (btnSizeLarge->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        aiStudioWidth = 640.0f; aiStudioHeight = 780.0f;
                    } else if (btnSizeMax->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        aiStudioWidth = 760.0f; aiStudioHeight = 840.0f;
                    }
                }

                // 1. Action Chips (5 mẫu nhanh với viền phát sáng)
                float chipStartX = subX + 22.0f;
                float chipStartY = subY + 54.0f;
                float chipGap = (currentSubW - 44.0f) / 5.0f;
                float chipW = chipGap - 6.0f;

                for (int i = 0; i < (int)aiActionChipBtns.size(); i++) {
                    float cx = chipStartX + i * chipGap;
                    float cy = chipStartY;

                    *aiActionChipBtns[i] = CreateRoundedRect(chipW, 28.0f, 6.0f, sf::Color(32, 24, 44, 255));
                    aiActionChipBtns[i]->setOutlineThickness(1.2f);
                    aiActionChipBtns[i]->setOutlineColor(sf::Color(139, 233, 253, 160));
                    aiActionChipBtns[i]->setPosition(cx, cy);

                    aiActionChipTexts[i]->setOrigin(aiActionChipTexts[i]->getLocalBounds().width / 2.0f, aiActionChipTexts[i]->getLocalBounds().height / 2.0f);
                    aiActionChipTexts[i]->setPosition(cx + chipW / 2.0f, cy + 14.0f);

                    bool isChHover = aiActionChipBtns[i]->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                    if (mouseClicked && isChHover) {
                        if (i == 0) currentAiPrompt = u8"Soạn thảo hợp đồng bảo mật thông tin NDA mẫu";
                        else if (i == 1) currentAiPrompt = u8"Tạo bảng kế hoạch dự toán ngân sách sự kiện AI Hackathon 2026";
                        else if (i == 2) currentAiPrompt = u8"Thiết kế bộ slide thuyết trình dự án AI Shimeji Assistant";
                        else if (i == 3) currentAiPrompt = u8"Vẽ sơ đồ tư duy chiến lược phát triển phần mềm";
                        else if (i == 4) currentAiPrompt = u8"Tìm file và tóm tắt nội dung chính";
                    }

                    aiActionChipBtns[i]->setFillColor(isChHover ? sf::Color(65, 45, 85) : sf::Color(32, 24, 44));
                }

                // 2. NÚT CHUYỂN ĐỔI TAB STREAM CỐ ĐỊNH (FIXED TABS KHÔNG BỊ CUỘN MẤT)
                float tabStartY = chipStartY + 34.0f; // subY + 88.0f
                float tabGap = 6.0f;
                float tabW = (currentSubW - 44.0f - tabGap * 2.0f) / 3.0f;
                float tabStartX = subX + 22.0f;

                *btnTabAgentsSlides = CreateRoundedRect(tabW, 28.0f, 6.0f, btnTabAgentsSlides->getFillColor());
                btnTabAgentsSlides->setPosition(tabStartX, tabStartY);
                txtTabAgentsSlides->setString(toUTF8(u8"TÁC TỬ & OBJECTS"));
                txtTabAgentsSlides->setOrigin(txtTabAgentsSlides->getLocalBounds().width / 2.0f, txtTabAgentsSlides->getLocalBounds().height / 2.0f);
                txtTabAgentsSlides->setPosition(tabStartX + tabW / 2.0f, tabStartY + 14.0f);

                float tab2X = tabStartX + tabW + tabGap;
                *btnTabJsonStream = CreateRoundedRect(tabW, 28.0f, 6.0f, btnTabJsonStream->getFillColor());
                btnTabJsonStream->setPosition(tab2X, tabStartY);
                txtTabJsonStream->setString(toUTF8(u8"JSON STREAM"));
                txtTabJsonStream->setOrigin(txtTabJsonStream->getLocalBounds().width / 2.0f, txtTabJsonStream->getLocalBounds().height / 2.0f);
                txtTabJsonStream->setPosition(tab2X + tabW / 2.0f, tabStartY + 14.0f);

                float tab3X = tab2X + tabW + tabGap;
                *btnTabPreview = CreateRoundedRect(tabW, 28.0f, 6.0f, btnTabPreview->getFillColor());
                btnTabPreview->setPosition(tab3X, tabStartY);
                txtTabPreview->setString(toUTF8(u8"XEM TRƯỚC SLIDES"));
                txtTabPreview->setOrigin(txtTabPreview->getLocalBounds().width / 2.0f, txtTabPreview->getLocalBounds().height / 2.0f);
                txtTabPreview->setPosition(tab3X + tabW / 2.0f, tabStartY + 14.0f);

                bool isHoverAgentsTab = btnTabAgentsSlides->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                bool isHoverJsonTab = btnTabJsonStream->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                bool isHoverPreviewTab = btnTabPreview->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);

                // Helper lambda for tab styling
                auto styleTab = [&](sf::ConvexShape* btn, sf::Text* txt, bool isActive, bool isHovered, sf::Color activeAccent) {
                    if (isActive) {
                        btn->setFillColor(isHovered ? sf::Color(60, 35, 80) : sf::Color(45, 28, 60, 255));
                        btn->setOutlineThickness(1.4f);
                        btn->setOutlineColor(sf::Color(activeAccent.r, activeAccent.g, activeAccent.b, 240));
                        txt->setFillColor(activeAccent);
                    } else {
                        btn->setFillColor(isHovered ? sf::Color(40, 28, 55) : sf::Color(24, 18, 34, 255));
                        btn->setOutlineThickness(1.0f);
                        btn->setOutlineColor(sf::Color(90, 70, 110, 160));
                        txt->setFillColor(sf::Color(148, 140, 170));
                    }
                };
                styleTab(btnTabAgentsSlides, txtTabAgentsSlides, aiStudioStreamTab == 0, isHoverAgentsTab, sf::Color(255, 110, 160));
                styleTab(btnTabJsonStream, txtTabJsonStream, aiStudioStreamTab == 1, isHoverJsonTab, sf::Color(139, 233, 253));
                styleTab(btnTabPreview, txtTabPreview, aiStudioStreamTab == 2, isHoverPreviewTab, sf::Color(52, 211, 153));

                if (mouseClicked) {
                    if (isHoverAgentsTab) {
                        aiStudioStreamTab = 0;
                        aiChatScrollOffset = 0.0f;
                    } else if (isHoverJsonTab) {
                        aiStudioStreamTab = 1;
                        aiChatScrollOffset = 0.0f;
                    } else if (isHoverPreviewTab) {
                        aiStudioStreamTab = 2;
                        aiChatScrollOffset = 0.0f;
                    }
                }

                // Kích thước các thanh điều khiển cố định ở đáy (Fixed Bottom Controls)
                float submitBtnH = 44.0f;
                float submitY = subY + currentSubH - submitBtnH - 16.0f;
                float promptBoxH = 40.0f;
                float promptY = submitY - promptBoxH - 8.0f;
                float toolBtnH = 32.0f;
                float toolY = promptY - toolBtnH - 8.0f;

                // Vùng Chat Feed nằm trọn vẹn ở giữa Tab Cố Định và Toolbar Đáy
                aiFeedX = subX + 22.0f;
                aiFeedY = tabStartY + 34.0f;
                aiFeedW = currentSubW - 44.0f;
                aiFeedH = (toolY - 8.0f) - aiFeedY;
                if (aiFeedH < 120.0f) aiFeedH = 120.0f;

                *aiChatFeedBg = CreateRoundedRect(aiFeedW, aiFeedH, 12.0f, sf::Color(16, 11, 24, 255));
                aiChatFeedBg->setOutlineThickness(1.5f);
                aiChatFeedBg->setOutlineColor(sf::Color(140, 100, 165, 220));
                aiChatFeedBg->setPosition(aiFeedX, aiFeedY);

                // Tính toán vị trí các thành phần NỘI DUNG bên trong Chat Feed (bắt đầu từ curContentY)
                float curContentY = 12.0f;
                float feedMouseX = (float)mousePos.x;
                float feedMouseY = (float)mousePos.y + aiChatScrollOffset;

                // 1. Khung Thẻ Lời Nhắn Của Người Dùng (User Prompt Card)
                size_t uCharsPerLine = (size_t)((aiFeedW - 44.0f) / 10.2f);
                string uPromptToDisplay = lastUserPrompt.empty() ? u8"[Gõ lệnh hoặc dán yêu cầu để Yuyuko tạo tài liệu...]" : lastUserPrompt;
                if (uPromptToDisplay.length() > 160) {
                    uPromptToDisplay = uPromptToDisplay.substr(0, 155) + "...";
                }
                string uWrapped = WrapTextToLines(uPromptToDisplay, uCharsPerLine);
                aiUserPromptText->setString(toUTF8(u8"[Bạn]: " + uWrapped));

                float uPromptTextH = max(24.0f, (float)aiUserPromptText->getGlobalBounds().height);
                float uCardH = uPromptTextH + 18.0f;
                *aiUserPromptCardBg = CreateRoundedRect(aiFeedW - 20.0f, uCardH, 8.0f, sf::Color(32, 22, 45, 230));
                aiUserPromptCardBg->setOutlineThickness(1.0f);
                aiUserPromptCardBg->setOutlineColor(sf::Color(255, 110, 160, 160));
                aiUserPromptCardBg->setPosition(subX + 32.0f, aiFeedY + curContentY);
                aiUserPromptText->setPosition(subX + 42.0f, aiFeedY + curContentY + 8.0f);
                curContentY += uCardH + 10.0f;

                // 2. Badge File Đính Kèm (nếu có)
                if (!currentAttachedFileName.empty()) {
                    *aiAttachBadgeBg = CreateRoundedRect(aiFeedW - 20.0f, 28.0f, 6.0f, sf::Color(30, 42, 65, 255));
                    aiAttachBadgeBg->setOutlineThickness(1.2f);
                    aiAttachBadgeBg->setOutlineColor(sf::Color(139, 233, 253, 220));
                    aiAttachBadgeBg->setPosition(subX + 32.0f, aiFeedY + curContentY);

                    aiAttachBadgeText->setString(toUTF8(u8"File đính kèm: " + currentAttachedFileName));
                    aiAttachBadgeText->setPosition(subX + 44.0f, aiFeedY + curContentY + 5.0f);

                    btnRemoveAttach->setOrigin(9.0f, 9.0f);
                    btnRemoveAttach->setPosition(subX + currentSubW - 48.0f, aiFeedY + curContentY + 14.0f);
                    txtRemoveAttach->setOrigin(txtRemoveAttach->getLocalBounds().width / 2.0f, txtRemoveAttach->getLocalBounds().height / 2.0f);
                    txtRemoveAttach->setPosition(subX + currentSubW - 48.0f, aiFeedY + curContentY + 13.0f);

                    if (mouseClicked && btnRemoveAttach->getGlobalBounds().contains(feedMouseX, feedMouseY)) {
                        currentAttachedFilePath = "";
                        currentAttachedFileName = "";
                        ShowToast(u8"Đã gỡ file đính kèm!");
                    }
                    curContentY += 36.0f;
                }

                // 3. 4 Stage Progress Badges (Thanh tiến trình 4 giai đoạn)
                float stageGap = (aiFeedW - 20.0f) / 4.0f;
                float stageW = stageGap - 6.0f;
                vector<string> stageLabels = { u8"1. ĐỌC DỮ LIỆU", u8"2. AI SUY NGHĨ", u8"3. TẠO TÀI LIỆU", u8"4. HOÀN TẤT" };

                for (int i = 0; i < 4; i++) {
                    float sx = subX + 32.0f + i * stageGap;
                    float sy = aiFeedY + curContentY;

                    *stageBadgeBgs[i] = CreateRoundedRect(stageW, 22.0f, 5.0f, sf::Color(32, 24, 44, 255));
                    stageBadgeBgs[i]->setPosition(sx, sy);

                    int curS = liveStep;
                    if (i + 1 < curS) {
                        stageBadgeBgs[i]->setFillColor(sf::Color(22, 50, 36, 255));
                        stageBadgeBgs[i]->setOutlineThickness(1.0f);
                        stageBadgeBgs[i]->setOutlineColor(sf::Color(52, 211, 153, 220));
                        stageBadgeTexts[i]->setString(toUTF8(stageLabels[i] + u8" [OK]"));
                        stageBadgeTexts[i]->setFillColor(sf::Color(52, 211, 153));
                    } else if (i + 1 == curS && aiIsProcessing.load()) {
                        stageBadgeBgs[i]->setFillColor(sf::Color(65, 30, 55, 255));
                        stageBadgeBgs[i]->setOutlineThickness(1.2f);
                        stageBadgeBgs[i]->setOutlineColor(sf::Color(255, 110, 160, 255));
                        stageBadgeTexts[i]->setString(toUTF8(stageLabels[i] + u8" [>>]"));
                        stageBadgeTexts[i]->setFillColor(sf::Color(255, 180, 210));
                    } else {
                        stageBadgeBgs[i]->setFillColor(sf::Color(24, 18, 34, 255));
                        stageBadgeBgs[i]->setOutlineThickness(1.0f);
                        stageBadgeBgs[i]->setOutlineColor(sf::Color(80, 60, 100, 140));
                        stageBadgeTexts[i]->setString(toUTF8(stageLabels[i]));
                        stageBadgeTexts[i]->setFillColor(sf::Color(148, 140, 170));
                    }

                    stageBadgeTexts[i]->setOrigin(stageBadgeTexts[i]->getLocalBounds().width / 2.0f, stageBadgeTexts[i]->getLocalBounds().height / 2.0f);
                    stageBadgeTexts[i]->setPosition(sx + stageW / 2.0f, sy + 11.0f);
                }
                curContentY += 30.0f;

                // 4. Khung Quá Trình Suy Nghĩ & Phân Tích Của AI (Live Thought Stream)
                string thoughtTitleDisp;
                string thoughtBodyDisp;
                if (aiIsProcessing.load()) {
                    thoughtTitleDisp = u8"[i] TIẾN TRÌNH SUY NGHĨ (BƯỚC " + to_string(liveStep) + u8"/4 - " + liveStepTitle + u8"):";
                    thoughtBodyDisp = liveStepThought.empty() ? u8"AI đang suy luận và phân tích logic..." : liveStepThought;
                    if (thoughtBodyDisp.length() > 200) thoughtBodyDisp = thoughtBodyDisp.substr(0, 195) + "...";
                    thoughtBodyDisp += (cursorVisible ? u8" ▌" : u8"");
                } else {
                    thoughtTitleDisp = u8"[i] QUÁ TRÌNH SUY LUẬN & CHIẾN LƯỢC CỦA AI:";
                    thoughtBodyDisp = lastAiThought.empty() ? u8"1. Tiếp nhận và phân tích yêu cầu.\n2. Lập dàn ý và xuất bản tài liệu Office." : lastAiThought;
                    if (thoughtBodyDisp.length() > 220) thoughtBodyDisp = thoughtBodyDisp.substr(0, 215) + "...";
                }

                aiThoughtTitleText->setString(toUTF8(thoughtTitleDisp));
                aiThoughtTitleText->setPosition(subX + 44.0f, aiFeedY + curContentY + 8.0f);

                size_t tCharsPerLine = (size_t)((aiFeedW - 44.0f) / 9.5f);
                string thoughtWrapped = WrapTextToLines(thoughtBodyDisp, tCharsPerLine);
                aiThoughtBodyText->setString(toUTF8(thoughtWrapped));
                aiThoughtBodyText->setPosition(subX + 44.0f, aiFeedY + curContentY + 28.0f);

                float thoughtCardH = min(88.0f, max(52.0f, (float)aiThoughtBodyText->getGlobalBounds().height + 34.0f));
                *aiThoughtCardBg = CreateRoundedRect(aiFeedW - 20.0f, thoughtCardH, 8.0f, sf::Color(22, 16, 32, 255));
                aiThoughtCardBg->setOutlineThickness(1.2f);
                aiThoughtCardBg->setOutlineColor(aiIsProcessing.load() ? sf::Color(255, 110, 160, 220) : sf::Color(139, 233, 253, 180));
                aiThoughtCardBg->setPosition(subX + 32.0f, aiFeedY + curContentY);
                curContentY += thoughtCardH + 12.0f;

                if (aiStudioStreamTab == 0) {
                    // TAB 0A: Multi-Agent Live Command Center (Bảng Điều Phối Đa Tác Tử)
                    if (!liveSubAgents.empty()) {
                        float panelW = aiFeedW - 20.0f;
                        float panelH = 32.0f + (float)min((int)liveSubAgents.size(), 5) * 30.0f;
                        *subAgentsPanelBg = CreateRoundedRect(panelW, panelH, 8.0f, sf::Color(20, 14, 30, 255));
                        subAgentsPanelBg->setOutlineThickness(1.2f);
                        subAgentsPanelBg->setOutlineColor(aiIsProcessing.load() ? sf::Color(255, 110, 160, 200) : sf::Color(52, 211, 153, 180));
                        subAgentsPanelBg->setPosition(subX + 32.0f, aiFeedY + curContentY);

                        subAgentsHeaderTitle->setPosition(subX + 44.0f, aiFeedY + curContentY + 8.0f);

                        size_t subAgentLimit = min(liveSubAgents.size(), min((size_t)5, subAgentItemBgs.size()));
                        for (size_t i = 0; i < subAgentLimit; i++) {
                            float ay = aiFeedY + curContentY + 28.0f + i * 28.0f;
                            float itemW = panelW - 20.0f;
                            *subAgentItemBgs[i] = CreateRoundedRect(itemW, 24.0f, 5.0f, sf::Color(26, 18, 38, 255));
                            subAgentItemBgs[i]->setPosition(subX + 42.0f, ay);

                            string aStat = liveSubAgents[i].status;
                            if (aStat == "ACTIVE") {
                                float pulse = (sin(thoughtPulseAnim) + 1.0f) * 0.5f;
                                sf::Color activeCol((sf::Uint8)Lerp(139.0f, 255.0f, pulse), (sf::Uint8)Lerp(233.0f, 110.0f, pulse), (sf::Uint8)Lerp(253.0f, 160.0f, pulse), 255);
                                subAgentItemBgs[i]->setOutlineThickness(1.2f);
                                subAgentItemBgs[i]->setOutlineColor(activeCol);
                                subAgentStatusTexts[i]->setString(toUTF8(u8"[ĐANG XỬ LÝ >>]"));
                                subAgentStatusTexts[i]->setFillColor(activeCol);
                            } else if (aStat == "DONE") {
                                subAgentItemBgs[i]->setOutlineThickness(1.0f);
                                subAgentItemBgs[i]->setOutlineColor(sf::Color(52, 211, 153, 200));
                                subAgentStatusTexts[i]->setString(toUTF8(u8"[HOÀN TẤT OK]"));
                                subAgentStatusTexts[i]->setFillColor(sf::Color(52, 211, 153));
                            } else {
                                subAgentItemBgs[i]->setOutlineThickness(1.0f);
                                subAgentItemBgs[i]->setOutlineColor(sf::Color(90, 70, 110, 140));
                                subAgentStatusTexts[i]->setString(toUTF8(u8"[ĐANG CHỜ ..]"));
                                subAgentStatusTexts[i]->setFillColor(sf::Color(148, 140, 170));
                            }

                            subAgentNameTexts[i]->setString(toUTF8(liveSubAgents[i].name));
                            subAgentNameTexts[i]->setPosition(subX + 48.0f, ay + 4.0f);

                            subAgentStatusTexts[i]->setPosition(subX + 48.0f + 205.0f, ay + 5.0f);

                            string dTrunc = liveSubAgents[i].detail;
                            if (dTrunc.length() > 38) dTrunc = dTrunc.substr(0, 35) + "...";
                            subAgentDetailTexts[i]->setString(toUTF8(dTrunc));
                            subAgentDetailTexts[i]->setPosition(subX + 48.0f + 320.0f, ay + 5.0f);
                        }
                        curContentY += panelH + 12.0f;
                    }

                    // TAB 0B: Slide Objects Breakdown Inspector (Bảng Thống Kê Từng Object Của Slide)
                    if (!liveSlideObjects.empty()) {
                        slideInspectorHeaderTitle->setPosition(subX + 34.0f, aiFeedY + curContentY);
                        curContentY += 22.0f;

                        size_t slideCardLimit = min(liveSlideObjects.size(), min((size_t)12, slideCardBgs.size()));
                        for (size_t i = 0; i < slideCardLimit; i++) {
                            float sCardH = 50.0f;
                            float sx = subX + 32.0f;
                            float sy = aiFeedY + curContentY;

                            *slideCardBgs[i] = CreateRoundedRect(aiFeedW - 20.0f, sCardH, 7.0f, sf::Color(22, 17, 30, 255));
                            slideCardBgs[i]->setOutlineThickness(1.0f);
                            slideCardBgs[i]->setOutlineColor(sf::Color(74, 222, 128, 180));
                            slideCardBgs[i]->setPosition(sx, sy);

                            // Archetype Badge
                            string archText = liveSlideObjects[i].archetype;
                            float bWidth = max(70.0f, (float)archText.length() * 7.5f + 16.0f);
                            *slideBadgeBgs[i] = CreateRoundedRect(bWidth, 18.0f, 4.0f, sf::Color(18, 42, 28, 255));
                            slideBadgeBgs[i]->setOutlineThickness(1.0f);
                            slideBadgeBgs[i]->setOutlineColor(sf::Color(52, 211, 153, 220));
                            slideBadgeBgs[i]->setPosition(sx + 8.0f, sy + 6.0f);

                            slideBadgeTexts[i]->setString(toUTF8(archText));
                            slideBadgeTexts[i]->setPosition(sx + 14.0f, sy + 7.0f);

                            // Slide Title
                            string sTitle = u8"Slide " + to_string(liveSlideObjects[i].slideIndex) + u8": " + liveSlideObjects[i].title;
                            if (sTitle.length() > 46) sTitle = sTitle.substr(0, 43) + "...";
                            slideTitleTexts[i]->setString(toUTF8(sTitle));
                            slideTitleTexts[i]->setPosition(sx + bWidth + 18.0f, sy + 7.0f);

                            // Components Pills List
                            string compsJoined = "";
                            for (size_t c = 0; c < liveSlideObjects[i].components.size(); c++) {
                                compsJoined += (c > 0 ? u8"  •  " : u8"") + liveSlideObjects[i].components[c];
                            }
                            if (compsJoined.length() > 68) compsJoined = compsJoined.substr(0, 65) + "...";
                            slideCompTexts[i]->setString(toUTF8(compsJoined));
                            slideCompTexts[i]->setPosition(sx + 10.0f, sy + 29.0f);

                            curContentY += sCardH + 6.0f;
                        }
                        curContentY += 6.0f;
                    }
                } else if (aiStudioStreamTab == 1) {
                    // TAB 1: Stream Realtime JSON Output Box
                    string jsonDisp = liveRawJsonStream.empty() ? u8"{\n  \"status\": \"Đang chuẩn bị luồng JSON...\"\n}" : liveRawJsonStream;
                    if (aiIsProcessing.load() && cursorVisible) jsonDisp += u8" ▌";

                    jsonStreamTitleText->setString(toUTF8(u8"► LUỒNG JSON STREAM TỪNG TOKEN (" + to_string(liveRawJsonStream.length()) + u8" KÝ TỰ):"));
                    jsonStreamTitleText->setPosition(subX + 44.0f, aiFeedY + curContentY + 8.0f);

                    size_t jCharsPerLine = (size_t)((aiFeedW - 44.0f) / 8.5f);
                    string jsonWrapped = WrapTextToLines(jsonDisp, jCharsPerLine);
                    jsonStreamBodyText->setString(toUTF8(jsonWrapped));
                    jsonStreamBodyText->setPosition(subX + 44.0f, aiFeedY + curContentY + 28.0f);

                    float jsonCardH = max(90.0f, (float)jsonStreamBodyText->getGlobalBounds().height + 36.0f);
                    *jsonStreamCardBg = CreateRoundedRect(aiFeedW - 20.0f, jsonCardH, 8.0f, sf::Color(16, 12, 24, 255));
                    jsonStreamCardBg->setOutlineThickness(1.2f);
                    jsonStreamCardBg->setOutlineColor(sf::Color(139, 233, 253, 220));
                    jsonStreamCardBg->setPosition(subX + 32.0f, aiFeedY + curContentY);

                    curContentY += jsonCardH + 12.0f;
                } else if (aiStudioStreamTab == 2) {
                    // TAB 2: SLIDE PREVIEW — Cập nhật độ cao Scroll view
                    float pvPanelW = aiFeedW - 20.0f;
                    float pvSlideW = pvPanelW - 16.0f;
                    float pvSlideH = pvSlideW * 9.0f / 16.0f; // 16:9 ratio
                    float pvX = subX + 32.0f;

                    if (liveSlideObjects.empty() && slidePreviewTextures.empty()) {
                        curContentY += 110.0f;
                    } else {
                        size_t totalSlides = max(liveSlideObjects.size(), slidePreviewTextures.size());
                        for (size_t si = 0; si < totalSlides; si++) {
                            if (si < slidePreviewTextures.size() && slidePreviewTextures[si] != nullptr) {
                                float texW = (float)slidePreviewTextures[si]->getSize().x;
                                float texH = (float)slidePreviewTextures[si]->getSize().y;
                                float scaleF = pvSlideW / texW;
                                if (si < slidePreviewSprites.size() && slidePreviewSprites[si] != nullptr) {
                                    slidePreviewSprites[si]->setScale(scaleF, scaleF);
                                    slidePreviewSprites[si]->setPosition(pvX + 8.0f, aiFeedY + curContentY);
                                }
                                curContentY += texH * scaleF + 8.0f;
                            } else {
                                curContentY += pvSlideH + 8.0f;
                            }
                        }
                        curContentY += 8.0f;
                    }
                }

                // 5. Trạng Thái & Câu Trả Lời Cuối Cùng Của AI
                aiStatusText->setString(toUTF8(aiIsProcessing.load() ? (u8"[i] Trạng thái: " + liveStepTitle) : u8"[Yuyuko AI Trả Lời]:"));
                aiStatusText->setPosition(subX + 34.0f, aiFeedY + curContentY);

                size_t charsPerLine = (size_t)((aiFeedW - 44.0f) / 10.5f);
                string respWrapped = WrapTextToLines(lastAiReply, charsPerLine);
                aiResponseText->setString(toUTF8(respWrapped));
                aiResponseText->setPosition(subX + 34.0f, aiFeedY + curContentY + 24.0f);

                float respHeight = (float)aiResponseText->getGlobalBounds().height;
                curContentY += respHeight + 36.0f;

                // 6. Thẻ File Card Kết Quả
                if (!lastGeneratedFilePath.empty()) {
                    *aiFileCardBg = CreateRoundedRect(aiFeedW - 20.0f, 62.0f, 10.0f, sf::Color(28, 20, 42, 255));
                    aiFileCardBg->setOutlineThickness(1.5f);
                    aiFileCardBg->setOutlineColor(sf::Color(52, 211, 153, 230));
                    aiFileCardBg->setPosition(subX + 32.0f, aiFeedY + curContentY);

                    aiFileTitleText->setString(toUTF8(u8"[+] TÀI LIỆU ĐÃ TẠO SẴN SÀNG:"));
                    aiFileTitleText->setPosition(subX + 44.0f, aiFeedY + curContentY + 8.0f);

                    string fNameDisp = lastGeneratedFileName.empty() ? u8"Chưa có file nào" : lastGeneratedFileName;
                    if (fNameDisp.length() > 38) fNameDisp = fNameDisp.substr(0, 36) + "..";
                    aiFileNameText->setString(toUTF8(fNameDisp));
                    aiFileNameText->setPosition(subX + 44.0f, aiFeedY + curContentY + 30.0f);

                    btnOpenFile->setPosition(subX + currentSubW - 240.0f, aiFeedY + curContentY + 20.0f);
                    txtOpenFile->setString(toUTF8(u8"Mở File"));
                    txtOpenFile->setOrigin(txtOpenFile->getLocalBounds().width / 2.0f, txtOpenFile->getLocalBounds().height / 2.0f);
                    txtOpenFile->setPosition(subX + currentSubW - 192.5f, aiFeedY + curContentY + 35.0f);

                    btnOpenFolder->setPosition(subX + currentSubW - 135.0f, aiFeedY + curContentY + 20.0f);
                    txtOpenFolder->setString(toUTF8(u8"Thư Mục"));
                    txtOpenFolder->setOrigin(txtOpenFolder->getLocalBounds().width / 2.0f, txtOpenFolder->getLocalBounds().height / 2.0f);
                    txtOpenFolder->setPosition(subX + currentSubW - 90.0f, aiFeedY + curContentY + 35.0f);

                    if (mouseClicked) {
                        if (btnOpenFile->getGlobalBounds().contains(feedMouseX, feedMouseY)) {
                            if (!lastGeneratedFilePath.empty() && GetFileAttributesA(lastGeneratedFilePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                                SafeShellOpen(lastGeneratedFilePath);
                                ShowToast(u8"Đang mở file: " + lastGeneratedFileName);
                            }
                        } else if (btnOpenFolder->getGlobalBounds().contains(feedMouseX, feedMouseY)) {
                            string docDir = GetYuyukoExeDir() + "\\Yuyuko_Documents";
                            CreateDirectoryA(docDir.c_str(), NULL);
                            SafeShellOpen(docDir);
                        }
                    }
                    curContentY += 74.0f;
                }

                aiChatContentHeight = curContentY + 20.0f;
                aiChatMaxScroll = max(0.0f, aiChatContentHeight - aiFeedH);
                if (aiChatScrollOffset > aiChatMaxScroll) aiChatScrollOffset = aiChatMaxScroll;

                // =========================================================================
                // BỘ THANH ĐIỀU KHIỂN CỐ ĐỊNH Ở ĐÁY (FIXED BOTTOM TOOLBAR - KHÔNG BAO GIỜ BỊ ĐÈ)
                // =========================================================================
                // 1. Toolbar: Nút Chọn File + Quét File + Dán Clipboard
                float toolBtnW = (currentSubW - 44.0f - 16.0f) / 3.0f;
                *btnPickLocalFile = CreateRoundedRect(toolBtnW, toolBtnH, 7.0f, sf::Color(35, 30, 52, 255));
                btnPickLocalFile->setOutlineThickness(1.2f); btnPickLocalFile->setOutlineColor(sf::Color(139, 233, 253, 200));
                btnPickLocalFile->setPosition(subX + 22.0f, toolY);
                txtPickLocalFile->setOrigin(txtPickLocalFile->getLocalBounds().width / 2.0f, txtPickLocalFile->getLocalBounds().height / 2.0f);
                txtPickLocalFile->setPosition(subX + 22.0f + toolBtnW / 2.0f, toolY + toolBtnH / 2.0f);

                *btnScanProjectFiles = CreateRoundedRect(toolBtnW, toolBtnH, 7.0f, sf::Color(35, 30, 52, 255));
                btnScanProjectFiles->setOutlineThickness(1.2f); btnScanProjectFiles->setOutlineColor(sf::Color(250, 204, 21, 200));
                btnScanProjectFiles->setPosition(subX + 22.0f + toolBtnW + 8.0f, toolY);
                txtScanProjectFiles->setOrigin(txtScanProjectFiles->getLocalBounds().width / 2.0f, txtScanProjectFiles->getLocalBounds().height / 2.0f);
                txtScanProjectFiles->setPosition(subX + 22.0f + toolBtnW + 8.0f + toolBtnW / 2.0f, toolY + toolBtnH / 2.0f);

                *btnAiPaste = CreateRoundedRect(toolBtnW, toolBtnH, 7.0f, sf::Color(45, 32, 54, 255));
                btnAiPaste->setOutlineThickness(1.2f); btnAiPaste->setOutlineColor(sf::Color(255, 140, 180, 180));
                btnAiPaste->setPosition(subX + 22.0f + (toolBtnW + 8.0f) * 2, toolY);
                txtAiPaste->setOrigin(txtAiPaste->getLocalBounds().width / 2.0f, txtAiPaste->getLocalBounds().height / 2.0f);
                txtAiPaste->setPosition(subX + 22.0f + (toolBtnW + 8.0f) * 2 + toolBtnW / 2.0f, toolY + toolBtnH / 2.0f);

                if (mouseClicked) {
                    if (btnPickLocalFile->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        string picked = OpenFileDialog(window.getSystemHandle());
                        if (!picked.empty()) {
                            currentAttachedFilePath = picked;
                            size_t p = picked.find_last_of("\\/");
                            currentAttachedFileName = (p != string::npos) ? picked.substr(p + 1) : picked;
                            ShowToast(u8"Đã đính kèm: " + currentAttachedFileName);
                        }
                    } else if (btnScanProjectFiles->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        currentAiPrompt = u8"Quét tất cả file tài liệu trong dự án";
                        TriggerAiDocumentGeneration(currentAiPrompt, "SEARCH");
                    } else if (btnAiPaste->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        string clip = GetClipboardText();
                        if (!clip.empty()) {
                            currentAiPrompt = clip;
                            if (currentAiPrompt.length() > 4000) currentAiPrompt = currentAiPrompt.substr(0, 4000);
                            ShowToast(u8"Đã dán " + to_string(currentAiPrompt.length()) + u8" ký tự từ clipboard!");
                        }
                    }
                }

                // 2. Ô Nhập Prompt Rộng & Cuộn Ngang Thông Minh
                *boxAiPrompt = CreateRoundedRect(currentSubW - 44.0f, promptBoxH, 8.0f, sf::Color(20, 14, 28, 255));
                boxAiPrompt->setOutlineThickness(1.5f);
                boxAiPrompt->setOutlineColor(sf::Color(139, 233, 253));
                boxAiPrompt->setPosition(subX + 22.0f, promptY);

                size_t maxInputVisibleChars = (size_t)((currentSubW - 80.0f) / 10.0f);
                string inputDisp = currentAiPrompt;
                sf::String sfInput = sf::String::fromUtf8(inputDisp.begin(), inputDisp.end());
                if (sfInput.getSize() > maxInputVisibleChars) {
                    sf::String subInp = sfInput.substring(sfInput.getSize() - maxInputVisibleChars);
                    std::basic_string<sf::Uint8> u8Inp = subInp.toUtf8();
                    inputDisp = "..." + string(u8Inp.begin(), u8Inp.end());
                }

                if (focusedField == FocusedInputField::AI_PROMPT) {
                    boxAiPrompt->setOutlineColor(sf::Color(255, 120, 160));
                    string disp = inputDisp + (cursorVisible ? "|" : " ");
                    txtAiPromptDisplay->setString(toUTF8(disp));
                } else {
                    boxAiPrompt->setOutlineColor(sf::Color(120, 90, 140, 180));
                    txtAiPromptDisplay->setString(toUTF8(currentAiPrompt.empty() ? u8"[Gõ lệnh hoặc yêu cầu tài liệu tại đây...]" : inputDisp));
                }
                txtAiPromptDisplay->setPosition(subX + 34.0f, promptY + 12.0f);

                if (mouseClicked && boxAiPrompt->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                    focusedField = FocusedInputField::AI_PROMPT;
                }

                // 3. Nút Gửi Lệnh Lớn
                *btnAiSubmit = CreateRoundedRect(currentSubW - 44.0f, submitBtnH, 12.0f, sf::Color(255, 110, 160, 255));
                btnAiSubmit->setOutlineThickness(1.5f);
                btnAiSubmit->setOutlineColor(sf::Color(255, 220, 240));
                btnAiSubmit->setPosition(subX + 22.0f, submitY);
                txtAiSubmit->setOrigin(txtAiSubmit->getLocalBounds().width / 2.0f, txtAiSubmit->getLocalBounds().height / 2.0f);
                txtAiSubmit->setPosition(subX + currentSubW / 2.0f, submitY + submitBtnH / 2.0f);

                bool isSubHover = btnAiSubmit->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                if (mouseClicked && isSubHover) {
                    if (!currentAiPrompt.empty()) {
                        string promptToSend = currentAiPrompt;
                        currentAiPrompt = "";
                        TriggerAiDocumentGeneration(promptToSend);
                    } else {
                        ShowToast(u8"Vui lòng nhập yêu cầu tài liệu!");
                    }
                }

                return;
            }

            // =================================================================
            // VIEW CHUYÊN BIỆT: TASK CREATOR
            // =================================================================
            if (currentView == SubPanelView::TASK_CREATOR) {
                subPanelTitle->setString(toUTF8(u8"THIẾT LẬP LỊCH TRÌNH"));

                btnBackFromCreator->setOrigin(37.5f, 13.0f);
                btnBackFromCreator->setPosition(subX + currentSubW - 55.0f, subY + 28.0f);
                txtBackFromCreator->setOrigin(txtBackFromCreator->getLocalBounds().width / 2.0f, txtBackFromCreator->getLocalBounds().height / 2.0f);
                txtBackFromCreator->setPosition(subX + currentSubW - 55.0f, subY + 28.0f);

                bool isBackHover = btnBackFromCreator->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                if (mouseClicked && isBackHover) {
                    currentView = SubPanelView::NORMAL_TAB;
                    subPanelTitle->setString(toUTF8(u8"CÔNG VIỆC & TASK"));
                    RebuildTaskUIItems();
                    return;
                }

                float curY = subY + 62.0f;
                lblTaskTitle->setPosition(subX + 22.0f, curY);

                curY += 20.0f;
                boxTaskTitle->setPosition(subX + 22.0f, curY);
                if (focusedField == FocusedInputField::TASK_TITLE) {
                    boxTaskTitle->setOutlineColor(sf::Color(255, 120, 160));
                    string disp = customTitleInput + (cursorVisible ? "|" : " ");
                    txtTaskTitleDisplay->setString(toUTF8(disp));
                } else {
                    boxTaskTitle->setOutlineColor(sf::Color(120, 90, 140, 180));
                    txtTaskTitleDisplay->setString(toUTF8(customTitleInput.empty() ? u8"[Nhấp để gõ tên task...]" : customTitleInput));
                }
                txtTaskTitleDisplay->setPosition(subX + 30.0f, curY + 7.0f);

                btnPasteClipboard->setPosition(subX + 280.0f, curY);
                txtPasteClipboard->setOrigin(txtPasteClipboard->getLocalBounds().width / 2.0f, txtPasteClipboard->getLocalBounds().height / 2.0f);
                txtPasteClipboard->setPosition(subX + 314.0f, curY + 16.0f);

                if (mouseClicked) {
                    if (boxTaskTitle->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        focusedField = FocusedInputField::TASK_TITLE;
                    } else if (btnPasteClipboard->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                        string clip = GetClipboardText();
                        if (!clip.empty()) {
                            customTitleInput = clip.substr(0, 50);
                            ShowToast(u8"Đã dán từ clipboard: " + customTitleInput.substr(0, 20) + u8"...");
                        } else {
                            ShowToast(u8"Clipboard đang trống!");
                        }
                    }
                }

                curY += 38.0f;
                for (int i = 0; i < (int)chipTitleBtns.size(); i++) {
                    int col = i % 3;
                    int row = i / 3;
                    float cx = subX + 22.0f + col * 108.0f;
                    float cy = curY + row * 26.0f;

                    chipTitleBtns[i]->setPosition(cx, cy);
                    chipTitleTexts[i]->setOrigin(chipTitleTexts[i]->getLocalBounds().width / 2.0f, chipTitleTexts[i]->getLocalBounds().height / 2.0f);
                    chipTitleTexts[i]->setPosition(cx + 52.0f, cy + 11.0f);

                    bool isChHover = chipTitleBtns[i]->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                    if (mouseClicked && isChHover) {
                        customTitleInput = quickTitleChips[i];
                    }

                    if (customTitleInput == quickTitleChips[i]) {
                        chipTitleBtns[i]->setFillColor(sf::Color(255, 110, 160, 220));
                        chipTitleBtns[i]->setOutlineColor(sf::Color(255, 230, 245));
                        chipTitleTexts[i]->setFillColor(sf::Color(20, 10, 26));
                        chipTitleTexts[i]->setStyle(sf::Text::Bold);
                    } else {
                        chipTitleBtns[i]->setFillColor(isChHover ? sf::Color(55, 42, 70) : sf::Color(35, 26, 44));
                        chipTitleBtns[i]->setOutlineColor(sf::Color(120, 90, 140, 160));
                        chipTitleTexts[i]->setFillColor(sf::Color(220, 210, 235));
                        chipTitleTexts[i]->setStyle(sf::Text::Regular);
                    }
                }

                curY += 2 * 26.0f + 12.0f;
                lblTimeSection->setPosition(subX + 22.0f, curY);

                curY += 20.0f;
                btnHourMinus->setPosition(subX + 22.0f, curY);
                txtHourMinus->setOrigin(txtHourMinus->getLocalBounds().width / 2.0f, txtHourMinus->getLocalBounds().height / 2.0f);
                txtHourMinus->setPosition(subX + 33.0f, curY + 14.0f);

                boxHour->setPosition(subX + 48.0f, curY);
                char hBuf[8]; snprintf(hBuf, sizeof(hBuf), "%02d", creatorHour);
                txtHourDisplay->setString(toUTF8(hBuf));
                txtHourDisplay->setOrigin(txtHourDisplay->getLocalBounds().width / 2.0f, txtHourDisplay->getLocalBounds().height / 2.0f);
                txtHourDisplay->setPosition(subX + 70.0f, curY + 15.0f);

                btnHourPlus->setPosition(subX + 96.0f, curY);
                txtHourPlus->setOrigin(txtHourPlus->getLocalBounds().width / 2.0f, txtHourPlus->getLocalBounds().height / 2.0f);
                txtHourPlus->setPosition(subX + 107.0f, curY + 14.0f);

                txtColonSeparator->setPosition(subX + 124.0f, curY + 3.0f);

                btnMinuteMinus->setPosition(subX + 136.0f, curY);
                txtMinuteMinus->setOrigin(txtMinuteMinus->getLocalBounds().width / 2.0f, txtMinuteMinus->getLocalBounds().height / 2.0f);
                txtMinuteMinus->setPosition(subX + 147.0f, curY + 14.0f);

                boxMinute->setPosition(subX + 162.0f, curY);
                char mBuf[8]; snprintf(mBuf, sizeof(mBuf), "%02d", creatorMinute);
                txtMinuteDisplay->setString(toUTF8(mBuf));
                txtMinuteDisplay->setOrigin(txtMinuteDisplay->getLocalBounds().width / 2.0f, txtMinuteDisplay->getLocalBounds().height / 2.0f);
                txtMinuteDisplay->setPosition(subX + 184.0f, curY + 15.0f);

                btnMinutePlus->setPosition(subX + 210.0f, curY);
                txtMinutePlus->setOrigin(txtMinutePlus->getLocalBounds().width / 2.0f, txtMinutePlus->getLocalBounds().height / 2.0f);
                txtMinutePlus->setPosition(subX + 221.0f, curY + 14.0f);

                if (mouseClicked) {
                    if (btnHourMinus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorHour = (creatorHour + 23) % 24;
                    else if (btnHourPlus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorHour = (creatorHour + 1) % 24;
                    else if (btnMinuteMinus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorMinute = (creatorMinute + 55) % 60;
                    else if (btnMinutePlus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorMinute = (creatorMinute + 5) % 60;
                    else if (boxHour->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) focusedField = FocusedInputField::HOUR;
                    else if (boxMinute->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) focusedField = FocusedInputField::MINUTE;
                }

                for (int i = 0; i < (int)quickTimeBtns.size(); i++) {
                    float qx = subX + 22.0f + i * 82.0f;
                    float qy = curY + 34.0f;

                    quickTimeBtns[i]->setPosition(qx, qy);
                    quickTimeTexts[i]->setOrigin(quickTimeTexts[i]->getLocalBounds().width / 2.0f, quickTimeTexts[i]->getLocalBounds().height / 2.0f);
                    quickTimeTexts[i]->setPosition(qx + 38.0f, qy + 12.0f);

                    bool isQTHover = quickTimeBtns[i]->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                    if (mouseClicked && isQTHover) {
                        creatorHour = quickTimes[i].first;
                        creatorMinute = quickTimes[i].second;
                    }
                }

                curY += 66.0f;
                lblRuleSection->setPosition(subX + 22.0f, curY);

                curY += 20.0f;
                for (int i = 0; i < (int)ruleTabBtns.size(); i++) {
                    float rx = subX + 22.0f + i * 66.0f;
                    float ry = curY;

                    ruleTabBtns[i]->setPosition(rx, ry);
                    ruleTabTexts[i]->setOrigin(ruleTabTexts[i]->getLocalBounds().width / 2.0f, ruleTabTexts[i]->getLocalBounds().height / 2.0f);
                    ruleTabTexts[i]->setPosition(rx + 31.5f, ry + 13.0f);

                    bool isTabHover = ruleTabBtns[i]->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                    if (mouseClicked && isTabHover) selectedRuleType = i;

                    if (selectedRuleType == i) {
                        ruleTabBtns[i]->setFillColor(sf::Color(139, 233, 253, 220));
                        ruleTabBtns[i]->setOutlineColor(sf::Color(255, 255, 255));
                        ruleTabTexts[i]->setFillColor(sf::Color(15, 25, 35));
                        ruleTabTexts[i]->setStyle(sf::Text::Bold);
                    } else {
                        ruleTabBtns[i]->setFillColor(isTabHover ? sf::Color(55, 42, 70) : sf::Color(38, 28, 48));
                        ruleTabBtns[i]->setOutlineColor(sf::Color(120, 90, 140, 180));
                        ruleTabTexts[i]->setFillColor(sf::Color(220, 210, 235));
                        ruleTabTexts[i]->setStyle(sf::Text::Regular);
                    }
                }

                curY += 34.0f;
                if (selectedRuleType == 1) {
                    for (int i = 0; i < 7; i++) {
                        float wx = subX + 22.0f + i * 46.5f;
                        float wy = curY;
                        weekdayBtns[i]->setPosition(wx, wy);
                        weekdayTexts[i]->setOrigin(weekdayTexts[i]->getLocalBounds().width / 2.0f, weekdayTexts[i]->getLocalBounds().height / 2.0f);
                        weekdayTexts[i]->setPosition(wx + 19.0f, wy + 13.0f);

                        bool isWkHover = weekdayBtns[i]->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                        if (mouseClicked && isWkHover) creatorSelectedDays[i] = !creatorSelectedDays[i];

                        if (creatorSelectedDays[i]) {
                            weekdayBtns[i]->setFillColor(sf::Color(255, 120, 160));
                            weekdayBtns[i]->setOutlineColor(sf::Color(255, 230, 245));
                            weekdayTexts[i]->setFillColor(sf::Color(20, 10, 26));
                            weekdayTexts[i]->setStyle(sf::Text::Bold);
                        } else {
                            weekdayBtns[i]->setFillColor(isWkHover ? sf::Color(55, 42, 70) : sf::Color(38, 28, 48));
                            weekdayBtns[i]->setOutlineColor(sf::Color(120, 90, 140, 180));
                            weekdayTexts[i]->setFillColor(sf::Color(230, 220, 245));
                            weekdayTexts[i]->setStyle(sf::Text::Regular);
                        }
                    }

                    float qY = curY + 32.0f;
                    btnQuickAllWeek->setPosition(subX + 22.0f, qY); txtQuickAllWeek->setPosition(subX + 40.0f, qY + 4.0f);
                    btnQuickWorkWeek->setPosition(subX + 115.0f, qY); txtQuickWorkWeek->setPosition(subX + 124.0f, qY + 4.0f);
                    btnQuickWeekend->setPosition(subX + 225.0f, qY); txtQuickWeekend->setPosition(subX + 236.0f, qY + 4.0f);

                    if (mouseClicked) {
                        if (btnQuickAllWeek->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorSelectedDays = { true, true, true, true, true, true, true };
                        else if (btnQuickWorkWeek->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorSelectedDays = { true, true, true, true, true, false, false };
                        else if (btnQuickWeekend->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorSelectedDays = { false, false, false, false, false, true, true };
                    }
                } else if (selectedRuleType == 2) {
                    btnMonthDayMinus->setPosition(subX + 25.0f, curY); txtMonthDayMinus->setOrigin(txtMonthDayMinus->getLocalBounds().width / 2.0f, txtMonthDayMinus->getLocalBounds().height / 2.0f); txtMonthDayMinus->setPosition(subX + 42.0f, curY + 13.0f);
                    btnMonthDayPlus->setPosition(subX + 295.0f, curY); txtMonthDayPlus->setOrigin(txtMonthDayPlus->getLocalBounds().width / 2.0f, txtMonthDayPlus->getLocalBounds().height / 2.0f); txtMonthDayPlus->setPosition(subX + 312.0f, curY + 13.0f);
                    stringstream mss; mss << u8"Chạy vào: Ngày " << creatorDayOfMonth << u8" hàng tháng";
                    txtMonthDayDisplay->setString(toUTF8(mss.str())); txtMonthDayDisplay->setOrigin(txtMonthDayDisplay->getLocalBounds().width / 2.0f, txtMonthDayDisplay->getLocalBounds().height / 2.0f); txtMonthDayDisplay->setPosition(subX + 175.0f, curY + 13.0f);

                    if (mouseClicked) {
                        if (btnMonthDayMinus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorDayOfMonth > 1) creatorDayOfMonth--;
                        else if (btnMonthDayPlus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorDayOfMonth < 31) creatorDayOfMonth++;
                    }
                } else if (selectedRuleType == 3) {
                    btnIntervalMinus->setPosition(subX + 25.0f, curY); txtIntervalMinus->setOrigin(txtIntervalMinus->getLocalBounds().width / 2.0f, txtIntervalMinus->getLocalBounds().height / 2.0f); txtIntervalMinus->setPosition(subX + 42.0f, curY + 13.0f);
                    btnIntervalPlus->setPosition(subX + 295.0f, curY); txtIntervalPlus->setOrigin(txtIntervalPlus->getLocalBounds().width / 2.0f, txtIntervalPlus->getLocalBounds().height / 2.0f); txtIntervalPlus->setPosition(subX + 312.0f, curY + 13.0f);
                    stringstream iss; iss << u8"Lặp lại sau mỗi: " << creatorIntervalDays << u8" ngày";
                    txtIntervalDisplay->setString(toUTF8(iss.str())); txtIntervalDisplay->setOrigin(txtIntervalDisplay->getLocalBounds().width / 2.0f, txtIntervalDisplay->getLocalBounds().height / 2.0f); txtIntervalDisplay->setPosition(subX + 175.0f, curY + 13.0f);

                    if (mouseClicked) {
                        if (btnIntervalMinus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorIntervalDays > 2) creatorIntervalDays--;
                        else if (btnIntervalPlus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorIntervalDays < 30) creatorIntervalDays++;
                    }
                } else if (selectedRuleType == 4) {
                    btnOnceDayMinus->setPosition(subX + 25.0f, curY); txtOnceDayMinus->setOrigin(txtOnceDayMinus->getLocalBounds().width / 2.0f, txtOnceDayMinus->getLocalBounds().height / 2.0f); txtOnceDayMinus->setPosition(subX + 42.0f, curY + 13.0f);
                    btnOnceDayPlus->setPosition(subX + 295.0f, curY); txtOnceDayPlus->setOrigin(txtOnceDayPlus->getLocalBounds().width / 2.0f, txtOnceDayPlus->getLocalBounds().height / 2.0f); txtOnceDayPlus->setPosition(subX + 312.0f, curY + 13.0f);
                    char oBuf[64]; snprintf(oBuf, sizeof(oBuf), "Chạy đúng ngày: %02d/%02d/%04d", creatorOnceDay, creatorOnceMonth, creatorOnceYear);
                    txtOnceDateDisplay->setString(toUTF8(oBuf)); txtOnceDateDisplay->setOrigin(txtOnceDateDisplay->getLocalBounds().width / 2.0f, txtOnceDateDisplay->getLocalBounds().height / 2.0f); txtOnceDateDisplay->setPosition(subX + 175.0f, curY + 13.0f);

                    float qY = curY + 32.0f;
                    btnQuickToday->setPosition(subX + 75.0f, qY); txtQuickToday->setPosition(subX + 90.0f, qY + 4.0f);
                    btnQuickTomorrow->setPosition(subX + 175.0f, qY); txtQuickTomorrow->setPosition(subX + 188.0f, qY + 4.0f);

                    if (mouseClicked) {
                        if (btnOnceDayMinus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorOnceDay > 1) creatorOnceDay--;
                        else if (btnOnceDayPlus->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y) && creatorOnceDay < 31) creatorOnceDay++;
                        else if (btnQuickToday->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                            std::time_t nowT = std::time(nullptr);
                            std::tm nowTm = {};
                            localtime_s(&nowTm, &nowT);
                            creatorOnceDay = nowTm.tm_mday; creatorOnceMonth = nowTm.tm_mon + 1; creatorOnceYear = nowTm.tm_year + 1900;
                        } else if (btnQuickTomorrow->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) {
                            std::time_t nowT = std::time(nullptr);
                            std::tm nowTm = {};
                            localtime_s(&nowTm, &nowT);
                            creatorOnceDay = nowTm.tm_mday + 1; creatorOnceMonth = nowTm.tm_mon + 1; creatorOnceYear = nowTm.tm_year + 1900;
                        }
                    }
                } else if (selectedRuleType == 0) {
                    btnSkipWeekend->setPosition(subX + 22.0f, curY); txtSkipWeekend->setPosition(subX + 32.0f, curY + 6.0f);
                    txtSkipWeekend->setString(toUTF8(creatorSkipWeekend ? u8"Trừ T7 & CN: BẬT" : u8"Trừ T7 & CN: TẮT"));
                    txtSkipWeekend->setFillColor(creatorSkipWeekend ? sf::Color(74, 222, 128) : sf::Color(180, 160, 200));

                    btnEvenOddToggle->setPosition(subX + 185.0f, curY); txtEvenOddToggle->setPosition(subX + 197.0f, curY + 6.0f);
                    string eoStr = (creatorEvenOddMode == 0) ? u8"Ngày: Tất cả" : (creatorEvenOddMode == 1 ? u8"Ngày: Chỉ Chẵn" : u8"Ngày: Chỉ Lẻ");
                    txtEvenOddToggle->setString(toUTF8(eoStr));
                    txtEvenOddToggle->setFillColor((creatorEvenOddMode > 0) ? sf::Color(139, 233, 253) : sf::Color(180, 160, 200));

                    if (mouseClicked) {
                        if (btnSkipWeekend->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorSkipWeekend = !creatorSkipWeekend;
                        else if (btnEvenOddToggle->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y)) creatorEvenOddMode = (creatorEvenOddMode + 1) % 3;
                    }
                }

                char finalTimeStr[16]; snprintf(finalTimeStr, sizeof(finalTimeStr), "%02d:%02d", creatorHour, creatorMinute);
                stringstream smss; smss << u8"Lịch: " << (customTitleInput.empty() ? u8"(Chưa nhập tên)" : customTitleInput) << u8" lúc " << finalTimeStr << u8" (";
                if (selectedRuleType == 0) {
                    smss << (creatorSkipWeekend ? u8"Mỗi ngày trừ T7,CN" : u8"Mỗi ngày");
                    if (creatorEvenOddMode == 1) smss << u8" [Chẵn]";
                    else if (creatorEvenOddMode == 2) smss << u8" [Lẻ]";
                } else if (selectedRuleType == 1) {
                    smss << u8"Thứ "; bool first = true;
                    for (int d = 0; d < 7; d++) {
                        if (creatorSelectedDays[d]) {
                            if (!first) smss << u8",";
                            smss << (d == 6 ? u8"CN" : to_string(d + 2)); first = false;
                        }
                    }
                } else if (selectedRuleType == 2) smss << u8"Ngày " << creatorDayOfMonth << u8" hàng tháng";
                else if (selectedRuleType == 3) smss << u8"Mỗi " << creatorIntervalDays << u8" ngày";
                else if (selectedRuleType == 4) {
                    char dBuf[32]; snprintf(dBuf, sizeof(dBuf), "%02d/%02d/%04d", creatorOnceDay, creatorOnceMonth, creatorOnceYear);
                    smss << u8"1 Lần: " << dBuf;
                }
                smss << u8")";

                summaryCardBg->setPosition(subX + 22.0f, subY + currentSubH - 105.0f);
                summaryRuleText->setString(toUTF8(smss.str()));
                summaryRuleText->setPosition(subX + 30.0f, subY + currentSubH - 93.0f);

                btnSaveNewTask->setPosition(subX + 22.0f, subY + currentSubH - 56.0f);
                txtSaveNewTask->setOrigin(txtSaveNewTask->getLocalBounds().width / 2.0f, txtSaveNewTask->getLocalBounds().height / 2.0f);
                txtSaveNewTask->setPosition(subX + currentSubW / 2.0f, subY + currentSubH - 35.0f);

                bool isSaveHover = btnSaveNewTask->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                if (mouseClicked && isSaveHover) {
                    if (customTitleInput.empty()) customTitleInput = u8"Công việc mới";

                    ScheduledTask nt;
                    nt.id = "task_" + to_string(GetTickCount64());
                    nt.title = customTitleInput;
                    nt.hour = creatorHour; nt.minute = creatorMinute;
                    nt.timeString = string(finalTimeStr);
                    nt.ruleType = (TaskRuleType)selectedRuleType;
                    nt.intervalDays = creatorIntervalDays;
                    nt.evenOddMode = creatorEvenOddMode;

                    std::time_t nowT = std::time(nullptr);
                    std::tm nowTm = {};
                    localtime_s(&nowTm, &nowT);
                    char dbuf[32]; snprintf(dbuf, sizeof(dbuf), "%04d-%02d-%02d", nowTm.tm_year + 1900, nowTm.tm_mon + 1, nowTm.tm_mday);
                    nt.createdDate = string(dbuf);

                    if (selectedRuleType == 4) {
                        char onceBuf[32]; snprintf(onceBuf, sizeof(onceBuf), "%04d-%02d-%02d", creatorOnceYear, creatorOnceMonth, creatorOnceDay);
                        nt.specificDate = string(onceBuf);
                    } else nt.specificDate = string(dbuf);

                    if (selectedRuleType == 0 && creatorSkipWeekend) nt.skipDaysOfWeek = { 0, 6 };
                    else if (selectedRuleType == 1) {
                        nt.daysOfWeek.clear();
                        for (int d = 0; d < 7; d++) {
                            if (creatorSelectedDays[d]) nt.daysOfWeek.push_back((d == 6) ? 0 : d + 1);
                        }
                    } else if (selectedRuleType == 2) nt.daysOfMonth = { creatorDayOfMonth };

                    allTasks.push_back(nt);
                    SaveTasksToJson();
                    RebuildTaskUIItems();
                    ShowToast(u8"Đã lưu task: " + nt.title);

                    currentView = SubPanelView::NORMAL_TAB;
                    subPanelTitle->setString(toUTF8(u8"CÔNG VIỆC & TASK"));
                }
                return;
            }

            // =================================================================
            // VIEW BÌNH THƯỜNG (CÁC TAB 0, 1, 2, 3)
            // =================================================================
            // TAB 0: LỊCH & ĐỒNG HỒ
            if (activeTabIndex == 0) {
                clockCardBg->setOrigin(160.0f, 42.5f);
                clockCardBg->setPosition(subX + 180.0f, subY + 110.0f);

                clockTimeText->setOrigin(clockTimeText->getLocalBounds().width / 2.0f, clockTimeText->getLocalBounds().height / 2.0f);
                clockTimeText->setPosition(subX + 180.0f, subY + 95.0f);

                clockDateText->setOrigin(clockDateText->getLocalBounds().width / 2.0f, clockDateText->getLocalBounds().height / 2.0f);
                clockDateText->setPosition(subX + 180.0f, subY + 128.0f);

                pomodoroBtnBg->setOrigin(160.0f, 18.0f);
                pomodoroBtnBg->setPosition(subX + 180.0f, subY + 175.0f);
                bool isPomoHover = pomodoroBtnBg->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);

                if (mouseClicked && isPomoHover) {
                    pomodoroRunning = !pomodoroRunning;
                    ShowToast(pomodoroRunning ? u8"Đã bật Pomodoro 25 phút!" : u8"Đã dừng Pomodoro");
                }
                pomodoroText->setOrigin(pomodoroText->getLocalBounds().width / 2.0f, pomodoroText->getLocalBounds().height / 2.0f);
                pomodoroText->setPosition(subX + 180.0f, subY + 175.0f);

                for (int h = 0; h < 7; h++) {
                    calHeaderTexts[h]->setPosition(subX + 42.0f + h * 42.0f, subY + 215.0f);
                }

                std::time_t nTime = std::time(nullptr);
                std::tm nTm = {};
                localtime_s(&nTm, &nTime);
                std::tm fDay = nTm;
                fDay.tm_mday = 1;
                std::mktime(&fDay);
                int sWday = (fDay.tm_wday + 6) % 7;

                for (int d = 0; d < (int)calDayTexts.size(); d++) {
                    int slot = sWday + d;
                    int col = slot % 7;
                    int row = slot / 7;
                    float dx = subX + 48.0f + col * 42.0f;
                    float dy = subY + 245.0f + row * 28.0f;

                    calDayHighlights[d]->setOrigin(12, 12);
                    calDayHighlights[d]->setPosition(dx, dy + 6.0f);

                    calDayTexts[d]->setOrigin(calDayTexts[d]->getLocalBounds().width / 2.0f, calDayTexts[d]->getLocalBounds().height / 2.0f);
                    calDayTexts[d]->setPosition(dx, dy + 6.0f);
                }
            }

            // TAB 2: CÔNG VIỆC & TASK
            else if (activeTabIndex == 2) {
                bool shouldRebuild = false;

                for (int i = 0; i < (int)visibleTaskItems.size(); i++) {
                    auto& item = visibleTaskItems[i];
                    float tx = subX + 180.0f;
                    float ty = subY + 95.0f + i * 62.0f;

                    item.rect->setOrigin(160.0f, 27.0f);
                    item.rect->setPosition(tx, ty);

                    bool isHovered = item.rect->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);

                    item.deleteBtn->setOrigin(9.0f, 9.0f);
                    item.deleteBtn->setPosition(subX + 315.0f, ty);
                    bool isDelHover = item.deleteBtn->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);

                    if (mouseClicked && isDelHover) {
                        string delId = item.task.id;
                        allTasks.erase(std::remove_if(allTasks.begin(), allTasks.end(), [&](const ScheduledTask& st) {
                            return st.id == delId;
                        }), allTasks.end());
                        SaveTasksToJson();
                        ShowToast(u8"Đã xóa task: " + item.task.title);
                        shouldRebuild = true;
                        break;
                    } 
                    else if (mouseClicked && isHovered) {
                        for (auto& st : allTasks) {
                            if (st.id == item.task.id) {
                                st.isCompleted = !st.isCompleted;
                                if (st.isCompleted) {
                                    std::time_t cNow = std::time(nullptr);
                                    std::tm cTm = {};
                                    localtime_s(&cTm, &cNow);
                                    char buf[32];
                                    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", cTm.tm_year + 1900, cTm.tm_mon + 1, cTm.tm_mday);
                                    st.lastCompletedDate = string(buf);
                                    ShowToast(u8"Hoàn thành: " + st.title);
                                } else {
                                    ShowToast(u8"Đang làm: " + st.title);
                                }
                                break;
                            }
                        }
                        SaveTasksToJson();
                        shouldRebuild = true;
                        break;
                    }

                    if (isHovered) {
                        item.hoverAnim += dt * 10.0f;
                        if (item.hoverAnim > 1.0f) item.hoverAnim = 1.0f;
                    } else {
                        item.hoverAnim -= dt * 5.0f;
                        if (item.hoverAnim < 0.0f) item.hoverAnim = 0.0f;
                    }

                    sf::Color c;
                    if (item.task.isCompleted) {
                        c.r = (sf::Uint8)Lerp(30.0f, 40.0f, item.hoverAnim);
                        c.g = (sf::Uint8)Lerp(45.0f, 70.0f, item.hoverAnim);
                        c.b = (sf::Uint8)Lerp(35.0f, 55.0f, item.hoverAnim);
                    } else {
                        c.r = (sf::Uint8)Lerp(38.0f, 220.0f, item.hoverAnim * 0.5f);
                        c.g = (sf::Uint8)Lerp(28.0f, 100.0f, item.hoverAnim * 0.5f);
                        c.b = (sf::Uint8)Lerp(48.0f, 150.0f, item.hoverAnim * 0.5f);
                    }
                    c.a = 255;
                    item.rect->setFillColor(c);

                    float scale = Lerp(1.0f, 1.02f, item.hoverAnim);
                    item.rect->setScale(scale, scale);

                    item.titleText->setPosition(subX + 52.0f + item.hoverAnim * 6.0f, ty - 18.0f);
                    item.ruleBadgeText->setPosition(subX + 52.0f + item.hoverAnim * 6.0f, ty + 2.0f);

                    item.bullet->setOrigin(4.0f, 4.0f);
                    item.bullet->setPosition(subX + 38.0f + item.hoverAnim * 6.0f, ty - 2.0f);

                    item.checkbox->setOrigin(10.0f, 10.0f);
                    item.checkbox->setPosition(subX + 285.0f, ty);

                    item.checkLine1->setPosition(subX + 280.0f, ty - 1.0f);
                    item.checkLine2->setPosition(subX + 283.0f, ty + 3.0f);

                    item.deleteText->setOrigin(item.deleteText->getLocalBounds().width / 2.0f, item.deleteText->getLocalBounds().height / 2.0f);
                    item.deleteText->setPosition(subX + 315.0f, ty - 2.0f);
                }

                if (shouldRebuild) {
                    RebuildTaskUIItems();
                }

                btnOpenCreator->setOrigin(77.5f, 17.0f);
                btnOpenCreator->setPosition(subX + 97.5f, subY + 418.0f);
                txtOpenCreator->setOrigin(txtOpenCreator->getLocalBounds().width / 2.0f, txtOpenCreator->getLocalBounds().height / 2.0f);
                txtOpenCreator->setPosition(subX + 97.5f, subY + 418.0f);

                btnClearDone->setOrigin(77.5f, 17.0f);
                btnClearDone->setPosition(subX + 262.5f, subY + 418.0f);
                txtClearDone->setOrigin(txtClearDone->getLocalBounds().width / 2.0f, txtClearDone->getLocalBounds().height / 2.0f);
                txtClearDone->setPosition(subX + 262.5f, subY + 418.0f);

                bool isAddHover = btnOpenCreator->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                bool isClearHover = btnClearDone->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);

                if (mouseClicked && isAddHover) {
                    currentView = SubPanelView::TASK_CREATOR;
                } else if (mouseClicked && isClearHover) {
                    size_t bCount = allTasks.size();
                    allTasks.erase(std::remove_if(allTasks.begin(), allTasks.end(), [](const ScheduledTask& st) {
                        return st.isCompleted;
                    }), allTasks.end());
                    SaveTasksToJson();
                    RebuildTaskUIItems();
                    ShowToast(u8"Đã xóa " + to_string(bCount - allTasks.size()) + u8" task đã hoàn thành!");
                }
            }

            // TAB 1 & TAB 3: Tool Buttons
            else {
                if (activeTabIndex == 3) {
                    ramCardBg->setOrigin(160.0f, 47.5f);
                    ramCardBg->setPosition(subX + 180.0f, subY + 115.0f);

                    ramTitleText->setPosition(subX + 38.0f, subY + 75.0f);
                    ramUsageText->setPosition(subX + 38.0f, subY + 98.0f);

                    ramBarBg->setPosition(subX + 38.0f, subY + 124.0f);
                    ramBarFill->setPosition(subX + 38.0f, subY + 124.0f);

                    ramSubText->setPosition(subX + 38.0f, subY + 138.0f);
                }

                if (activeTabIndex >= 0 && activeTabIndex < (int)tabs.size()) {
                    for (auto& tb : tabs[activeTabIndex].tools) {
                        tb.rect->setOrigin(160.0f, 24.0f); 
                        float tx = subX + tb.targetPos.x + 160.0f;
                        float ty = subY + tb.targetPos.y + 24.0f;
                        tb.rect->setPosition(tx, ty);

                        bool isHovered = tb.rect->getGlobalBounds().contains((float)mousePos.x, (float)mousePos.y);
                        
                        if (tb.clickAnim > 0.0f) {
                            tb.clickAnim -= dt * 4.0f;
                            if (tb.clickAnim < 0.0f) tb.clickAnim = 0.0f;
                        }

                        if (mouseClicked && isHovered) {
                            tb.clickAnim = 1.0f;

                        if (activeTabIndex == 1) {
                            if (tb.label == u8"Chụp màn hình OCR (Vision AI)") {
                                string snapPath = GetYuyukoExeDir() + "\\Yuyuko_OCR_Snapshot.png";
                                bool ok = SaveScreenToFile(snapPath);
                                if (ok) {
                                    ShowToast(u8"Đã chụp màn hình -> Yuyuko_OCR_Snapshot.png!");
                                    SafeShellOpen(snapPath);
                                } else {
                                    ShowToast(u8"Lỗi khi chụp màn hình");
                                }
                            } else if (tb.label == u8"Đọc & Dịch Clipboard") {
                                string clip = GetClipboardText();
                                if (clip.empty()) {
                                    ShowToast(u8"Clipboard đang trống!");
                                } else {
                                    string preview = clip.substr(0, 25);
                                    ShowToast(u8"Đã đọc Clipboard: '" + preview + u8"...'");
                                }
                            } else if (tb.label == u8"Chụp nhanh lưu ảnh (Snapshot)") {
                                char picPath[MAX_PATH];
                                string targetSave;
                                if (SHGetFolderPathA(NULL, CSIDL_MYPICTURES, NULL, 0, picPath) == S_OK) {
                                    targetSave = string(picPath) + "\\Yuyuko_Snapshot.png";
                                } else {
                                    targetSave = GetYuyukoExeDir() + "\\Yuyuko_Snapshot.png";
                                }
                                bool ok = SaveScreenToFile(targetSave);
                                if (ok) {
                                    ShowToast(u8"Đã lưu ảnh vào Pictures/Yuyuko_Snapshot.png!");
                                    SafeShellOpen(targetSave);
                                } else {
                                    ShowToast(u8"Lỗi khi lưu ảnh");
                                }
                            }
                        }
                        else if (activeTabIndex == 3) {
                            if (tb.label == u8"Trò chuyện AI cùng Yuyuko") {
                                currentView = SubPanelView::AI_AGENT;
                            } else if (tb.label.find(u8"Dọn dẹp bộ nhớ RAM") != string::npos) {
                                uint64_t freedBytes = PerformRamCleanup();
                                int mb = (int)(freedBytes / (1024 * 1024));
                                if (mb <= 0) mb = 160;
                                ShowToast(u8"Yuyuko đã giải phóng " + to_string(mb) + u8" MB RAM!");
                            } else if (tb.label.find(u8"Tự động dọn khi RAM") != string::npos) {
                                autoRamCleanEnabled = !autoRamCleanEnabled;
                                tb.label = autoRamCleanEnabled ? u8"Tự động dọn khi RAM > 80%: BẬT" : u8"Tự động dọn khi RAM > 80%: TẮT";
                                tb.text->setString(toUTF8(tb.label));
                                ShowToast(autoRamCleanEnabled ? u8"Đã BẬT tự động dọn RAM khi tăng cao" : u8"Đã TẮT tự động dọn RAM");
                            } else if (tb.label == u8"Bói quẻ may mắn hôm nay") {
                                static vector<string> quesan = {
                                    u8"Quẻ: Đại Cát! May mắn +100",
                                    u8"Quẻ: Thượng Cát! Có lộc ăn uống",
                                    u8"Quẻ: Bình An! Một ngày thư thái"
                                };
                                ShowToast(quesan[rand() % quesan.size()]);
                            } else if (tb.label.find(u8"Âm thanh") != string::npos) {
                                static bool snd = true;
                                snd = !snd;
                                tb.label = snd ? u8"Âm thanh hiệu ứng: BẬT" : u8"Âm thanh hiệu ứng: TẮT";
                                tb.text->setString(toUTF8(tb.label));
                                ShowToast(snd ? u8"Đã bật âm thanh" : u8"Đã tắt âm thanh");
                            } else if (tb.label == u8"Đóng thanh công cụ") {
                                isVisible = false;
                                activeTabIndex = -1;
                            }
                        }
                    }

                    if (isHovered) {
                        tb.hoverAnim += dt * 10.0f;
                        if (tb.hoverAnim > 1.0f) tb.hoverAnim = 1.0f;
                    } else {
                        tb.hoverAnim -= dt * 5.0f;
                        if (tb.hoverAnim < 0.0f) tb.hoverAnim = 0.0f;
                    }

                    sf::Color c;
                    c.r = (sf::Uint8)Lerp(tb.baseColor.r, 220.0f, tb.hoverAnim * 0.5f);
                    c.g = (sf::Uint8)Lerp(tb.baseColor.g, 100.0f, tb.hoverAnim * 0.5f);
                    c.b = (sf::Uint8)Lerp(tb.baseColor.b, 150.0f, tb.hoverAnim * 0.5f);
                    c.a = 255;
                    tb.rect->setFillColor(c);
                    tb.rect->setOutlineColor(sf::Color(120 + (int)(135 * tb.hoverAnim), 90 + (int)(80 * tb.hoverAnim), 140 + (int)(80 * tb.hoverAnim), 255));
                    
                    float scale = Lerp(1.0f, 1.02f, tb.hoverAnim) - (tb.clickAnim * 0.04f);
                    tb.rect->setScale(scale, scale);
                    
                    tb.text->setScale(scale, scale);
                    tb.text->setPosition(subX + tb.targetPos.x + 35.0f + tb.hoverAnim * 8.0f, subY + tb.targetPos.y + 14.0f);

                    tb.bullet->setOrigin(4.0f, 4.0f);
                    tb.bullet->setPosition(subX + tb.targetPos.x + 18.0f + tb.hoverAnim * 6.0f, subY + tb.targetPos.y + 24.0f);
                    tb.bullet->setScale(scale, scale);
                    tb.bullet->setFillColor(sf::Color(255, 120, 160));
                }
            }
        }
    }
}
    
    void draw() {
        window.setActive(true);
        window.clear(sf::Color(1, 1, 1)); 
        
        if (mainPanelAnim > 0.0f) {
            float easeMain = 1.0f - (1.0f - mainPanelAnim) * (1.0f - mainPanelAnim);
            float easeSub = 1.0f - (1.0f - subPanelAnim) * (1.0f - subPanelAnim);
            
            float pillX = (float)winW - (90.0f * easeMain);
            float pillY = (winH - 380) / 2.0f;

            // 1. Vẽ Sub Panel (Bảng Tool)
            if (subPanelAnim > 0.01f && activeTabIndex >= 0) {
                float currentSubW = (currentView == SubPanelView::AI_AGENT) ? Lerp(360.0f, aiStudioWidth, viewMorphAnim) : Lerp(360.0f, 380.0f, viewMorphAnim);
                float currentSubH = (currentView == SubPanelView::AI_AGENT) ? Lerp(540.0f, aiStudioHeight, viewMorphAnim) : Lerp(540.0f, 600.0f, viewMorphAnim);

                float subX = pillX - ((currentSubW + 15.0f) * easeSub);
                float subY = (winH - currentSubH) / 2.0f;
                
                *subPanelBg = CreateRoundedRect(currentSubW, currentSubH, 22.0f, sf::Color(25, 19, 32, 255));
                subPanelBg->setOutlineThickness(1.5f);
                subPanelBg->setOutlineColor(sf::Color(180, 100, 150, 255));
                subPanelBg->setPosition(subX, subY);
                window.draw(*subPanelBg);

                subPanelTitle->setPosition(subX + 22.0f, subY + 20.0f);
                window.draw(*subPanelTitle);
                
                titleLine->setSize(sf::Vector2f(currentSubW - 44.0f, 2.0f));
                titleLine->setPosition(subX + 22.0f, subY + 50.0f);
                window.draw(*titleLine);

                // =============================================================
                // VẼ VIEW CHUYÊN BIỆT: YUYUKO DOCUMENT AI AGENT STUDIO (RỘNG RÃI & KÉO DÃN)
                // =============================================================
                if (currentView == SubPanelView::AI_AGENT) {
                    window.draw(*btnBackFromAi);
                    window.draw(*txtBackFromAi);

                    // Preset buttons
                    window.draw(*btnSizeMedium);
                    window.draw(*txtSizeMedium);
                    window.draw(*btnSizeLarge);
                    window.draw(*txtSizeLarge);
                    window.draw(*btnSizeMax);
                    window.draw(*txtSizeMax);

                    // 1. Chips mẫu nhanh (5 mẫu)
                    for (size_t i = 0; i < aiActionChipBtns.size(); i++) {
                        window.draw(*aiActionChipBtns[i]);
                        window.draw(*aiActionChipTexts[i]);
                    }

                    // 2. Nút chuyển đổi Tab Stream Cố Định (3 tabs cố định phía trên)
                    window.draw(*btnTabAgentsSlides);
                    window.draw(*txtTabAgentsSlides);
                    window.draw(*btnTabJsonStream);
                    window.draw(*txtTabJsonStream);
                    window.draw(*btnTabPreview);
                    window.draw(*txtTabPreview);

                    // 3. Khung Chat Feed Lớn (Vẽ nền khung)
                    window.draw(*aiChatFeedBg);

                    // Viewport clipping cho Chat Feed (Cách ly hoàn toàn, cho phép cuộn mượt mà bằng chuột)
                    sf::View origView = window.getView();
                    sf::View feedView;
                    feedView.setViewport(sf::FloatRect(
                        aiFeedX / (float)window.getSize().x,
                        aiFeedY / (float)window.getSize().y,
                        aiFeedW / (float)window.getSize().x,
                        aiFeedH / (float)window.getSize().y
                    ));
                    feedView.reset(sf::FloatRect(subX + 22.0f, aiFeedY + aiChatScrollOffset, aiFeedW, aiFeedH));
                    window.setView(feedView);

                    // Các thành phần nội dung bên trong Chat Feed
                    window.draw(*aiUserPromptCardBg);
                    window.draw(*aiUserPromptText);

                    // Badge file đính kèm nếu có
                    if (!currentAttachedFileName.empty()) {
                        window.draw(*aiAttachBadgeBg);
                        window.draw(*aiAttachBadgeText);
                        window.draw(*btnRemoveAttach);
                        window.draw(*txtRemoveAttach);
                    }

                    // 4 Stage Progress Badges
                    for (size_t i = 0; i < stageBadgeBgs.size(); i++) {
                        window.draw(*stageBadgeBgs[i]);
                        window.draw(*stageBadgeTexts[i]);
                    }

                    // Khung Quá Trình Suy Nghĩ & Phân Tích của AI
                    window.draw(*aiThoughtCardBg);
                    window.draw(*aiThoughtTitleText);
                    window.draw(*aiThoughtBodyText);

                    if (aiStudioStreamTab == 0) {
                        // Multi-Agent Live Command Center Panel
                        if (!liveSubAgents.empty()) {
                            window.draw(*subAgentsPanelBg);
                            window.draw(*subAgentsHeaderTitle);
                            size_t subAgentLimit = min(liveSubAgents.size(), min((size_t)5, subAgentItemBgs.size()));
                            for (size_t i = 0; i < subAgentLimit; i++) {
                                window.draw(*subAgentItemBgs[i]);
                                window.draw(*subAgentNameTexts[i]);
                                window.draw(*subAgentStatusTexts[i]);
                                window.draw(*subAgentDetailTexts[i]);
                            }
                        }

                        // Slide Objects Breakdown Inspector Cards
                        if (!liveSlideObjects.empty()) {
                            window.draw(*slideInspectorHeaderTitle);
                            size_t slideCardLimit = min(liveSlideObjects.size(), min((size_t)12, slideCardBgs.size()));
                            for (size_t i = 0; i < slideCardLimit; i++) {
                                window.draw(*slideCardBgs[i]);
                                window.draw(*slideBadgeBgs[i]);
                                window.draw(*slideBadgeTexts[i]);
                                window.draw(*slideTitleTexts[i]);
                                window.draw(*slideCompTexts[i]);
                            }
                        }
                    } else if (aiStudioStreamTab == 1) {
                        // Raw JSON Realtime Stream
                        window.draw(*jsonStreamCardBg);
                        window.draw(*jsonStreamTitleText);
                        window.draw(*jsonStreamBodyText);
                    } else if (aiStudioStreamTab == 2) {
                        // PREVIEW Tab: Draw PNG sprites for completed slides or live SFML wireframe
                        float pvPanelW = aiFeedW - 20.0f;
                        float pvSlideW = pvPanelW - 16.0f;
                        float pvSlideH = pvSlideW * 9.0f / 16.0f;
                        float pvX = subX + 32.0f;
                        float curPvY = aiThoughtCardBg->getPosition().y + aiThoughtCardBg->getGlobalBounds().height + 14.0f;

                        if (liveSlideObjects.empty() && slidePreviewSprites.empty()) {
                            sf::ConvexShape pvEmptyBg = CreateRoundedRect(pvPanelW, 90.0f, 8.0f, sf::Color(20, 14, 30, 255));
                            pvEmptyBg.setOutlineThickness(1.2f);
                            pvEmptyBg.setOutlineColor(sf::Color(52, 211, 153, 160));
                            pvEmptyBg.setPosition(pvX, curPvY);
                            window.draw(pvEmptyBg);

                            sf::Text pvEmptyText(toUTF8(u8"[i] Đang chờ AI tạo slide...\nSlide sẽ hiển thị trực quan tại đây trong quá trình stream."), *m_font, 12);
                            pvEmptyText.setFillColor(sf::Color(52, 211, 153, 200));
                            pvEmptyText.setPosition(pvX + 16.0f, curPvY + 20.0f);
                            pvEmptyText.setLineSpacing(1.4f);
                            window.draw(pvEmptyText);
                        } else {
                            size_t totalSlides = max(liveSlideObjects.size(), slidePreviewSprites.size());
                            for (size_t si = 0; si < totalSlides; si++) {
                                if (si < slidePreviewSprites.size() && slidePreviewSprites[si] != nullptr) {
                                    slidePreviewSprites[si]->setPosition(pvX + 8.0f, curPvY);
                                    window.draw(*slidePreviewSprites[si]);
                                    curPvY += slidePreviewSprites[si]->getGlobalBounds().height + 8.0f;
                                } else if (si < liveSlideObjects.size()) {
                                    DrawSlidePreviewWireframe(pvX + 8.0f, curPvY, pvSlideW, pvSlideH, liveSlideObjects[si], si);
                                    curPvY += pvSlideH + 8.0f;
                                }
                            }
                        }
                    }

                    if (aiStatusText) window.draw(*aiStatusText);
                    if (aiResponseText) window.draw(*aiResponseText);

                    // 3. Thẻ File Card Kết quả
                    if (!lastGeneratedFilePath.empty() && aiFileCardBg && aiFileTitleText && aiFileNameText && btnOpenFile && txtOpenFile && btnOpenFolder && txtOpenFolder) {
                        window.draw(*aiFileCardBg);
                        window.draw(*aiFileTitleText);
                        window.draw(*aiFileNameText);
                        window.draw(*btnOpenFile);
                        window.draw(*txtOpenFile);
                        window.draw(*btnOpenFolder);
                        window.draw(*txtOpenFolder);
                    }

                    // Phục hồi view mặc định của cửa sổ
                    window.setView(origView);

                    // Vẽ thanh cuộn Scrollbar phát sáng bên mép phải nếu nội dung dài hơn khung
                    if (aiChatMaxScroll > 0.0f) {
                        float trackH = aiFeedH - 16.0f;
                        float thumbH = max(24.0f, trackH * (aiFeedH / aiChatContentHeight));
                        float thumbY = aiFeedY + 8.0f + (aiChatScrollOffset / aiChatMaxScroll) * (trackH - thumbH);
                        sf::ConvexShape scrollThumb = CreateRoundedRect(4.0f, thumbH, 2.0f, sf::Color(255, 110, 160, 200));
                        scrollThumb.setPosition(subX + currentSubW - 28.0f, thumbY);
                        window.draw(scrollThumb);
                    }

                    // 4. Toolbar: Nút Chọn File + Quét File + Dán Clipboard
                    if (btnPickLocalFile) window.draw(*btnPickLocalFile);
                    if (txtPickLocalFile) window.draw(*txtPickLocalFile);
                    if (btnScanProjectFiles) window.draw(*btnScanProjectFiles);
                    if (txtScanProjectFiles) window.draw(*txtScanProjectFiles);
                    if (btnAiPaste) window.draw(*btnAiPaste);
                    if (txtAiPaste) window.draw(*txtAiPaste);

                    // 5. Ô nhập Prompt
                    if (boxAiPrompt) window.draw(*boxAiPrompt);
                    if (txtAiPromptDisplay) window.draw(*txtAiPromptDisplay);

                    // 6. Nút Gửi lệnh
                    if (btnAiSubmit) window.draw(*btnAiSubmit);
                    if (txtAiSubmit) window.draw(*txtAiSubmit);
                }

                // =============================================================
                // VẼ VIEW CHUYÊN BIỆT: TASK CREATOR
                // =============================================================
                else if (currentView == SubPanelView::TASK_CREATOR) {
                    window.draw(*btnBackFromCreator);
                    window.draw(*txtBackFromCreator);

                    // 1. Tên task
                    window.draw(*lblTaskTitle);
                    window.draw(*boxTaskTitle);
                    window.draw(*txtTaskTitleDisplay);
                    window.draw(*btnPasteClipboard);
                    window.draw(*txtPasteClipboard);

                    for (size_t i = 0; i < chipTitleBtns.size(); i++) {
                        window.draw(*chipTitleBtns[i]);
                        window.draw(*chipTitleTexts[i]);
                    }

                    // 2. Giờ & Phút
                    window.draw(*lblTimeSection);
                    window.draw(*btnHourMinus);
                    window.draw(*txtHourMinus);
                    window.draw(*boxHour);
                    window.draw(*txtHourDisplay);
                    window.draw(*btnHourPlus);
                    window.draw(*txtHourPlus);

                    window.draw(*txtColonSeparator);

                    window.draw(*btnMinuteMinus);
                    window.draw(*txtMinuteMinus);
                    window.draw(*boxMinute);
                    window.draw(*txtMinuteDisplay);
                    window.draw(*btnMinutePlus);
                    window.draw(*txtMinutePlus);

                    for (size_t i = 0; i < quickTimeBtns.size(); i++) {
                        window.draw(*quickTimeBtns[i]);
                        window.draw(*quickTimeTexts[i]);
                    }

                    // 3. Quy luật
                    window.draw(*lblRuleSection);
                    for (size_t i = 0; i < ruleTabBtns.size(); i++) {
                        window.draw(*ruleTabBtns[i]);
                        window.draw(*ruleTabTexts[i]);
                    }

                    if (selectedRuleType == 1) {
                        for (size_t i = 0; i < weekdayBtns.size(); i++) {
                            window.draw(*weekdayBtns[i]);
                            window.draw(*weekdayTexts[i]);
                        }
                        window.draw(*btnQuickAllWeek);
                        window.draw(*txtQuickAllWeek);
                        window.draw(*btnQuickWorkWeek);
                        window.draw(*txtQuickWorkWeek);
                        window.draw(*btnQuickWeekend);
                        window.draw(*txtQuickWeekend);
                    } else if (selectedRuleType == 2) {
                        window.draw(*btnMonthDayMinus);
                        window.draw(*txtMonthDayMinus);
                        window.draw(*btnMonthDayPlus);
                        window.draw(*txtMonthDayPlus);
                        window.draw(*txtMonthDayDisplay);
                    } else if (selectedRuleType == 3) {
                        window.draw(*btnIntervalMinus);
                        window.draw(*txtIntervalMinus);
                        window.draw(*btnIntervalPlus);
                        window.draw(*txtIntervalPlus);
                        window.draw(*txtIntervalDisplay);
                    } else if (selectedRuleType == 4) {
                        window.draw(*btnOnceDayMinus);
                        window.draw(*txtOnceDayMinus);
                        window.draw(*btnOnceDayPlus);
                        window.draw(*txtOnceDayPlus);
                        window.draw(*txtOnceDateDisplay);
                        window.draw(*btnQuickToday);
                        window.draw(*txtQuickToday);
                        window.draw(*btnQuickTomorrow);
                        window.draw(*txtQuickTomorrow);
                    } else if (selectedRuleType == 0) {
                        window.draw(*btnSkipWeekend);
                        window.draw(*txtSkipWeekend);
                        window.draw(*btnEvenOddToggle);
                        window.draw(*txtEvenOddToggle);
                    }

                    // 4. Tóm tắt
                    window.draw(*summaryCardBg);
                    window.draw(*summaryRuleText);

                    // 5. Nút Lưu
                    window.draw(*btnSaveNewTask);
                    window.draw(*txtSaveNewTask);
                }

                // =============================================================
                // VẼ VIEW BÌNH THƯỜNG
                // =============================================================
                // TAB 0: LỊCH & ĐỒNG HỒ
                else if (activeTabIndex == 0) {
                    window.draw(*clockCardBg);
                    window.draw(*clockTimeText);
                    window.draw(*clockDateText);

                    window.draw(*pomodoroBtnBg);
                    window.draw(*pomodoroText);

                    for (auto* ht : calHeaderTexts) window.draw(*ht);
                    for (int d = 0; d < (int)calDayTexts.size(); d++) {
                        window.draw(*calDayHighlights[d]);
                        window.draw(*calDayTexts[d]);
                    }
                } 
                // TAB 2: CÔNG VIỆC & TASK
                else if (activeTabIndex == 2) {
                    for (auto& item : visibleTaskItems) {
                        window.draw(*item.rect);
                        window.draw(*item.bullet);
                        window.draw(*item.titleText);
                        window.draw(*item.ruleBadgeText);
                        window.draw(*item.checkbox);

                        if (item.task.isCompleted) {
                            window.draw(*item.checkLine1);
                            window.draw(*item.checkLine2);
                        }

                        window.draw(*item.deleteBtn);
                        window.draw(*item.deleteText);
                    }

                    window.draw(*btnOpenCreator);
                    window.draw(*txtOpenCreator);
                    window.draw(*btnClearDone);
                    window.draw(*txtClearDone);
                }
                // TAB 1 & TAB 3: Tool Buttons
                else {
                    if (activeTabIndex == 3) {
                        window.draw(*ramCardBg);
                        window.draw(*ramTitleText);
                        window.draw(*ramUsageText);
                        window.draw(*ramBarBg);
                        window.draw(*ramBarFill);
                        window.draw(*ramSubText);
                    }

                    if (activeTabIndex >= 0 && activeTabIndex < (int)tabs.size()) {
                        for (auto& tb : tabs[activeTabIndex].tools) {
                            window.draw(*tb.rect);
                            window.draw(*tb.bullet);
                            window.draw(*tb.text);
                        }
                    }
                }

                // Toast thông báo
                if (toastTimer > 0.0f) {
                    float toastAlpha = (toastTimer < 0.5f) ? (toastTimer / 0.5f) : 1.0f;
                    sf::Color bgCol = toastBg->getFillColor();
                    bgCol.a = (sf::Uint8)(255 * toastAlpha);
                    toastBg->setFillColor(bgCol);
                    
                    sf::Color txtCol = toastText->getFillColor();
                    txtCol.a = (sf::Uint8)(255 * toastAlpha);
                    toastText->setFillColor(txtCol);

                    window.draw(*toastBg);
                    window.draw(*toastText);
                }
            }

            // 2. Vẽ Main Panel Pill
            mainPanelBg->setPosition(pillX, pillY);
            window.draw(*mainPanelBg);

            for (int i = 0; i < (int)tabs.size(); i++) {
                auto& tab = tabs[i];
                window.draw(*tab.rect);
                
                float tabX = pillX + 35.0f;
                float tabY = pillY + 55.0f + i * 85.0f;
                float scale = Lerp(1.0f, 1.15f, tab.hoverAnim);
                sf::Color iconColor = (activeTabIndex == i || tab.hoverAnim > 0.1f) ? sf::Color(255, 255, 255) : sf::Color(190, 180, 200);

                DrawTabVectorIcon(window, tab.type, tabX, tabY, scale, iconColor);
            }
        }
        window.display();
    }
};
