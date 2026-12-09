// =============================================================
// MODULE: SmartOrganizer.cpp  PHIÊN BẢN 2.0
// =============================================================

#define _CRT_SECURE_NO_WARNINGS
#include "SmartOrganizer.h"
#include "json.hpp"
#include <windows.h>
#include <winhttp.h>
#include <shlwapi.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <thread>
#include <algorithm>
#include <chrono>
#include <shobjidl.h>
#include <shlobj.h>
#include <objbase.h>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shlwapi.lib")

namespace fs = std::filesystem;
using json = nlohmann::json;

// =============================================================
// KHỞI TẠO
// =============================================================
SmartOrganizer::SmartOrganizer(const std::string& baseFolder, std::function<std::string()> layKhoaOpenRouter)
    : m_baseFolder(baseFolder)
    , m_layKhoa(std::move(layKhoaOpenRouter))
    , m_treeJsonPath(baseFolder + "\\folder_tree.json")
{
    CreateDirRecursive(m_baseFolder);
    m_root.name = "YuyukoFiles";
    m_root.fullPath = m_baseFolder;
    m_root.description = u8"Thu muc goc do Yuyuko quan ly";
    m_root.fileCount = 0;
}

// =============================================================
// DIALOG CHỌN THƯ MỤC
// =============================================================
std::string SmartOrganizer::PickFolderDialog()
{
    std::string result;
    IFileOpenDialog* pDlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL,
        IID_IFileOpenDialog, reinterpret_cast<void**>(&pDlg))))
    {
        DWORD opt = 0;
        pDlg->GetOptions(&opt);
        pDlg->SetOptions(opt | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pDlg->SetTitle(L"Chu nhan hay chon thu muc muon Yuyuko don dep~");
        if (SUCCEEDED(pDlg->Show(NULL))) {
            IShellItem* pItem = nullptr;
            if (SUCCEEDED(pDlg->GetResult(&pItem))) {
                PWSTR pszPath = nullptr;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                    int sz = WideCharToMultiByte(CP_UTF8, 0, pszPath, -1, NULL, 0, NULL, NULL);
                    if (sz > 1) {
                        result.resize(sz - 1);
                        WideCharToMultiByte(CP_UTF8, 0, pszPath, -1, &result[0], sz, NULL, NULL);
                    }
                    CoTaskMemFree(pszPath);
                }
                pItem->Release();
            }
        }
        pDlg->Release();
    }
    return result;
}

// =============================================================
// DỌN DẸP HÀNG LOẠT
// =============================================================
void SmartOrganizer::CleanFolderDialog(std::function<void(std::string)> logCallback)
{
    std::string targetPath = PickFolderDialog();
    if (targetPath.empty()) {
        if (logCallback) logCallback(u8"Dạ, em đã hủy dọn dẹp rồi ạ.");
        return;
    }

    fs::path targetFolder = fs::u8path(targetPath);
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    fs::path myLocation = fs::path(exePath).parent_path();

    // Tách TOÀN BỘ quá trình quét vào 1 luồng duy nhất
    std::thread([this, targetFolder, myLocation, logCallback]() {
        try {
            int successCount = 0;
            int failCount = 0;
            std::error_code ec;

            if (logCallback) logCallback(u8"Bắt đầu dọn dẹp chậm rãi:\n" + targetFolder.string());

            // 1. Thu thập danh sách TẤT CẢ các file cần dọn dẹp vào một mảng trước
            std::vector<fs::path> filesToProcess;
            for (const auto& entry : fs::directory_iterator(targetFolder, ec)) {
                if (ec) break;
                if (!entry.is_regular_file()) continue;

                fs::path filePath = entry.path();
                std::string name = filePath.filename().string();

                if (filePath.parent_path() == myLocation || name == "desktop.ini" || name == "folder_tree.json") continue;

                filesToProcess.push_back(filePath);
            }

            // 2. Xử lý TUẦN TỰ từng file trong mảng
            for (size_t i = 0; i < filesToProcess.size(); ++i) {
                std::string fileName = filesToProcess[i].filename().string();
                if (logCallback) {
                    logCallback(u8"Đang phân loại (" + std::to_string(i + 1) + "/" + std::to_string(filesToProcess.size()) + "): " + fileName);
                }

                // Gọi hàm phân loại đồng bộ
                ClassifyResult res = ClassifyAndMoveInPlace(filesToProcess[i].string(), targetFolder.string());

                if (res.success) {
                    successCount++;
                }
                else {
                    failCount++;
                    // NẾU THẤT BẠI (Có thể do Rate Limit), nghỉ giải lao 5 giây để OpenRouter hạ hỏa
                    if (logCallback) logCallback(u8"Lỗi API, em tạm nghỉ 5s rồi làm tiếp nhé!");
                    std::this_thread::sleep_for(std::chrono::milliseconds(5000));
                }

                // 3. THỜI GIAN NGHỈ BẮT BUỘC GIỮA CÁC FILE (Cực kỳ quan trọng)
                // Vì Model 70B ngốn khoảng 600 TPM mỗi file, giới hạn 12000 TPM -> Tối đa 20 file/phút.
                // Nghĩa là: 60 giây / 20 file = 3 giây/file.
                // Vậy ta cài đặt cứng 3000ms.
                std::this_thread::sleep_for(std::chrono::milliseconds(3000));
            }

            std::string finalReport = std::string(u8"✨ HOÀN THÀNH! ✨\n") +
                u8"✅ Đã sắp xếp: " + std::to_string(successCount) + u8" file\n" +
                u8"❌ Thất bại: " + std::to_string(failCount) + u8" file";
            if (logCallback) logCallback(finalReport);
        }
        catch (...) {}
        }).detach();
}
// Phân loại tại chỗ (di chuyển trong cùng thư mục đích)
ClassifyResult SmartOrganizer::ClassifyAndMoveInPlace(
    const std::string& filePath, const std::string& currentDir)
{
    ClassifyResult result;

    // QUÉT XEM TẠI CHỖ ĐANG CÓ FOLDER GÌ RỒI
    std::string existingFolders = "Cac thu muc hien co tai day: ";
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(currentDir, ec)) {
        if (!ec && entry.is_directory()) {
            existingFolders += entry.path().filename().string() + ", ";
        }
    }

    std::string preview = ExtractFilePreview(filePath);
    // TRUYỀN DANH SÁCH VỪA QUÉT CHO AI
    std::string response = AskModelForCategory(preview, existingFolders);
    std::string catPath, reason;
    if (!ParseCategoryResponse(response, catPath, reason)) return result;

    fs::path destDir = fs::u8path(currentDir) / fs::u8path(catPath);
    std::error_code err;
    fs::create_directories(destDir, err);

    std::string moved = MoveFileTo(filePath, destDir.string());
    if (!moved.empty()) {
        result.success = true;
        result.categoryPath = catPath;
        result.destFolder = destDir.string();
    }
    return result;
}

// =============================================================
// PHÂN LOẠI ASYNC / ĐỒNG BỘ
// =============================================================
void SmartOrganizer::ClassifyAndMoveAsync(
    const std::string& filePath,
    std::function<void(ClassifyResult)> callback)
{
    std::thread([this, filePath, callback]() {
        callback(ClassifyAndMove(filePath));
        }).detach();
}

ClassifyResult SmartOrganizer::ClassifyAndMove(const std::string& filePath)
{
    ClassifyResult result;

    std::string preview = ExtractFilePreview(filePath);
    if (preview.empty()) { result.errorMsg = u8"Khong doc duoc file!"; return result; }
    std::string treeInfo = BuildTreeSummary();
    std::string resp = AskModelForCategory(preview, treeInfo);
    if (resp.empty()) { result.errorMsg = u8"AI khong phan hoi (OpenRouter)!";  return result; }

    std::string catPath, reason;
    if (!ParseCategoryResponse(resp, catPath, reason)) {
        result.errorMsg = u8"Du lieu AI loi: " + resp;
        return result;
    }

    result.categoryPath = catPath;
    result.reasoning = reason;

    std::string dest = EnsureFolderExists(catPath);
    if (dest.empty()) { result.errorMsg = u8"Khong tao duoc thu muc!"; return result; }
    result.destFolder = dest;

    std::string moved = MoveFileTo(filePath, dest);
    if (moved.empty()) { result.errorMsg = u8"Khong di chuyen duoc file!"; return result; }

    SaveFolderTree();
    result.success = true;
    return result;
}
// =============================================================
// BÍ THUẬT: ĐỌC LÕI WORD & PDF BẰNG POWERSHELL + MS WORD
// =============================================================
static std::string ReadDocumentViaPowerShell_Internal(const std::string& filePath) {
    char tempDir[MAX_PATH];
    GetTempPathA(MAX_PATH, tempDir);
    std::string tempPs1 = std::string(tempDir) + "smartorg_reader_" + std::to_string(GetTickCount64()) + ".ps1";

    std::ofstream outFile(tempPs1, std::ios::binary);
    if (!outFile.is_open()) return "";

    unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
    outFile.write((char*)bom, sizeof(bom));

    std::string safePath = filePath;
    size_t pos = 0;
    while ((pos = safePath.find("'", pos)) != std::string::npos) {
        safePath.replace(pos, 1, "''"); pos += 2;
    }

    outFile << "[Console]::OutputEncoding = [System.Text.Encoding]::UTF8\r\n";
    outFile << "$word = $null\r\n";
    outFile << "try {\r\n";
    outFile << "    $word = New-Object -ComObject Word.Application\r\n";
    outFile << "    $word.Visible = $false\r\n";
    outFile << "    $word.DisplayAlerts = 0\r\n";
    outFile << "    $path = '" << safePath << "'\r\n";
    outFile << "    $falseVar = $false\r\n";
    outFile << "    $trueVar = $true\r\n";
    outFile << "    $doc = $word.Documents.Open([ref]$path, [ref]$falseVar, [ref]$trueVar)\r\n";
    outFile << "    if ($doc -ne $null) {\r\n";
    outFile << "        Write-Output $doc.Content.Text\r\n";
    outFile << "        $saveChanges = 0\r\n";
    outFile << "        $doc.Close([ref]$saveChanges)\r\n";
    outFile << "    }\r\n";
    outFile << "} catch {\r\n";
    outFile << "} finally {\r\n";
    outFile << "    if ($word -ne $null) {\r\n";
    outFile << "        $word.Quit()\r\n";
    outFile << "        [System.Runtime.InteropServices.Marshal]::ReleaseComObject($word) | Out-Null\r\n";
    outFile << "    }\r\n";
    outFile << "}\r\n";
    outFile.close();

    std::string fullCmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + tempPs1 + "\"";
    FILE* pipe = _popen(fullCmd.c_str(), "r");
    std::string result = "";
    char buffer[512];
    if (pipe) {
        while (fgets(buffer, sizeof(buffer), pipe) != NULL) { result += buffer; }
        _pclose(pipe);
    }

    DeleteFileA(tempPs1.c_str());
    if (!result.empty()) result.erase(result.find_last_not_of(" \n\r\t") + 1);
    return result;
}
// =============================================================
// BƯỚC 1: ĐỌC PREVIEW FILE
// =============================================================
// =============================================================
// BƯỚC 1: ĐỌC PREVIEW FILE (BẢN V2 - XUYÊN GIÁP WORD/PDF)
// =============================================================
std::string SmartOrganizer::ExtractFilePreview(const std::string& filePath)
{
    size_t sp = filePath.find_last_of("\\/");
    std::string name = (sp != std::string::npos) ? filePath.substr(sp + 1) : filePath;
    size_t dp = name.find_last_of('.');
    std::string ext = (dp != std::string::npos) ? name.substr(dp + 1) : "";
    std::string extL = ext;
    std::transform(extL.begin(), extL.end(), extL.begin(), ::tolower);

    static const std::vector<std::string> TEXT_EXTS = {
        "txt","md","json","xml","csv","html","htm","css","js","ts","py",
        "cpp","c","h","java","cs","go","rs","rb","php","sql","yaml","yml",
        "ini","cfg","bat","sh","log","rtf"
    };
    bool isText = std::find(TEXT_EXTS.begin(), TEXT_EXTS.end(), extL) != TEXT_EXTS.end();
    bool isDoc = (extL == "doc" || extL == "docx" || extL == "pdf");

    std::string c500;

    // NHÁNH 1: ĐỌC FILE PLAIN TEXT BÌNH THƯỜNG
    if (isText) {
        std::ifstream f(filePath, std::ios::binary);
        if (f.is_open()) {
            char buf[501] = {};
            f.read(buf, 500);
            c500 = std::string(buf, (size_t)f.gcount());
            std::string cl;
            for (unsigned char c : c500)
                if (c >= 32 || c == '\n' || c == '\t') cl += (char)c;
            c500 = cl;
        }
    }
    // NHÁNH 2: ĐỌC FILE WORD / PDF BẰNG BÍ THUẬT
    else if (isDoc) {
        std::string fullText = ReadDocumentViaPowerShell_Internal(filePath);
        if (!fullText.empty()) {
            // Lấy 500 ký tự đầu tiên để AI đọc (tránh vượt quá số Token cho phép)
            if (fullText.length() > 500) {
                c500 = fullText.substr(0, 500) + "...";
            }
            else {
                c500 = fullText;
            }
        }
    }

    std::ostringstream oss;
    oss << "FileName: " << name << "\nExtension: " << extL << "\n";
    if (!c500.empty()) oss << "First500Chars:\n" << c500 << "\n";
    else               oss << "Note: Binary/media — classify by name/ext only.\n";
    return oss.str();
}

// =============================================================
// HÀM MỚI: XÂY DỰNG TÓM TẮT CÂY HIỆN CÓ
// Đây là chìa khóa để AI biết thư mục nào đã tồn tại
// và tái sử dụng thay vì tạo mới.
// =============================================================
std::string SmartOrganizer::BuildTreeSummary() const
{
    if (m_root.children.empty())
        return "(chua co thu muc nao - hay tao moi)";

    std::string s;
    for (const auto& [l1name, l1node] : m_root.children) {
        s += "- " + l1name;
        if (!l1node.children.empty()) {
            s += "/[";
            bool first = true;
            for (const auto& [l2name, _] : l1node.children) {
                if (!first) s += ", ";
                s += l2name;
                first = false;
            }
            s += "]";
        }
        s += " (" + std::to_string(l1node.fileCount) + " file)\n";
    }
    return s;
}

// =============================================================
// BƯỚC 2: GỌI AI QUA OPENROUTER - PROMPT V2 (CỐT LÕI CẢI TIẾN)
//
// 3 thay đổi quan trọng nhất so với v1:
//   A. Gửi BuildTreeSummary() → AI tái dùng thư mục cũ
//   B. Quy tắc "LUON KIEM TRA truoc khi tao moi"
//   C. 8 nhóm cấp 1 CỐ ĐỊNH + cấp 2 là chủ đề rộng
// =============================================================
std::string SmartOrganizer::AskModelForCategory(const std::string& filePreview, const std::string& contextFolders)
{
    const std::string key = m_layKhoa ? m_layKhoa() : std::string();
    if (key.empty())
        return "";
    std::string existingTree = contextFolders.empty() ? "(chua co thu muc nao)" : contextFolders;
    //std::string existingTree = BuildTreeSummary();

    // ── SYSTEM PROMPT V2 ───────────────────────────────────────
    std::string sys =
        // ── PHẦN 1: ROLE (Ngắn, rõ vai trò) ──────────────────────
        "You are a file classification engine. "
        "Your ONLY job: decide which folder a file belongs to.\n\n"

        // ── PHẦN 2: EXISTING TREE (Dữ liệu động, inject vào) ─────
        "## EXISTING FOLDER TREE\n"
        "```\n"
        + existingTree +   // <- inject BuildTreeSummary() vào đây
        "```\n\n"

        // ── PHẦN 3: DECISION FLOW (Ép LLM suy luận đúng thứ tự) ──
        // Đây là phần quan trọng nhất - thay vì "quy tắc", dùng
        // IF/ELSE flow để LLM không thể bỏ qua bước kiểm tra cây
        "## HOW TO DECIDE (follow this flow IN ORDER)\n"
        "STEP 1 — SCAN existing tree above.\n"
        "         Does any existing folder CLEARLY match the file's topic?\n"
        "         YES → use that exact folder path. DONE. Do NOT create new.\n"
        "         NO  → go to STEP 2.\n\n"
        "STEP 2 — Pick Level-1 from EXACTLY these 8 options (no others allowed):\n"
        "         Hoc_Tap | Cong_Viec | Giai_Tri | Hinh_Anh\n"
        "         Am_Nhac | Video     | Ma_Nguon | Khac\n\n"
        "STEP 3 — Create Level-2 as a BROAD SUBJECT (not a file name).\n"
        "         A good Level-2 can hold 10+ similar files in the future.\n"
        "         Ask yourself: 'Would other files on the same subject go here?'\n"
        "         YES → good name. NO → make it broader.\n\n"

        // ── PHẦN 4: HARD CONSTRAINTS (Ngắn, in hoa, dễ nhớ) ──────
        "## HARD CONSTRAINTS (violations = wrong answer)\n"
        "- OUTPUT FORMAT: exactly 2 levels: Level1/Level2. NO Level3.\n"
        "- LEVEL-2 must be a topic, NEVER a file name or date.\n"
        "- ASCII only, underscores for spaces, no Vietnamese diacritics.\n"
        "- Images with meaningless names (img_001, 1.jpg) → Hinh_Anh/Khac.\n\n"

        // ── PHẦN 5: FEW-SHOT EXAMPLES (Đúng + Sai) ───────────────
        // Few-shot là phần hiệu quả nhất để LLM học pattern
        // Mỗi example có: file → suy luận ngắn → output
        "## EXAMPLES\n"
        // --- Nhóm 1: Tái dùng thư mục cũ (quan trọng nhất) ---
        "Existing tree has: Hoc_Tap/[Toan, Van]\n"
        "File: bai_tap_vat_ly_lop10.pdf\n"
        "Reasoning: Physics = school subject → Hoc_Tap. No 'Vat_Ly' yet → create.\n"
        "Output: {\"path\":\"Hoc_Tap/Vat_Ly\",\"reason\":\"Physics schoolwork\"}\n\n"

        "Existing tree has: Hoc_Tap/[Toan, Van]\n"
        "File: de_thi_cuoi_ki_toan.docx\n"
        "Reasoning: Math exam → Hoc_Tap. 'Toan' already EXISTS → reuse it.\n"
        "Output: {\"path\":\"Hoc_Tap/Toan\",\"reason\":\"Math exam reuses existing folder\"}\n\n"

        // --- Nhóm 2: Phân biệt đúng/sai cấp 2 ---
        "File: main.cpp (content: sorting algorithm)\n"
        "BAD:  {\"path\":\"Ma_Nguon/Sorting_Algorithm_Project_2024\"} ← too specific\n"
        "GOOD: {\"path\":\"Ma_Nguon/CPP\",\"reason\":\"C++ source file\"}\n\n"

        "File: report_Q3_sales.xlsx\n"
        "BAD:  {\"path\":\"Cong_Viec/Q3_Sales_Report_2024\"} ← file name as folder\n"
        "GOOD: {\"path\":\"Cong_Viec/Bao_Cao\",\"reason\":\"Business report\"}\n\n"

        // --- Nhóm 3: Ảnh ---
        "File: screenshot_minecraft.png\n"
        "Output: {\"path\":\"Hinh_Anh/Gaming\",\"reason\":\"Game screenshot\"}\n\n"

        "File: IMG_20241231.jpg\n"
        "Output: {\"path\":\"Hinh_Anh/Khac\",\"reason\":\"Meaningless filename\"}\n\n"

        // --- Nhóm 4: Edge case ---
        "File: nhac_trinh_cong_son.mp3\n"
        "Output: {\"path\":\"Am_Nhac/Nhac_Viet\",\"reason\":\"Vietnamese music\"}\n\n"

        // ── PHẦN 6: OUTPUT FORMAT (Nhắc lại cuối cùng) ───────────
        // Nhắc lại output format ngay trước khi LLM trả lời
        // giúp LLM "nhớ" format thay vì bị ảnh hưởng bởi examples
        "## YOUR RESPONSE\n"
        "Return ONLY valid JSON, no markdown, no explanation:\n"
        "{\"path\":\"Level1/Level2\",\"reason\":\"one short sentence\"}";
    std::string usr = "Target file to classify:\n" + filePreview;

    // 🌟 DANH SÁCH CHIẾN BINH DỰ PHÒNG 🌟 [28/10/2026: OpenRouter thay Groq]
    // Vị trí 0: Model chính (DeepSeek V4.1 Flash, tắt nghĩ — 1,1–1,5 s)
    // Vị trí 1: Model dự phòng (Llama 3.3 70B)
    std::vector<std::string> models = { "deepseek/deepseek-v4.1-flash", "meta-llama/llama-3.3-70b-instruct" };

    // Vòng lặp thử từng model
    for (size_t i = 0; i < models.size(); ++i) {
        json body;
        body["model"] = models[i];
        body["temperature"] = 0.1;
        body["max_tokens"] = 120;
        if (models[i].find("deepseek") != std::string::npos) body["reasoning"] = { {"enabled", false} };

        json msgs = json::array();
        msgs.push_back({ {"role","system"}, {"content", sys} });
        msgs.push_back({ {"role","user"},   {"content", usr} });
        body["messages"] = msgs;
        std::string bodyStr = body.dump(-1, ' ', false, json::error_handler_t::replace);

        // WinHTTP Setup (tu dong theo proxy/VPN he thong, fallback NO_PROXY neu can)
        std::string resp;
        for (DWORD accessType : { (DWORD)WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, (DWORD)WINHTTP_ACCESS_TYPE_NO_PROXY }) {
            resp.clear();
            HINTERNET hS = WinHttpOpen(L"SmartOrgV2", accessType, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (!hS) continue;
            WinHttpSetTimeouts(hS, 30000, 30000, 30000, 30000);
            DWORD decompressAll = WINHTTP_DECOMPRESSION_FLAG_ALL;
            WinHttpSetOption(hS, WINHTTP_OPTION_DECOMPRESSION, &decompressAll, sizeof(decompressAll));
            DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
            WinHttpSetOption(hS, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof(tls));

            HINTERNET hC = WinHttpConnect(hS, L"openrouter.ai", INTERNET_DEFAULT_HTTPS_PORT, 0);
            if (!hC) { WinHttpCloseHandle(hS); continue; }
            HINTERNET hR = WinHttpOpenRequest(hC, L"POST", L"/api/v1/chat/completions", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
            if (!hR) { WinHttpCloseHandle(hC); WinHttpCloseHandle(hS); continue; }

            std::wstring hdrs = L"Content-Type: application/json\r\nAccept: application/json\r\nHTTP-Referer: https://yuyuko.local\r\nX-Title: Yuyuko Shimeji\r\nAuthorization: Bearer " + std::wstring(key.begin(), key.end()) + L"\r\n";

            bool sentOk = WinHttpSendRequest(hR, hdrs.c_str(), (DWORD)hdrs.length(), (LPVOID)bodyStr.c_str(), (DWORD)bodyStr.length(), (DWORD)bodyStr.length(), 0)
                && WinHttpReceiveResponse(hR, NULL);
            if (sentOk) {
                DWORD sz = 0;
                do {
                    sz = 0;
                    WinHttpQueryDataAvailable(hR, &sz);
                    if (!sz) break;
                    std::string buf(sz, 0); DWORD dl = 0;
                    WinHttpReadData(hR, &buf[0], sz, &dl);
                    buf.resize(dl); resp += buf;
                } while (sz > 0);
            }
            WinHttpCloseHandle(hR); WinHttpCloseHandle(hC); WinHttpCloseHandle(hS);
            if (sentOk && !resp.empty()) break;
        }
        if (resp.empty()) {
            if (i + 1 < models.size()) continue;
            return "";
        }

        try {
            json j = json::parse(resp);

            // 🌟 CƠ CHẾ ĐỌC LỖI VÀ CHUYỂN ĐỔI MODEL 🌟
            if (j.contains("error")) {
                // Hết hạn mức / nhà cung cấp lỗi / model bị gỡ: chuyển model dự phòng, hết thì chịu thua
                if (i + 1 < models.size()) {
                    std::cout << "\n[YUYUKO]: " << models[i] << " loi! Chuyen sang " << models[i + 1] << " de ho tro...\n";
                    std::this_thread::sleep_for(std::chrono::milliseconds(1500)); // Nghỉ 1.5s cho an toàn trước khi gọi lại
                    continue;
                }
                return "";
            }

            // Nếu thành công (Không có lỗi)
            if (j.contains("choices") && !j["choices"].empty()) {
                return j["choices"][0]["message"]["content"].get<std::string>();
            }
        }
        catch (...) {}
    }
    return "";
}

// =============================================================
// BƯỚC 3: PARSE JSON + GIỚI HẠN CỨNG 2 CẤP
// =============================================================
bool SmartOrganizer::ParseCategoryResponse(
    const std::string& jsonResponse,
    std::string& outPath,
    std::string& outReason)
{
    size_t s = jsonResponse.find('{'), e = jsonResponse.rfind('}');
    if (s == std::string::npos || e == std::string::npos || e < s) return false;

    try {
        json j = json::parse(jsonResponse.substr(s, e - s + 1));
        if (!j.contains("path")) return false;

        outPath = j["path"].get<std::string>();
        outReason = j.value("reason", "AI phan loai");

        // Làm sạch: chỉ giữ alnum, /, _, -
        std::string clean;
        for (char c : outPath) {
            if (isalnum((unsigned char)c) || c == '/' || c == '_' || c == '-'
                || (unsigned char)c > 127)
                clean += c;
            else if (c == ' ')
                clean += '_';
        }
        outPath = clean;

        // Xóa / đầu/cuối
        while (!outPath.empty() && outPath.front() == '/') outPath.erase(0, 1);
        while (!outPath.empty() && outPath.back() == '/') outPath.pop_back();

        // ══ GIỚI HẠN CỨNG: tối đa 2 cấp ══
        // Dù AI có tạo ra Cap1/Cap2/Cap3 -> cắt bỏ cấp 3 trở đi
        auto parts = SplitPath(outPath);
        if (parts.size() > 2)
            outPath = parts[0] + "/" + parts[1];
        // ═══════════════════════════════════

        return !outPath.empty();
    }
    catch (...) { return false; }
}

// =============================================================
// BƯỚC 4: TẠO THƯ MỤC + CẬP NHẬT CÂY
// =============================================================
std::string SmartOrganizer::EnsureFolderExists(const std::string& catPath)
{
    auto parts = SplitPath(catPath);
    if (parts.empty()) return "";

    std::string disk = m_baseFolder;
    FolderNode* node = &m_root;

    for (const std::string& p : parts) {
        if (p.empty()) continue;
        disk += "\\" + p;
        if (!CreateDirRecursive(disk)) return "";
        if (node->children.find(p) == node->children.end()) {
            FolderNode n; n.name = p; n.fullPath = disk;
            node->children[p] = n;
        }
        node = &node->children[p];
    }
    node->fileCount++;
    return disk;
}

// =============================================================
// BƯỚC 5: DI CHUYỂN FILE
// =============================================================
std::string SmartOrganizer::MoveFileTo(
    const std::string& src, const std::string& destDir)
{
    fs::path pSrc = fs::u8path(src);
    fs::path pDest = fs::u8path(destDir);
    fs::path pOut = pDest / pSrc.filename();

    if (fs::exists(pOut)) {
        std::string base = pSrc.stem().string(), ext = pSrc.extension().string();
        int i = 1;
        do { pOut = pDest / (base + "_(" + std::to_string(i++) + ")" + ext); } while (fs::exists(pOut) && i < 999);
    }

    std::error_code ec;
    for (int t = 0; t < 3; t++) {
        fs::rename(pSrc, pOut, ec);
        if (!ec) return pOut.string();
        if (ec.value() == 32) {
            std::this_thread::sleep_for(std::chrono::milliseconds(800));
            continue;
        }
        fs::copy(pSrc, pOut, fs::copy_options::overwrite_existing, ec);
        if (!ec) { fs::remove(pSrc); return pOut.string(); }
        break;
    }
    return "";
}

// =============================================================
// JSON CÂY
// =============================================================
static json NodeToJ(const FolderNode& n) {
    json j;
    j["name"] = n.name; j["fullPath"] = n.fullPath;
    j["description"] = n.description; j["fileCount"] = n.fileCount;
    j["children"] = json::object();
    for (const auto& [k, v] : n.children) j["children"][k] = NodeToJ(v);
    return j;
}
static FolderNode JToNode(const json& j) {
    FolderNode n;
    n.name = j.value("name", "");
    n.fullPath = j.value("fullPath", "");
    n.description = j.value("description", "");
    n.fileCount = j.value("fileCount", 0);
    if (j.contains("children") && j["children"].is_object())
        for (auto& [k, v] : j["children"].items()) n.children[k] = JToNode(v);
    return n;
}

void SmartOrganizer::LoadFolderTree() {
    std::ifstream f(m_treeJsonPath);
    if (!f.is_open()) return;
    try { json j; f >> j; m_root = JToNode(j); }
    catch (...) {
        m_root = FolderNode();
        m_root.name = "YuyukoFiles"; m_root.fullPath = m_baseFolder;
    }
}
void SmartOrganizer::SaveFolderTree() {
    std::ofstream f(m_treeJsonPath);
    if (f.is_open()) f << NodeToJ(m_root).dump(2, ' ', false, json::error_handler_t::replace);
}
void SmartOrganizer::ResetTree() {
    m_root = FolderNode();
    m_root.name = "YuyukoFiles"; m_root.fullPath = m_baseFolder;
    SaveFolderTree();
}

// In cây
void SmartOrganizer::PrintTreeRecursive(
    const FolderNode& n, const std::string& pfx, std::string& out) const
{
    if (!n.name.empty() && n.name != "YuyukoFiles") {
        out += pfx + u8"📁 " + n.name;
        if (n.fileCount > 0) out += " (" + std::to_string(n.fileCount) + " file)";
        out += "\n";
    }
    std::string cp = (n.name == "YuyukoFiles") ? "  " : pfx + "  ";
    for (const auto& [k, v] : n.children) PrintTreeRecursive(v, cp, out);
}
std::string SmartOrganizer::PrintTree() const {
    if (m_root.children.empty())
        return u8"📂 Chua co thu muc nao!\nKeo tha file vao Yuyuko de bat dau~";
    int tf = 0, tfi = 0; GetStats(tf, tfi);
    std::string out;
    out += u8"🌳 CAY THU MUC YUYUKO\n📂 " + m_baseFolder + "\n";
    PrintTreeRecursive(m_root, "", out);
    out += u8"\n─── " + std::to_string(tf) + u8" thu muc | " + std::to_string(tfi) + u8" file";
    return out;
}

void SmartOrganizer::CountRecursive(const FolderNode& n, int& fc, int& fic) const {
    fc += (int)n.children.size(); fic += n.fileCount;
    for (const auto& [k, v] : n.children) CountRecursive(v, fc, fic);
}
void SmartOrganizer::GetStats(int& of, int& ofi) const {
    of = ofi = 0; CountRecursive(m_root, of, ofi);
}

// Tiện ích
void SmartOrganizer::SetBaseFolder(const std::string& nb) {
    m_baseFolder = nb; m_treeJsonPath = nb + "\\folder_tree.json";
    CreateDirRecursive(m_baseFolder);
}
std::vector<std::string> SmartOrganizer::SplitPath(const std::string& path) {
    std::vector<std::string> v;
    std::istringstream ss(path); std::string t;
    while (std::getline(ss, t, '/')) {
        t.erase(0, t.find_first_not_of(" \t"));
        if (!t.empty()) t.erase(t.find_last_not_of(" \t") + 1);
        if (!t.empty()) v.push_back(t);
    }
    return v;
}
bool SmartOrganizer::CreateDirRecursive(const std::string& path) {
    // Đường dẫn là UTF-8; CreateDirectoryA hiểu theo bảng mã ANSI nên tên có dấu sẽ ra chữ rác.
    try {
        std::error_code ec;
        fs::create_directories(fs::u8path(path), ec);
        return !ec;
    }
    catch (const std::exception&) {}   // không phải UTF-8 (đường dẫn ANSI từ GetModuleFileNameA): đi đường cũ
    std::string cur;
    for (char c : path) {
        cur += c;
        if ((c == '\\' || c == '/') && cur.size() >= 3) CreateDirectoryA(cur.c_str(), NULL);
    }
    BOOL ok = CreateDirectoryA(path.c_str(), NULL);
    return ok || GetLastError() == ERROR_ALREADY_EXISTS;
}
std::string SmartOrganizer::NodeToJson(const FolderNode& n, int i) const {
    return NodeToJ(n).dump(i, ' ', false, json::error_handler_t::replace);
}
bool SmartOrganizer::JsonToNode(const std::string& s, FolderNode& out) {
    try { out = JToNode(json::parse(s)); return true; }
    catch (...) { return false; }
}
