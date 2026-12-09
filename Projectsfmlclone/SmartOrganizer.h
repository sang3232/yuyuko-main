#pragma once
#ifndef SMART_ORGANIZER_H
#define SMART_ORGANIZER_H
// =============================================================
// MODULE: SmartOrganizer.h  PHIÊN BẢN 2.0
// CẢI TIẾN SO VỚI V1:
//   - BuildTreeSummary(): xuất cây hiện có thành chuỗi gửi AI
//   - Prompt v2: AI ưu tiên tái dùng thư mục cũ, tối đa 2 cấp
//   - ParseCategoryResponse: cắt cứng >= 3 cấp -> chỉ giữ Cap1/Cap2
//   - [28/10/2026] Gọi OpenRouter (DeepSeek V4.1 Flash, dự phòng Llama 3.3 70B) thay Groq
//   - Temperature 0.1 (nhất quán) thay vì 0.3
// =============================================================

#include <string>
#include <vector>
#include <map>
#include <functional>

struct FolderNode {
    std::string name;
    std::string fullPath;
    std::string description;
    int fileCount = 0;
    std::map<std::string, FolderNode> children;
};

struct ClassifyResult {
    bool        success = false;
    std::string categoryPath;   // VD: "Hoc_Tap/Toan"
    std::string reasoning;
    std::string destFolder;
    std::string errorMsg;
};

class SmartOrganizer {
public:
    // layKhoaOpenRouter: trả key sk-or-... hiện tại — đọc lại mỗi lần gọi nên đổi key giữa chừng vẫn ăn.
    SmartOrganizer(const std::string& baseFolder, std::function<std::string()> layKhoaOpenRouter);
    ~SmartOrganizer() = default;

    // Phân loại 1 file (di chuyển vào YuyukoFiles/...)
    void          ClassifyAndMoveAsync(const std::string& filePath,
        std::function<void(ClassifyResult)> callback);
    ClassifyResult ClassifyAndMove(const std::string& filePath);

    // Dọn dẹp hàng loạt 1 thư mục (tại chỗ, không di chuyển ra ngoài)
    void CleanFolderDialog(std::function<void(std::string)> logCallback);
    ClassifyResult ClassifyAndMoveInPlace(const std::string& filePath,
        const std::string& currentDir);

    // Quản lý cây
    void              LoadFolderTree();
    void              SaveFolderTree();
    void              ResetTree();
    const FolderNode& GetRootNode() const { return m_root; }
    std::string       PrintTree() const;

    // Tiện ích
    void        SetBaseFolder(const std::string& newBase);
    std::string GetBaseFolder() const { return m_baseFolder; }
    void        GetStats(int& outFolders, int& outFiles) const;

private:
    std::string m_baseFolder;
    std::function<std::string()> m_layKhoa;
    std::string m_treeJsonPath;
    FolderNode  m_root;

    // Hàm nội bộ
    std::string PickFolderDialog();
    std::string ExtractFilePreview(const std::string& filePath);
    std::string BuildTreeSummary() const;          // ← MỚI: tóm tắt cây để gửi AI
    // Thay vì chỉ nhận filePreview, thêm 1 biến contextFolders
    std::string AskModelForCategory(const std::string& filePreview, const std::string& contextFolders = "");
    bool        ParseCategoryResponse(const std::string& jsonResponse,
        std::string& outCategoryPath,
        std::string& outReasoning);
    std::string EnsureFolderExists(const std::string& categoryPath);
    std::string MoveFileTo(const std::string& srcPath, const std::string& destFolder);

    std::vector<std::string> SplitPath(const std::string& path);
    bool        CreateDirRecursive(const std::string& path);
    void        PrintTreeRecursive(const FolderNode& node,
        const std::string& prefix,
        std::string& output) const;
    void        CountRecursive(const FolderNode& node, int& fc, int& fileC) const;
    std::string NodeToJson(const FolderNode& node, int indent) const;
    bool        JsonToNode(const std::string& json, FolderNode& outNode);
};

#endif // SMART_ORGANIZER_H
