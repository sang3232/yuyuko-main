#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <locale>
#include <string>
#include <utility>
#include <vector>
#include "json.hpp"

// Compile-time module feature switches (default ON = 1).
// To build Core Yuyuko without optional subsystems (e.g. clean GitHub builds), pass:
//   -DYUYUKO_NO_COMIC_REVIEW  (or -DYUYUKO_ENABLE_COMIC_REVIEW=0)
//   -DYUYUKO_NO_ZALO_BOT      (or -DYUYUKO_ENABLE_ZALO_BOT=0)
//   -DYUYUKO_NO_DOC_AGENT     (or -DYUYUKO_ENABLE_DOC_AGENT=0)
#ifndef YUYUKO_ENABLE_COMIC_REVIEW
#  ifdef YUYUKO_NO_COMIC_REVIEW
#    define YUYUKO_ENABLE_COMIC_REVIEW 0
#  else
#    define YUYUKO_ENABLE_COMIC_REVIEW 1
#  endif
#endif

#ifndef YUYUKO_ENABLE_ZALO_BOT
#  ifdef YUYUKO_NO_ZALO_BOT
#    define YUYUKO_ENABLE_ZALO_BOT 0
#  else
#    define YUYUKO_ENABLE_ZALO_BOT 1
#  endif
#endif

#ifndef YUYUKO_ENABLE_DOC_AGENT
#  ifdef YUYUKO_NO_DOC_AGENT
#    define YUYUKO_ENABLE_DOC_AGENT 0
#  else
#    define YUYUKO_ENABLE_DOC_AGENT 1
#  endif
#endif

namespace YuyukoModules {

enum class ModuleCheDo { AUTO = 0, BAT = 1, TAT = 2 };

struct TrangThaiComicReview {
	bool daBienDich = (YUYUKO_ENABLE_COMIC_REVIEW != 0);
	ModuleCheDo cheDo = ModuleCheDo::AUTO;
	bool coAgentLocal = false;    // yuyuko_story_agent.py
	bool coAgentCloud = false;    // yuyuko_story_agent_cloud.py
	bool coPhongDung = false;     // bang_tien_do.py
	bool coChupNgam = false;      // chup_ngam.py
	bool coToMau = false;         // colorize_agent.py
	bool coSapXepGiong = false;   // script_arranger.py
	bool coBaoCao = false;        // pipeline_report.py
	bool coGiongThu = false;      // voice_preview.py
	bool coTiengTruoc = false;    // tieng_truoc.py
	bool coScriptNao = false;     // any core pipeline script found
	bool kichHoat = false;        // effective availability
	bool phongDungKichHoat = false;
};

struct TrangThaiZaloBot {
	bool daBienDich = (YUYUKO_ENABLE_ZALO_BOT != 0);
	ModuleCheDo cheDo = ModuleCheDo::AUTO;
	bool coHopThu = false;        // yuyuko_hop_thu.jsonl or .vitri
	bool coThuMucBot = false;     // C:\zalobot or configured bot dir
	bool coAppZalo = false;       // Zalo.exe present on machine
	bool hopThuKichHoat = false;  // inbox watcher enabled
	bool appZaloKichHoat = false; // desktop Zalo launcher enabled
};

struct TrangThaiDocAgent {
	bool daBienDich = (YUYUKO_ENABLE_DOC_AGENT != 0);
	ModuleCheDo cheDo = ModuleCheDo::AUTO;
	bool coScript = false;        // yuyuko_doc_agent.py
	bool kichHoat = false;
};

struct TrangThaiHopThuZalo {
	bool daNapViTri = false;
	std::uintmax_t viTri = 0;
};

struct KetQuaHopThuZalo {
	bool daDoc = false;
	std::vector<std::pair<std::string, bool>> thongBaoMoi; // (message, isReminder)
	struct TaskMoi {
		std::string tieuDe;
		std::string ghiChu;
		std::string ngay;
		int gio = 7;
		int phut = 0;
	};
	std::vector<TaskMoi> taskMoi;
};

struct YuyukoSecrets {
	std::string openrouterKey;
	std::string googleKey;
	std::string tavilyKey;
	std::string telegramBotToken;
	std::string telegramChatId;
};

inline bool LaChuoiPlaceholder(const std::string& raw) {
	if (raw.empty()) return true;
	size_t b = 0, e = raw.size();
	while (b < e && (unsigned char)raw[b] <= ' ') b++;
	while (e > b && (unsigned char)raw[e - 1] <= ' ') e--;
	if (b >= e) return true;
	const std::string s = raw.substr(b, e - b);
	return s.rfind("YOUR_", 0) == 0 || s.rfind("TOKEN_", 0) == 0 || s == "<REQUIRED>";
}

inline std::string LayBienMoiTruong(const char* name) {
	if (!name || !*name) return "";
	DWORD n = GetEnvironmentVariableA(name, NULL, 0);
	if (n <= 1) return "";
	std::string out(n, '\0');
	DWORD got = GetEnvironmentVariableA(name, &out[0], n);
	if (got == 0) return "";
	out.resize(got);
	return out;
}

inline void DocSecretsTuJson(const nlohmann::json& j, YuyukoSecrets& out) {
	if (!j.is_object()) return;
	auto pick = [&](const char* k1, const char* k2, std::string& dst) {
		for (const char* k : { k1, k2 }) {
			if (!k) continue;
			if (j.contains(k) && j[k].is_string()) {
				std::string v = j[k].get<std::string>();
				if (!LaChuoiPlaceholder(v)) { dst = v; return; }
			}
		}
	};
	pick("openrouter_key", "openrouter_api_key", out.openrouterKey);
	pick("google_key", "gemini_api_key", out.googleKey);
	pick("tavily_key", "tavily_api_key", out.tavilyKey);
	pick("telegram_bot_token", "telegram_token", out.telegramBotToken);
	pick("telegram_chat_id", nullptr, out.telegramChatId);
}

inline bool NapSecretsTuTep(const std::filesystem::path& secretsPath, YuyukoSecrets& out) {
	std::error_code ec;
	if (secretsPath.empty() || !std::filesystem::exists(secretsPath, ec)) return false;
	try {
		std::ifstream f(secretsPath);
		if (!f.is_open()) return false;
		nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded()) return false;
		DocSecretsTuJson(j, out);
		return true;
	}
	catch (...) { return false; }
}

inline void BoSungSecretsTuMoiTruong(YuyukoSecrets& out) {
	auto fallback = [&](const char* e1, const char* e2, std::string& dst) {
		if (!LaChuoiPlaceholder(dst)) return;
		for (const char* en : { e1, e2 }) {
			if (!en) continue;
			std::string v = LayBienMoiTruong(en);
			if (!LaChuoiPlaceholder(v)) { dst = v; return; }
		}
	};
	fallback("YUYUKO_OPENROUTER_API_KEY", "OPENROUTER_API_KEY", out.openrouterKey);
	fallback("YUYUKO_GOOGLE_API_KEY", "GOOGLE_API_KEY", out.googleKey);
	fallback("YUYUKO_TAVILY_API_KEY", "TAVILY_API_KEY", out.tavilyKey);
	fallback("YUYUKO_TELEGRAM_BOT_TOKEN", nullptr, out.telegramBotToken);
	fallback("YUYUKO_TELEGRAM_CHAT_ID", nullptr, out.telegramChatId);
}

inline std::string& CheDoComicRuntime() {
	static std::string v = "auto";
	return v;
}
inline std::string& CheDoZaloRuntime() {
	static std::string v = "auto";
	return v;
}
inline std::string& CheDoDocAgentRuntime() {
	static std::string v = "auto";
	return v;
}

inline std::string ChuanHoaChuThuong(const std::string& raw) {
	size_t b = 0;
	size_t e = raw.size();
	while (b < e && (unsigned char)raw[b] <= ' ') b++;
	while (e > b && (unsigned char)raw[e - 1] <= ' ') e--;
	std::string out = raw.substr(b, e - b);
	for (char& ch : out) {
		ch = (char)std::tolower((unsigned char)ch);
	}
	return out;
}

inline ModuleCheDo PhanTichCheDo(const std::string& raw) {
	const std::string s = ChuanHoaChuThuong(raw);
	if (s == "on" || s == "bat" || s == "enable" || s == "enabled" || s == "true" || s == "1") {
		return ModuleCheDo::BAT;
	}
	if (s == "off" || s == "tat" || s == "disable" || s == "disabled" || s == "false" || s == "0") {
		return ModuleCheDo::TAT;
	}
	return ModuleCheDo::AUTO;
}

inline const char* TenCheDo(ModuleCheDo c) {
	switch (c) {
	case ModuleCheDo::BAT: return "on";
	case ModuleCheDo::TAT: return "off";
	default: return "auto";
	}
}

inline std::string ChuanHoaCheDo(const std::string& raw) {
	return TenCheDo(PhanTichCheDo(raw));
}

inline void DatCheDoRuntime(const std::string& comic, const std::string& zalo, const std::string& docAgent) {
	CheDoComicRuntime() = ChuanHoaCheDo(comic);
	CheDoZaloRuntime() = ChuanHoaCheDo(zalo);
	CheDoDocAgentRuntime() = ChuanHoaCheDo(docAgent);
}

inline std::string DocCheDoTuJson(const nlohmann::json& j, const char* flatKey, const char* nestedKey,
	const std::string& fallback = "auto") {
	auto parseVal = [&](const nlohmann::json& val) -> std::string {
		if (val.is_string()) return ChuanHoaCheDo(val.get<std::string>());
		if (val.is_boolean()) return val.get<bool>() ? "on" : "off";
		return ChuanHoaCheDo(fallback);
	};
	if (j.contains(flatKey) && (j[flatKey].is_string() || j[flatKey].is_boolean())) {
		return parseVal(j[flatKey]);
	}
	if (j.contains("modules") && j["modules"].is_object()) {
		const auto& m = j["modules"];
		if (m.contains(nestedKey) && (m[nestedKey].is_string() || m[nestedKey].is_boolean())) {
			return parseVal(m[nestedKey]);
		}
	}
	return ChuanHoaCheDo(fallback);
}

inline bool TepTonTaiAnToan(const std::filesystem::path& p) {
	if (p.empty()) return false;
	std::error_code ec;
	return std::filesystem::exists(p, ec);
}

inline std::filesystem::path ThuMucExeHienTai() {
	wchar_t buf[MAX_PATH] = { 0 };
	DWORD n = GetModuleFileNameW(NULL, buf, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) return std::filesystem::path();
	return std::filesystem::path(buf).parent_path();
}

inline std::filesystem::path TimDuongDanZaloMacDinh() {
	wchar_t buf[MAX_PATH] = { 0 };
	DWORD n = ExpandEnvironmentStringsW(L"%LocalAppData%\\Programs\\Zalo\\Zalo.exe", buf, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) return std::filesystem::path();
	return std::filesystem::path(buf);
}

inline TrangThaiComicReview KiemTraComicReview(const std::filesystem::path& exeDir, ModuleCheDo cheDo,
	bool daBienDich = (YUYUKO_ENABLE_COMIC_REVIEW != 0)) {
	TrangThaiComicReview st;
	st.daBienDich = daBienDich;
	st.cheDo = cheDo;
	if (!exeDir.empty()) {
		st.coAgentLocal = TepTonTaiAnToan(exeDir / "yuyuko_story_agent.py");
		st.coAgentCloud = TepTonTaiAnToan(exeDir / "yuyuko_story_agent_cloud.py");
		st.coPhongDung = TepTonTaiAnToan(exeDir / "bang_tien_do.py");
		st.coChupNgam = TepTonTaiAnToan(exeDir / "chup_ngam.py");
		st.coToMau = TepTonTaiAnToan(exeDir / "colorize_agent.py");
		st.coSapXepGiong = TepTonTaiAnToan(exeDir / "script_arranger.py");
		st.coBaoCao = TepTonTaiAnToan(exeDir / "pipeline_report.py");
		st.coGiongThu = TepTonTaiAnToan(exeDir / "voice_preview.py");
		st.coTiengTruoc = TepTonTaiAnToan(exeDir / "tieng_truoc.py");
		st.coScriptNao = st.coAgentLocal || st.coAgentCloud || st.coPhongDung ||
			st.coChupNgam || st.coToMau || st.coSapXepGiong || st.coBaoCao;
	}
	if (!st.daBienDich || st.cheDo == ModuleCheDo::TAT) {
		st.kichHoat = false;
		st.phongDungKichHoat = false;
	}
	else if (st.cheDo == ModuleCheDo::BAT) {
		st.kichHoat = true;
		st.phongDungKichHoat = st.coPhongDung;
	}
	else {
		st.kichHoat = st.coScriptNao;
		st.phongDungKichHoat = st.coPhongDung;
	}
	return st;
}

inline TrangThaiZaloBot KiemTraZaloBot(const std::filesystem::path& exeDir,
	const std::filesystem::path& zaloExePath,
	const std::filesystem::path& zaloBotDir,
	ModuleCheDo cheDo,
	bool daBienDich = (YUYUKO_ENABLE_ZALO_BOT != 0)) {
	TrangThaiZaloBot st;
	st.daBienDich = daBienDich;
	st.cheDo = cheDo;
	if (!exeDir.empty()) {
		st.coHopThu = TepTonTaiAnToan(exeDir / "yuyuko_hop_thu.jsonl") ||
			TepTonTaiAnToan(exeDir / "yuyuko_hop_thu.vitri");
	}
	st.coThuMucBot = TepTonTaiAnToan(zaloBotDir);
	st.coAppZalo = TepTonTaiAnToan(zaloExePath);

	if (!st.daBienDich || st.cheDo == ModuleCheDo::TAT) {
		st.hopThuKichHoat = false;
		st.appZaloKichHoat = false;
	}
	else if (st.cheDo == ModuleCheDo::BAT) {
		st.hopThuKichHoat = true;
		st.appZaloKichHoat = st.coAppZalo;
	}
	else {
		st.hopThuKichHoat = st.coHopThu || st.coThuMucBot;
		st.appZaloKichHoat = st.coAppZalo;
	}
	return st;
}

inline TrangThaiDocAgent KiemTraDocAgent(const std::filesystem::path& exeDir, ModuleCheDo cheDo,
	bool daBienDich = (YUYUKO_ENABLE_DOC_AGENT != 0)) {
	TrangThaiDocAgent st;
	st.daBienDich = daBienDich;
	st.cheDo = cheDo;
	st.coScript = !exeDir.empty() && TepTonTaiAnToan(exeDir / "yuyuko_doc_agent.py");
	st.kichHoat = st.daBienDich && st.cheDo != ModuleCheDo::TAT && st.coScript;
	return st;
}

inline bool LaTenLenhZalo(const std::string& dynamicApp) {
	if (dynamicApp.empty()) return false;
	std::filesystem::path p(dynamicApp);
	std::string name = ChuanHoaChuThuong(p.filename().string());
	return name == "zalo.exe" || name == "zalo";
}

inline bool LaYeuCauZalo(int appId, const std::string& dynamicApp) {
	return appId == 206 || (appId == 999 && LaTenLenhZalo(dynamicApp));
}

// Resolves target application path safely before ShellExecuteA.
// Returns false cleanly when Zalo is disabled, compiled out, or missing on disk,
// avoiding Windows modal "cannot find file" error dialogs.
inline bool ChonDichMoApp(int appId, const std::string& dynamicApp,
	const std::filesystem::path& zaloExePath,
	ModuleCheDo cheDoZalo,
	bool zaloCompiledIn,
	std::string& outTarget,
	bool& outBiChanZalo) {
	outTarget.clear();
	outBiChanZalo = false;

	if (LaYeuCauZalo(appId, dynamicApp)) {
		if (!zaloCompiledIn || cheDoZalo == ModuleCheDo::TAT || !TepTonTaiAnToan(zaloExePath)) {
			outBiChanZalo = true;
			return false;
		}
		outTarget = zaloExePath.u8string();
		return true;
	}

	if (appId == 201) outTarget = "calc.exe";
	else if (appId == 202) outTarget = "explorer.exe";
	else if (appId == 203) outTarget = "notepad.exe";
	else if (appId == 204) outTarget = "ms-settings:";
	else if (appId == 205) outTarget = "ms-clock:";
	else if (appId == 207) outTarget = "ms-photos:";
	else if (appId == 208) outTarget = "msedge.exe";
	else if (appId == 999 && !dynamicApp.empty()) outTarget = dynamicApp;

	return !outTarget.empty();
}

// Reads newly appended lines from Zalo bot IPC inbox safely.
// No-ops cleanly with zero filesystem side effects when Zalo Bot module is off/compiled out/absent.
inline KetQuaHopThuZalo XuLyHopThuZaloTai(const std::filesystem::path& exeDir,
	const std::filesystem::path& zaloBotDir,
	ModuleCheDo cheDo,
	bool daBienDich,
	TrangThaiHopThuZalo& trangThai,
	std::time_t bayGio) {
	KetQuaHopThuZalo kq;
	if (!daBienDich || cheDo == ModuleCheDo::TAT || exeDir.empty()) return kq;

	const std::filesystem::path duong = exeDir / "yuyuko_hop_thu.jsonl";
	const std::filesystem::path duongViTri = exeDir / "yuyuko_hop_thu.vitri";

	if (cheDo == ModuleCheDo::AUTO) {
		const bool coHop = TepTonTaiAnToan(duong) || TepTonTaiAnToan(duongViTri);
		const bool coDir = TepTonTaiAnToan(zaloBotDir);
		if (!coHop && !coDir) return kq;
	}

	try {
		if (!trangThai.daNapViTri) {
			trangThai.daNapViTri = true;
			std::ifstream fv(duongViTri);
			if (!(fv >> trangThai.viTri)) trangThai.viTri = 0;
		}
		std::error_code ec;
		const std::uintmax_t kichThuoc = std::filesystem::file_size(duong, ec);
		if (ec) return kq;
		if (kichThuoc < trangThai.viTri) trangThai.viTri = 0;
		if (kichThuoc == trangThai.viTri) return kq;

		std::ifstream f(duong, std::ios::binary);
		if (!f.is_open()) return kq;
		f.seekg((std::streamoff)trangThai.viTri);
		std::string phan((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		const size_t cuoi = phan.rfind('\n');
		if (cuoi == std::string::npos) return kq;
		trangThai.viTri += cuoi + 1;
		kq.daDoc = true;

		size_t dau = 0;
		while (dau <= cuoi) {
			const size_t het = phan.find('\n', dau);
			std::string dong = phan.substr(dau, het - dau);
			dau = het + 1;
			if (!dong.empty() && dong.back() == '\r') dong.pop_back();
			if (dong.empty()) continue;
			try {
				nlohmann::json j = nlohmann::json::parse(dong);
				const std::string loai = j.value("loai", std::string());
				if (loai == "lich_moi") {
					KetQuaHopThuZalo::TaskMoi t;
					t.tieuDe = j.value("tieu_de", std::string(u8"Việc từ Zalo"));
					t.ghiChu = j.value("ghi_chu", std::string());
					t.ngay = j.value("ngay", std::string());
					t.gio = j.value("gio", 7);
					t.phut = j.value("phut", 0);
					kq.taskMoi.push_back(t);
					continue;
				}
				const std::string noiDung = j.value("noi_dung", std::string());
				if (noiDung.empty() || (double)bayGio - j.value("t", 0.0) > 30 * 60) continue;
				kq.thongBaoMoi.push_back({ noiDung, loai == "nhac" });
				if (kq.thongBaoMoi.size() > 10) kq.thongBaoMoi.erase(kq.thongBaoMoi.begin());
			}
			catch (...) {}
		}

		std::ofstream fv(duongViTri, std::ios::trunc);
		fv.imbue(std::locale::classic());
		if (fv.is_open()) fv << trangThai.viTri;
	}
	catch (...) {}
	return kq;
}

inline TrangThaiComicReview KiemTraComicReviewHienTai() {
	return KiemTraComicReview(ThuMucExeHienTai(), PhanTichCheDo(CheDoComicRuntime()));
}

inline TrangThaiZaloBot KiemTraZaloBotHienTai() {
	return KiemTraZaloBot(ThuMucExeHienTai(), TimDuongDanZaloMacDinh(),
		std::filesystem::path("C:\\zalobot"), PhanTichCheDo(CheDoZaloRuntime()));
}

inline TrangThaiDocAgent KiemTraDocAgentHienTai() {
	return KiemTraDocAgent(ThuMucExeHienTai(), PhanTichCheDo(CheDoDocAgentRuntime()));
}

} // namespace YuyukoModules
