// =============================================================
// BỘ TEST LOGIC CƠ BẢN CỦA SHIMEJI
// Gọi thẳng code thật: include FileName.cpp và đổi tên main() của app, nên không phải sửa
// một dòng nào trong mã nguồn. main() của app KHÔNG chạy, vì vậy test không mở cửa sổ,
// không gọi mạng và không khởi động các luồng nền.
// Mọi tệp ghi ra đều nằm cạnh exe test (tests\build), không đụng dữ liệu ở x64\Release.
// =============================================================
#define main shimeji_app_main
#include "../FileName.cpp"
#undef main

#include <functional>

// ─── Khung test tối giản ─────────────────────────────────────
struct LoiTest { std::string chiTiet; };
struct MotTest { const char* nhom; const char* ten; void (*ham)(); };
static std::vector<MotTest>& DsTest() { static std::vector<MotTest> ds; return ds; }
struct DangKy { DangKy(const char* n, const char* t, void (*h)()) { DsTest().push_back({ n, t, h }); } };

#define TEST(nhom, ten) \
	static void nhom##_##ten(); \
	static DangKy dk_##nhom##_##ten(#nhom, #ten, nhom##_##ten); \
	static void nhom##_##ten()

static std::string ChoIn(const std::string& s) { return "\"" + s + "\""; }
static std::string ChoIn(const char* s) { return ChoIn(std::string(s)); }
static std::string ChoIn(bool b) { return b ? "true" : "false"; }
template <typename T> static std::string ChoIn(const T& v) { return std::to_string(v); }

#define KIEM(dk) do { if (!(dk)) throw LoiTest{ std::string("Sai: " #dk " (dòng ") + std::to_string(__LINE__) + ")" }; } while (0)
#define BANG(thuc, mong) do { auto _t = (thuc); auto _m = (mong); if (!(_t == _m)) \
	throw LoiTest{ "Dòng " + std::to_string(__LINE__) + ": " #thuc "\n      nhận:  " + ChoIn(_t) + "\n      mong:  " + ChoIn(_m) }; } while (0)

// ─── Tiện ích ────────────────────────────────────────────────
static fs::path CanhExe(const std::string& ten) { return fs::u8path(GetExePath()) / fs::u8path(ten); }
static void Xoa(const std::string& ten) { std::error_code ec; fs::remove(CanhExe(ten), ec); }
static void GhiTep(const fs::path& p, const std::string& nd) { std::ofstream f(p, std::ios::binary); f << nd; }
static std::string DocTep(const fs::path& p) {
	std::ifstream f(p, std::ios::binary);
	return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static fs::path ThuMucTam(const std::string& ten) {
	fs::path p = CanhExe("_sandbox") / ten;
	std::error_code ec; fs::remove_all(p, ec); fs::create_directories(p, ec);
	return p;
}
static std::tm Ngay(int nam, int thang, int ngay) {
	std::tm t = {}; t.tm_year = nam - 1900; t.tm_mon = thang - 1; t.tm_mday = ngay; t.tm_hour = 12;
	std::mktime(&t);
	return t;
}

// Gọi hàm private của SmartOrganizer mà không sửa lớp (mẹo explicit instantiation, đúng chuẩn C++).
template <typename Tag, typename Tag::type M> struct Mo { friend typename Tag::type Lay(Tag) { return M; } };
struct TagParse { using type = bool (SmartOrganizer::*)(const std::string&, std::string&, std::string&); friend type Lay(TagParse); };
struct TagEnsure { using type = std::string(SmartOrganizer::*)(const std::string&); friend type Lay(TagEnsure); };
struct TagMove { using type = std::string(SmartOrganizer::*)(const std::string&, const std::string&); friend type Lay(TagMove); };
template struct Mo<TagParse, &SmartOrganizer::ParseCategoryResponse>;
template struct Mo<TagEnsure, &SmartOrganizer::EnsureFolderExists>;
template struct Mo<TagMove, &SmartOrganizer::MoveFileTo>;

// ─── Chuỗi và UTF-8 ──────────────────────────────────────────
TEST(Chuoi, CatUTF8_khong_cat_ngang_ky_tu) {
	BANG(CatUTF8(u8"Việt", 3), std::string("Vi"));    // "ệ" chiếm byte 2-4, cắt giữa thì phải lùi về đầu chữ
	BANG(CatUTF8(u8"Việt", 4), std::string("Vi"));
	BANG(CatUTF8(u8"Việt", 5), std::string(u8"Việ"));
	BANG(CatUTF8(u8"Việt", 100), std::string(u8"Việt"));
	BANG(CatUTF8("", 5), std::string(""));
}
TEST(Chuoi, CatUTF8Cham_chi_them_ba_cham_khi_co_cat) {
	BANG(CatUTF8Cham("abc", 3), std::string("abc"));
	BANG(CatUTF8Cham("abcd", 3), std::string("abc..."));
}
TEST(Chuoi, SoOHienThi_dem_dung_o) {
	BANG(SoOHienThi("abc"), 3);
	BANG(SoOHienThi(u8"Việt"), 4);
	BANG(SoOHienThi(u8"🌸"), 2);
}
TEST(Chuoi, CatTheoO_giu_trong_gioi_han) {
	BANG(CatTheoO(u8"Việt Nam", 4), std::string(u8"Việt"));
	BANG(CatTheoO("abc", 0), std::string(""));
	BANG(CatTheoO(u8"a🌸b", 2), std::string("a"));    // emoji 2 ô không lọt vào ô còn lại
}
TEST(Chuoi, UrlEncode) {
	BANG(UrlEncode("a b-c_d.e~"), std::string("a%20b-c_d.e~"));
	BANG(UrlEncode(u8"ệ"), std::string("%E1%BB%87"));
	BANG(UrlEncode("a&b=c"), std::string("a%26b%3Dc"));
}
TEST(Chuoi, Base64_vector_chuan) {
	auto b = [](const char* s) { return base64_encode((const unsigned char*)s, (unsigned)strlen(s)); };
	BANG(b(""), std::string(""));
	BANG(b("f"), std::string("Zg=="));
	BANG(b("fo"), std::string("Zm8="));
	BANG(b("foo"), std::string("Zm9v"));
	BANG(b("foobar"), std::string("Zm9vYmFy"));
}
TEST(Chuoi, GetDomainFromUrl_duong_dan_thuong) {
	BANG(GetDomainFromUrl("https://www.example.com/a/b"), std::string("example.com"));
	BANG(GetDomainFromUrl("example.com"), std::string("example.com"));
}
TEST(Chuoi, GetDomainFromUrl_bo_cong_va_query) {
	BANG(GetDomainFromUrl("https://example.com:8080/a"), std::string("example.com"));
	BANG(GetDomainFromUrl("https://example.com?x=1"), std::string("example.com"));
}
TEST(Chuoi, XungHo_theo_canh_gioi) {
	BANG(XungHo(5, false), std::string(u8"em"));
	BANG(XungHo(1, true), std::string(u8"Ta"));
	BANG(XungHo(3, true), std::string(u8"Bổn tọa"));
	BANG(XungHo(4, true), std::string(u8"Bản Tôn"));
}
TEST(Chuoi, ModelChatOpenRouter_doi_id_cu) {
	BANG(ModelChatOpenRouter("llama-3.3-70b-versatile"), std::string("meta-llama/llama-3.3-70b-instruct"));
	BANG(ModelChatOpenRouter(""), std::string("deepseek/deepseek-v4.1-flash"));
	BANG(ModelChatOpenRouter("openai/gpt-oss-120b"), std::string("openai/gpt-oss-120b"));
}
#if YUYUKO_ENABLE_COMIC_REVIEW
TEST(Chuoi, TenTruyen_tu_tieu_de_tab) {
	BANG(TenTruyenTuTieuDeTab("Solo Leveling Chapter 12 - MangaDex - Google Chrome"), std::string("Solo Leveling"));
	BANG(TenTruyenTuTieuDeTab(u8"Đấu Phá Thương Khung Chương 5 | NetTruyen - Microsoft Edge"), std::string(u8"Đấu Phá Thương Khung"));
	BANG(TenTruyenTuTieuDeTab("New Tab - Google Chrome"), std::string(""));
}
#endif
TEST(Chuoi, AutoWrapText_tu_dau_qua_dai_khong_tao_dong_trong) {
	sf::Font font; KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	sf::String ra = AutoWrapText("Sieuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuudai ngan", font, 16, 60.f);
	KIEM(ra.getSize() > 0);
	BANG((unsigned)ra[0] == (unsigned)'\n', false);
}

// ─── Thời gian và phụ đề ─────────────────────────────────────
TEST(ThoiGian, FormatDurationVN) {
	BANG(FormatDurationVN(5), std::string(u8"5 giây"));
	BANG(FormatDurationVN(59.6), std::string(u8"1 phút 0 giây"));
	BANG(FormatDurationVN(3661), std::string(u8"1 giờ 1 phút 1 giây"));
	BANG(FormatDurationVN(-3), std::string(u8"0 giây"));
}
TEST(ThoiGian, GioSrt_GioMoc) {
	BANG(GioSrt(3723004), std::string("01:02:03,004"));
	BANG(GioMoc(65, false), std::string("01:05"));
	BANG(GioMoc(3725, true), std::string("1:02:05"));
}
TEST(ThoiGian, DocSrt_co_BOM_va_CRLF) {
	fs::path p = ThuMucTam("srt") / "a.srt";
	GhiTep(p, "\xEF\xBB\xBF" "1\r\n00:00:01,000 --> 00:00:02,500\r\nDong mot\r\nDong hai\r\n\r\n2\r\n00:00:03,000 --> 00:00:04,000\r\nCau hai\r\n");
	std::vector<CauSrt> ds;
	KIEM(DocSrt(p, ds));
	BANG((int)ds.size(), 2);
	BANG(ds[0].t0, 1000LL);
	BANG(ds[0].t1, 2500LL);
	BANG(ds[0].chu, std::string("Dong mot\nDong hai"));
	BANG(ds[1].chu, std::string("Cau hai"));
}

// ─── Lịch việc (trợ lý) ──────────────────────────────────────
TEST(LichViec, Hang_ngay_va_ngay_bo_qua) {
	ScheduledTask t; t.ruleType = TaskRuleType::DAILY;
	KIEM(IsTaskActiveToday(t, Ngay(2026, 10, 31)));
	t.skipDaysOfWeek = { 6 };   // 31/10/2026 là thứ Bảy
	KIEM(!IsTaskActiveToday(t, Ngay(2026, 10, 31)));
}
TEST(LichViec, Hang_tuan_va_hang_thang) {
	ScheduledTask t; t.ruleType = TaskRuleType::WEEKLY; t.daysOfWeek = { 1 };
	KIEM(IsTaskActiveToday(t, Ngay(2026, 11, 2)));
	KIEM(!IsTaskActiveToday(t, Ngay(2026, 11, 3)));
	ScheduledTask m; m.ruleType = TaskRuleType::MONTHLY; m.daysOfMonth = { 15 };
	KIEM(IsTaskActiveToday(m, Ngay(2026, 11, 15)));
	KIEM(!IsTaskActiveToday(m, Ngay(2026, 11, 16)));
}
TEST(LichViec, Mot_lan_dung_ngay) {
	ScheduledTask t; t.ruleType = TaskRuleType::ONCE; t.specificDate = "2026-11-02";
	KIEM(IsTaskActiveToday(t, Ngay(2026, 11, 2)));
	KIEM(!IsTaskActiveToday(t, Ngay(2026, 11, 3)));
}
TEST(LichViec, Ngay_chan_le) {
	ScheduledTask t; t.ruleType = TaskRuleType::DAILY; t.evenOddMode = 1;
	KIEM(IsTaskActiveToday(t, Ngay(2026, 11, 2)));
	KIEM(!IsTaskActiveToday(t, Ngay(2026, 11, 3)));
}
TEST(LichViec, Cach_ngay_tinh_theo_ngay_duoc_hoi) {
	// Việc cách 2 ngày tạo từ 01/01/2020: ngày 03 và 05 có, ngày 04 không, bất kể hôm nay là ngày nào.
	ScheduledTask t; t.ruleType = TaskRuleType::INTERVAL_DAYS; t.intervalDays = 2; t.createdDate = "2020-01-01";
	KIEM(IsTaskActiveToday(t, Ngay(2020, 1, 3)));
	KIEM(!IsTaskActiveToday(t, Ngay(2020, 1, 4)));
	KIEM(IsTaskActiveToday(t, Ngay(2020, 1, 5)));
}

// ─── Lưu và nạp cấu hình ─────────────────────────────────────
TEST(CauHinh, Ghi_roi_nap_giu_nguyen) {
	Xoa("config.json"); Xoa("story_config_cloud.json");
	Config::MAX_CLONES = 7; Config::CURRENT_MODEL = "openai/gpt-oss-120b"; Config::BASE_SIZE = 2.0f;
	Config::SHOW_FPS = true; Config::THIEN_NHAN_MODE = 2; Config::OPENROUTER_API_KEY = "khoa-gia";
	SaveConfig();
	Config::MAX_CLONES = 0; Config::CURRENT_MODEL = ""; Config::BASE_SIZE = 0; Config::SHOW_FPS = false; Config::THIEN_NHAN_MODE = 0; Config::OPENROUTER_API_KEY = "";
	LoadConfig();
	BANG(Config::MAX_CLONES, 7);
	BANG(Config::CURRENT_MODEL, std::string("openai/gpt-oss-120b"));
	BANG(Config::BASE_SIZE, 2.0f);
	BANG(Config::SHOW_FPS, true);
	BANG(Config::THIEN_NHAN_MODE, 2);
	BANG(Config::OPENROUTER_API_KEY, std::string("khoa-gia"));
	Xoa("config.json");
}
TEST(CauHinh, Tep_hong_khong_lam_sap) {
	GhiTep(CanhExe("config.json"), "{ day khong phai json");
	LoadConfig();
	Xoa("config.json");
}
TEST(CauHinh, Thieu_khoa_show_fps_giu_mac_dinh_tat) {
	GhiTep(CanhExe("config.json"), "{}");
	Config::SHOW_FPS = false;
	LoadConfig();
	Xoa("config.json");
	BANG(Config::SHOW_FPS, false);   // Mặc định trong namespace Config là false
}
#if YUYUKO_ENABLE_COMIC_REVIEW
TEST(CauHinh, ReviewSetup_ghi_nap_va_giu_khoa_la) {
	GhiTep(CanhExe("review_setup.json"), "{\"khoa_python\": 42}");
	ReviewSetup::maxImages = 9; ReviewSetup::reviewMode = "recap"; ReviewSetup::videoServerPort = 9001; ReviewSetup::phuDe = false;
	ReviewSetup::Save();
	ReviewSetup::maxImages = 1; ReviewSetup::reviewMode = "novel"; ReviewSetup::videoServerPort = 1; ReviewSetup::phuDe = true;
	ReviewSetup::Load();
	BANG(ReviewSetup::maxImages, 9);
	BANG(ReviewSetup::reviewMode, std::string("recap"));
	BANG(ReviewSetup::videoServerPort, 9001);
	BANG(ReviewSetup::phuDe, false);
	json j = json::parse(DocTep(CanhExe("review_setup.json")));
	BANG(j.value("khoa_python", 0), 42);
	Xoa("review_setup.json");
}
TEST(CauHinh, ReviewSetup_kep_gia_tri_la) {
	GhiTep(CanhExe("review_setup.json"), "{\"max_images\": 999, \"review_mode\": \"banana\", \"video_server_port\": 70000, \"nhac_nen\": \"xyz\"}");
	ReviewSetup::Load();
	BANG(ReviewSetup::maxImages, 4);
	BANG(ReviewSetup::reviewMode, std::string("novel"));
	BANG(ReviewSetup::videoServerPort, 8002);
	BANG(ReviewSetup::nhacNen, std::string("tat"));
	Xoa("review_setup.json");
}
TEST(CauHinh, GocReview_chuan_hoa_duong_dan) {
	std::string cu = ReviewSetup::thuMucReview;
	ReviewSetup::thuMucReview = "E:/Truyen/"; std::string a = ReviewSetup::GocReview();
	ReviewSetup::thuMucReview = ""; std::string b = ReviewSetup::GocReview();
	ReviewSetup::thuMucReview = cu;
	BANG(a, std::string("E:\\Truyen"));
	BANG(b, std::string("C:\\ReviewTruyen"));
}
#endif
TEST(CauHinh, Hop_dong_da_ky_doc_canh_exe) {
	// Đọc sai chỗ thì ShowContract mở cửa sổ ký và chờ bấm: test treo tức là lỗi này quay lại.
	sf::Font font; KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GhiTep(CanhExe("contract_signed.txt"), "Da Ky Huyet Khe!");
	KIEM(ShowContract(font));
	Xoa("contract_signed.txt");
}
TEST(CauHinh, Danh_xung_doc_canh_exe_khong_theo_thu_muc_hien_hanh) {
	// Danh xưng lưu theo thư mục hiện hành: mở app từ chỗ khác là mất cách gọi đã chọn.
	GhiTep(CanhExe("user_title.txt"), "Sep");
	std::string goi = GoiUser(0, false);
	Xoa("user_title.txt");
	BANG(goi, std::string("Sep"));
}

// ─── Nhạc và tiến độ ─────────────────────────────────────────
TEST(LuuTru, Lich_su_nhac_bo_bai_qua_30_ngay) {
	const time_t bayGio = time(0);
	g_musicHistory.clear();
	g_musicHistory.push_back({ u8"Bài mới", bayGio });
	g_musicHistory.push_back({ u8"Bài cũ", bayGio - 31 * 86400 });
	SaveMusicHistory();
	g_musicHistory.clear();
	LoadMusicHistory();
	BANG((int)g_musicHistory.size(), 1);
	BANG(g_musicHistory[0].name, std::string(u8"Bài mới"));
	g_musicHistory.clear();
	Xoa("music_history.json");
}
#if YUYUKO_ENABLE_COMIC_REVIEW
TEST(LuuTru, Tien_do_truyen_ghi_nap) {
	ComicReviewConfig::currentChapter = 1234; ComicReviewConfig::batchTotal = 5; ComicReviewConfig::batchDone = 2;
	SaveStoryProgress();
	ComicReviewConfig::currentChapter = 0; ComicReviewConfig::batchTotal = 0; ComicReviewConfig::batchDone = 0;
	LoadStoryProgress();
	BANG(ComicReviewConfig::currentChapter, 1234);
	BANG(ComicReviewConfig::batchTotal, 5);
	BANG(ComicReviewConfig::batchDone, 2);
	Xoa("story_progress.json");
}

// ─── Sổ tiến trình ───────────────────────────────────────────
TEST(TienTrinh, TaoId_bo_dau_va_ky_tu_la) {
	BANG(TienTrinh::TaoId(u8"Đấu Phá Thương Khung"), std::string("dau_pha_thuong_khung"));
	BANG(TienTrinh::TaoId("!!!"), std::string("bo_truyen"));
	KIEM(TienTrinh::TaoId(std::string(100, 'a')).size() <= 40);
}
TEST(TienTrinh, Ghi_nap_giu_so_lon_va_chuong) {
	Xoa("tien_trinh.json");
	TienTrinh::Nap();
	TienTrinh::BoTruyen b;
	b.id = "bo_thu"; b.ten = u8"Bộ thử"; b.thuMuc = "E:\\bo_thu"; b.nhipTim = 1788001135LL; b.chuongKe = 3;
	TienTrinh::Chuong c; c.so = 2; c.thuMuc = "E:\\bo_thu\\Chap_2"; b.chuong.push_back(c);
	TienTrinh::CapNhat(b);
	TienTrinh::Nap();
	TienTrinh::BoTruyen ra;
	KIEM(TienTrinh::LayBo("bo_thu", ra));
	BANG(ra.ten, std::string(u8"Bộ thử"));
	BANG(ra.nhipTim, 1788001135LL);
	BANG(ra.chuongKe, 3);
	BANG((int)ra.chuong.size(), 1);
	Xoa("tien_trinh.json");
	TienTrinh::Nap();
}
TEST(TienTrinh, Tim_lai_bo_khi_tab_doi_cach_viet) {
	Xoa("tien_trinh.json");
	TienTrinh::Nap();
	TienTrinh::BoTruyen b;
	b.ten = "The Heavenly Demons Otherworld"; b.id = TienTrinh::TaoId(b.ten); b.thuMuc = "E:\\x";
	TienTrinh::CapNhat(b);
	TienTrinh::BoTruyen ra;
	KIEM(TienTrinh::LayBoTheoTen("the-heavenly-demons-otherworld", ra));
	BANG(ra.id, b.id);
	Xoa("tien_trinh.json");
	TienTrinh::Nap();
}
#endif

// ─── Danh sách chặn ──────────────────────────────────────────
static void DonBlacklist() {
	BlacklistManager::apps.clear(); BlacklistManager::domains.clear();
	BlacklistManager::urls.clear(); BlacklistManager::titles.clear();
}
TEST(DanhSachChan, Chan_app_tieu_de_url_khong_phan_biet_hoa_thuong) {
	DonBlacklist();
	BlacklistManager::apps = { "Notepad.exe" };
	BlacklistManager::titles = { "bi mat" };
	BlacklistManager::urls = { "https://a.com/x" };
	KIEM(BlacklistManager::IsBlocked("NOTEPAD.EXE", "", ""));
	KIEM(BlacklistManager::IsBlocked("x", "Tep BI MAT cua toi", ""));
	KIEM(BlacklistManager::IsBlocked("x", "y", "HTTPS://A.COM/X"));
	KIEM(!BlacklistManager::IsBlocked("x", "y", "https://b.com"));
	DonBlacklist();
}
TEST(DanhSachChan, Nap_hai_lan_khong_nhan_doi) {
	DonBlacklist();
	GhiTep(CanhExe("blacklist.json"), "{\"apps\":[\"a.exe\"]}");
	BlacklistManager::Load();
	BlacklistManager::Load();
	size_t n = BlacklistManager::apps.size();
	DonBlacklist();
	Xoa("blacklist.json");
	BANG((int)n, 1);
}
TEST(DanhSachChan, Chan_ten_mien_khong_trung_nham_trang_khac) {
	DonBlacklist();
	BlacklistManager::domains = { "a.com" };
	bool dung = BlacklistManager::IsBlocked("x", "y", "https://www.a.com/trang")
		&& BlacklistManager::IsBlocked("x", "y", "https://m.a.com/trang")
		&& BlacklistManager::IsBlocked("x", "y", "a.com");
	bool nham1 = BlacklistManager::IsBlocked("x", "y", "https://data.com/trang");
	bool nham2 = BlacklistManager::IsBlocked("x", "y", "https://b.com/?ref=a.com");
	DonBlacklist();
	KIEM(dung);
	KIEM(!nham1);
	KIEM(!nham2);
}

// ─── Hộp thư Zalo ────────────────────────────────────────────
#if YUYUKO_ENABLE_ZALO_BOT
TEST(HopThu, Vi_tri_da_doc_la_so_thuan) {
	// Hộp thư trên 1000 byte: main() đặt locale .UTF-8 nên ofstream có thể chèn dấu phẩy hàng nghìn.
	std::string nd;
	while (nd.size() < 1500) nd += "{\"t\":0,\"loai\":\"thong_bao\",\"noi_dung\":\"cu\"}\n";
	GhiTep(CanhExe("yuyuko_hop_thu.jsonl"), nd);
	Xoa("yuyuko_hop_thu.vitri");
	YuyukoHopThuZalo(nullptr, nullptr);
	Sleep(2100);
	YuyukoHopThuZalo(nullptr, nullptr);
	std::string vt = DocTep(CanhExe("yuyuko_hop_thu.vitri"));
	Xoa("yuyuko_hop_thu.jsonl"); Xoa("yuyuko_hop_thu.vitri");
	BANG(vt, std::to_string(nd.size()));
}
#endif

TEST(HopThu, Vi_tri_co_dau_phay_van_doc_lai_dung) {
	// Cùng cách đọc với YuyukoHopThuZalo: đọc sai là mở lại app sẽ xử lý lại thư cũ.
	GhiTep(CanhExe("vitri_thu.txt"), "1,505");
	std::ifstream fv(CanhExe("vitri_thu.txt"));
	std::uintmax_t viTri = 0;
	if (!(fv >> viTri)) viTri = 0;
	fv.close();
	Xoa("vitri_thu.txt");
	BANG(viTri, (std::uintmax_t)1505);
}

// ─── Phân loại tệp (SmartOrganizer) ──────────────────────────
static SmartOrganizer TaoOrg(const std::string& ten) {
	return SmartOrganizer(ThuMucTam(ten).string(), [] { return std::string(); });
}
TEST(PhanLoai, Doc_tra_loi_AI) {
	SmartOrganizer o = TaoOrg("parse");
	std::string p, r;
	KIEM((o.*Lay(TagParse{}))("Day: {\"path\":\"Hoc_Tap/Toan\",\"reason\":\"x\"} het", p, r));
	BANG(p, std::string("Hoc_Tap/Toan"));
	KIEM((o.*Lay(TagParse{}))("{\"path\":\"A/B/C/D\"}", p, r));
	BANG(p, std::string("A/B"));
	KIEM(!(o.*Lay(TagParse{}))("khong co json", p, r));
	KIEM(!(o.*Lay(TagParse{}))("{\"path\":123}", p, r));
	KIEM(!(o.*Lay(TagParse{}))("{\"reason\":\"x\"}", p, r));
}
TEST(PhanLoai, Duong_dan_AI_khong_thoat_khoi_thu_muc_goc) {
	SmartOrganizer o = TaoOrg("thoat");
	std::string p, r;
	KIEM((o.*Lay(TagParse{}))("{\"path\":\"../../Windows\"}", p, r));
	KIEM(p.find("..") == std::string::npos);
	KIEM(p.find('\\') == std::string::npos);
}
TEST(PhanLoai, Tao_thu_muc_va_dem_tep) {
	SmartOrganizer o = TaoOrg("tao");
	std::string d = (o.*Lay(TagEnsure{}))("Hoc_Tap/Toan");
	KIEM(fs::is_directory(d));
	(o.*Lay(TagEnsure{}))("Hoc_Tap/Toan");
	int thuMuc = 0, tep = 0; o.GetStats(thuMuc, tep);
	BANG(thuMuc, 2);
	BANG(tep, 2);
}
TEST(PhanLoai, Thu_muc_tieng_Viet_dung_ten_tren_o_dia) {
	// AI được phép trả tên có dấu (ParseCategoryResponse giữ byte > 127).
	fs::path goc = ThuMucTam("tv");
	SmartOrganizer o(goc.string(), [] { return std::string(); });
	(o.*Lay(TagEnsure{}))(u8"Học_Tập");
	KIEM(fs::is_directory(goc / fs::u8path(u8"Học_Tập")));
}
TEST(PhanLoai, Chuyen_tep_vao_thu_muc_tieng_Viet) {
	fs::path goc = ThuMucTam("tv2");
	SmartOrganizer o(goc.string(), [] { return std::string(); });
	GhiTep(goc / "a.txt", "1");
	const std::string dich = (o.*Lay(TagEnsure{}))(u8"Học_Tập");
	KIEM(!(o.*Lay(TagMove{}))((goc / "a.txt").u8string(), dich).empty());
}
TEST(PhanLoai, Chuyen_tep_va_doi_ten_khi_trung) {
	fs::path goc = ThuMucTam("chuyen");
	SmartOrganizer o(goc.string(), [] { return std::string(); });
	fs::create_directories(goc / "dich");
	GhiTep(goc / "a.txt", "1");
	KIEM(!(o.*Lay(TagMove{}))((goc / "a.txt").string(), (goc / "dich").string()).empty());
	KIEM(fs::exists(goc / "dich" / "a.txt"));
	GhiTep(goc / "a.txt", "2");
	KIEM(!(o.*Lay(TagMove{}))((goc / "a.txt").string(), (goc / "dich").string()).empty());
	KIEM(fs::exists(goc / "dich" / "a_(1).txt"));
	BANG(DocTep(goc / "dich" / "a.txt"), std::string("1"));
}
TEST(PhanLoai, Tep_tieng_Viet_trung_ten_van_chuyen_duoc) {
	fs::path goc = ThuMucTam("chuyen_tv");
	SmartOrganizer o(goc.string(), [] { return std::string(); });
	fs::create_directories(goc / "dich");
	const fs::path ten = fs::u8path(u8"Bài tập.txt");
	GhiTep(goc / "dich" / ten, "cu");
	GhiTep(goc / ten, "moi");
	const std::string nguon = (goc / ten).u8string(), dich = (goc / "dich").u8string();
	KIEM(!(o.*Lay(TagMove{}))(nguon, dich).empty());
	KIEM(fs::exists(goc / "dich" / fs::u8path(u8"Bài tập_(1).txt")));
}
TEST(PhanLoai, Cay_thu_muc_ghi_nap) {
	fs::path goc = ThuMucTam("cay");
	{
		SmartOrganizer o(goc.string(), [] { return std::string(); });
		(o.*Lay(TagEnsure{}))("Video/Phim");
		o.SaveFolderTree();
	}
	SmartOrganizer o2(goc.string(), [] { return std::string(); });
	o2.LoadFolderTree();
	int thuMuc = 0, tep = 0; o2.GetStats(thuMuc, tep);
	BANG(thuMuc, 2);
	BANG(tep, 1);
	GhiTep(goc / "folder_tree.json", "hong");
	o2.LoadFolderTree();
	o2.GetStats(thuMuc, tep);
	BANG(thuMuc, 0);
}

// ─── Toán, vị trí và so khung hình ───────────────────────────
TEST(Toan, Lerp_va_so_ngau_nhien) {
	BANG(lerp(0.f, 10.f, 0.5f), 5.f);
	for (int i = 0; i < 1000; i++) { int v = GetRandomInt(3, 5); KIEM(v >= 3 && v <= 5); }
}
TEST(Toan, Dich_chuyen_nam_trong_man_hinh) {
	GlobalEnvironment env; env.vLeft = -1920; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	for (int i = 0; i < 1000; i++) {
		float x, y; TeleportToRandomSpot(x, y, env);
		KIEM(x >= env.vLeft && x <= env.vRight);
		KIEM(y >= env.vTop && y <= env.vBottom);
	}
}
#if YUYUKO_ENABLE_COMIC_REVIEW
TEST(Khung, Hai_khung_giong_nhau_la_da_cham_day) {
	const int w = 100, h = 100;
	std::vector<sf::Uint8> a(w * h * 4);
	for (size_t i = 0; i < a.size(); i++) a[i] = (sf::Uint8)(i * 7 % 251);
	KIEM(IsAtBottomOfPage(a, a, w, h));
	KIEM(TrangDaDungYen(a, a, w, h));
	KIEM(!IsFrameStillChanging(a, a, w, h));
}
TEST(Khung, Khung_khac_han_la_con_cuon_duoc) {
	const int w = 100, h = 100;
	std::vector<sf::Uint8> a(w * h * 4), b(w * h * 4);
	for (size_t i = 0; i < a.size(); i++) { a[i] = (sf::Uint8)(i * 7 % 251); b[i] = (sf::Uint8)(i * 13 % 241 + 5); }
	KIEM(!IsAtBottomOfPage(a, b, w, h));
	KIEM(!TrangDaDungYen(a, b, w, h));
	KIEM(IsFrameStillChanging(a, b, w, h));
	std::vector<sf::Uint8> rong;
	KIEM(!IsAtBottomOfPage(a, rong, w, h));
}
#endif

// ─── Cảnh giới tu tiên ───────────────────────────────────────
TEST(TuTien, bang_co_du_mot_cap_ten_nguong_tang_dan) {
	BANG(CANH_GIOI_TOI_DA, 9);
	BANG(BANG_CANH_GIOI[0].nguong, 0.0f);
	for (int i = 1; i <= CANH_GIOI_TOI_DA; i++) {
		KIEM(BANG_CANH_GIOI[i].nguong > BANG_CANH_GIOI[i - 1].nguong);
		KIEM(std::string(BANG_CANH_GIOI[i].ten) != std::string(BANG_CANH_GIOI[i - 1].ten));
	}
	BANG(std::string(TraCanhGioi(9).ten), std::string(u8"Độ Kiếp"));
	BANG(std::string(TraCanhGioi(8).ten), std::string(u8"Đại Thừa"));
}
TEST(TuTien, ngoai_bang_thi_kep_ve_trong_bang) {
	BANG(KepCanhGioi(-3), 0);
	BANG(KepCanhGioi(15), 9);
	BANG(KepCanhGioi(4), 4);
	BANG(std::string(TraCanhGioi(99).ten), std::string(TraCanhGioi(9).ten));
	BANG(std::string(TraCanhGioi(-1).ten), std::string(TraCanhGioi(0).ten));
}
TEST(TuTien, moi_lan_chi_len_mot_bac_va_dung_o_dinh) {
	BANG(CanhGioiKeTiep(0, 499.0f), 0);
	BANG(CanhGioiKeTiep(0, 500.0f), 1);
	BANG(CanhGioiKeTiep(0, 1e9f), 1);          // Đủ linh khí cho bậc cao vẫn phải đi từng bậc
	BANG(CanhGioiKeTiep(8, 1999999.0f), 8);
	BANG(CanhGioiKeTiep(8, 2000000.0f), 9);
	BANG(CanhGioiKeTiep(9, 1e9f), 9);          // Độ Kiếp là đỉnh
	BANG(CanhGioiKeTiep(15, 1e9f), 9);         // Giá trị vượt mức không lên tiếp
}
TEST(TuTien, loi_dot_pha_goi_dung_ten_canh_gioi_dich) {
	for (int i = 1; i <= CANH_GIOI_TOI_DA; i++) {
		std::string loi = LoiDotPha(i, u8"Ta");
		KIEM(loi.find(BANG_CANH_GIOI[i].ten) != std::string::npos);
	}
	// Lỗi cũ: vào Độ Kiếp mà câu thoại lại nói chứng đạo Đại Thừa
	KIEM(LoiDotPha(9, u8"Ta").find(u8"Đại Thừa") == std::string::npos);
}
TEST(TuTien, tam_canh_cho_AI_goi_dung_ten_canh_gioi) {
	for (int i = 1; i <= CANH_GIOI_TOI_DA; i++)
		KIEM(TamCanhCanhGioi(i).find(BANG_CANH_GIOI[i].ten) != std::string::npos);
	KIEM(TamCanhCanhGioi(9).find(u8"Đại Thừa") == std::string::npos);
	KIEM(TamCanhCanhGioi(0).find(u8"Tu vi") == std::string::npos);
}
TEST(TuTien, thanh_tien_do_tinh_tu_moc_cua_bac_va_day_o_dinh) {
	BANG(TienDoCanhGioi(1, 500.0f), 0.0f);
	BANG(TienDoCanhGioi(1, 1250.0f), 0.5f);
	BANG(TienDoCanhGioi(1, 2000.0f), 1.0f);
	BANG(TienDoCanhGioi(1, 0.0f), 0.0f);       // Ít hơn mốc thì không ra số âm
	BANG(TienDoCanhGioi(8, 1300000.0f), 0.5f); // Lỗi cũ: có thanh thứ hai tính Đại Thừa tới 1 triệu
	BANG(TienDoCanhGioi(9, 0.0f), 1.0f);
	BANG(TienDoCanhGioi(9, 2000000.0f), 1.0f); // Lỗi cũ: thanh ở đỉnh chạy tới mốc 9.999.999 không có thật
	BANG(TienDoCanhGioi(15, 0.0f), 1.0f);
}
static void ChayHaiDang(HaiDangDoKiep& h, bool muonHoDen, float giay) {
	for (int i = 0; i < (int)(giay * 60.0f + 0.5f); i++) h.Buoc(muonHoDen, muonHoDen, 1.0f / 60.0f);
}
TEST(TuTien, mot_vong_do_kiep_dai_hai_phut) {
	BANG(DO_KIEP_GIAY_BACH_NGUYET + DO_KIEP_GIAY_HUYET_THUC + DO_KIEP_GIAY_HAC_DONG + DO_KIEP_GIAY_LO_TRANG, 120.0f);
}
TEST(TuTien, ngoi_tu_thi_trang_thanh_ho_den_sau_dung_thoi_gian) {
	HaiDangDoKiep h;
	KIEM(h.LaBachNguyet());
	ChayHaiDang(h, true, DO_KIEP_GIAY_HUYET_THUC - 0.5f);
	KIEM(h.p > 0.9f && h.p < 1.0f);
	KIEM(!h.LaBachNguyet());
	ChayHaiDang(h, true, 1.0f);
	BANG(h.p, 1.0f);
	KIEM(!h.dangHoanNguyen);
	BANG(h.daiSen, 1.0f);
	ChayHaiDang(h, true, 60.0f); // Còn ngồi thì cứ giữ Hắc động
	BANG(h.p, 1.0f);
	KIEM(!h.dangHoanNguyen);
}
TEST(TuTien, het_gio_ngoi_thi_qua_lo_trang_roi_ve_bach_nguyet) {
	HaiDangDoKiep h;
	h.p = 1.0f;
	h.Buoc(false, true, 1.0f / 60.0f);
	KIEM(h.dangHoanNguyen);
	BANG(h.q, 0.0f);
	ChayHaiDang(h, false, DO_KIEP_GIAY_LO_TRANG - 0.5f);
	KIEM(h.dangHoanNguyen);          // Chưa xong thì chưa được đứng dậy
	KIEM(!h.LaBachNguyet());
	KIEM(h.q > 0.9f && h.q < 1.0f);
	ChayHaiDang(h, false, 1.0f);
	KIEM(h.LaBachNguyet());
	BANG(h.p, 0.0f);
	BANG(h.q, 0.0f);
}
TEST(TuTien, tat_tu_tien_khi_trang_chua_sup_thi_lui_ve_khong_qua_lo_trang) {
	HaiDangDoKiep h;
	h.p = DO_KIEP_P_BAT_DAU_SUP - 0.01f;
	bool coLoTrang = false;
	for (int i = 0; i < 60 * 3; i++) { h.Buoc(false, false, 1.0f / 60.0f); if (h.dangHoanNguyen) coLoTrang = true; }
	KIEM(!coLoTrang);
	KIEM(h.LaBachNguyet());
}
TEST(TuTien, tat_tu_tien_khi_trang_da_sup_thi_mo_xong_ho_den_roi_moi_hoan_nguyen) {
	HaiDangDoKiep h;
	h.p = DO_KIEP_P_BAT_DAU_SUP;
	float truoc = h.p;
	while (!h.dangHoanNguyen) {
		h.Buoc(false, false, 1.0f / 60.0f);
		if (!h.dangHoanNguyen) { KIEM(h.p >= truoc); truoc = h.p; }
	}
	BANG(truoc, 1.0f);
	BANG(h.daiSen, 0.0f); // Không còn ngồi thì hoa và đài sen thu lại
}
static void NgatHaiDang(HaiDangDoKiep& h, float giay) {
	for (int i = 0; i < (int)(giay * 60.0f + 0.5f); i++) h.Buoc(false, false, 1.0f / 60.0f, true);
}
TEST(TuTien, bi_ngat_luc_ho_den_thi_giu_toi_khi_ngoi_lai_roi_sang_lo_trang) {
	HaiDangDoKiep h;
	h.p = 1.0f; h.daiSen = 1.0f;
	NgatHaiDang(h, 300.0f);
	BANG(h.p, 1.0f);
	KIEM(!h.dangHoanNguyen);
	KIEM(!h.LaBachNguyet());
	BANG(h.daiSen, 0.0f); // Hố đen còn đó nhưng hoa và đài sen thu lại vì không còn ngồi
	h.Buoc(false, true, 1.0f / 60.0f); // Vừa ngồi xuống lại
	KIEM(h.dangHoanNguyen);
	BANG(h.q, 0.0f);
}
TEST(TuTien, bi_ngat_luc_chua_sup_thi_van_tan_ve_trang) {
	HaiDangDoKiep h;
	h.p = DO_KIEP_P_BAT_DAU_SUP - 0.01f;
	NgatHaiDang(h, 3.0f);
	KIEM(h.LaBachNguyet());
}
TEST(TuTien, bi_ngat_luc_dang_sup_thi_sup_not_roi_giu_ho_den) {
	HaiDangDoKiep h;
	h.p = DO_KIEP_P_BAT_DAU_SUP;
	NgatHaiDang(h, 60.0f);
	BANG(h.p, 1.0f);
	KIEM(!h.dangHoanNguyen);
}
TEST(TuTien, bi_ngat_luc_lo_trang_thi_dung_o_doan_yen) {
	auto thu = [](float q0) { HaiDangDoKiep h; h.p = 1.0f; h.dangHoanNguyen = true; h.q = q0; NgatHaiDang(h, 120.0f); return h; };
	HaiDangDoKiep nin = thu(0.1f);
	BANG(nin.q, 0.1f); KIEM(nin.dangHoanNguyen); // Đang nín thì dừng ngay, vẫn là hố đen
	HaiDangDoKiep chop = thu(DO_KIEP_Q_DAO_CHIEU + 0.02f);
	KIEM(chop.dangHoanNguyen);
	KIEM(chop.q >= DO_KIEP_Q_HET_CHOP && chop.q < DO_KIEP_Q_HET_CHOP + 0.01f); // Đang chớp thì không đứng hình giữa lúc chớp
	HaiDangDoKiep phun = thu(0.5f);
	BANG(phun.q, 0.5f); KIEM(phun.dangHoanNguyen);
	HaiDangDoKiep ducTrang = thu(0.7f);
	KIEM(ducTrang.LaBachNguyet()); // Trăng đang thành hình thì cho thành hình luôn
}
TEST(TuTien, ngoi_lai_sau_khi_bi_ngat_o_lo_trang_thi_chay_tiep_tu_cho_do) {
	HaiDangDoKiep h;
	h.p = 1.0f; h.dangHoanNguyen = true; h.q = 0.5f;
	NgatHaiDang(h, 30.0f);
	ChayHaiDang(h, false, DO_KIEP_GIAY_LO_TRANG * 0.5f - 0.5f);
	KIEM(h.dangHoanNguyen); // Không nhảy cóc: vẫn phải đi hết phần còn lại
	ChayHaiDang(h, false, 1.0f);
	KIEM(h.LaBachNguyet());
}
TEST(TuTien, ngoi_lai_giua_luc_hoan_nguyen_thi_xong_roi_moi_hoa_tiep) {
	HaiDangDoKiep h;
	h.dangHoanNguyen = true; h.p = 1.0f; h.q = 0.5f;
	ChayHaiDang(h, true, DO_KIEP_GIAY_LO_TRANG * 0.25f);
	KIEM(h.dangHoanNguyen);
	ChayHaiDang(h, true, DO_KIEP_GIAY_LO_TRANG * 0.3f);
	KIEM(!h.dangHoanNguyen);
	KIEM(h.p > 0.0f && h.p < 0.5f); // Đã về Bạch nguyệt rồi mới nhuốm máu lại từ đầu
}
TEST(TuTien, canh_6_den_8_dung_ve_rieng_con_9_giu_vong_do_kiep) {
	KIEM(!LaCanhCao(5));
	KIEM(LaCanhCao(6));
	KIEM(LaCanhCao(7));
	KIEM(LaCanhCao(8));
	KIEM(!LaCanhCao(9));
}
TEST(TuTien, do_no_canh_6_den_8_tang_giam_deu_trong_khoang_0_1) {
	float mo = 0.0f;
	int tick = 0;
	while (mo < 1.0f && tick < 1000) { mo = BuocMoCanhCao(mo, true, 1.0f / 60.0f); tick++; }
	KIEM(mo == 1.0f);
	KIEM(std::abs(tick / 60.0f - CANH_CAO_GIAY_MO) < 0.05f);
	mo = BuocMoCanhCao(mo, true, 1.0f); // Ngồi tiếp vẫn không vượt 1
	KIEM(mo == 1.0f);
	tick = 0;
	while (mo > 0.0f && tick < 1000) { mo = BuocMoCanhCao(mo, false, 1.0f / 60.0f); tick++; }
	KIEM(mo == 0.0f);
	KIEM(std::abs(tick / 60.0f - CANH_CAO_GIAY_MO) < 0.05f);
}
TEST(TuTien, canh_6_den_8_moi_canh_mot_mau_sen) {
	KIEM(MauSenCanhCao(6) != MauSenCanhCao(7));
	KIEM(MauSenCanhCao(7) != MauSenCanhCao(8));
}

TEST(ThanThong, tat_tu_tien_hoac_chua_du_bac_thi_van_di_bo) {
	BANG((int)ChonKieuDi(false, 9, 0, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 0, 0, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 1, 0, true), (int)DI_BO);
	for (int cg = 0; cg <= CANH_GIOI_TOI_DA; cg++) BANG((int)ChonKieuDi(true, cg, 99, true), (int)DI_BO); // Vẫn còn lúc đi bộ
}
TEST(ThanThong, mo_dan_theo_canh_gioi) {
	// Luyện Khí chưa có cách đi nào khác, Trúc Cơ có kiếm, Nguyên Anh thêm thuấn di, Phản Hư thêm xé không gian
	BANG((int)ChonKieuDi(true, 1, 60, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 2, 60, true), (int)DI_NGU_KIEM);
	BANG((int)ChonKieuDi(true, 3, 30, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 4, 30, true), (int)DI_THUAN_DI);
	BANG((int)ChonKieuDi(true, 4, 0, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 5, 0, true), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 6, 0, true), (int)DI_XE_KHONG);
	BANG((int)ChonKieuDi(true, 9, 0, true), (int)DI_XE_KHONG);
	BANG((int)ChonKieuDi(true, 9, 30, true), (int)DI_THUAN_DI);
	BANG((int)ChonKieuDi(true, 9, 60, true), (int)DI_NGU_KIEM);
}
TEST(ThanThong, dang_hoi_chieu_thi_khong_xe_khong_gian) {
	BANG((int)ChonKieuDi(true, 6, 0, false), (int)DI_BO);
	BANG((int)ChonKieuDi(true, 9, 0, false), (int)DI_BO);
}
static XeKhong LanXeThu(bool thiPhap) { XeKhong x; x.dangChay = true; x.thiPhap = thiPhap; return x; }
TEST(ThanThong, canh_6_7_phai_thi_phap_canh_cao_hon_thi_khong) {
	KIEM(XeKhongCanThiPhap(6));
	KIEM(XeKhongCanThiPhap(7));
	KIEM(!XeKhongCanThiPhap(8));
	KIEM(!XeKhongCanThiPhap(9));
}
TEST(ThanThong, thi_phap_xong_moi_buoc_di) {
	XeKhong x = LanXeThu(true);
	for (x.t = 0.0f; x.t < x.GiayBatDauDi() - 0.001f; x.t += 0.01f) { KIEM(x.DangThiPhap()); BANG(x.LechChan(), -XE_KHONG_KC); }
	x.t = XE_KHONG_GIAY_GIU_TAY;
	BANG(x.Mo(), 1.0f); // Hạ tay lúc vết nứt đã mở hẳn
	x.t = x.GiayBatDauDi() + 0.1f;
	KIEM(!x.DangThiPhap());
	KIEM(x.LechChan() > -XE_KHONG_KC);
}
TEST(ThanThong, khong_thi_phap_thi_vet_nut_vua_hien_la_di) {
	XeKhong x = LanXeThu(false);
	KIEM(!x.DangThiPhap());
	BANG(x.Dai(), 0.0f); // Chưa thấy gì rồi mới hiện ra
	x.t = x.GiayBatDauDi() + 0.1f;
	KIEM(x.Dai() > 0.0f);
	KIEM(x.LechChan() > -XE_KHONG_KC);
	KIEM(LanXeThu(false).GiayVao() < LanXeThu(true).GiayVao()); // Cảnh cao vào nhanh hơn
}
TEST(ThanThong, vet_nut_mo_truoc_khi_cham_nguoi_va_khep_sau_khi_khuat_han) {
	const float NUA_NGUOI = 78.0f;
	for (bool thiPhap : { true, false }) {
		XeKhong x = LanXeThu(thiPhap);
		for (x.t = 0.0f; !x.DaXong(); x.t += 0.004f) {
			float lech = x.LechChan();
			if (lech > -NUA_NGUOI && lech < NUA_NGUOI) KIEM(x.Mo() > 0.85f); // Người đang ở trong khe thì khe phải mở
			if (x.Mo() < 0.5f && !x.DangThiPhap() && x.t > 0.5f) KIEM(x.Hut() >= 0.999f || x.Hut() <= 0.001f); // Khe đang khép thì đã khuất hẳn hoặc đã ra hẳn
		}
		x.t = x.GiayKhuatHan();
		BANG(x.Mo(), 1.0f); KIEM(x.Hut() > 0.999f); // Khuất hẳn lúc khe còn mở
		KIEM(!x.DaSangNoiDen());
		x.t = x.GiayVao() - 0.0001f;
		KIEM(x.Mo() < 0.001f); KIEM(x.Dai() < 0.001f); // Khép xong mới đổi chỗ, không thấy cửa sổ nhảy
	}
}
TEST(ThanThong, noi_den_rach_truoc_roi_moi_buoc_ra) {
	for (bool thiPhap : { true, false }) {
		XeKhong x = LanXeThu(thiPhap);
		x.t = x.GiayVao();
		KIEM(x.DaSangNoiDen());
		BANG(x.Hut(), 1.0f); BANG(x.Dai(), 0.0f); // Vừa sang thì chưa thấy gì
		x.t = x.GiayVao() + XE_KHONG_GIAY_CHO_RA - 0.001f;
		BANG(x.Hut(), 1.0f); KIEM(x.Mo() > 0.5f); // Vết nứt mở rồi mới thấy người
		x.t = x.GiayVao() + x.GiayRaHan();
		BANG(x.Hut(), 0.0f); BANG(x.Mo(), 1.0f); // Bước ra hẳn khi khe còn mở
		KIEM(!x.DaXong());
		x.t = x.GiayVao() + x.GiayRa();
		KIEM(x.DaXong());
		KIEM(x.Dai() < 0.001f); KIEM(x.Mo() < 0.001f);
		KIEM(x.LechChan() <= XE_KHONG_CAN_RA); // Đoạn đất đã chừa đủ cho bước đi này
	}
}
TEST(ThanThong, chan_di_deu_ve_mot_huong_trong_tung_doan) {
	for (bool thiPhap : { true, false }) {
		XeKhong x = LanXeThu(thiPhap);
		const float nhip = 1.0f / 60.0f, buocMax = XE_KHONG_TOC_DO * nhip + 0.05f;
		float truoc = x.LechChan();
		for (x.t = nhip; x.t < x.GiayVao(); x.t += nhip) { float l = x.LechChan(); KIEM(l >= truoc - 0.0001f); KIEM(l - truoc <= buocMax); truoc = l; }
		BANG(truoc, XE_KHONG_KHUAT); // Vào hết rồi mới sang
		x.t = x.GiayVao(); truoc = x.LechChan();
		BANG(truoc, -XE_KHONG_KHUAT); // Sang nơi đến vẫn còn khuất sau vết nứt
		for (x.t = x.GiayVao() + nhip; !x.DaXong(); x.t += nhip) { float l = x.LechChan(); KIEM(l >= truoc - 0.0001f); KIEM(l - truoc <= buocMax); truoc = l; }
	}
}
TEST(ThanThong, phan_nguoi_thay_duoc_doi_ben_theo_huong) {
	XeKhong x = LanXeThu(false);
	x.huong = 1.0f;
	BANG(x.PhiaThay(), -1.0f); // Đi sang phải vào khe: phần còn thấy ở bên trái khe
	x.huong = -1.0f;
	BANG(x.PhiaThay(), 1.0f);
	x.t = x.GiayVao() + 1.0f;
	x.huong = 1.0f;
	BANG(x.PhiaThay(), 1.0f); // Đi sang phải ra khỏi khe: phần đã ra ở bên phải khe
	x.huong = -1.0f;
	BANG(x.PhiaThay(), -1.0f);
}
static GlobalEnvironment MoiTruongThu() {
	GlobalEnvironment e;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	e.monitors.push_back(m);
	e.vLeft = 0; e.vTop = 0; e.vRight = 1920; e.vBottom = 1080;
	return e;
}
TEST(ThanThong, noi_den_cach_xa_va_dung_tren_mat_dat_that) {
	GlobalEnvironment e = MoiTruongThu();
	WindowInfo truoc; truoc.hwnd = NULL; truoc.rect = { 100, 500, 900, 900 }; truoc.isMax = false;
	WindowInfo sau; sau.hwnd = NULL; sau.rect = { 300, 400, 1700, 800 }; sau.isMax = false;
	WindowInfo toManHinh; toManHinh.hwnd = NULL; toManHinh.rect = { 0, 350, 1920, 1040 }; toManHinh.isMax = true;
	WindowInfo satDinh; satDinh.hwnd = NULL; satDinh.rect = { 200, 100, 1000, 600 }; satDinh.isMax = false;
	e.windows = { truoc, sau, toManHinh, satDinh };
	int soLanTrenCuaSo = 0;
	for (int lan = 0; lan < 2000; lan++) {
		float x = 1000.0f, y = 1040.0f;
		ChonNoiDenXeKhong(x, y, e);
		KIEM(std::abs(x - 1000.0f) >= 400.0f);                  // Phải thấy rõ là chỗ khác
		KIEM(x >= 60.0f && x <= 1860.0f);                       // Không sát mép màn hình
		KIEM(y == 1040.0f || y == 500.0f || y == 400.0f);       // Sàn hoặc đỉnh cửa sổ thường
		KIEM(y != 350.0f);                                      // Không đứng trên cửa sổ phóng to
		KIEM(y != 100.0f);                                      // Sát đỉnh màn hình thì không đủ chỗ cho người và vết rách
		if (y != 1040.0f) soLanTrenCuaSo++;
	}
	KIEM(soLanTrenCuaSo > 0);
}
TEST(ThanThong, noi_den_khong_nam_o_phan_cua_so_bi_che) {
	GlobalEnvironment e = MoiTruongThu();
	WindowInfo truoc; truoc.hwnd = NULL; truoc.rect = { 0, 200, 1200, 900 }; truoc.isMax = false; // Che phần trái của cửa sổ sau
	WindowInfo sau; sau.hwnd = NULL; sau.rect = { 300, 500, 1700, 800 }; sau.isMax = false;
	e.windows = { truoc, sau };
	for (int lan = 0; lan < 2000; lan++) {
		float x = 100.0f, y = 1040.0f;
		ChonNoiDenXeKhong(x, y, e);
		if (y == 500.0f) KIEM(x > 1200.0f);
	}
}
TEST(ThanThong, khong_con_cho_nao_khac_thi_ra_san_phia_xa) {
	GlobalEnvironment e = MoiTruongThu();
	float x = 300.0f, y = 200.0f;
	ChonNoiDenXeKhong(x, y, e);
	BANG(y, 1040.0f);
	KIEM(std::abs(x - 300.0f) >= 400.0f);
	GlobalEnvironment rong;
	float x2 = 10.0f, y2 = 10.0f;
	ChonNoiDenXeKhong(x2, y2, rong); // Chưa có màn hình nào thì cũng không được đổ
}
TEST(ThanThong, huong_vao_ca_hai_chieu_giua_san) {
	GlobalEnvironment e = MoiTruongThu();
	BANG(ChonHuongXeKhong(960.0f, 1040.0f, XE_KHONG_KC, true, e), 1.0f);
	BANG(ChonHuongXeKhong(960.0f, 1040.0f, XE_KHONG_KC, false, e), -1.0f);
}
TEST(ThanThong, sat_mep_man_hinh_thi_quay_lai) {
	GlobalEnvironment e = MoiTruongThu();
	BANG(ChonHuongXeKhong(100.0f, 1040.0f, XE_KHONG_KC, false, e), 1.0f);
	BANG(ChonHuongXeKhong(1850.0f, 1040.0f, XE_KHONG_KC, true, e), -1.0f);
}
TEST(ThanThong, tren_noc_cua_so_khong_di_ra_khoang_khong) {
	GlobalEnvironment e = MoiTruongThu();
	WindowInfo c; c.hwnd = NULL; c.rect = { 600, 500, 1000, 900 }; c.isMax = false;
	e.windows = { c };
	BANG(ChonHuongXeKhong(950.0f, 500.0f, XE_KHONG_KC, true, e), -1.0f);  // Sát mép phải cửa sổ
	BANG(ChonHuongXeKhong(650.0f, 500.0f, XE_KHONG_KC, false, e), 1.0f);  // Sát mép trái cửa sổ
	BANG(ChonHuongXeKhong(800.0f, 500.0f, XE_KHONG_KC, false, e), -1.0f); // Giữa thì đi đâu cũng được
	BANG(ChonHuongXeKhong(800.0f, 500.0f, XE_KHONG_KC, true, e), 1.0f);
	BANG(ChonHuongXeKhong(950.0f, 1040.0f, XE_KHONG_KC, true, e), 1.0f);  // Đứng ở sàn thì cửa sổ đó không liên quan
}
TEST(ThanThong, hai_ben_deu_hep_thi_ve_ben_rong_hon) {
	GlobalEnvironment e = MoiTruongThu();
	WindowInfo c; c.hwnd = NULL; c.rect = { 600, 500, 700, 900 }; c.isMax = false;
	e.windows = { c };
	BANG(ChonHuongXeKhong(630.0f, 500.0f, XE_KHONG_KC, false, e), 1.0f);
	BANG(ChonHuongXeKhong(670.0f, 500.0f, XE_KHONG_KC, true, e), -1.0f);
}
TEST(ThanThong, chua_co_man_hinh_thi_theo_y_muon) {
	GlobalEnvironment rong;
	BANG(ChonHuongXeKhong(10.0f, 10.0f, XE_KHONG_KC, true, rong), 1.0f);
	BANG(ChonHuongXeKhong(10.0f, 10.0f, XE_KHONG_KC, false, rong), -1.0f);
}
TEST(ThanThong, mat_cua_so_qua_hep_thi_khong_ra_tren_do) {
	GlobalEnvironment e = MoiTruongThu();
	WindowInfo hep; hep.hwnd = NULL; hep.rect = { 1500, 500, 1740, 900 }; hep.isMax = false; // Rộng 240, trừ lề còn 160: không đủ chỗ bước ra
	e.windows = { hep };
	for (int lan = 0; lan < 500; lan++) {
		float x = 300.0f, y = 1040.0f;
		ChonNoiDenXeKhong(x, y, e);
		BANG(y, 1040.0f);
	}
}
TEST(TuTien, pha_mau_di_tu_mau_dau_toi_mau_cuoi) {
	KIEM(PhaMau(sf::Color(0, 0, 0), sf::Color(200, 100, 50), 0.0f) == sf::Color(0, 0, 0));
	KIEM(PhaMau(sf::Color(0, 0, 0), sf::Color(200, 100, 50), 1.0f) == sf::Color(200, 100, 50));
	KIEM(PhaMau(sf::Color(255, 255, 255), sf::Color(55, 155, 55), 0.5f) == sf::Color(155, 205, 155));
}

// ─── Cỡ chữ và bảng (lệnh /chu) ──────────────────────────────
struct GiuTiLeChu { // đặt lại tỉ lệ cũ dù test có ném lỗi giữa đường
	float cu;
	GiuTiLeChu(float moi) : cu(Config::TI_LE_CHU) { Config::TI_LE_CHU = moi; }
	~GiuTiLeChu() { Config::TI_LE_CHU = cu; }
};

TEST(CoChu, GioiHanTiLeChu_kep_trong_khoang_cho_phep) {
	BANG(GioiHanTiLeChu(1.0f), 1.0f);
	BANG(GioiHanTiLeChu(1.3f), 1.3f);
	BANG(GioiHanTiLeChu(0.1f), TI_LE_CHU_MIN);
	BANG(GioiHanTiLeChu(99.0f), TI_LE_CHU_MAX);
	BANG(GioiHanTiLeChu(std::numeric_limits<float>::quiet_NaN()), 1.0f);
}
TEST(CoChu, CoChu_khong_doi_gi_o_muc_mot) {
	GiuTiLeChu g(1.0f);
	BANG(CoChu(18), 18u); BANG(CoChu(14), 14u); BANG(CoChu(12), 12u);
}
TEST(CoChu, CoChu_nhan_theo_ti_le) {
	{ GiuTiLeChu g(1.5f); BANG(CoChu(18), 27u); BANG(CoChu(14), 21u); }
	{ GiuTiLeChu g(2.0f); BANG(CoChu(18), 36u); }
}
TEST(CoChu, TiLeBangVuaManHinh_khong_de_bang_vuot_man_hinh) {
	// Bảng 720x620: trên màn 1920x1080 thì chiều cao chặn trước (1080*0,92/620 = 1,60)
	BANG(TiLeBangVuaManHinh(2.5f, 720, 620, 1920, 1080), 1080.0f * 0.92f / 620.0f);
	BANG(TiLeBangVuaManHinh(1.0f, 720, 620, 1920, 1080), 1.0f); // vừa thừa chỗ: giữ nguyên
	BANG(TiLeBangVuaManHinh(1.3f, 720, 620, 1920, 1080), 1.3f);
	KIEM(TiLeBangVuaManHinh(2.5f, 720, 620, 200, 200) >= 0.5f); // màn tí xíu vẫn không về 0
	BANG(TiLeBangVuaManHinh(1.3f, 0, 0, 1920, 1080), 1.3f);     // số đo vô nghĩa: trả tỉ lệ đã kẹp
}
TEST(CoChu, DocSoThapPhan_nhan_ca_dau_phay) {
	float ra = 0.0f;
	KIEM(DocSoThapPhan("1.3", ra)); KIEM(std::abs(ra - 1.3f) < 0.0001f);
	KIEM(DocSoThapPhan("1,3", ra)); KIEM(std::abs(ra - 1.3f) < 0.0001f); // locale Việt gõ dấu phẩy
	KIEM(DocSoThapPhan("2", ra)); BANG(ra, 2.0f);
	KIEM(DocSoThapPhan("0,25", ra)); KIEM(std::abs(ra - 0.25f) < 0.0001f);
	KIEM(DocSoThapPhan("-0.5", ra)); KIEM(std::abs(ra + 0.5f) < 0.0001f);
	BANG(DocSoThapPhan("", ra), false);
	BANG(DocSoThapPhan("to", ra), false);
	BANG(DocSoThapPhan("1.2.3", ra), false);
	BANG(DocSoThapPhan("1.3x", ra), false);
	BANG(DocSoThapPhan(".", ra), false);
}
TEST(CoChu, ChuoiTiLe_in_mot_chu_so_thap_phan) {
	BANG(ChuoiTiLe(1.0f), std::string("1,0"));
	BANG(ChuoiTiLe(1.3f), std::string("1,3"));
	BANG(ChuoiTiLe(2.5f), std::string("2,5"));
	BANG(ChuoiTiLe(0.8f), std::string("0,8"));
}

// ─── Di chuyển: mặt đất thật, tường đang leo, nhường giữa màn hình ───
// Màn hình thử là 1920x1080, vùng làm việc cao 1040 (MoiTruongThu), nên dải mép 20% = 384 px:
// khoảng phải nhường là (384, 1536).
static GlobalEnvironment MoiTruongTapTrung(bool canTapTrung) {
	GlobalEnvironment e = MoiTruongThu();
	e.focus.hwnd = (HWND)0x1000;
	e.focus.rect = { 0, 0, 1920, 1040 }; // cửa sổ phóng to giữa màn hình chính
	e.focus.canTapTrung = canTapTrung;
	return e;
}
static WindowInfo CuaSo(HWND h, LONG l, LONG t, LONG r, LONG b, bool phongTo = false) {
	WindowInfo w; w.hwnd = h; w.rect = { l, t, r, b }; w.isMax = phongTo;
	return w;
}

TEST(DiChuyen, DiemBiChe_chi_xet_cua_so_nam_tren) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 800, 200, 1200, 900), CuaSo((HWND)2, 400, 300, 900, 800) };
	BANG(DiemBiChe(e, 1, 850.0f, 500.0f), true);  // cửa sổ 1 nằm trên, che điểm này
	BANG(DiemBiChe(e, 1, 500.0f, 500.0f), false); // ngoài cửa sổ 1
	BANG(DiemBiChe(e, 0, 850.0f, 500.0f), false); // không cửa sổ nào nằm trên cửa sổ 0
	BANG(DiemBiChe(e, 99, 850.0f, 500.0f), true); // chỉ số quá cỡ vẫn phải an toàn
	GlobalEnvironment rong;
	BANG(DiemBiChe(rong, 3, 10.0f, 10.0f), false);
}
TEST(DiChuyen, CuaSoTrenCungTaiDiem_tra_cua_so_tren_cung) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 800, 200, 1200, 900), CuaSo((HWND)2, 400, 300, 900, 800) };
	const WindowInfo* w = CuaSoTrenCungTaiDiem(e, 850.0f, 500.0f);
	KIEM(w != nullptr); BANG(w->hwnd == (HWND)1, true);
	w = CuaSoTrenCungTaiDiem(e, 500.0f, 500.0f);
	KIEM(w != nullptr); BANG(w->hwnd == (HWND)2, true);
	BANG(CuaSoTrenCungTaiDiem(e, 100.0f, 100.0f) == nullptr, true);
}
TEST(DiChuyen, TuongConDung_cua_so_con_nguyen_thi_dung_duoc) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 400, 300, 900, 800) };
	float tx = 0, dinh = 0, day = 0;
	// tuongBenTrai = tường ở bên trái nhân vật, tức đang bám cạnh PHẢI của cửa sổ
	BANG(TuongConDung(e, (HWND)1, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), true);
	BANG(tx, 900.0f); BANG(dinh, 300.0f); BANG(day, 800.0f);
	BANG(TuongConDung(e, (HWND)1, { 400, 300, 900, 800 }, false, 500.0f, tx, dinh, day), true);
	BANG(tx, 400.0f); // bám cạnh trái
}
TEST(DiChuyen, TuongConDung_cua_so_bien_mat_thi_khong_con) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 400, 300, 900, 800) };
	float tx = 0, dinh = 0, day = 0;
	BANG(TuongConDung(e, (HWND)9, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), false);
	BANG(TuongConDung(e, NULL, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), false);
	GlobalEnvironment rong = MoiTruongThu(); // đóng cửa sổ rồi: không còn trong môi trường
	BANG(TuongConDung(rong, (HWND)1, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), false);
}
TEST(DiChuyen, TuongConDung_cua_so_doi_cho_thi_cap_nhat_toa_do) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 400, 300, 900, 800) }; // môi trường còn cũ (làm mới 0,5 s/lần)
	float tx = 0, dinh = 0, day = 0;
	BANG(TuongConDung(e, (HWND)1, { 450, 320, 950, 820 }, true, 500.0f, tx, dinh, day), true);
	BANG(tx, 950.0f); BANG(dinh, 320.0f); BANG(day, 820.0f); // trượt theo cửa sổ vừa bị kéo
}
TEST(DiChuyen, TuongConDung_bi_che_hoac_phong_to_thi_khong_con) {
	GlobalEnvironment e = MoiTruongThu();
	// Cửa sổ 2 bị cửa sổ 1 (nằm trên) che đúng chỗ mép phải
	e.windows = { CuaSo((HWND)1, 800, 200, 1200, 900), CuaSo((HWND)2, 400, 300, 900, 800) };
	float tx = 0, dinh = 0, day = 0;
	BANG(TuongConDung(e, (HWND)2, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), false);
	// Mép trái của nó thì vẫn thấy
	BANG(TuongConDung(e, (HWND)2, { 400, 300, 900, 800 }, false, 500.0f, tx, dinh, day), true);
	// Phóng to rồi thì cạnh đó không còn là tường để leo
	GlobalEnvironment e2 = MoiTruongThu();
	e2.windows = { CuaSo((HWND)3, 400, 300, 900, 800, true) };
	BANG(TuongConDung(e2, (HWND)3, { 400, 300, 900, 800 }, true, 500.0f, tx, dinh, day), false);
}
TEST(DiChuyen, TuongConDung_ra_ngoai_chieu_cao_cua_so_thi_khong_con) {
	GlobalEnvironment e = MoiTruongThu();
	e.windows = { CuaSo((HWND)1, 400, 300, 900, 800) };
	float tx = 0, dinh = 0, day = 0;
	BANG(TuongConDung(e, (HWND)1, { 400, 300, 900, 800 }, true, 1000.0f, tx, dinh, day), false);
	BANG(TuongConDung(e, (HWND)1, { 400, 300, 900, 800 }, true, 100.0f, tx, dinh, day), false);
}
TEST(DiChuyen, TrongVungNhuong_chi_khi_dang_tap_trung) {
	GlobalEnvironment lamViec = MoiTruongTapTrung(true);
	BANG(TrongVungNhuong(lamViec, 960.0f), true);   // giữa màn hình
	BANG(TrongVungNhuong(lamViec, 200.0f), false);  // dải mép trái
	BANG(TrongVungNhuong(lamViec, 1700.0f), false); // dải mép phải
	BANG(TrongVungNhuong(lamViec, 384.0f), false);  // đúng biên thì chưa tính là trong
	GlobalEnvironment ranh = MoiTruongTapTrung(false);
	BANG(TrongVungNhuong(ranh, 960.0f), false);
	GlobalEnvironment khongAi = MoiTruongThu();
	BANG(TrongVungNhuong(khongAi, 960.0f), false);
}
TEST(DiChuyen, TrongVungNhuong_tat_co_thi_di_lai_thoai_mai) {
	GlobalEnvironment e = MoiTruongTapTrung(true);
	bool cu = Config::NHUONG_KHI_TAP_TRUNG;
	Config::NHUONG_KHI_TAP_TRUNG = false;
	bool ra = TrongVungNhuong(e, 960.0f);
	Config::NHUONG_KHI_TAP_TRUNG = cu;
	BANG(ra, false);
}
TEST(DiChuyen, TrongVungNhuong_man_hinh_khac_thi_khong_phai_nhuong) {
	GlobalEnvironment e = MoiTruongTapTrung(true);
	MonitorInfo phu; phu.rect = { 1920, 0, 3840, 1080 }; phu.workRect = { 1920, 0, 3840, 1040 }; phu.isPrimary = false;
	e.monitors.push_back(phu);
	e.vRight = 3840;
	BANG(TrongVungNhuong(e, 960.0f), true);   // màn hình đang làm việc
	BANG(TrongVungNhuong(e, 2880.0f), false); // màn hình bên cạnh: cứ chơi
}
TEST(DiChuyen, MepNhuongGanNhat_di_ve_ben_gan) {
	GlobalEnvironment e = MoiTruongTapTrung(true);
	BANG(MepNhuongGanNhat(e, 500.0f), 384.0f);
	BANG(MepNhuongGanNhat(e, 1400.0f), 1536.0f);
	BANG(MepNhuongGanNhat(e, 960.0f), 384.0f); // cân bằng thì về bên trái
	GlobalEnvironment ranh = MoiTruongTapTrung(false);
	BANG(MepNhuongGanNhat(ranh, 960.0f), 960.0f); // không phải nhường: đứng đâu ở đó
}
TEST(DiChuyen, ChonHuongDi_trong_vung_nhuong_thi_luon_ra_mep) {
	GlobalEnvironment e = MoiTruongTapTrung(true);
	for (int xucXac = 0; xucXac < 100; xucXac++) {
		BANG(ChonHuongDi(500.0f, true, e, xucXac), false);  // gần mép trái -> đi trái
		BANG(ChonHuongDi(1400.0f, false, e, xucXac), true); // gần mép phải -> đi phải
	}
}
TEST(DiChuyen, ChonHuongDi_dang_tap_trung_thi_khong_lai_gan) {
	GlobalEnvironment e = MoiTruongTapTrung(true);
	e.focus.rect = { 1500, 0, 1900, 1040 }; // cửa sổ focus ở bên phải nhưng Chủ nhân đang tập trung
	for (int xucXac = 0; xucXac < 100; xucXac++) BANG(ChonHuongDi(200.0f, false, e, xucXac), true); // chỉ đảo hướng như cũ
}
TEST(DiChuyen, ChonHuongDi_ranh_thi_hay_lai_gan_cua_so_dang_dung) {
	GlobalEnvironment e = MoiTruongTapTrung(false);
	e.focus.rect = { 1500, 200, 1900, 800 }; // tâm 1700, ở bên phải Yuyuko
	BANG(ChonHuongDi(200.0f, true, e, 10), true);   // xúc xắc < 60: lại gần
	BANG(ChonHuongDi(200.0f, true, e, 70), false);  // xúc xắc >= 60: đảo hướng như cũ
	e.focus.rect = { 100, 200, 400, 800 };          // tâm 250, sát ngay Yuyuko
	BANG(ChonHuongDi(200.0f, true, e, 10), false);  // gần quá thì không kéo nữa
	GlobalEnvironment khongAi = MoiTruongThu();
	BANG(ChonHuongDi(200.0f, true, khongAi, 10), false);
	BANG(ChonHuongDi(200.0f, false, khongAi, 10), true);
}

// ─── Kho nhạc (/play tải một lần, lần sau phát luôn) ─────────
// Kho nằm cạnh exe test (tests\build\Yuyuko\nhac), không đụng kho thật ở x64\Release.
static void DonSachKhoThu() {
	std::error_code ec;
	fs::remove_all(fs::u8path(ThuMucKhoNhac()), ec);
	fs::create_directories(fs::u8path(ThuMucKhoNhac()), ec);
}
static fs::path TepTrongKho(const std::string& ten) { return fs::u8path(ThuMucKhoNhac()) / fs::u8path(ten); }
static void GhiBaiNhacGia(const fs::path& p, size_t coByte) { GhiTep(p, std::string(coByte, 'x')); }

TEST(KhoNhac, ChuanHoaTenBai_gop_cach_go_khac_nhau) {
	BANG(ChuanHoaTenBai("  Shape   Of  You \r\n"), std::string("shape of you"));
	BANG(ChuanHoaTenBai("shape of you"), std::string("shape of you"));
	BANG(ChuanHoaTenBai("   \t\r\n "), std::string(""));
	BANG(ChuanHoaTenBai(u8"Đừng Làm Trái Tim Anh Đau"), std::string(u8"đừng làm trái tim anh đau"));
	// Chữ Việt có dấu cũng phải hạ được, không thì gõ hoa/thường ra hai tệp cho cùng một bài.
	BANG(ChuanHoaTenBai(u8"ĐỪNG LÀM TRÁI TIM ANH ĐAU"), ChuanHoaTenBai(u8"đừng làm trái tim anh đau"));
	BANG(ChuanHoaTenBai(u8"Nơi Này Có Anh"), std::string(u8"nơi này có anh"));
	BANG(ChuanHoaTenBai(u8"🌸 hoa"), std::string(u8"🌸 hoa")); // emoji 4 byte phải đi qua nguyên vẹn
}
TEST(KhoNhac, TenTepKhoNhac_cung_bai_ra_cung_tep) {
	BANG(TenTepKhoNhac("Shape Of You"), TenTepKhoNhac("  shape   of you  "));
	KIEM(TenTepKhoNhac("shape of you") != TenTepKhoNhac("shape of me"));
}
TEST(KhoNhac, TenTepKhoNhac_luon_dat_duoc_tren_windows) {
	// Tên tiếng Việt có dấu, dấu nháy, dấu gạch chéo... đều phải ra tên tệp hợp lệ.
	const char* thu[] = { u8"Đừng Làm Trái Tim Anh Đau", u8"AC/DC - T.N.T", u8"\"nháy\" & ? * |", u8"日本語", "   " };
	for (const char* q : thu) {
		std::string ten = TenTepKhoNhac(q);
		KIEM(ten.size() >= 17);                       // ít nhất "x_" + 16 chữ hex
		BANG(ten[ten.size() - 17] == '_', true);
		for (size_t i = 0; i < ten.size(); i++) {
			unsigned char c = (unsigned char)ten[i];
			bool hopLe = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
			BANG(hopLe, true);
		}
	}
	BANG(TenTepKhoNhac("   ").substr(0, 4), std::string("bai_")); // câu rỗng vẫn có tên gọi
}
TEST(KhoNhac, TimTrongKhoNhac_chua_tai_thi_rong) {
	DonSachKhoThu();
	BANG(TimTrongKhoNhac("bai chua he nghe bao gio"), std::string(""));
	BANG(TimTrongKhoNhac("   "), std::string(""));
}
TEST(KhoNhac, TimTrongKhoNhac_tai_roi_thi_tra_duong_dan) {
	DonSachKhoThu();
	std::string bai = u8"Đừng Làm Trái Tim Anh Đau";
	fs::path p = TepTrongKho(TenTepKhoNhac(bai) + ".mp3");
	GhiBaiNhacGia(p, 20000);
	BANG(TimTrongKhoNhac(bai), p.string());
	BANG(TimTrongKhoNhac(u8"  đừng làm trái tim anh đau "), p.string()); // gõ khác kiểu vẫn ra
}
TEST(KhoNhac, TimTrongKhoNhac_bo_qua_tep_hut) {
	// Tải đứt giữa đường để lại tệp rỗng/ngắn; coi là "đã có" thì phát ra khoảng lặng.
	DonSachKhoThu();
	std::string bai = "bai tai dut";
	fs::path p = TepTrongKho(TenTepKhoNhac(bai) + ".mp3");
	GhiBaiNhacGia(p, 0);
	BANG(TimTrongKhoNhac(bai), std::string(""));
	GhiBaiNhacGia(p, 500);
	BANG(TimTrongKhoNhac(bai), std::string(""));
	GhiBaiNhacGia(p, 16384);
	BANG(TimTrongKhoNhac(bai), p.string());
}
TEST(KhoNhac, DonKhoNhac_giu_bai_moi_bo_bai_lau_khong_nghe) {
	DonSachKhoThu();
	size_t tong = SO_BAI_GIU_TRONG_KHO + 5;
	std::vector<fs::path> ds;
	for (size_t i = 0; i < tong; i++) {
		fs::path p = TepTrongKho("bai" + std::to_string(i) + "_0000000000000000.mp3");
		GhiBaiNhacGia(p, 20000);
		std::error_code ec;
		fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(tong - i), ec);
		ds.push_back(p); // ds[0] cũ nhất
	}
	DonKhoNhac();
	size_t con = 0;
	for (const auto& e : fs::directory_iterator(fs::u8path(ThuMucKhoNhac()))) { (void)e; con++; }
	BANG(con, SO_BAI_GIU_TRONG_KHO);
	for (size_t i = 0; i < 5; i++) BANG(fs::exists(ds[i]), false);          // 5 bài cũ nhất bị bỏ
	for (size_t i = 5; i < tong; i++) BANG(fs::exists(ds[i]), true);        // phần còn lại giữ nguyên
}
TEST(KhoNhac, DonKhoNhac_duoi_han_thi_khong_xoa_gi) {
	DonSachKhoThu();
	fs::path p = TepTrongKho("mot_bai_0000000000000001.mp3");
	GhiBaiNhacGia(p, 20000);
	DonKhoNhac();
	BANG(fs::exists(p), true);
}
TEST(KhoNhac, DonRacTaiNhac_bo_tep_do_dang_khong_bo_mp3) {
	DonSachKhoThu();
	std::string base = (TepTrongKho("rac_0000000000000002")).string();
	GhiBaiNhacGia(fs::u8path(base + ".mp3"), 20000);
	GhiBaiNhacGia(fs::u8path(base + ".webm"), 1000);
	GhiBaiNhacGia(fs::u8path(base + ".part"), 1000);
	GhiBaiNhacGia(fs::u8path(base + ".m4a"), 1000);
	DonRacTaiNhac(base);
	BANG(fs::exists(fs::u8path(base + ".mp3")), true);
	BANG(fs::exists(fs::u8path(base + ".webm")), false);
	BANG(fs::exists(fs::u8path(base + ".part")), false);
	BANG(fs::exists(fs::u8path(base + ".m4a")), false);
}
// Hai test dưới gọi thẳng DownloadAndPlayHidden. Cạnh exe test không có yt-dlp.exe nên nhánh
// tải thoát ngay bằng "NO_YTDLP": test không ra mạng và không chờ 120 giây.
TEST(KhoNhac, DownloadAndPlayHidden_co_trong_kho_thi_khong_tai_lai) {
	DonSachKhoThu();
	std::string bai = u8"Đừng Làm Trái Tim Anh Đau";
	fs::path p = TepTrongKho(TenTepKhoNhac(bai) + ".mp3");
	GhiBaiNhacGia(p, 20000);
	g_musicPath = ""; g_musicName = ""; g_musicTuKho.store(false); g_hasNewMusic.store(false);
	DownloadAndPlayHidden(u8"  đừng làm trái tim anh đau  "); // gõ khác kiểu vẫn phải ra bản trong kho
	BANG(g_musicPath, p.string());
	BANG(g_musicTuKho.load(), true);
	BANG(g_hasNewMusic.load(), true);
	g_hasNewMusic.store(false);
}
TEST(KhoNhac, DownloadAndPlayHidden_chua_co_thi_di_duong_tai) {
	DonSachKhoThu();
	g_musicPath = ""; g_musicTuKho.store(true); g_hasNewMusic.store(false);
	DownloadAndPlayHidden("bai chac chan chua tai bao gio");
	BANG(g_musicPath, std::string("NO_YTDLP")); // tới được nhánh tải, không nhận vơ là có trong kho
	BANG(g_hasNewMusic.load(), true);
	g_hasNewMusic.store(false);
}
TEST(KhoNhac, ChamGioNgheBai_doi_gio_sua_len_hien_tai) {
	DonSachKhoThu();
	fs::path p = TepTrongKho("cham_gio_0000000000000003.mp3");
	GhiBaiNhacGia(p, 20000);
	std::error_code ec;
	fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(48), ec);
	ChamGioNgheBai(p.string());
	auto cach = fs::file_time_type::clock::now() - fs::last_write_time(p, ec);
	KIEM(cach < std::chrono::minutes(5));
}

TEST(OpenRouter, NhanDien_va_CatKhoangTrang) {
	BANG(CatKhoangTrangAscii("  sk-or-abc \r\n"), std::string("sk-or-abc"));
	BANG(CatKhoangTrangAscii("   "), std::string(""));
	KIEM(LaLoiDinhTuyenRelay("Request path cannot be relayed"));
	KIEM(!LaLoiDinhTuyenRelay("Rate limit exceeded"));
}

TEST(OpenRouter, ChuyenSangMessagesPayload_van_ban_va_bo_multimodal) {
	json chatBody = {
		{"model", "deepseek/deepseek-v4.1-flash"},
		{"max_tokens", 800},
		{"temperature", 0.9},
		{"reasoning", {{"enabled", false}}},
		{"messages", json::array({
			json::object({{"role", "system"}, {"content", "Sys1"}}),
			json::object({{"role", "user"}, {"content", "Hi"}}),
			json::object({{"role", "assistant"}, {"content", "Hello"}}),
			json::object({{"role", "user"}, {"content", "How are you"}})
		})}
	};
	json msgBody;
	KIEM(ChuyenSangMessagesPayload(chatBody, msgBody));
	BANG(msgBody["model"].get<std::string>(), std::string("deepseek/deepseek-v4.1-flash"));
	BANG(msgBody["system"].get<std::string>(), std::string("Sys1"));
	BANG(msgBody["max_tokens"].get<int>(), 800);
	BANG((int)msgBody["messages"].size(), 3);
	BANG(msgBody["thinking"]["type"].get<std::string>(), std::string("disabled"));

	json mmBody = {
		{"model", "meta-llama/llama-4-scout"},
		{"messages", json::array({
			json::object({{"role", "user"}, {"content", json::array({json::object({{"type", "text"}, {"text", "hi"}})})}})
		})}
	};
	json outMm;
	KIEM(!ChuyenSangMessagesPayload(mmBody, outMm));
}

TEST(OpenRouter, GiaiMaPhanHoi_chat_messages_va_loi_relay) {
	std::string loi;
	int ma = 0;
	std::string rChat = R"({"choices":[{"message":{"content":"Xin chao"}}]})";
	BANG(GiaiMaPhanHoiOpenRouter(rChat, 200, false, loi, &ma), std::string("Xin chao"));

	std::string rMsg = R"({"content":[{"type":"thinking","thinking":"..."},{"type":"text","text":"Chao "},{"type":"text","text":"Chu nhan"}]})";
	BANG(GiaiMaPhanHoiOpenRouter(rMsg, 200, true, loi, &ma), std::string("Chao Chu nhan"));

	std::string rErr = R"({"error":{"message":"Request path cannot be relayed","code":400}})";
	BANG(GiaiMaPhanHoiOpenRouter(rErr, 400, false, loi, &ma), std::string(""));
	BANG(ma, 400);
	KIEM(LaLoiDinhTuyenRelay(loi));
}

// ─── Bố cục bong bóng chống đè Tu Tiên & bản siêu thu nhỏ ───────
static bool GiaoNhauHCN(float ax0, float ay0, float ax1, float ay1,
                        float bx0, float by0, float bx1, float by1) {
	return (ax0 < bx1) && (ax1 > bx0) && (ay0 < by1) && (ay1 > by0);
}

TEST(BoCucTuTien, KhongDeCanhGioi6_KhiChiCoTimer_VaBanSieuThuNho) {
	ThamSoBoCucUI p;
	p.footX = 960.0f; p.footY = 1030.0f;
	p.sizeMultiplier = 0.7f; p.tiLeChu = 1.3f;
	p.isCultivating = true; p.canhGioi = 6;
	p.coChat = false; p.coTimer = true;

	for (bool thuNho : { false, true }) {
		p.timerLaThuNho = thuNho;
		p.timerW = thuNho ? 176.0f : 190.0f;
		p.timerH = thuNho ? 34.0f : 115.0f;

		const VungTuTien v = TinhVungTuTien(p);
		const KetQuaBoCucUI kq = TinhBoCucBongBong(p);

		const float tl = GioiHanTiLeChu(p.tiLeChu);
		const float tx0 = kq.timerX + 10.0f * tl;
		const float ty0 = kq.timerY + 10.0f * tl;
		const float tx1 = tx0 + p.timerW * tl;
		const float ty1 = ty0 + p.timerH * tl;

		// Khung cửa sổ phải chứa trọn thẻ nhạc (không bị cắt mép trên -50 như trước)
		KIEM(tx0 >= 0.0f && ty0 >= 0.0f);
		KIEM(tx1 <= (float)kq.winW && ty1 <= (float)kq.winH);
		// Không đè lên vùng cảnh giới 6 (Thiên Mạc)
		const float cx = kq.winW * 0.5f;
		const float tuTienTop = (float)kq.winH + v.dinhRelY;
		KIEM(!GiaoNhauHCN(tx0, ty0, tx1, ty1,
			cx - v.nuaRong, tuTienTop, cx + v.nuaRong, (float)kq.winH));
	}
}

TEST(BoCucTuTien, DatCanhTuTien_KhiCoChatVaTimer_KhongChongLenHaoQuang) {
	for (int cg : { 5, 6, 9 }) {
		ThamSoBoCucUI p;
		p.footX = 900.0f; p.footY = 1020.0f;
		p.sizeMultiplier = 0.7f; p.tiLeChu = 1.3f;
		p.isCultivating = true; p.isSitting = true;
		p.nominalLiftPx = 70.0f * p.sizeMultiplier;
		p.canhGioi = cg;
		p.coChat = true; p.chatW = 260.0f; p.chatH = 260.0f; p.chatPhanDuoiH = 6.0f; p.chatFullHeight = 260;
		p.coTimer = true; p.timerW = 190.0f; p.timerH = 115.0f;

		const VungTuTien v = TinhVungTuTien(p);
		const KetQuaBoCucUI kq = TinhBoCucBongBong(p);
		KIEM(kq.datCanhTuTien);

		const float cx = kq.winW * 0.5f;
		const float tuTienTop = (float)kq.winH + v.dinhRelY;
		const float tl = GioiHanTiLeChu(p.tiLeChu);
		const float tx0 = kq.timerX + 10.0f * tl, ty0 = kq.timerY + 10.0f * tl;
		const float tx1 = tx0 + p.timerW * tl, ty1 = ty0 + p.timerH * tl;

		KIEM(!GiaoNhauHCN(kq.chatX, kq.chatY, kq.chatX + p.chatW, kq.chatY + p.chatH + p.chatPhanDuoiH,
			cx - v.nuaRong, tuTienTop, cx + v.nuaRong, (float)kq.winH));
		KIEM(!GiaoNhauHCN(tx0, ty0, tx1, ty1,
			cx - v.nuaRong, tuTienTop, cx + v.nuaRong, (float)kq.winH));
		KIEM(!GiaoNhauHCN(tx0, ty0, tx1, ty1,
			kq.chatX, kq.chatY, kq.chatX + p.chatW, kq.chatY + p.chatH));
		KIEM(tx0 >= 0.0f && ty0 >= 0.0f && kq.chatX >= 0.0f && kq.chatY >= 0.0f);
		KIEM(tx1 <= (float)kq.winW && kq.chatX + p.chatW <= (float)kq.winW);
	}
}

TEST(BoCucTuTien, FlipTraiKhiSatMepPhai_VaSangCanhKhiManHinhThap) {
	// Gần mép phải -> bong bóng tự lật sang bên trái vùng Tu Tiên
	ThamSoBoCucUI pPhai;
	pPhai.footX = 1850.0f; pPhai.footY = 1000.0f;
	pPhai.sizeMultiplier = 0.7f; pPhai.tiLeChu = 1.0f;
	pPhai.isCultivating = true; pPhai.canhGioi = 6;
	pPhai.coChat = true; pPhai.chatW = 200.0f; pPhai.chatH = 180.0f;
	const VungTuTien vp = TinhVungTuTien(pPhai);
	const KetQuaBoCucUI kqPhai = TinhBoCucBongBong(pPhai);
	KIEM(kqPhai.datCanhTuTien);
	KIEM(kqPhai.chatDuoiBenPhai);
	KIEM(kqPhai.chatX + pPhai.chatW <= kqPhai.winW * 0.5f - vp.nuaRong);

	// Phóng to 2.0x -> hiệu ứng quá cao, chỉ có Timer phải dạt sang cạnh chứ không đẩy ra khỏi đỉnh màn hình
	ThamSoBoCucUI pLon;
	pLon.footX = 960.0f; pLon.footY = 1020.0f;
	pLon.sizeMultiplier = 2.0f; pLon.tiLeChu = 1.3f;
	pLon.isCultivating = true; pLon.canhGioi = 8;
	pLon.coChat = false; pLon.coTimer = true;
	pLon.timerW = 190.0f; pLon.timerH = 115.0f;
	const VungTuTien vl = TinhVungTuTien(pLon);
	const KetQuaBoCucUI kqLon = TinhBoCucBongBong(pLon);
	KIEM(kqLon.datCanhTuTien);
	const float tl = GioiHanTiLeChu(pLon.tiLeChu);
	const float tx0 = kqLon.timerX + 10.0f * tl;
	KIEM(tx0 >= kqLon.winW * 0.5f + vl.nuaRong);
}

TEST(BoCucTuTien, CheDoSieuThuNho_KichThuocVaConfig) {
	const float cuTl = Config::TI_LE_CHU;
	const bool cuSieu = Config::SIEU_THU_NHO;
	Config::TI_LE_CHU = 1.0f;
	Config::SIEU_THU_NHO = false;

	sf::Font f;
	SpeechBubble sb(f);
	TimerBubble tb(f);

	sb.ApDungTiLe();
	sb.show(u8"Xin chào Chủ nhân", 10.0f);
	KIEM(!sb.isCompact);
	float fullW = sb.RongHienTai(), fullH = sb.CaoHienTai();
	sb.DatThuNho(true);
	KIEM(sb.isCompact);
	KIEM(sb.RongHienTai() < fullW);
	KIEM(sb.CaoHienTai() < 50.0f);
	BANG(sb.CaoPhanDuoiHienTai(), 0.0f);

	tb.showMusic(u8"cầu thần bái phật");
	KIEM(!tb.isCompact);
	BANG(tb.ChieuCaoHienTai(), 115.0f);
	tb.DatThuNho(true);
	KIEM(tb.isCompact);
	BANG(tb.ChieuCaoHienTai(), 34.0f);
	KIEM(tb.ChieuRongMucTieu(false, 200.0f) < 190.0f);

	Config::SIEU_THU_NHO = true;
	SaveConfig();
	Config::SIEU_THU_NHO = false;
	LoadConfig();
	KIEM(Config::SIEU_THU_NHO);

	Config::TI_LE_CHU = cuTl;
	Config::SIEU_THU_NHO = cuSieu;
	SaveConfig();
}

TEST(BoCucTuTien, MoRongCuaSo_CacTruongHopThanThongVaTrangThai) {
	// 1. Xé không gian (kể cả khi canhGioi = 0 dùng /xekhong)
	{
		ThamSoBoCucUI p;
		p.footX = 960.0f; p.footY = 1000.0f;
		p.sizeMultiplier = 1.0f; p.isCultivating = true; p.canhGioi = 0;
		p.coXeKhong = true; p.xeKhongLechMax = 110.0f;
		p.coTimer = true; p.timerW = 176.0f; p.timerH = 34.0f; p.timerLaThuNho = true;
		const VungTuTien v = TinhVungTuTien(p);
		const KetQuaBoCucUI kq = TinhBoCucBongBong(p);
		KIEM(v.coHieuUng);
		KIEM(v.nuaRong >= 265.0f);
		KIEM(kq.winW >= 620 && kq.winH >= 440);
		const float tl = GioiHanTiLeChu(p.tiLeChu);
		const float ty1 = kq.timerY + (10.0f + p.timerH) * tl;
		const float cx = kq.winW * 0.5f;
		const float tx0 = kq.timerX + 10.0f * tl, tx1 = tx0 + p.timerW * tl;
		KIEM(!GiaoNhauHCN(tx0, kq.timerY + 10.0f * tl, tx1, ty1,
			cx - v.nuaRong, (float)kq.winH + v.dinhRelY, cx + v.nuaRong, (float)kq.winH));
	}

	// 2. Ngự kiếm & Thuấn di (cảnh 2 chỉ có nuaRong nhỏ -> phải bung theo kiếm/tàn ảnh)
	{
		ThamSoBoCucUI p;
		p.footX = 960.0f; p.footY = 1000.0f;
		p.sizeMultiplier = 1.0f; p.isCultivating = true; p.canhGioi = 2;
		p.coNguKiem = true; p.nominalLiftPx = 50.0f;
		const VungTuTien vKiem = TinhVungTuTien(p);
		const KetQuaBoCucUI kqKiem = TinhBoCucBongBong(p);
		KIEM(vKiem.nuaRong >= 285.0f);
		KIEM(kqKiem.winW >= 620);

		p.coNguKiem = false; p.coThuanDi = true; p.thuanDiLechMax = 240.0f; p.nominalLiftPx = 0.0f;
		const VungTuTien vTd = TinhVungTuTien(p);
		const KetQuaBoCucUI kqTd = TinhBoCucBongBong(p);
		KIEM(vTd.nuaRong >= 305.0f);
		KIEM(kqTd.winW >= 620);
	}

	// 3. Khinh thân khi rơi, Sóng đáp đất & Fetching (ném app lên trời)
	{
		ThamSoBoCucUI p;
		p.footX = 960.0f; p.footY = 900.0f; p.sizeMultiplier = 1.0f;
		p.canhGioi = 1; p.isCultivating = true; p.coKhinhThan = true; p.coSongDat = true;
		const VungTuTien v = TinhVungTuTien(p);
		const KetQuaBoCucUI kq = TinhBoCucBongBong(p);
		KIEM(v.nuaRong >= 225.0f);
		KIEM(v.dinhRelY <= -255.0f);
		KIEM(kq.winH >= 600);

		ThamSoBoCucUI pf;
		pf.footX = 960.0f; pf.footY = 900.0f; pf.sizeMultiplier = 0.7f; pf.isFetching = true;
		const KetQuaBoCucUI kqf = TinhBoCucBongBong(pf);
		KIEM(kqf.winH >= (int)(200.0f * 0.7f + 320));
	}
}

TEST(BoCucTuTien, MoRongCuaSo_DoiTamVaHopThe) {
	// Lệnh /height đẩy tâm hào quang lên 400 -> winH tự mở rộng chứ không kẹt ở 600*s
	ThamSoBoCucUI ph;
	ph.footX = 960.0f; ph.footY = 1000.0f; ph.sizeMultiplier = 1.0f;
	ph.isCultivating = true; ph.canhGioi = 6; ph.auraHeightOffset = 400.0f;
	const KetQuaBoCucUI kqh = TinhBoCucBongBong(ph);
	KIEM(kqh.winH >= 770);

	// Hợp thể (MERGE_LEADER) với nhiều phân thân -> mở rộng theo fusionWindowScale
	ThamSoBoCucUI pm;
	pm.footX = 960.0f; pm.footY = 900.0f; pm.sizeMultiplier = 1.2f;
	pm.isMergeLeader = true; pm.fusionWindowScale = 1.6f; pm.canhGioi = 0;
	const VungTuTien vm = TinhVungTuTien(pm);
	const KetQuaBoCucUI kqm = TinhBoCucBongBong(pm);
	KIEM(vm.nuaRong >= 245.0f * 1.6f);
	KIEM(kqm.winW >= 800 && kqm.winH >= 800);
}

TEST(BoCucTuTien, KhongTuTien_KhongDeLenMu256_VaCanGiuaTheoChat) {
	// 1. Khi không Tu Tiên và chỉ có Timer/Nhạc (cả bản thường lẫn siêu thu nhỏ, đứng hay ngồi thả chân)
	// đáy thẻ phải nằm hoàn toàn phía trên chóp nón 256*s của Yuyuko.
	for (float s : { 0.7f, 1.0f }) {
		for (bool thuNho : { false, true }) {
			ThamSoBoCucUI p;
			p.footX = 960.0f; p.footY = 1000.0f;
			p.sizeMultiplier = s; p.tiLeChu = 1.3f;
			p.isCultivating = false; p.canhGioi = 0;
			p.isSittingDangle = thuNho;
			p.coChat = false; p.coTimer = true;
			p.timerLaThuNho = thuNho;
			p.timerW = thuNho ? 176.0f : 190.0f;
			p.timerH = thuNho ? 34.0f : 115.0f;

			const KetQuaBoCucUI kq = TinhBoCucBongBong(p);
			const float tl = GioiHanTiLeChu(p.tiLeChu);
			const float tx0 = kq.timerX + 10.0f * tl;
			const float ty1 = kq.timerY + (10.0f + p.timerH) * tl;
			const float hatTopY = (float)kq.winH - 256.0f * s;
			KIEM(ty1 <= hatTopY);
			// Căn đúng giữa theo chiều ngang quanh footX
			BANG(tx0 + p.timerW * tl * 0.5f, kq.winW * 0.5f);
		}
	}

	// 2. Khi mở đồng thời Bong bóng chat + Timer siêu thu nhỏ: thẻ Timer phải căn giữa đối xứng trên chat
	ThamSoBoCucUI pc;
	pc.footX = 500.0f; pc.footY = 1000.0f;
	pc.sizeMultiplier = 0.7f; pc.tiLeChu = 1.3f;
	pc.coChat = true; pc.chatW = 260.0f; pc.chatH = 180.0f; pc.chatFullHeight = 140;
	pc.coTimer = true; pc.timerLaThuNho = true; pc.timerW = 176.0f; pc.timerH = 34.0f;
	const KetQuaBoCucUI kqc = TinhBoCucBongBong(pc);
	const float tl = GioiHanTiLeChu(pc.tiLeChu);
	const float visTimerX = kqc.timerX + 10.0f * tl;
	const float visTimerCenterX = visTimerX + (pc.timerW * tl) * 0.5f;
	const float chatCenterX = kqc.chatX + pc.chatW * 0.5f;
	BANG(visTimerCenterX, chatCenterX);
}

TEST(BoCucTuTien, GiuTrangThaiThuNhoPill_KhiQuaBaiMoi) {
	const bool cuSieu = Config::SIEU_THU_NHO;
	Config::SIEU_THU_NHO = false;

	sf::Font f;
	TimerBubble tb(f);
	tb.showMusic(u8"Mạc Vấn Quy Kỳ");
	KIEM(!tb.isCompact);

	// Chủ nhân bấm [-] thu nhỏ thành pill
	tb.DatThuNho(true);
	KIEM(tb.isCompact);

	// Hết bài tự động gọi hideMusic() (làm timers rỗng), rồi phát bài mới gọi showMusic()
	tb.hideMusic();
	KIEM(tb.timers.empty());
	tb.showMusic(u8"Cầu Thần Bái Phật");
	KIEM(tb.isCompact);
	BANG(tb.ChieuCaoHienTai(), 34.0f);
	BANG(tb.ChieuRongMucTieu(false, 200.0f), 176.0f);

	// Thêm timer mới sau khi tắt cũng giữ nguyên trạng thái thu nhỏ đang chọn
	tb.hideMusic();
	tb.addTimer(60.0f, u8"Nhắc nghỉ");
	KIEM(tb.isCompact);

	Config::SIEU_THU_NHO = cuSieu;
}

TEST(Module, PhanTichCheDo_va_ConfigJson) {
	using namespace YuyukoModules;
	KIEM(PhanTichCheDo("auto") == ModuleCheDo::AUTO);
	KIEM(PhanTichCheDo("  ON ") == ModuleCheDo::BAT);
	KIEM(PhanTichCheDo("bat") == ModuleCheDo::BAT);
	KIEM(PhanTichCheDo("true") == ModuleCheDo::BAT);
	KIEM(PhanTichCheDo("off") == ModuleCheDo::TAT);
	KIEM(PhanTichCheDo("TAT") == ModuleCheDo::TAT);
	KIEM(PhanTichCheDo("false") == ModuleCheDo::TAT);
	KIEM(PhanTichCheDo("la_la_la") == ModuleCheDo::AUTO);

	json j1 = json::parse("{\"module_comic_review\":\"off\",\"modules\":{\"zalo_bot\":true,\"doc_agent\":\"OFF\"}}");
	BANG(DocCheDoTuJson(j1, "module_comic_review", "comic_review"), std::string("off"));
	BANG(DocCheDoTuJson(j1, "module_zalo_bot", "zalo_bot"), std::string("on"));
	BANG(DocCheDoTuJson(j1, "module_doc_agent", "doc_agent"), std::string("off"));

	const std::string cuC = Config::MODULE_COMIC_REVIEW;
	const std::string cuZ = Config::MODULE_ZALO_BOT;
	const std::string cuD = Config::MODULE_DOC_AGENT;
	Config::MODULE_COMIC_REVIEW = "off";
	Config::MODULE_ZALO_BOT = "on";
	Config::MODULE_DOC_AGENT = "la_la";
	SaveConfig();
	Config::MODULE_COMIC_REVIEW = "on";
	Config::MODULE_ZALO_BOT = "off";
	Config::MODULE_DOC_AGENT = "off";
	LoadConfig();
	BANG(Config::MODULE_COMIC_REVIEW, std::string("off"));
	BANG(Config::MODULE_ZALO_BOT, std::string("on"));
	BANG(Config::MODULE_DOC_AGENT, std::string("auto"));
	Xoa("config.json");
	Config::MODULE_COMIC_REVIEW = cuC;
	Config::MODULE_ZALO_BOT = cuZ;
	Config::MODULE_DOC_AGENT = cuD;
	DatCheDoRuntime(cuC, cuZ, cuD);
}

TEST(Module, ThieuScriptComicReview_auto_tu_dong_tat_khong_bao_loi) {
	using namespace YuyukoModules;
	const fs::path dir = ThuMucTam("mod_comic");

	// 1. Thư mục sạch như vừa clone GitHub -> Auto tự nhận biết chưa cài, không báo lỗi
	auto st0 = KiemTraComicReview(dir, ModuleCheDo::AUTO, true);
	KIEM(!st0.coScriptNao);
	KIEM(!st0.kichHoat);
	KIEM(!st0.phongDungKichHoat);

	// 2. Có agent cloud nhưng chưa có Phòng dựng -> Comic chạy được, Phòng dựng báo thiếu gọn
	GhiTep(dir / "yuyuko_story_agent_cloud.py", "# dummy\n");
	auto st1 = KiemTraComicReview(dir, ModuleCheDo::AUTO, true);
	KIEM(st1.coAgentCloud);
	KIEM(st1.coScriptNao);
	KIEM(st1.kichHoat);
	KIEM(!st1.coPhongDung);
	KIEM(!st1.phongDungKichHoat);

	// 3. Có thêm bang_tien_do.py -> Phòng dựng bật theo
	GhiTep(dir / "bang_tien_do.py", "# dummy\n");
	auto st2 = KiemTraComicReview(dir, ModuleCheDo::AUTO, true);
	KIEM(st2.coPhongDung);
	KIEM(st2.phongDungKichHoat);

	// 4. Đặt chế độ OFF thì dù đủ file vẫn tắt
	auto stOff = KiemTraComicReview(dir, ModuleCheDo::TAT, true);
	KIEM(!stOff.kichHoat);
	KIEM(!stOff.phongDungKichHoat);

	// 5. Biên dịch rút gọn (daBienDich=false) thì bật BAT cũng vẫn tắt sạch
	auto stNoComp = KiemTraComicReview(dir, ModuleCheDo::BAT, false);
	KIEM(!stNoComp.kichHoat);
	KIEM(!stNoComp.phongDungKichHoat);

	// 6. MoBangTienDo khi thiếu bang_tien_do.py cạnh exe trả về false an toàn
	BANG(MoBangTienDo(false), false);
}

TEST(Module, ThieuZaloBotVaAppZalo_khong_loi_va_bo_qua_sach) {
	using namespace YuyukoModules;
	const fs::path dir = ThuMucTam("mod_zalo");
	const fs::path dirHop = dir / "app";
	const fs::path dirBot = dir / "zalobot";
	const fs::path missingZalo = dir / "Zalo_missing.exe";
	std::error_code ec;
	fs::create_directories(dirHop, ec);

	// 1. Chưa có hộp thư, chưa có C:\zalobot, chưa cài Zalo.exe -> tắt hết không tạo rác
	auto st0 = KiemTraZaloBot(dirHop, missingZalo, dirBot, ModuleCheDo::AUTO, true);
	KIEM(!st0.hopThuKichHoat);
	KIEM(!st0.appZaloKichHoat);

	TrangThaiHopThuZalo tt0;
	auto kq0 = XuLyHopThuZaloTai(dirHop, dirBot, ModuleCheDo::AUTO, true, tt0, 10000);
	KIEM(!kq0.daDoc);
	KIEM(!fs::exists(dirHop / "yuyuko_hop_thu.vitri"));

	// 2. Mở app Zalo khi chưa cài hoặc chế độ OFF -> trả false sạch, không gọi ShellExecuteA
	std::string dich;
	bool biChan = false;
	KIEM(!ChonDichMoApp(206, "", missingZalo, ModuleCheDo::AUTO, true, dich, biChan));
	KIEM(biChan);
	KIEM(dich.empty());

	const fs::path realZalo = dir / "Zalo.exe";
	GhiTep(realZalo, "MZ");
	KIEM(!ChonDichMoApp(999, "zalo.exe", realZalo, ModuleCheDo::TAT, true, dich, biChan));
	KIEM(biChan);
	KIEM(!ChonDichMoApp(206, "", realZalo, ModuleCheDo::AUTO, false, dich, biChan));
	KIEM(biChan);
	KIEM(ChonDichMoApp(999, "Zalo.exe", realZalo, ModuleCheDo::AUTO, true, dich, biChan));
	KIEM(!biChan);
	BANG(dich, realZalo.u8string());

	// 3. Khi có yuyuko_hop_thu.jsonl: OFF vẫn bỏ qua, AUTO thì đọc & ghi .vitri chuẩn
	const fs::path hopJsonl = dirHop / "yuyuko_hop_thu.jsonl";
	GhiTep(hopJsonl,
		"{\"t\":9990,\"loai\":\"nhac\",\"noi_dung\":\"Hop 5p\"}\n"
		"{\"loai\":\"lich_moi\",\"tieu_de\":\"Di cho\",\"ngay\":\"2026-12-09\",\"gio\":8,\"phut\":15}\n");
	TrangThaiHopThuZalo ttOff;
	auto kqOff = XuLyHopThuZaloTai(dirHop, dirBot, ModuleCheDo::TAT, true, ttOff, 10000);
	KIEM(!kqOff.daDoc);
	KIEM(!fs::exists(dirHop / "yuyuko_hop_thu.vitri"));

	TrangThaiHopThuZalo ttAuto;
	auto kqAuto = XuLyHopThuZaloTai(dirHop, dirBot, ModuleCheDo::AUTO, true, ttAuto, 10000);
	KIEM(kqAuto.daDoc);
	BANG((int)kqAuto.thongBaoMoi.size(), 1);
	BANG(kqAuto.thongBaoMoi[0].first, std::string("Hop 5p"));
	BANG(kqAuto.thongBaoMoi[0].second, true);
	BANG((int)kqAuto.taskMoi.size(), 1);
	BANG(kqAuto.taskMoi[0].tieuDe, std::string("Di cho"));
	KIEM(fs::exists(dirHop / "yuyuko_hop_thu.vitri"));
}

TEST(Module, ThieuDocAgent_va_BienDichTat) {
	using namespace YuyukoModules;
	const fs::path dir = ThuMucTam("mod_doc");

	auto d0 = KiemTraDocAgent(dir, ModuleCheDo::AUTO, true);
	KIEM(!d0.coScript);
	KIEM(!d0.kichHoat);

	GhiTep(dir / "yuyuko_doc_agent.py", "# doc\n");
	auto d1 = KiemTraDocAgent(dir, ModuleCheDo::AUTO, true);
	KIEM(d1.coScript);
	KIEM(d1.kichHoat);

	auto dOff = KiemTraDocAgent(dir, ModuleCheDo::TAT, true);
	KIEM(!dOff.kichHoat);

	auto dNoComp = KiemTraDocAgent(dir, ModuleCheDo::BAT, false);
	KIEM(!dNoComp.kichHoat);
}

TEST(Module, TachSecrets_DocTuSecretsJson_va_KhongGhiLoTrongConfig) {
	using namespace YuyukoModules;
	KIEM(LaChuoiPlaceholder(""));
	KIEM(LaChuoiPlaceholder("YOUR_TELEGRAM_TOKEN"));
	KIEM(LaChuoiPlaceholder("TOKEN_DEMO"));
	KIEM(!LaChuoiPlaceholder("demo-key-123"));

	const std::string cuOr = Config::OPENROUTER_API_KEY;
	const std::string cuG = Config::GOOGLE_API_KEY;
	const std::string cuTv = Config::TAVILY_API_KEY;
	const std::string cuTb = Config::TELEGRAM_BOT_TOKEN;
	const std::string cuTc = Config::TELEGRAM_CHAT_ID;

	GhiTep(CanhExe("config.json"), "{\"openrouter_key\":\"YOUR_KEY\",\"telegram_bot_token\":\"\"}");
	GhiTep(CanhExe("secrets.json"), "{\"openrouter_key\":\"sk-or-test-sec\",\"telegram_bot_token\":\"111:bot\",\"telegram_chat_id\":\"222\"}");
	LoadConfig();
	BANG(Config::OPENROUTER_API_KEY, std::string("sk-or-test-sec"));
	BANG(Config::TELEGRAM_BOT_TOKEN, std::string("111:bot"));
	BANG(Config::TELEGRAM_CHAT_ID, std::string("222"));

	SaveConfig();
	const json jc = json::parse(DocTep(CanhExe("config.json")));
	BANG(jc.value("openrouter_key", std::string("x")), std::string(""));
	KIEM(!jc.contains("telegram_bot_token"));

	const json js = json::parse(DocTep(CanhExe("secrets.json")));
	BANG(js.value("openrouter_key", std::string("")), std::string("sk-or-test-sec"));
	BANG(js.value("telegram_bot_token", std::string("")), std::string("111:bot"));

	Xoa("secrets.json");
	Xoa("config.json");
	Config::OPENROUTER_API_KEY = cuOr;
	Config::GOOGLE_API_KEY = cuG;
	Config::TAVILY_API_KEY = cuTv;
	Config::TELEGRAM_BOT_TOKEN = cuTb;
	Config::TELEGRAM_CHAT_ID = cuTc;
}

TEST(DaClone, VirtualScreenBounds_va_TimWorkRectGanNhat) {
	KIEM(sizeof(VirtualScreenBounds) <= 16);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 3840; env.vBottom = 1080;
	RECT rEmpty = TimWorkRectGanNhat(env, 500.0f, 500.0f);
	KIEM(rEmpty.right > rEmpty.left + 100);
	KIEM(rEmpty.bottom > rEmpty.top + 100);

	MonitorInfo m1; m1.rect = { 0, 0, 1920, 1080 }; m1.workRect = { 0, 0, 1920, 1040 }; m1.isPrimary = true;
	MonitorInfo m2; m2.rect = { 1920, 0, 3840, 1080 }; m2.workRect = { 1920, 40, 3840, 1080 }; m2.isPrimary = false;
	env.monitors = { m1, m2 };

	RECT r2 = TimWorkRectGanNhat(env, 2400.0f, 300.0f);
	BANG((int)r2.left, 1920);
	BANG((int)r2.top, 40);

	// Điểm bay ra ngoài mép phải phải chọn màn hình 2 (gần nhất)
	RECT rOff = TimWorkRectGanNhat(env, 4200.0f, 300.0f);
	BANG((int)rOff.left, 1920);
}

TEST(DaClone, SpeechBubble_LazyInitTextCanvas_chi_tao_khi_draw) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	const float cuTiLe = Config::TI_LE_CHU;
	Config::TI_LE_CHU = 1.0f;

	SpeechBubble sb(font);
	KIEM(!sb.textCanvasReady);
	BANG(sb.textCanvas.getSize().x, 0u);

	Config::TI_LE_CHU = 1.4f;
	sb.ApDungTiLe();
	KIEM(!sb.textCanvasReady);

	sb.show(u8"Thử nghiệm lazy canvas", 5.0f);
	KIEM(!sb.textCanvasReady);

	sf::RenderWindow win(sf::VideoMode(400, 400), "TestLazyCanvas", sf::Style::None);
	ShowWindow(win.getSystemHandle(), SW_HIDE);
	sb.draw(win);
	KIEM(sb.textCanvasReady);
	BANG((int)sb.textCanvas.getSize().x, sb.bubbleWidth);

	Config::TI_LE_CHU = cuTiLe;
}

TEST(DaClone, Render_BoQuaKhiDungYen_va_DonHookKhiHuy) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(64, 64, sf::Color(200, 150, 220, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[FALLING].push_back(t);
	tex[SITTING].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	HWND trackedHwnd = NULL;
	{
		auto s = std::make_unique<Shimeji>(500.0f, 500.0f, font);
		trackedHwnd = s->hwnd;
		ShowWindow(trackedHwnd, SW_HIDE);
		InstallIMEHook(trackedHwnd);
		KIEM(g_origWndProcs.count(trackedHwnd) == 1);

		s->SetState(IDLE, &env);
		s->isCultivating = false;
		s->canhGioi = 0;

		int wx = 0, wy = 0;
		KIEM(s->PrepareWindowMove(env, wx, wy));
		s->lastWinX = wx; s->lastWinY = wy;
		KIEM(s->Render(tex, env, font, 1, true));
		KIEM(!s->needsRedraw);

		// Đứng yên, không đổi vị trí & trạng thái -> bỏ qua cả PrepareWindowMove lẫn Render OpenGL
		KIEM(!s->PrepareWindowMove(env, wx, wy));
		KIEM(!s->Render(tex, env, font, 1, true));

		// Đổi hướng nhân vật -> snapshot phát hiện thay đổi và vẽ lại 1 lượt
		s->scaleX = -1.0f;
		KIEM(s->Render(tex, env, font, 1, true));
		KIEM(!s->Render(tex, env, font, 1, true));

		// Mở rồi đóng bong bóng: lượt đầu khi đóng phải vẽ 1 khung dọn sạch nền, lượt sau nghỉ
		s->bubble->show(u8"Alo", 5.0f);
		KIEM(s->Render(tex, env, font, 1, true));
		s->bubble->timer = 0.0f;
		KIEM(s->Render(tex, env, font, 1, true));
		KIEM(!s->Render(tex, env, font, 1, true));

		// Clone phụ ở chế độ đông (> 4 clone) đang tu tiên -> LOD hoạt động sạch, reset cờ sau Render
		s->isCultivating = true;
		s->canhGioi = 5;
		s->SetState(SITTING, &env);
		KIEM(s->Render(tex, env, font, 8, false));
		KIEM(!g_lodThapRender);
	}
	// Sau khi huỷ Shimeji phải gỡ hook & xoá khỏi g_origWndProcs
	KIEM(trackedHwnd != NULL);
	KIEM(g_origWndProcs.count(trackedHwnd) == 0);
}

TEST(DaClone, Falling_RoiXuongSan_KhongKet_Va_KhongTransparent) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(64, 64, sf::Color(200, 150, 220, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[IDLE].push_back(t);
	tex[FALLING].push_back(t);
	tex[DRAGGED].push_back(t);
	tex[WALKING].push_back(t);
	tex[SITTING].push_back(t);
	tex[SITTING_DANGLE].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	auto s = std::make_unique<Shimeji>(500.0f, 300.0f, font);
	ShowWindow(s->hwnd, SW_HIDE);

	LONG_PTR exStyle = GetWindowLongPtr(s->hwnd, GWL_EXSTYLE);
	KIEM((exStyle & WS_EX_LAYERED) != 0);
	KIEM((exStyle & WS_EX_TRANSPARENT) == 0);

	// Render frame 0 builds sprite bounds for click hit-testing
	int wx = 0, wy = 0;
	KIEM(s->PrepareWindowMove(env, wx, wy));
	KIEM(s->Render(tex, env, font, 1, true));
	KIEM(s->sprite.getGlobalBounds().width > 0.0f);
	KIEM(s->sprite.getGlobalBounds().height > 0.0f);

	// Fall from y=300 down to workRect.bottom=1040
	std::unique_ptr<Shimeji> baby;
	int globalCmd = 0;
	for (int tick = 0; tick < 120; tick++) {
		s->UpdatePhysics(env, 1.0f, baby, font, globalCmd);
	}
	KIEM(s->footY >= 1039.0f);
	KIEM(s->state != FALLING);

	// Dragged state keeps Render active
	s->isDragging = true;
	s->SetState(DRAGGED, &env);
	KIEM(s->Render(tex, env, font, 1, true));
	KIEM(s->Render(tex, env, font, 1, true));
	s->isDragging = false;

	// Changing currentFrame forces Render redraw
	s->SetState(IDLE, &env);
	s->currentFrame = 0;
	KIEM(s->Render(tex, env, font, 1, true));
	KIEM(!s->Render(tex, env, font, 1, true));
	s->currentFrame = 1;
	KIEM(s->Render(tex, env, font, 1, true));
}

TEST(DaClone, ClickChuotTrai_NhanEventVaBatKeo) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(128, 128, sf::Color(220, 140, 200, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[FALLING].push_back(t);
	tex[DRAGGED].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	auto s = std::make_unique<Shimeji>(500.0f, 500.0f, font);
	ShowWindow(s->hwnd, SW_HIDE);
	InstallIMEHook(s->hwnd);

	int wx = 0, wy = 0;
	s->PrepareWindowMove(env, wx, wy);
	KIEM(s->Render(tex, env, font, 1, true));

	const sf::FloatRect gb = s->sprite.getGlobalBounds();
	KIEM(gb.width > 10.0f);
	const int clickX = (int)(gb.left + gb.width * 0.5f);
	const int clickY = (int)(gb.top + gb.height * 0.5f);

	KIEM(PostMessageW(s->hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(clickX, clickY)) != FALSE);
	bool alive = true;
	int globalCmd = 0;
	s->HandleEvents(1, alive, globalCmd);
	KIEM(alive);
	KIEM(s->isDragging);
	BANG((int)s->state, (int)DRAGGED);

	KIEM(PostMessageW(s->hwnd, WM_LBUTTONUP, 0, MAKELPARAM(clickX, clickY)) != FALSE);
	s->HandleEvents(1, alive, globalCmd);
	KIEM(!s->isDragging);
	BANG((int)s->state, (int)FALLING);
}

TEST(DaClone, DiChuyenCuaSo_DeferWindowPos_CapNhatToaDoThucTe) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	auto s1 = std::make_unique<Shimeji>(420.0f, 600.0f, font);
	auto s2 = std::make_unique<Shimeji>(820.0f, 650.0f, font);
	ShowWindow(s1->hwnd, SW_HIDE);
	ShowWindow(s2->hwnd, SW_HIDE);

	int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
	KIEM(s1->PrepareWindowMove(env, x1, y1));
	KIEM(s2->PrepareWindowMove(env, x2, y2));

	HDWP hdwp = BeginDeferWindowPos(2);
	KIEM(hdwp != NULL);
	hdwp = DeferWindowPos(hdwp, s1->hwnd, NULL, x1, y1, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	KIEM(hdwp != NULL);
	hdwp = DeferWindowPos(hdwp, s2->hwnd, NULL, x2, y2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	KIEM(hdwp != NULL);
	KIEM(EndDeferWindowPos(hdwp) != FALSE);

	RECT r1 = {}, r2 = {};
	KIEM(GetWindowRect(s1->hwnd, &r1) != FALSE);
	KIEM(GetWindowRect(s2->hwnd, &r2) != FALSE);
	BANG((int)r1.left, x1);
	BANG((int)r1.top, y1);
	BANG((int)r2.left, x2);
	BANG((int)r2.top, y2);
}

static int DemChamMepAnh(const sf::Image& img) {
	const sf::Vector2u sz = img.getSize();
	int dem = 0;
	auto ghi = [&](unsigned x, unsigned y, const sf::Color& c) {
		if (dem < 12) std::cout << "    [mep] (" << x << "," << y << ") rgba=(" << (int)c.r << "," << (int)c.g << "," << (int)c.b << "," << (int)c.a << ")\n";
		dem++;
	};
	for (unsigned y = 0; y < sz.y; y++) {
		const sf::Color a = img.getPixel(0, y), b = img.getPixel(sz.x - 1, y);
		if (!(a.r == 1 && a.g == 1 && a.b == 1)) ghi(0, y, a);
		if (!(b.r == 1 && b.g == 1 && b.b == 1)) ghi(sz.x - 1, y, b);
	}
	for (unsigned x = 0; x < sz.x; x++) {
		const sf::Color a = img.getPixel(x, 0);
		if (!(a.r == 1 && a.g == 1 && a.b == 1)) ghi(x, 0, a);
	}
	return dem;
}

static int DemPixelKhacKhoaMau(const sf::Image& img) {
	const sf::Vector2u sz = img.getSize();
	int count = 0;
	for (unsigned y = 0; y < sz.y; y += 2) {
		for (unsigned x = 0; x < sz.x; x += 2) {
			const sf::Color c = img.getPixel(x, y);
			if (!(c.r == 1 && c.g == 1 && c.b == 1)) count++;
		}
	}
	return count;
}

TEST(DaClone, HoatDongTapThe_TranTuLinh_TangLinhKhi_Va_RenderAnToan) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(64, 64, sf::Color(200, 150, 220, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[WALKING].push_back(t);
	tex[SITTING].push_back(t);
	tex[FALLING].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(700.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(550.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(850.0f, 1040.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);

	float chorusTimer = 0.0f;
	int chorusSpeaker = 0;
	KhoiTaoHoatDongTapThe(104, pop, env, chorusTimer);
	BANG((int)pop[0]->swarmMode, (int)SWARM_MODE_FORMATION);
	BANG((int)pop[1]->swarmMode, (int)SWARM_MODE_FORMATION);
	KIEM(pop[0]->leader == nullptr);
	KIEM(pop[1]->leader == pop[0].get());
	KIEM(pop[2]->leader == pop[0].get());

	const KetQuaBoCucUI kqLeader = pop[0]->UpdateLayout(&env);
	KIEM(kqLeader.winW >= 540);
	KIEM(kqLeader.winH >= 360);

	// Verify 1.5x linhKhi gain compared to solo cultivation in identical walking state
	auto solo = std::make_unique<Shimeji>(960.0f, 1040.0f, font);
	ShowWindow(solo->hwnd, SW_HIDE);
	solo->isCultivating = true;
	solo->canhGioi = 1;
	solo->linhKhi = 0.0f;
	solo->SetState(WALKING, &env);

	pop[0]->isCultivating = true;
	pop[0]->canhGioi = 1;
	pop[0]->linhKhi = 0.0f;
	pop[0]->footX = 700.0f; // Stay away from target so it remains WALKING for the comparison tick
	std::unique_ptr<Shimeji> baby;
	int cmd = 0;
	pop[0]->UpdatePhysics(env, 1.0f, baby, font, cmd);
	solo->UpdatePhysics(env, 1.0f, baby, font, cmd);
	KIEM(pop[0]->linhKhi > solo->linhKhi * 1.49f);
	KIEM(pop[0]->linhKhi < solo->linhKhi * 1.51f);

	CapNhatBongVaDongCa(pop, env, 1.0f, chorusTimer, chorusSpeaker);
	BANG((int)g_swarmFormationPeers.size(), 2);

	int wx = 0, wy = 0;
	pop[0]->PrepareWindowMove(env, wx, wy);
	KIEM(pop[0]->Render(tex, env, font, 3, true));
	pop[1]->PrepareWindowMove(env, wx, wy);
	KIEM(pop[1]->Render(tex, env, font, 3, false));
	KIEM(!g_lodThapRender);

	KetThucHoatDongTapThe(pop);
	KIEM(g_swarmFormationPeers.empty());
	BANG((int)pop[0]->swarmMode, (int)SWARM_NONE);
}

TEST(DaClone, HoatDongTapThe_BatBongLinhCau_NemBat_Va_ChiVeMotClone) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(64, 64, sf::Color(200, 150, 220, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[WALKING].push_back(t);
	tex[POPPING].push_back(t);
	tex[FALLING].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(700.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(1220.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(640.0f, 1040.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);

	g_swarmBall = SwarmBall{};
	float chorusTimer = 0.0f;
	int chorusSpeaker = 0;
	KhoiTaoHoatDongTapThe(105, pop, env, chorusTimer);
	KIEM(g_swarmBall.active);
	BANG((int)pop[0]->swarmMode, (int)SWARM_MODE_CATCH_BALL);

	// Place clones at targets so catcher receives the parabolic throw cleanly
	for (auto& s : pop) {
		s->footX = s->swarmTargetX;
		s->footY = s->swarmTargetY;
	}
	NemLinhCauSang(pop, 0, 1);
	const float startVy = g_swarmBall.vy;
	for (int tick = 0; tick < 60; tick++) {
		CapNhatBongVaDongCa(pop, env, 1.0f, chorusTimer, chorusSpeaker);
		if (tick == 5 && g_swarmBall.throwCount == 0) {
			KIEM(g_swarmBall.vy > startVy); // Gravity bends trajectory downwards
		}
		if (g_swarmBall.throwCount > 0) break;
	}
	KIEM(g_swarmBall.throwCount >= 1);
	KIEM(g_swarmBall.drawOwnerIdx >= 0 && g_swarmBall.drawOwnerIdx < (int)pop.size());

	int wx = 0, wy = 0;
	for (int k = 0; k < (int)pop.size(); k++) {
		pop[k]->PrepareWindowMove(env, wx, wy);
		pop[k]->Render(tex, env, font, 3, k == 0);
	}

	KetThucHoatDongTapThe(pop);
	KIEM(!g_swarmBall.active);
}

TEST(DaClone, HoatDongTapThe_KiemTran_DoiHinhV_Va_DonConTroKhiXoa) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(800.0f, 380.0f, font));
	pop.push_back(std::make_unique<Shimeji>(720.0f, 380.0f, font));
	pop.push_back(std::make_unique<Shimeji>(720.0f, 380.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);

	float chorusTimer = 0.0f;
	KhoiTaoHoatDongTapThe(106, pop, env, chorusTimer);
	BANG((int)pop[0]->swarmMode, (int)SWARM_MODE_SWORD_PARADE);
	KIEM(pop[0]->nguKiem && pop[1]->nguKiem && pop[2]->nguKiem);
	KIEM(pop[1]->leader == pop[0].get());
	KIEM(pop[2]->leader == pop[0].get());

	std::unique_ptr<Shimeji> baby;
	int cmd = 0;
	for (int tick = 0; tick < 30; tick++) {
		for (auto& s : pop) s->UpdatePhysics(env, 1.0f, baby, font, cmd);
	}
	// Followers trail behind rightward leader on opposite vertical wings
	KIEM(pop[1]->footX < pop[0]->footX - 10.0f);
	KIEM(pop[2]->footX < pop[0]->footX - 10.0f);
	KIEM(pop[1]->footY > pop[0]->footY + 5.0f);
	KIEM(pop[2]->footY < pop[0]->footY - 5.0f);

	// Leader deletion clears dangling leader pointers cleanly
	DonConTroDanKhiXoa(pop, pop[0].get());
	KIEM(pop[1]->leader == nullptr);
	KIEM(pop[2]->leader == nullptr);
	BANG((int)pop[1]->swarmMode, (int)SWARM_NONE);
	KIEM(!pop[1]->nguKiem);
	BANG((int)pop[1]->state, (int)FALLING);
}

TEST(DaClone, HoatDongTapThe_DongCa_XoayLuotBubbleThuNho) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(800.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(900.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(1000.0f, 1040.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);

	float chorusTimer = 0.0f;
	int chorusSpeaker = 0;
	KhoiTaoHoatDongTapThe(107, pop, env, chorusTimer);
	BANG((int)pop[0]->swarmMode, (int)SWARM_MODE_CHORUS);
	KIEM(chorusTimer >= 3.5f);

	// Advance enough ticks to reach 4.5s and trigger speaker 0 compact bubble
	for (int tick = 0; tick < 60; tick++) {
		CapNhatBongVaDongCa(pop, env, 1.0f, chorusTimer, chorusSpeaker);
		if (chorusSpeaker > 0) break;
	}
	BANG(chorusSpeaker, 1);
	KIEM(pop[0]->bubble->timer > 0.0f);
	KIEM(pop[0]->bubble->isCompact);
	KIEM(pop[1]->bubble->timer <= 0.0f);
	KIEM(pop[2]->bubble->timer <= 0.0f);

	// Advance 4.6s to rotate to clone 1
	for (int tick = 0; tick < 280; tick++) {
		CapNhatBongVaDongCa(pop, env, 1.0f, chorusTimer, chorusSpeaker);
		if (chorusSpeaker > 1) break;
	}
	BANG(chorusSpeaker, 2);
	KIEM(pop[1]->bubble->timer > 0.0f);
	KIEM(pop[1]->bubble->isCompact);
	KIEM(pop[2]->bubble->timer <= 0.0f);

	KetThucHoatDongTapThe(pop);
}

TEST(DaClone, HoatDongTapThe_TuanTra_BamCuaSo_Va_KetThucSach) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);
	WindowInfo win;
	win.hwnd = (HWND)0x1234;
	win.rect = { 400, 260, 1200, 760 };
	win.isMax = false;
	env.windows.push_back(win);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(500.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(900.0f, 1040.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);

	float chorusTimer = 0.0f;
	KhoiTaoHoatDongTapThe(108, pop, env, chorusTimer);
	BANG((int)pop[0]->swarmMode, (int)SWARM_MODE_PATROL);
	KIEM(std::abs(pop[0]->swarmTargetY - 260.0f) < 1.0f);
	KIEM(pop[0]->swarmTargetX >= 400.0f && pop[0]->swarmTargetX <= 1200.0f);

	std::unique_ptr<Shimeji> baby;
	int cmd = 0;
	for (int tick = 0; tick < 80; tick++) {
		pop[0]->UpdatePhysics(env, 1.0f, baby, font, cmd);
	}
	KIEM(std::abs(pop[0]->footX - pop[0]->swarmTargetX) < 1.0f);
	KIEM(std::abs(pop[0]->footY - 260.0f) < 1.0f);
	KIEM(pop[0]->state == SITTING_DANGLE || pop[0]->state == SITTING);

	KetThucHoatDongTapThe(pop);
	BANG((int)pop[0]->swarmMode, (int)SWARM_NONE);
	BANG((int)pop[0]->state, (int)FALLING);
}

TEST(TuTien, CanhDoKiep_v2_ShaderCompile_VeHuyetThuc_LoTrang_Va_LodThap) {
	sf::RenderTexture rt;
	KIEM(rt.create(600, 600));
	KIEM(rt.setActive(true));

	DoKiep::TaiNguyen* tn = DoKiep::LayTaiNguyen();
	KIEM(tn != nullptr);
	KIEM(tn->chung != nullptr);
	if (sf::Shader::isAvailable()) {
		KIEM(tn->coThienKiep);
		KIEM(tn->coDiaBoiTu);
		KIEM(tn->coSuongHoa);
	}

	auto KiemTraKhung = [&](float p, float q, bool dangHoanNguyen, float daiSen, bool lodThap, float t) {
		rt.clear(sf::Color(1, 1, 1, 0));
		CanhDoKiep canh;
		canh.t = t;
		canh.hai.p = p;
		canh.hai.q = q;
		canh.hai.dangHoanNguyen = dangHoanNguyen;
		canh.hai.daiSen = daiSen;
		canh.tamX = 300.0f;
		canh.dayY = 600.0f;
		canh.tiLe = 1.0f;
		canh.chanY = 540.0f;
		canh.hien = 1.0f;
		canh.lodThap = lodThap;
		VeCanhDoKiep(rt, canh);
		rt.display();
		const sf::Image img = rt.getTexture().copyToImage();
		KIEM(DemPixelKhacKhoaMau(img) > 5000);
		BANG(DemChamMepAnh(img), 0);
	};

	KiemTraKhung(0.72f, 0.0f, false, 1.0f, false, 4.2f);
	KiemTraKhung(1.00f, 0.35f, true, 1.0f, false, 8.5f);
	KiemTraKhung(0.85f, 0.0f, false, 1.0f, true, 5.1f);
	KiemTraKhung(1.00f, 0.55f, true, 1.0f, true, 10.2f);
}

TEST(TuTien, CanhDoKiep_KhongTranVienTren_KhiDungVaNgoiTiLe07) {
	for (float s : { 0.7f, 1.0f }) {
		ThamSoBoCucUI p;
		p.footX = 960.0f; p.footY = 1000.0f;
		p.sizeMultiplier = s;
		p.isCultivating = true; p.isSitting = false;
		p.canhGioi = 9;
		const KetQuaBoCucUI kq = TinhBoCucBongBong(p);
		KIEM(kq.winW >= (int)(600.0f * s));
		KIEM(kq.winH >= (int)std::ceil(646.0f * s) + 10);

		sf::RenderTexture rt;
		KIEM(rt.create((unsigned)kq.winW, (unsigned)kq.winH));
		KIEM(rt.setActive(true));
		for (float ph : { 0.0f, 0.72f }) {
			rt.clear(sf::Color(1, 1, 1, 0));
			CanhDoKiep canh;
			canh.t = 3.0f;
			canh.hai.p = ph;
			canh.hai.daiSen = 0.0f;
			canh.tamX = kq.winW * 0.5f;
			canh.dayY = (float)kq.winH;
			canh.tiLe = s;
			canh.chanY = 600.0f;
			canh.hien = 1.0f;
			VeCanhDoKiep(rt, canh);
			rt.display();
			const sf::Image img = rt.getTexture().copyToImage();
			BANG(DemChamMepAnh(img), 0);
			int topLeaks = 0;
			for (int y = 0; y < 10; y++) {
				for (int x = 0; x < kq.winW; x++) {
					const sf::Color c = img.getPixel((unsigned)x, (unsigned)y);
					if (!(c.r == 1 && c.g == 1 && c.b == 1)) topLeaks++;
				}
			}
			BANG(topLeaks, 0);
		}
	}
}

TEST(DaClone, ChongDeLenNhau_ResolveSeparation_Va_SinhPhanThan) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	// 1. Spawn separation: child spawns offset horizontally and bounces outward
	auto parent = std::make_unique<Shimeji>(960.0f, 1040.0f, font);
	ShowWindow(parent->hwnd, SW_HIDE);
	parent->scaleX = -1.0f;
	std::unique_ptr<Shimeji> baby;
	parent->SinhPhanThan(baby, env, font);
	KIEM(baby != nullptr);
	ShowWindow(baby->hwnd, SW_HIDE);
	KIEM(std::abs(baby->footX - parent->footX) >= 90.0f);
	KIEM(baby->velY < -3.0f);
	KIEM(std::abs(baby->velX) >= 2.0f);

	// 2. Three clones starting at identical (960, 1040) separate cleanly via ResolveCloneSeparation
	std::vector<std::unique_ptr<Shimeji>> pop;
	for (int i = 0; i < 3; i++) {
		pop.push_back(std::make_unique<Shimeji>(960.0f, 1040.0f, font));
		ShowWindow(pop[i]->hwnd, SW_HIDE);
		pop[i]->SetState(SITTING, &env);
	}
	for (int tick = 0; tick < 80; tick++) {
		ResolveCloneSeparation(pop, env, 1.0f);
	}
	for (size_t i = 0; i < pop.size(); i++) {
		KIEM(pop[i]->footX >= 45.0f && pop[i]->footX <= 1875.0f);
		for (size_t j = i + 1; j < pop.size(); j++) {
			KIEM(std::abs(pop[i]->footX - pop[j]->footX) >= 122.0f);
		}
	}

	// 2b. Ten clones bunched near the right edge transfer pushes inward without crushing
	std::vector<std::unique_ptr<Shimeji>> crowd;
	for (int i = 0; i < 10; i++) {
		crowd.push_back(std::make_unique<Shimeji>(1860.0f + (float)(i % 4) * 5.0f, 1040.0f, font));
		ShowWindow(crowd[i]->hwnd, SW_HIDE);
		crowd[i]->sizeMultiplier = 1.0f;
		crowd[i]->SetState(SITTING, &env);
	}
	for (int tick = 0; tick < 150; tick++) {
		ResolveCloneSeparation(crowd, env, 1.0f);
	}
	for (size_t i = 0; i < crowd.size(); i++) {
		KIEM(crowd[i]->footX >= 45.0f && crowd[i]->footX <= 1875.0f);
		for (size_t j = i + 1; j < crowd.size(); j++) {
			KIEM(std::abs(crowd[i]->footX - crowd[j]->footX) >= 118.0f);
		}
	}

	// 3. Focus yield zone splits even/odd slotIndex to opposite edges, while default -1 keeps nearest edge
	GlobalEnvironment envFocus = env;
	envFocus.focus.hwnd = (HWND)0x9999;
	envFocus.focus.rect = { 0, 0, 1920, 1040 };
	envFocus.focus.canTapTrung = true;
	KIEM(TrongVungNhuong(envFocus, 960.0f));
	BANG(ChonHuongDi(500.0f, true, envFocus, 50), false); // legacy 4-arg default uses nearest edge
	BANG(ChonHuongDi(960.0f, true, envFocus, 50, 0), false); // even -> left edge
	BANG(ChonHuongDi(960.0f, false, envFocus, 50, 1), true); // odd -> right edge
}

TEST(DaClone, OnDinhZOrder_Va_ChiaSlotTapTrungVaNoiDuoi) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	for (int i = 0; i < 4; i++) {
		pop.push_back(std::make_unique<Shimeji>(900.0f, 1040.0f, font));
		ShowWindow(pop[i]->hwnd, SW_HIDE);
	}
	float chorusTimer = 0.0f;
	KhoiTaoHoatDongTapThe(102, pop, env, chorusTimer);
	for (size_t i = 0; i < pop.size(); i++) {
		BANG((int)pop[i]->state, (int)SWARM_GATHER);
		for (size_t j = i + 1; j < pop.size(); j++) {
			KIEM(std::abs(pop[i]->swarmTargetX - pop[j]->swarmTargetX) >= 120.0f);
		}
	}

	// Z-order sync places dragging clone above non-dragging clones
	pop[2]->isDragging = true;
	DongBoThuTuZOrder(pop, true);
	HWND nextAfter2 = GetNextWindow(pop[2]->hwnd, GW_HWNDNEXT);
	KIEM(nextAfter2 == pop[0]->hwnd);
	pop[2]->isDragging = false;
	KetThucHoatDongTapThe(pop);
}

TEST(TuTien, CongHuongNhom_DongBoDaiSen_TangLinhKhi_Va_HoPhapDotPha) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	map<ActionState, vector<sf::Texture>> tex;
	sf::Image im; im.create(64, 64, sf::Color(200, 150, 220, 255));
	sf::Texture t; t.loadFromImage(im);
	tex[IDLE].push_back(t);
	tex[WALKING].push_back(t);
	tex[SITTING].push_back(t);
	tex[SITTING_CASTING].push_back(t);
	tex[FALLING].push_back(t);

	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	g_groupCult = GroupCultivationState{};
	g_groupCultResonators.clear();
	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(760.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(920.0f, 1040.0f, font));
	pop.push_back(std::make_unique<Shimeji>(1080.0f, 1040.0f, font));
	for (auto& s : pop) {
		ShowWindow(s->hwnd, SW_HIDE);
		s->isCultivating = true;
		s->canhGioi = 2;
		s->linhKhi = 0.0f;
		s->SetState(SITTING, &env);
	}
	pop[1]->canhGioi = 4; // Highest realm becomes leaderIdx

	for (int tick = 0; tick < 10; tick++) {
		CapNhatCongHuongNhom(pop, env, 1.0f);
	}
	BANG(g_groupCult.leaderIdx, 1);
	BANG(g_groupCult.activeCultivators, 3);
	KIEM(g_groupCult.resonanceLevel > 0.35f);
	KIEM(pop[1]->isGroupLeader);
	KIEM(!pop[0]->isGroupLeader && pop[0]->groupResonating);
	KIEM(std::abs(pop[0]->magicAuraAngle - g_groupCult.syncedPhase) < 0.001f);
	KIEM(std::abs(pop[1]->magicAuraAngle - g_groupCult.syncedPhase) < 0.001f);
	BANG((int)g_groupCultResonators.size(), 2);

	// 3 cultivators -> 1.5x linhKhi rate compared to solo
	auto solo = std::make_unique<Shimeji>(400.0f, 1040.0f, font);
	ShowWindow(solo->hwnd, SW_HIDE);
	solo->isCultivating = true;
	solo->canhGioi = 2;
	solo->linhKhi = 0.0f;
	solo->SetState(SITTING, &env);
	std::unique_ptr<Shimeji> baby;
	int cmd = 0;
	pop[0]->linhKhi = 0.0f;
	pop[0]->UpdatePhysics(env, 1.0f, baby, font, cmd);
	solo->UpdatePhysics(env, 1.0f, baby, font, cmd);
	KIEM(pop[0]->linhKhi > solo->linhKhi * 1.49f);
	KIEM(pop[0]->linhKhi < solo->linhKhi * 1.51f);

	int wx = 0, wy = 0;
	pop[1]->PrepareWindowMove(env, wx, wy);
	KIEM(pop[1]->Render(tex, env, font, 3, true));
	pop[0]->PrepareWindowMove(env, wx, wy);
	KIEM(pop[0]->Render(tex, env, font, 3, false));

	// Breakthrough Guardian ritual & outward explosion shockwave at 4.3s
	pop[1]->isBreakingThrough = true;
	pop[1]->targetCanhGioi = 5;
	pop[1]->breakThroughTimer = 1.0f;
	pop[1]->daTruyenXungKich = false;
	pop[0]->footX = 860.0f; // within 140px of pop[1] at 920 -> pushes away before sitting
	pop[0]->SetState(IDLE, &env);
	for (int tick = 0; tick < 35; tick++) {
		CapNhatCongHuongNhom(pop, env, 1.0f);
	}
	KIEM(std::abs(pop[0]->footX - pop[1]->footX) >= 138.0f);
	KIEM(pop[0]->hoPhapDotPha);
	KIEM(pop[2]->state == SITTING);

	pop[1]->breakThroughTimer = 4.35f;
	CapNhatCongHuongNhom(pop, env, 1.0f);
	KIEM(pop[1]->daTruyenXungKich);
	BANG((int)pop[0]->state, (int)FALLING);
	BANG((int)pop[2]->state, (int)FALLING);
	KIEM(pop[0]->songDat >= 0.5f);
	KIEM(std::abs(pop[0]->velX) > 3.0f);

	g_groupCult = GroupCultivationState{};
	g_groupCultResonators.clear();
}

TEST(TuTien, CongHuongCanhCao_Va_DoKiep_HoPhapNhe_KhongChamMep) {
	sf::RenderTexture rt;
	KIEM(rt.create(600, 600));
	KIEM(rt.setActive(true));

	// Test Grades 6, 7, 8 in both Leader (congHuong=0.8) and Resonator (laHoPhap=true) modes
	for (int cg : { 6, 7, 8 }) {
		for (bool laHoPhap : { false, true }) {
			rt.clear(sf::Color(1, 1, 1, 0));
			ThamSoCanhCao canh;
			canh.t = 3.2f;
			canh.m = 1.0f;
			canh.tamX = 300.0f;
			canh.dayY = 600.0f;
			canh.tiLe = 1.0f;
			canh.huong = 1.0f;
			canh.congHuong = laHoPhap ? 0.0f : 0.8f;
			canh.laHoPhap = laHoPhap;
			canh.huongVeTam = sf::Vector2f(0.8f, -0.6f);
			VeCanhCao(rt, cg, canh);
			rt.display();
			const sf::Image img = rt.getTexture().copyToImage();
			KIEM(DemPixelKhacKhoaMau(img) > 20);
			BANG(DemChamMepAnh(img), 0);
		}
	}

	// Test Grade 9 CanhDoKiep in both Leader resonance and Ho Phap lightweight lightning mode
	for (bool hoanNguyen : { false, true }) {
		for (bool laHoPhap : { false, true }) {
			rt.clear(sf::Color(1, 1, 1, 0));
			CanhDoKiep dk;
			dk.t = 4.6f;
			dk.hai.p = 0.72f;
			dk.hai.q = 0.35f;
			dk.hai.dangHoanNguyen = hoanNguyen;
			dk.hai.daiSen = 1.0f;
			dk.tamX = 300.0f;
			dk.dayY = 600.0f;
			dk.tiLe = 1.0f;
			dk.chanY = 540.0f;
			dk.hien = 1.0f;
			dk.congHuong = laHoPhap ? 0.0f : 0.85f;
			dk.laHoPhap = laHoPhap;
			dk.huongVeTam = sf::Vector2f(0.7f, -0.7f);
			VeCanhDoKiep(rt, dk);
			rt.display();
			const sf::Image img = rt.getTexture().copyToImage();
			KIEM(DemPixelKhacKhoaMau(img) > 50);
			BANG(DemChamMepAnh(img), 0);
		}
	}
}

TEST(DaClone, VanKiem_TanAnh_Va_CongXeKhongTapTheLechPha) {
	sf::Font font;
	KIEM(font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf"));
	GlobalEnvironment env;
	env.vLeft = 0; env.vTop = 0; env.vRight = 1920; env.vBottom = 1080;
	MonitorInfo m; m.rect = { 0, 0, 1920, 1080 }; m.workRect = { 0, 0, 1920, 1040 }; m.isPrimary = true;
	env.monitors.push_back(m);

	std::vector<std::unique_ptr<Shimeji>> pop;
	pop.push_back(std::make_unique<Shimeji>(1825.0f, 380.0f, font));
	pop.push_back(std::make_unique<Shimeji>(1760.0f, 414.0f, font));
	pop.push_back(std::make_unique<Shimeji>(1760.0f, 346.0f, font));
	for (auto& s : pop) ShowWindow(s->hwnd, SW_HIDE);
	pop[0]->canhGioi = BAC_THUAN_DI;
	pop[1]->canhGioi = BAC_THUAN_DI;

	float chorusTimer = 0.0f;
	KhoiTaoHoatDongTapThe(106, pop, env, chorusTimer);
	pop[0]->footX = 1835.0f; // Near right bounce edge (1920 - 75 = 1845)
	std::unique_ptr<Shimeji> baby;
	int cmd = 0;
	for (int tick = 0; tick < 8; tick++) {
		for (auto& s : pop) s->UpdatePhysics(env, 1.0f, baby, font, cmd);
	}
	KIEM(!pop[0]->aiMovingRight);
	KIEM(pop[0]->swordBoostTimer > 0.0f);
	KIEM(!pop[0]->tanAnh.empty());
	KIEM(!pop[1]->tanAnh.empty());

	// Group spatial rift teleport for distant 102 gather when leader >= BAC_XE_KHONG
	KetThucHoatDongTapThe(pop);
	pop[0]->footX = 200.0f; pop[0]->footY = 1040.0f;
	pop[1]->footX = 280.0f; pop[1]->footY = 1040.0f;
	pop[2]->footX = 360.0f; pop[2]->footY = 1040.0f;
	pop[0]->isCultivating = true;
	pop[0]->canhGioi = BAC_XE_KHONG;
	KhoiTaoHoatDongTapThe(102, pop, env, chorusTimer);
	KIEM(pop[0]->xeKhong.dangChay && pop[0]->xeKhong.dungNoiDenCoDinh);
	BANG(pop[0]->xeKhong.triHoan, 0.0f);
	KIEM(pop[1]->xeKhong.triHoan > 0.15f && pop[1]->xeKhong.triHoan < 0.25f);
	KIEM(pop[2]->xeKhong.triHoan > 0.35f && pop[2]->xeKhong.triHoan < 0.45f);
	// Step until all portals finish
	for (int tick = 0; tick < 360; tick++) {
		for (auto& s : pop) s->UpdatePhysics(env, 1.0f, baby, font, cmd);
		if (!pop[0]->xeKhong.dangChay && !pop[1]->xeKhong.dangChay && !pop[2]->xeKhong.dangChay) break;
	}
	KIEM(!pop[0]->xeKhong.dangChay && !pop[2]->xeKhong.dangChay);
	KIEM(std::abs(pop[0]->footX - pop[0]->swarmTargetX) < 10.0f);
	KIEM(std::abs(pop[2]->footX - pop[2]->swarmTargetX) < 10.0f);
	KetThucHoatDongTapThe(pop);
}

// ─── Chạy ────────────────────────────────────────────────────
int main(int argc, char** argv) {
	// Cùng điều kiện với main() của app: nhiều lỗi chỉ lộ ra dưới locale này.
	std::locale::global(std::locale(".UTF-8"));
	SetConsoleOutputCP(CP_UTF8);

	// Chặn tuyệt đối việc chạy cạnh dữ liệu thật.
	if (GetExePath().find("x64\\Release") != std::string::npos) {
		std::cout << "Tu choi chay trong x64\\Release: test ghi de tep cau hinh canh exe.\n";
		return 2;
	}
	const fs::path sandbox = CanhExe("_sandbox");
	std::error_code ec;
	fs::create_directories(sandbox, ec);
	fs::current_path(sandbox, ec);

	const std::string loc = argc > 1 ? argv[1] : "";
	int dat = 0, truot = 0;
	std::vector<std::string> dsTruot;
	std::string nhomCu;
	for (const auto& t : DsTest()) {
		const std::string ten = std::string(t.nhom) + "." + t.ten;
		if (!loc.empty() && ten.find(loc) == std::string::npos) continue;
		if (nhomCu != t.nhom) { nhomCu = t.nhom; std::cout << "\n[" << t.nhom << "]\n"; }
		try {
			t.ham();
			dat++;
			std::cout << "  DAT    " << t.ten << "\n";
		}
		catch (const LoiTest& e) {
			truot++; dsTruot.push_back(ten);
			std::cout << "  TRUOT  " << t.ten << "\n      " << e.chiTiet << "\n";
		}
		catch (const std::exception& e) {
			truot++; dsTruot.push_back(ten);
			std::cout << "  TRUOT  " << t.ten << "\n      Ngoai le: " << e.what() << "\n";
		}
		catch (...) {
			truot++; dsTruot.push_back(ten);
			std::cout << "  TRUOT  " << t.ten << "\n      Ngoai le khong ro\n";
		}
		std::cout.flush();
	}
	std::cout << "\n=== " << dat << " dat, " << truot << " truot ===\n";
	for (const auto& s : dsTruot) std::cout << "  - " << s << "\n";
	std::cout.flush();

	fs::current_path(fs::u8path(GetExePath()), ec);
	fs::remove_all(sandbox, ec);
	// Thoát thẳng: bỏ qua huỷ biến toàn cục của app (SFML, OLE) vì test không khởi tạo chúng theo thứ tự của main().
	ExitProcess(truot == 0 ? 0 : 1);
}
