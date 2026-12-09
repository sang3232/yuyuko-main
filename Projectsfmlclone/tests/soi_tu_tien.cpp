// =============================================================
// SOI CẢNH TU TIÊN: vẽ cảnh thật của lớp Shimeji rồi ghi ra PNG, không cần chạy app.
// Giống test_main.cpp: include FileName.cpp và đổi tên main(), nên không có cửa hậu nào trong
// mã nguồn, không mở Telegram, không nạp apikey, không gọi mạng. Cửa sổ Shimeji bị giấu ngay
// sau khi tạo, ảnh đọc thẳng từ bộ đệm OpenGL nên không dính màn hình của Chủ nhân.
//
// App dùng khoá màu RGB(1,1,1): đúng màu đó thì trong suốt, mọi màu khác là ĐẶC 100%.
// Vì vậy ảnh ở đây được ghép đúng theo luật ấy lên nền sáng và nền tối.
//
// Chạy: yuyuko_soi.exe <thư mục ra> [nhãn] [manhinh|dokiep|thanthong]
// =============================================================
#define main shimeji_app_main
#ifdef SOI_GPU_YEU // Giấu cờ xin card rời: driver không thấy nên chạy trên GPU tích hợp, để đo ở máy yếu hơn
#define NvOptimusEnablement NvOptimusEnablement_tat
#define AmdPowerXpressRequestHighPerformance AmdPowerXpressRequestHighPerformance_tat
#endif
#include "../FileName.cpp"
#undef main

#include <SFML/OpenGL.hpp>
#pragma comment(lib, "opengl32.lib")

static std::ofstream g_log;
#define GHI(x) do { g_log << x << "\n"; g_log.flush(); } while (0)

// ─── Đọc pixel và ghép theo khoá màu ─────────────────────────
static sf::Image DocCuaSo(sf::RenderWindow& w) {
	w.setActive(true);
	sf::Vector2u sz = w.getSize();
	std::vector<sf::Uint8> px(sz.x * sz.y * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadBuffer(GL_FRONT);
	glReadPixels(0, 0, sz.x, sz.y, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
	glReadBuffer(GL_BACK);
	std::vector<sf::Uint8> lat(px.size());
	for (unsigned y = 0; y < sz.y; y++)
		memcpy(&lat[(sz.y - 1 - y) * sz.x * 4], &px[y * sz.x * 4], sz.x * 4);
	sf::Image img; img.create(sz.x, sz.y, lat.data());
	return img;
}

static sf::Color MauNen(bool sang, unsigned x, unsigned y) {
	if (sang) {
		// Giả một trang tài liệu: nền trắng, dòng chữ xám
		if (y % 26 < 7 && x % 400 > 20 && x % 400 < 360) return sf::Color(170, 175, 185);
		return sf::Color(246, 247, 249);
	}
	// Nền tối kiểu trình soạn thảo
	if (y % 26 < 5 && x % 400 > 20 && x % 400 < 300) return sf::Color(70, 74, 92);
	return sf::Color(30, 30, 46);
}

static sf::Image GhepNen(const sf::Image& goc, bool sang) {
	sf::Vector2u sz = goc.getSize();
	sf::Image ra; ra.create(sz.x, sz.y);
	for (unsigned y = 0; y < sz.y; y++) for (unsigned x = 0; x < sz.x; x++) {
		sf::Color c = goc.getPixel(x, y);
		bool laKhoa = (c.r == 1 && c.g == 1 && c.b == 1);
		sf::Color d = laKhoa ? MauNen(sang, x, y) : sf::Color(c.r, c.g, c.b, 255);
		ra.setPixel(x, y, d);
	}
	return ra;
}

// Tỉ lệ điểm ảnh tối đặc (không phải khoá màu, nhưng gần như đen): chính là "đĩa đen" trên màn hình.
static float TiLeDiaDen(const sf::Image& goc) {
	sf::Vector2u sz = goc.getSize();
	long tong = 0, den = 0;
	for (unsigned y = 0; y < sz.y; y++) for (unsigned x = 0; x < sz.x; x++) {
		sf::Color c = goc.getPixel(x, y);
		if (c.r == 1 && c.g == 1 && c.b == 1) continue;
		tong++;
		if (std::max({ c.r, c.g, c.b }) < 48) den++;
	}
	return tong ? (float)den / tong : 0.0f;
}

// Điểm ảnh khác khoá màu nằm sát mép trái/phải/trên cửa sổ: cảnh bị cắt vuông bởi khung cửa sổ.
static int DemChamMep(const sf::Image& goc) {
	sf::Vector2u sz = goc.getSize();
	int dem = 0;
	for (unsigned y = 0; y < sz.y; y++) {
		sf::Color a = goc.getPixel(0, y), b = goc.getPixel(sz.x - 1, y);
		if (!(a.r == 1 && a.g == 1 && a.b == 1)) dem++;
		if (!(b.r == 1 && b.g == 1 && b.b == 1)) dem++;
	}
	for (unsigned x = 0; x < sz.x; x++) {
		sf::Color a = goc.getPixel(x, 0);
		if (!(a.r == 1 && a.g == 1 && a.b == 1)) dem++;
	}
	return dem;
}

static void GhiPNG(const sf::Image& goc, const fs::path& thuMuc, const std::string& ten) {
	GhepNen(goc, true).saveToFile((thuMuc / (ten + "_sang.png")).string());
	GhepNen(goc, false).saveToFile((thuMuc / (ten + "_toi.png")).string());
}

// Bảng ghép nhiều cảnh trong một ảnh để so nhanh.
static void GhiBang(const std::vector<sf::Image>& ds, int cot, unsigned o, const fs::path& p, bool sang) {
	int hang = ((int)ds.size() + cot - 1) / cot;
	sf::Image bang; bang.create(cot * o, hang * o, sf::Color(90, 90, 100));
	for (size_t i = 0; i < ds.size(); i++) {
		sf::Image m = GhepNen(ds[i], sang);
		sf::Vector2u sz = m.getSize();
		float tl = (float)std::max(sz.x, sz.y) / (float)(o - 4);
		for (unsigned y = 0; y < o - 4; y++) for (unsigned x = 0; x < o - 4; x++) {
			unsigned sx = (unsigned)(x * tl), sy = (unsigned)(y * tl);
			if (sx < sz.x && sy < sz.y)
				bang.setPixel((unsigned)(i % cot) * o + x + 2, (unsigned)(i / cot) * o + y + 2, m.getPixel(sx, sy));
		}
	}
	bang.saveToFile(p.string());
}

static void Bom(Shimeji& s) { sf::Event e; while (s.window->pollEvent(e)) {} }

// ─── Cảnh ngồi tu ở từng cảnh giới, kèm số đo thời gian vẽ ───
static void SoiTungCanhGioi(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	std::vector<sf::Image> bang;
	for (int cg = 1; cg <= 9; cg++) {
		s.canhGioi = cg; s.isCultivating = true; s.isBreakingThrough = false;
		s.SetState(SITTING); s.currentFrame = 5; s.linhKhi = 0; s.moCanhCao = 1.0f; s.moSenCao = 1.0f;
		sf::Clock dong; int soKhung = 90; float tong = 0, dinh = 0;
		for (int i = 0; i < soKhung; i++) {
			Bom(s);
			s.magicAuraAngle += 0.05f;
			s.needsRedraw = true;
			dong.restart();
			s.Render(tex, env, font);
			glFinish();
			float ms = dong.getElapsedTime().asSeconds() * 1000.0f;
			if (i >= 10) { tong += ms; dinh = std::max(dinh, ms); }
		}
		sf::Image anh = DocCuaSo(*s.window);
		GHI("canh gioi " << cg << ": ve TB " << (tong / (soKhung - 10)) << " ms, dinh " << dinh << " ms; dia den "
			<< (int)(TiLeDiaDen(anh) * 100) << "%; cham mep " << DemChamMep(anh) << " diem; cua so "
			<< anh.getSize().x << "x" << anh.getSize().y);
		GhiPNG(anh, ra, nhan + "_canh_gioi_" + std::to_string(cg));
		bang.push_back(anh);
	}
	GhiBang(bang, 3, 420, ra / (nhan + "_bang_canh_gioi_sang.png"), true);
	GhiBang(bang, 3, 420, ra / (nhan + "_bang_canh_gioi_toi.png"), false);
}

// ─── Cảnh đột phá: chạy logic thật UpdatePhysics, chụp ở các mốc thời gian ───
static void SoiDotPha(Shimeji& s, int dich, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	std::vector<float> moc = { 1.0f, 3.0f, 4.1f, 4.35f, 5.0f, 5.7f };
	size_t iMoc = 0;
	s.canhGioi = std::max(0, dich - 1); s.isCultivating = true;
	s.SetState(SITTING_CASTING);
	s.footX = 900; s.footY = 800; s.breakthroughStartY = s.footY;
	s.isBreakingThrough = true; s.targetCanhGioi = dich; s.breakThroughTimer = 0.0f;
	std::vector<sf::Image> bang;
	std::unique_ptr<Shimeji> be; int lenh = 0;
	sf::Clock dong; float tong = 0, dinh = 0, tDinh = 0; int soKhung = 0;
	size_t hatMax = 0;
	while (s.isBreakingThrough && soKhung < 1000) {
		Bom(s);
		s.needsRedraw = true;
		dong.restart();
		s.UpdatePhysics(env, 1.0f, be, font, lenh);
		s.Render(tex, env, font);
		glFinish();
		float ms = dong.getElapsedTime().asSeconds() * 1000.0f;
		if (soKhung > 5) { tong += ms; if (ms > dinh) { dinh = ms; tDinh = s.breakThroughTimer; } }
		soKhung++;
		hatMax = std::max(hatMax, s.particles.size() + s.expParticles.size());
		if (iMoc < moc.size() && s.breakThroughTimer >= moc[iMoc]) {
			sf::Image anh = DocCuaSo(*s.window);
			GhiPNG(anh, ra, nhan + "_dot_pha_" + std::to_string(dich) + "_t" + std::to_string((int)(moc[iMoc] * 100)));
			bang.push_back(anh);
			iMoc++;
		}
	}
	GHI("dot pha -> " << dich << ": " << soKhung << " khung, ve TB " << (tong / std::max(1, soKhung - 6)) << " ms, dinh " << dinh
		<< " ms luc t=" << tDinh << "; hat toi da " << hatMax << "; ket thuc canhGioi=" << s.canhGioi << "; khung " << s.currentWinWidth << "x" << s.currentWinHeight << "; size " << s.sizeMultiplier << "; scale " << s.fusionWindowScale);
	GhiBang(bang, 3, 420, ra / (nhan + "_bang_dot_pha_" + std::to_string(dich) + "_sang.png"), true);
	GhiBang(bang, 3, 420, ra / (nhan + "_bang_dot_pha_" + std::to_string(dich) + "_toi.png"), false);
}

// ─── Rê chuột vào cảnh: không đụng con trỏ của Chủ nhân, đặt cửa sổ (đang giấu) sao cho con trỏ nằm đúng tâm ───
static void SoiRiChuot(Shimeji& s, int cg, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	POINT cp; GetCursorPos(&cp);
	s.canhGioi = cg; s.isCultivating = true; s.isBreakingThrough = false;
	s.SetState(SITTING); s.currentFrame = 5;
	s.linhKhi = BANG_CANH_GIOI[cg].nguong + 500.0f;
	if (cg < CANH_GIOI_TOI_DA) s.linhKhi = (BANG_CANH_GIOI[cg].nguong + BANG_CANH_GIOI[cg + 1].nguong) / 2.0f;
	s.footX = (float)cp.x;
	s.footY = (float)cp.y + (cg >= 6 ? 390.0f : 280.0f); // Tâm con mắt / tâm hào quang so với chân
	for (int i = 0; i < 60; i++) {
		Bom(s);
		s.magicAuraAngle += 0.05f;
		s.needsRedraw = true;
		s.Render(tex, env, font);
	}
	glFinish();
	sf::Image anh = DocCuaSo(*s.window);
	GHI("ri chuot canh gioi " << cg << ": cham mep " << DemChamMep(anh) << " diem");
	GhiPNG(anh, ra, nhan + "_ri_chuot_" + std::to_string(cg));
}

// ─── Hiện thật lên màn hình trên nền của chính mình để soát khoá màu ───
// Nền là cửa sổ riêng phủ kín vùng chụp, soát góc nền trước khi ghi nên không dính nội dung khác.
static LRESULT CALLBACK NenProc(HWND h, UINT m, WPARAM w, LPARAM l) {
	if (m == WM_PAINT) {
		PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
		RECT r; GetClientRect(h, &r);
		HBRUSH trang = CreateSolidBrush(RGB(246, 247, 249)); FillRect(dc, &r, trang); DeleteObject(trang);
		HBRUSH xam = CreateSolidBrush(RGB(170, 175, 185));
		for (int y = 8; y < r.bottom; y += 26) { RECT d = { 20, y, r.right - 20, y + 7 }; FillRect(dc, &d, xam); }
		DeleteObject(xam);
		EndPaint(h, &ps); return 0;
	}
	return DefWindowProcW(h, m, w, l);
}
static void SoiManHinhThat(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	const int LE = 20;
	s.canhGioi = 5; s.isCultivating = true; s.isBreakingThrough = false;
	s.SetState(SITTING); s.currentFrame = 5;
	s.footX = 500.0f; s.footY = 760.0f;
	s.Render(tex, env, font);
	RECT rw; GetWindowRect(s.hwnd, &rw);
	int X = rw.left, Y = rw.top, W = rw.right - rw.left, H = rw.bottom - rw.top;

	WNDCLASSW wc = {}; wc.lpfnWndProc = NenProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"SoiNen";
	wc.hCursor = LoadCursor(0, IDC_ARROW); RegisterClassW(&wc);
	HWND nen = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"SoiNen", L"nen", WS_POPUP, X - LE, Y - LE, W + 2 * LE, H + 2 * LE, 0, 0, wc.hInstance, 0);
	ShowWindow(nen, SW_SHOWNOACTIVATE); UpdateWindow(nen);
	ShowWindow(s.hwnd, SW_SHOWNOACTIVATE);
	SetWindowPos(s.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	for (int i = 0; i < 30; i++) { Bom(s); s.magicAuraAngle += 0.05f; s.needsRedraw = true; s.Render(tex, env, font); }

	auto ai = [&](int x, int y) { POINT p{ X + x, Y + y }; HWND w = WindowFromPoint(p); return std::string(w == s.hwnd ? "SHIMEJI" : (w == nen ? "nen" : "khac")); };
	GHI("[man hinh] chuot o goc cua so: " << ai(4, 4));

	HDC scr = GetDC(0); HDC mem = CreateCompatibleDC(scr);
	HBITMAP bm = CreateCompatibleBitmap(scr, W + 2 * LE, H + 2 * LE); SelectObject(mem, bm);
	BitBlt(mem, 0, 0, W + 2 * LE, H + 2 * LE, scr, X - LE, Y - LE, SRCCOPY | CAPTUREBLT);
	COLORREF g1 = GetPixel(mem, 2, 2), g2 = GetPixel(mem, W + 2 * LE - 3, 2), g3 = GetPixel(mem, 2, H + 2 * LE - 3);
	bool dungNen = g1 == RGB(246, 247, 249) && g2 == g1 && g3 == g1;
	GHI("[man hinh] soat goc nen: " << (dungNen ? "dung" : "SAI, khong ghi anh"));
	if (dungNen) {
		sf::Image im; im.create(W + 2 * LE, H + 2 * LE);
		for (int y = 0; y < H + 2 * LE; y++) for (int x = 0; x < W + 2 * LE; x++) {
			COLORREF c = GetPixel(mem, x, y); im.setPixel(x, y, sf::Color(GetRValue(c), GetGValue(c), GetBValue(c)));
		}
		im.saveToFile((ra / (nhan + "_man_hinh_that.png")).string());
		// Đếm điểm trong vùng quầng sáng mà chuột xuyên qua được: màn che phải để lộ nền thật
		int xuyen = 0, tong = 0;
		for (int y = 100; y < 260; y += 3) for (int x = W / 2 - 80; x < W / 2 + 80; x += 3) { tong++; if (ai(x, y) == "nen") xuyen++; }
		GHI("[man hinh] vung hao quang: " << xuyen << "/" << tong << " diem chuot xuyen qua");
	}
	ShowWindow(s.hwnd, SW_HIDE); DestroyWindow(nen);
}

// ─── Hành vi logic quanh cảnh giới 9 trên code thật ──────────
static void SoiLogicCanhGioi9(Shimeji& s, const GlobalEnvironment& env, const sf::Font& font) {
	std::unique_ptr<Shimeji> be; int lenh = 0;
	s.footX = 900; s.footY = 800;
	s.canhGioi = 8; s.linhKhi = 2000000.0f; s.isCultivating = true; s.isBreakingThrough = false;
	s.SetState(SITTING);
	s.UpdatePhysics(env, 1.0f, be, font, lenh);
	GHI("[logic] canhGioi=8, linhKhi=2.000.000 -> dot pha=" << s.isBreakingThrough << ", dich=" << s.targetCanhGioi);
	{
		auto u8s = s.bubble->fullWrappedAI.toUtf8();
		GHI("[logic] loi thoai khi vao dich: " << std::string(u8s.begin(), u8s.end()));
	}
	int soTick = 0;
	while (s.isBreakingThrough && soTick < 1000) { s.UpdatePhysics(env, 1.0f, be, font, lenh); soTick++; }
	GHI("[logic] xong sau " << soTick << " tick: canhGioi=" << s.canhGioi);
	s.linhKhi = 99999999.0f; s.SetState(SITTING);
	s.UpdatePhysics(env, 1.0f, be, font, lenh);
	GHI("[logic] canhGioi=9, linhKhi=99.999.999 -> dot pha=" << s.isBreakingThrough << ", canhGioi=" << s.canhGioi);
	GHI("[logic] XungHo(9)=" << XungHo(9, true) << ", GoiUser(9)=" << GoiUser(9, true));
}

// ─── Cảnh giới 9: chạy logic thật một lượt ngồi, xem bao lâu thì hoá hố đen, hoàn nguyên, đứng dậy ───
static void SoiLogicDoKiep(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font) {
	std::unique_ptr<Shimeji> be; int lenh = 0;
	s.canhGioi = 9; s.linhKhi = 2000000.0f; s.isCultivating = true; s.isBreakingThrough = false;
	s.haiDang = HaiDangDoKiep();
	s.footX = 900; s.SetState(FALLING);
	for (int i = 0; i < 2000 && s.state == FALLING; i++) { s.UpdatePhysics(env, 1.0f, be, font, lenh); }
	GHI("[do kiep] sau khi roi: state=" << (int)s.state << " footY=" << s.footY);
	s.SetState(SITTING);
	float hanNgoi = s.HanNgoi();
	int tNhuomMau = -1, tHoDen = -1, tLoTrang = -1, tDung = -1, soKhungChuaXong = 0;
	for (int i = 0; i < 60 * 180; i++) {
		s.UpdatePhysics(env, 1.0f, be, font, lenh);
		s.UpdateAnimation(tex, 1, be, env, 1.0f, font);
		if (tNhuomMau < 0 && s.haiDang.p > 0.0f) tNhuomMau = i;
		if (tHoDen < 0 && s.haiDang.p >= 1.0f) tHoDen = i;
		if (tLoTrang < 0 && s.haiDang.dangHoanNguyen) tLoTrang = i;
		if (s.state != SITTING) {
			tDung = i;
			if (!s.haiDang.LaBachNguyet()) soKhungChuaXong++;
			break;
		}
	}
	GHI("[do kiep] han ngoi " << hanNgoi / 60.0f << " s; nhuom mau tu " << tNhuomMau / 60.0f << " s; ho den sau " << tHoDen / 60.0f << " s; lo trang bat dau " << tLoTrang / 60.0f << " s; dung day " << tDung / 60.0f
		<< " s; trang thai sau do " << (int)s.state << "; dung day khi chua ve Bach nguyet: " << soKhungChuaXong);

	// Bị ngắt giữa chừng, chạy bằng trạng thái thật. Đặt hẹn đổi việc thật xa để nhân vật không tự ngồi xuống giữa lúc đo.
	auto chayGiay = [&](float giay) { for (int i = 0; i < (int)(giay * 60.0f); i++) { if (s.state == WALKING || s.state == IDLE) { s.aiTimer = 0.0f; s.footX = 900.0f; } s.UpdatePhysics(env, 1.0f, be, font, lenh); s.UpdateAnimation(tex, 1, be, env, 1.0f, font); } };
	auto ghiHai = [&](const char* luc) { GHI("[bi ngat] " << luc << ": state " << (int)s.state << " p " << s.haiDang.p << " hoan nguyen " << s.haiDang.dangHoanNguyen << " q " << s.haiDang.q << " sen " << s.haiDang.daiSen); };
	s.SetState(SITTING); s.haiDang = HaiDangDoKiep(); s.haiDang.p = 1.0f; s.haiDang.daiSen = 1.0f; s.sittingDurationCounter = 60.0f * 60.0f;
	chayGiay(2.0f); ghiHai("dang ngoi ho den");
	s.SetState(DRAGGED); chayGiay(1.0f); ghiHai("dang keo");
	s.SetState(WALKING); chayGiay(30.0f); ghiHai("di bo 30 s");
	s.SetState(SITTING); chayGiay(0.1f); ghiHai("vua ngoi lai");
	chayGiay(4.0f); ghiHai("ngoi them 4 s");
	s.SetState(WALKING); chayGiay(30.0f); ghiHai("lai di bo 30 s");
	s.SetState(SITTING);
	int tickVeTrang = 0;
	while (!s.haiDang.LaBachNguyet() && tickVeTrang < 60 * 60) { chayGiay(1.0f / 60.0f + 0.001f); tickVeTrang++; }
	GHI("[bi ngat] ngoi lai roi ve trang sau " << tickVeTrang / 60.0f << " s, state " << (int)s.state);
	int tickDung = 0;
	while (s.state == SITTING && tickDung < 60 * 200) { chayGiay(1.0f / 60.0f + 0.001f); tickDung++; }
	GHI("[bi ngat] ngoi tiep them " << tickDung / 60.0f << " s roi dung day, ve trang chua " << s.haiDang.LaBachNguyet());
	s.haiDang = HaiDangDoKiep();
	s.SetState(FALLING);
	s.bubble->timer = 0.0f;
}

// ─── Cảnh giới 9: chụp từng mốc của vòng Bạch nguyệt - Hắc động - Lỗ trắng, đo thời gian vẽ ───
static void SoiDoKiep(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	s.canhGioi = 9; s.isCultivating = true; s.isBreakingThrough = false;
	s.bubble->timer = 0.0f;
	s.footX = 900; s.footY = 800;
	s.SetState(SITTING); s.currentFrame = 5;
	auto chup = [&](const HaiDangDoKiep& h, float t) {
		s.haiDang = h;
		s.magicAuraAngle = t * 3.0f;
		for (int i = 0; i < 2; i++) { Bom(s); s.needsRedraw = true; s.Render(tex, env, font); }
		glFinish();
		return DocCuaSo(*s.window);
	};
	std::vector<sf::Image> bangHT, bangLT;
	int chamMep = 0;
	for (float p : { 0.0f, 0.1f, 0.25f, 0.38f, 0.5f, 0.6f, 0.7f, 0.85f, 1.0f }) {
		HaiDangDoKiep h; h.p = p; h.daiSen = 1.0f;
		sf::Image anh = chup(h, 3.0f + p * DO_KIEP_GIAY_HUYET_THUC);
		int m = DemChamMep(anh); chamMep = std::max(chamMep, m);
		GHI("huyet thuc p=" << p << ": cham mep " << m);
		bangHT.push_back(anh);
	}
	for (float q : { 0.0f, 0.08f, 0.15f, 0.18f, 0.2f, 0.24f, 0.3f, 0.4f, 0.5f, 0.6f, 0.68f, 0.76f, 0.84f, 0.92f, 0.97f, 0.999f }) {
		HaiDangDoKiep h; h.p = 1.0f; h.q = q; h.dangHoanNguyen = true; h.daiSen = 1.0f;
		sf::Image anh = chup(h, 3.0f + q * DO_KIEP_GIAY_LO_TRANG);
		int m = DemChamMep(anh); chamMep = std::max(chamMep, m);
		GHI("lo trang q=" << q << ": cham mep " << m);
		bangLT.push_back(anh);
	}
	GhiBang(bangHT, 3, 400, ra / (nhan + "_huyet_thuc_toi.png"), false);
	GhiBang(bangHT, 3, 400, ra / (nhan + "_huyet_thuc_sang.png"), true);
	// Đang đi bộ mà vẫn giữ hố đen, lỗ trắng vì bị ngắt: không hoa, không đài sen
	std::vector<sf::Image> bangGiu;
	s.SetState(WALKING); s.currentFrame = 0;
	{
		HaiDangDoKiep den; den.p = 1.0f;
		bangGiu.push_back(chup(den, 7.0f));
		for (float q : { 0.1f, DO_KIEP_Q_HET_CHOP, 0.55f }) {
			HaiDangDoKiep h; h.p = 1.0f; h.q = q; h.dangHoanNguyen = true;
			sf::Image anh = chup(h, 7.0f + q);
			GHI("giu khi di bo q=" << q << ": cham mep " << DemChamMep(anh));
			bangGiu.push_back(anh);
		}
	}
	GhiBang(bangGiu, 2, 500, ra / (nhan + "_giu_khi_di_bo_toi.png"), false);
	GhiBang(bangGiu, 2, 500, ra / (nhan + "_giu_khi_di_bo_sang.png"), true);
	s.SetState(SITTING); s.currentFrame = 5;
	GhiBang(bangLT, 4, 300, ra / (nhan + "_lo_trang_toi.png"), false);
	GhiBang(bangLT, 4, 300, ra / (nhan + "_lo_trang_sang.png"), true);
	GhepNen(bangHT.front(), false).saveToFile((ra / (nhan + "_bach_nguyet_toi.png")).string());
	GhepNen(bangHT.back(), false).saveToFile((ra / (nhan + "_hac_dong_toi.png")).string());
	GhepNen(bangLT[8], false).saveToFile((ra / (nhan + "_lo_trang_giua_toi.png")).string());
	GHI("cham mep lon nhat ca vong: " << chamMep);

	// Đo tốc độ từng dạng, đo cả lúc đang đi bộ (không hoa, không đài sen)
	struct Do { const char* ten; float p, q; bool hn; float sen; ActionState st; };
	const Do ds[] = { { "bach nguyet ngoi", 0.0f, 0.0f, false, 1.0f, SITTING }, { "huyet thuc giua", 0.3f, 0.0f, false, 1.0f, SITTING }, { "ho den", 1.0f, 0.0f, false, 1.0f, SITTING },
		{ "lo trang giua", 1.0f, 0.45f, true, 1.0f, SITTING }, { "bach nguyet di bo", 0.0f, 0.0f, false, 0.0f, WALKING } };
	for (const Do& d : ds) {
		s.SetState(d.st); s.currentFrame = (d.st == SITTING) ? 5 : 0;
		s.haiDang = HaiDangDoKiep(); s.haiDang.p = d.p; s.haiDang.q = d.q; s.haiDang.dangHoanNguyen = d.hn; s.haiDang.daiSen = d.sen;
		sf::Clock dong; float tong = 0, dinh = 0; const int N = 120;
		for (int i = 0; i < N; i++) {
			Bom(s); s.magicAuraAngle += 0.05f; s.needsRedraw = true;
			dong.restart(); s.Render(tex, env, font); glFinish();
			float ms = dong.getElapsedTime().asSeconds() * 1000.0f;
			if (i >= 10) { tong += ms; dinh = std::max(dinh, ms); }
		}
		GHI("[toc do] " << d.ten << ": TB " << tong / (N - 10) << " ms, dinh " << dinh << " ms; dia den " << (int)(TiLeDiaDen(DocCuaSo(*s.window)) * 100) << "%");
	}
	GhepNen(DocCuaSo(*s.window), false).saveToFile((ra / (nhan + "_di_bo_toi.png")).string());

	// Nhân vật to nhỏ khác nhau: cảnh phải co giãn theo và không chạm mép
	std::vector<sf::Image> bangCo;
	for (float co : { 0.6f, 1.5f }) {
		s.sizeMultiplier = co;
		s.SetState(SITTING); s.currentFrame = 5;
		for (int dang = 0; dang < 3; dang++) {
			HaiDangDoKiep h; h.daiSen = 1.0f;
			if (dang == 1) h.p = 1.0f;
			if (dang == 2) { h.p = 1.0f; h.q = 0.45f; h.dangHoanNguyen = true; }
			sf::Image anh = chup(h, 5.0f);
			GHI("co " << co << ", dang " << dang << ": cua so " << anh.getSize().x << "x" << anh.getSize().y << ", cham mep " << DemChamMep(anh));
			bangCo.push_back(anh);
		}
	}
	GhiBang(bangCo, 3, 400, ra / (nhan + "_co_khac_toi.png"), false);
	s.sizeMultiplier = 1.0f;
	s.haiDang = HaiDangDoKiep();
}

// ─── Cảnh 6-8: dạng đi, dạng ngồi, lúc chuyển, các cỡ, tốc độ vẽ, phần trăm điểm chặn chuột ───
static float TiLeDac(const sf::Image& goc) {
	sf::Vector2u sz = goc.getSize();
	long dac = 0;
	for (unsigned y = 0; y < sz.y; y++) for (unsigned x = 0; x < sz.x; x++) { sf::Color c = goc.getPixel(x, y); if (!(c.r == 1 && c.g == 1 && c.b == 1)) dac++; }
	return (float)dac / (sz.x * sz.y);
}
static void GhiGpu(Shimeji& s) {
	s.window->setActive(true);
	GHI("[gl] " << (const char*)glGetString(GL_RENDERER) << " | " << (const char*)glGetString(GL_VERSION) << " | GLSL " << (const char*)glGetString(0x8B8C));
}
// Phần trăm điểm đặc trong dải 36 px sát mép trái, phải, trên: cảnh nằm gọn trong khung thì gần như không có gì ở đây.
static float TiLeDaiMep(const sf::Image& goc) {
	sf::Vector2u sz = goc.getSize();
	const unsigned D = 36;
	long dac = 0, tong = 0;
	for (unsigned y = 0; y < sz.y; y++) for (unsigned x = 0; x < sz.x; x++) {
		if (x >= D && x < sz.x - D && y >= D) continue;
		tong++;
		sf::Color c = goc.getPixel(x, y);
		if (!(c.r == 1 && c.g == 1 && c.b == 1)) dac++;
	}
	return (float)dac / tong;
}
static float MoChoM(float m) { float lo = 0.0f, hi = 1.0f; for (int i = 0; i < 24; i++) { float g = (lo + hi) * 0.5f; (DoKiep::Ss(0.0f, 1.0f, g) < m ? lo : hi) = g; } return hi; }
// Tốc độ vẽ: đo cả khung gồm màn che và nhân vật. Cảnh 5 làm mốc so sánh.
static void DoTocDoCanhCao(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font) {
	s.isCultivating = true; s.isBreakingThrough = false; s.bubble->timer = 0.0f; s.footX = 900; s.footY = 800;
	GhiGpu(s);
	for (float co : { 1.0f, 1.5f, 2.0f, 3.0f }) for (int cg : { 5, 6, 7, 8, 9 }) for (float m : { 0.0f, 1.0f }) {
		s.sizeMultiplier = co; s.canhGioi = cg; s.linhKhi = BANG_CANH_GIOI[cg].nguong; s.haiDang = HaiDangDoKiep(); s.haiDang.daiSen = m;
		s.SetState(m >= 0.5f ? SITTING : WALKING); s.currentFrame = (m >= 0.5f) ? 5 : 0; s.moCanhCao = 1.0f; s.moSenCao = m; s.magicAuraAngle = 9.0f;
		sf::Clock dong; float tong = 0, dinh = 0; const int N = 120;
		for (int i = 0; i < N; i++) {
			Bom(s); s.magicAuraAngle += 0.05f; s.needsRedraw = true;
			dong.restart(); s.Render(tex, env, font); glFinish();
			float ms = dong.getElapsedTime().asSeconds() * 1000.0f;
			if (i >= 20) { tong += ms; dinh = std::max(dinh, ms); }
		}
		GHI("[toc do] co " << co << " canh " << cg << (m > 0.5f ? " ngoi" : " di") << ": TB " << tong / (N - 20) << " ms, dinh " << dinh << " ms");
	}
	s.sizeMultiplier = 1.0f;
}
static void SoiCanhCao(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	std::unique_ptr<Shimeji> be; int lenh = 0;
	s.isCultivating = true; s.isBreakingThrough = false; s.haiDang = HaiDangDoKiep();
	s.bubble->timer = 0.0f; s.footX = 900; s.footY = 800;
	auto dat = [&](int cg, float m, float t) {
		s.canhGioi = cg; s.linhKhi = BANG_CANH_GIOI[cg].nguong; s.SetState(m >= 0.5f ? SITTING : WALKING); s.currentFrame = (m >= 0.5f) ? 5 : 0;
		s.moCanhCao = MoChoM(m); s.moSenCao = (m >= 0.5f) ? 1.0f : 0.0f; s.magicAuraAngle = t * 3.0f; s.scaleX = 1.0f; s.huongCanhCao = 1.0f;
	};
	auto chup = [&]() { for (int i = 0; i < 2; i++) { Bom(s); s.needsRedraw = true; s.Render(tex, env, font); } glFinish(); return DocCuaSo(*s.window); };
	const int CG[3] = { 6, 7, 8 };
	std::vector<sf::Image> ngoi, di, chuyen;
	for (int cg : CG) {
		dat(cg, 1.0f, 7.3f); sf::Image a = chup(); ngoi.push_back(a);
		GHI("[canh " << cg << " ngoi] khung " << a.getSize().x << "x" << a.getSize().y << ", dac " << (int)(TiLeDac(a) * 100) << "%, cham mep " << DemChamMep(a) << ", dai mep " << TiLeDaiMep(a) * 100 << "%");
		dat(cg, 1.0f, 7.3f); s.SetState(WALKING); s.currentFrame = 0; s.moSenCao = 0.0f; a = chup(); di.push_back(a);
		GHI("[canh " << cg << " dung] dac " << (int)(TiLeDac(a) * 100) << "%, cham mep " << DemChamMep(a) << ", dai mep " << TiLeDaiMep(a) * 100 << "%");
	}
	GhiBang(ngoi, 3, 604, ra / (nhan + "_ngoi_toi.png"), false);
	GhiBang(ngoi, 3, 604, ra / (nhan + "_ngoi_sang.png"), true);
	GhiBang(di, 3, 604, ra / (nhan + "_di_toi.png"), false);
	GhiBang(di, 3, 604, ra / (nhan + "_di_sang.png"), true);
	for (int cg : CG) for (float m : { 0.2f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f }) { dat(cg, m, 6.4f); chuyen.push_back(chup()); }
	GhiBang(chuyen, 6, 300, ra / (nhan + "_chuyen_toi.png"), false);
	// Đi sang phải: hồn và sương phải theo về bên trái
	{
		std::vector<sf::Image> phai;
		for (int cg : CG) { dat(cg, 1.0f, 7.3f); s.SetState(WALKING); s.currentFrame = 0; s.moSenCao = 0.0f; s.scaleX = -1.0f; s.huongCanhCao = -1.0f; phai.push_back(chup()); }
		GhiBang(phai, 3, 604, ra / (nhan + "_di_phai_toi.png"), false);
	}
	DoTocDoCanhCao(s, tex, env, font);
	// Cỡ khác: cảnh co giãn theo, không chạm mép
	{
		std::vector<sf::Image> bangCo;
		for (float co : { 0.6f, 1.5f }) {
			s.sizeMultiplier = co;
			for (int cg : CG) {
				dat(cg, 1.0f, 7.3f); sf::Image a = chup();
				GHI("[co " << co << "] canh " << cg << " khung " << a.getSize().x << "x" << a.getSize().y << ", cham mep " << DemChamMep(a) << ", dai mep " << TiLeDaiMep(a) * 100 << "%");
				bangCo.push_back(a);
			}
		}
		s.sizeMultiplier = 1.0f;
		GhiBang(bangCo, 3, 500, ra / (nhan + "_co_khac_toi.png"), false);
	}
	// Logic thật: ngồi xuống thì nở, đứng dậy thì thu về
	{
		dat(8, 0.0f, 3.0f);
		s.SetState(FALLING);
		for (int i = 0; i < 4000 && s.state == FALLING; i++) s.UpdatePhysics(env, 1.0f, be, font, lenh);
		s.moCanhCao = 1.0f; s.moSenCao = 0.0f;
		s.SetState(SITTING);
		int tick = 0;
		while (s.moSenCao < 1.0f && tick < 1000) { s.sittingDurationCounter = 0.0f; s.UpdatePhysics(env, 1.0f, be, font, lenh); tick++; }
		GHI("[logic] ngoi xuong: sen no het sau " << tick / 60.0f << " s, canh van " << s.moCanhCao);
		s.SetState(WALKING);
		tick = 0;
		while (s.moSenCao > 0.0f && tick < 1000) { s.aiTimer = 0.0f; s.footX = 900.0f; s.UpdatePhysics(env, 1.0f, be, font, lenh); tick++; }
		GHI("[logic] dung day: sen thu het sau " << tick / 60.0f << " s, canh van " << s.moCanhCao << ", state " << (int)s.state);
		s.isCultivating = false; s.moCanhCao = 0.5f; s.SetState(WALKING);
		for (int i = 0; i < 200; i++) { s.aiTimer = 0.0f; s.footX = 900.0f; s.UpdatePhysics(env, 1.0f, be, font, lenh); }
		GHI("[logic] tat tu tien, canh dang no do: sau 3,3 s mo " << s.moCanhCao);
		s.isCultivating = true;
	}
	// Phim: đang đi rồi ngồi xuống, cảnh luôn đủ, chỉ đài sen nở theo
	for (int phan = 0; phan < 4; phan++) {
		std::vector<sf::Image> bang;
		for (int f = phan * 13; f < (phan + 1) * 13; f++) {
			float u = std::max(0.0f, std::min(1.0f, (f - 10) / 24.0f));
			float k = u * u * (3.0f - 2.0f * u);
			for (int cg : CG) { dat(cg, 1.0f, 4.0f + f * 0.1f); if (k < 0.5f) { s.SetState(WALKING); s.currentFrame = f % 3; } s.moSenCao = k; bang.push_back(chup()); }
		}
		GhiBang(bang, 3, 300, ra / (nhan + "_phim_" + std::to_string(phan) + ".png"), false);
	}
	GHI("[phim] xong");
}

// ─── Thần thông: chạy logic thật, ghi từng khung để dựng ảnh động, đo thời gian vẽ ───
static void SoiThanThong(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	std::unique_ptr<Shimeji> be; int lenh = 0;
	fs::path khung = ra / (nhan + "_khung");
	std::error_code ec; fs::create_directories(khung, ec);
	s.isCultivating = true; s.isBreakingThrough = false; s.haiDang = HaiDangDoKiep();
	s.bubble->timer = 0.0f;
	const GlobalEnvironment* mt = &env; // Có lượt thử trên môi trường giả để ép đứng trên nóc cửa sổ
	auto chamDat = [&](int cg) {
		s.canhGioi = cg; s.linhKhi = BANG_CANH_GIOI[cg].nguong; // Linh khí đúng mốc, thừa là tự đột phá giữa lúc đo
		s.footX = 900; s.footY = 800; s.SetState(FALLING);
		for (int i = 0; i < 4000 && s.state == FALLING; i++) s.UpdatePhysics(*mt, 1.0f, be, font, lenh);
		s.songDat = 0.0f; s.doNguKiem = 0.0f; s.tanAnh.clear(); s.nguKiem = false;
	};
	struct Do { float tong = 0, dinh = 0; int n = 0; };
	// Chạy đúng nhịp 60 khung một giây để khung ảnh của nhân vật (tính theo đồng hồ thật) khớp với logic
	auto chay = [&](const std::string& ten, int soTick, int moiMayTick, std::function<bool()> xong) {
		Do d; sf::Clock dong, nhip; std::vector<sf::Image> ds; int so = 0;
		for (int i = 0; i < soTick && !xong(); i++) {
			nhip.restart();
			Bom(s);
			s.UpdatePhysics(*mt, 1.0f, be, font, lenh);
			s.UpdateAnimation(tex, 1, be, *mt, 1.0f, font);
			s.needsRedraw = true;
			dong.restart(); s.Render(tex, *mt, font); glFinish();
			float ms = dong.getElapsedTime().asSeconds() * 1000.0f;
			if (i > 2) { d.tong += ms; d.dinh = std::max(d.dinh, ms); d.n++; }
			if (i % moiMayTick == 0) {
				sf::Image anh = DocCuaSo(*s.window);
				char tenTep[64]; snprintf(tenTep, sizeof(tenTep), "%s_%03d.png", ten.c_str(), so++);
				GhepNen(anh, false).saveToFile((khung / tenTep).string());
				ds.push_back(anh);
				if (ten.rfind("xe_khong", 0) == 0) {
					// Bản thô giữ màu khoá và vị trí cửa sổ trên màn hình, để ghép ảnh nhìn toàn màn hình
					anh.saveToFile((khung / ("tho_" + std::string(tenTep))).string());
					std::ofstream vt(khung / ("vi_tri_" + ten + ".txt"), std::ios::app);
					vt << tenTep << " " << s.lastWinX << " " << s.lastWinY << " " << anh.getSize().x << " " << anh.getSize().y << "\n";
				}
			}
			sf::sleep(sf::milliseconds(std::max(0, 16 - nhip.getElapsedTime().asMilliseconds())));
		}
		GHI("[" << ten << "] " << d.n << " khung, ve TB " << (d.n ? d.tong / d.n : 0) << " ms, dinh " << d.dinh << " ms; state cuoi " << (int)s.state << "; chan " << (int)s.footX << "," << (int)s.footY);
		// Bảng 12 khung trải đều để xem nhanh
		std::vector<sf::Image> chon;
		for (int k = 0; k < 12 && !ds.empty(); k++) chon.push_back(ds[k * (ds.size() - 1) / 11]);
		GhiBang(chon, 4, 300, ra / (nhan + "_" + ten + "_toi.png"), false);
		GhiBang(chon, 4, 300, ra / (nhan + "_" + ten + "_sang.png"), true);
	};

	// Xé rách không gian, đi hết từng lượt bằng logic thật: đủ chiều vào và ra, có và không thi pháp, ra trên nóc cửa sổ
	GlobalEnvironment moiTruongNoc = env;
	{
		WindowInfo noc; noc.hwnd = NULL; noc.rect = { 1100, 1000, 2300, 1516 }; noc.isMax = false;
		moiTruongNoc.windows = { noc };
	}
	struct Luot { const char* ten; int cg; bool vaoPhai, raPhai, raTrenNoc; };
	const Luot dsLuot[] = {
		{ "xe_khong_cg8", 8, true, false, false },
		{ "xe_khong_cg9", 9, false, true, false },
		{ "xe_khong_cg6", 6, true, true, false },
		{ "xe_khong_cg7", 7, false, false, false },
		{ "xe_khong_noc", 8, true, true, true },
	};
	for (const Luot& l : dsLuot) {
		mt = l.raTrenNoc ? &moiTruongNoc : &env;
		chamDat(l.cg);
		float x0 = s.footX, truoc = s.footX, kheVao = 0.0f, kheRa = 0.0f, huongVao = 0.0f, huongRa = 0.0f, yRa = 0.0f, buocLon = 0.0f;
		int saiHuong = 0, saiMat = 0, tickSau = 0; bool daEp = false;
		s.aiMovingRight = l.vaoPhai; s.BatDauXeKhong(); s.xeKhong.hat = 321;
		{
			std::ofstream m(khung / ("moi_truong_" + std::string(l.ten) + ".txt"));
			m << mt->vLeft << " " << mt->vTop << " " << mt->vRight << " " << mt->vBottom << "\n";
			for (const auto& a : mt->monitors) m << "man " << a.workRect.left << " " << a.workRect.top << " " << a.workRect.right << " " << a.workRect.bottom << "\n";
			for (const auto& a : mt->windows) if (!a.isMax) m << "cua " << a.rect.left << " " << a.rect.top << " " << a.rect.right << " " << a.rect.bottom << "\n";
		}
		chay(l.ten, 600, 2, [&]() {
			if (s.xeKhong.dangChay && s.xeKhong.daDatKhe) {
				bool sang = s.xeKhong.DaSangNoiDen();
				if (sang && !daEp) { // Ép hướng ra để lần nào cũng đủ chiều, chọn ngẫu nhiên thì đã có test logic
					daEp = true;
					if (l.raTrenNoc) { s.footY = 1000.0f; s.xeKhong.kheX = 1500.0f; }
					s.xeKhong.huong = l.raPhai ? 1.0f : -1.0f;
					s.footX = s.xeKhong.kheX + s.xeKhong.huong * s.xeKhong.LechChan();
					s.scaleX = (s.xeKhong.huong > 0.0f) ? -1.0f : 1.0f;
					truoc = s.footX;
				}
				(sang ? kheRa : kheVao) = s.xeKhong.kheX;
				(sang ? huongRa : huongVao) = s.xeKhong.huong;
				if (sang) yRa = s.footY;
				float buoc = (s.footX - truoc) * s.xeKhong.huong;
				if (buoc < -0.001f) saiHuong++;
				buocLon = std::max(buocLon, buoc);
				if ((s.xeKhong.huong > 0.0f) != (s.scaleX < 0.0f)) saiMat++;
				truoc = s.footX;
				return false;
			}
			if (s.xeKhong.dangChay) return false;
			return ++tickSau > 30; // Xem thêm lúc đi tiếp sau khi ra
		});
		GHI("[" << l.ten << "] cg " << l.cg << " thi phap " << XeKhongCanThiPhap(l.cg) << "; di tu " << (int)x0 << "; vao huong " << huongVao << " khe " << (int)kheVao << "; ra huong " << huongRa << " khe " << (int)kheRa << "," << (int)yRa << "; sai huong " << saiHuong << " sai mat " << saiMat << " buoc lon nhat " << buocLon << "; sau cung chan " << (int)s.footX << "," << (int)s.footY << " di bo " << (s.state == WALKING) << " sang phai " << s.aiMovingRight);
	}
	mt = &env;
	for (int lan = 0; lan < 8; lan++) {
		float x = 900.0f, y = 1516.0f;
		ChonNoiDenXeKhong(x, y, env);
		GHI("[noi den thu " << lan << "] " << (int)x << "," << (int)y << " cach " << (int)std::abs(x - 900.0f) << " px; huong ra " << ChonHuongXeKhong(x, y, XE_KHONG_CAN_RA, GetRandomInt(0, 1) == 0, env));
	}

	// Màu vết nứt theo từng cảnh giới, lúc mở hẳn và xa chân nhất
	std::vector<sf::Image> bangRach;
	s.footX = 900; s.footY = 800;
	for (int cg = BAC_XE_KHONG; cg <= CANH_GIOI_TOI_DA; cg++) {
		s.canhGioi = cg; s.SetState(TELEPORT_OUT); s.currentFrame = XeKhongCanThiPhap(cg) ? 7 : 0;
		s.xeKhong = XeKhong(); s.xeKhong.dangChay = true; s.xeKhong.hat = cg * 77; s.xeKhong.thiPhap = XeKhongCanThiPhap(cg); s.xeKhong.huong = (cg % 2) ? 1.0f : -1.0f;
		s.xeKhong.t = s.xeKhong.thiPhap ? XE_KHONG_GIAY_GIU_TAY : 0.5f; s.xeKhong.daDatKhe = true; s.xeKhong.kheX = s.footX + s.xeKhong.huong * XE_KHONG_KC;
		s.scaleX = -s.xeKhong.huong;
		Bom(s); s.needsRedraw = true; s.Render(tex, env, font); glFinish();
		sf::Image anh = DocCuaSo(*s.window);
		GHI("[rach cg " << cg << "] cham mep " << DemChamMep(anh));
		bangRach.push_back(anh);
	}
	GhiBang(bangRach, 3, 400, ra / (nhan + "_rach_canh_gioi_toi.png"), false);
	GhiBang(bangRach, 3, 400, ra / (nhan + "_rach_canh_gioi_sang.png"), true);
	s.xeKhong = XeKhong();

	// Cỡ khác: vết nứt và chỗ cắt người phải co giãn theo
	std::vector<sf::Image> bangCo;
	for (float co : { 0.5f, 2.0f, 3.0f }) {
		s.sizeMultiplier = co;
		chamDat(8);
		s.aiMovingRight = true; s.BatDauXeKhong(); s.xeKhong.hat = 321;
		auto chupLuc = [&](float giay, const char* lanh) {
			while (s.xeKhong.dangChay && s.xeKhong.t < giay) { Bom(s); s.UpdatePhysics(env, 1.0f, be, font, lenh); s.UpdateAnimation(tex, 1, be, env, 1.0f, font); }
			Bom(s); s.needsRedraw = true; s.Render(tex, env, font); glFinish();
			sf::Image anh = DocCuaSo(*s.window);
			GHI("[xe_khong co " << co << " " << lanh << "] khung " << anh.getSize().x << "x" << anh.getSize().y << " chan cach vet nut " << (s.footX - s.xeKhong.kheX) * s.xeKhong.huong << " cham mep " << DemChamMep(anh));
			bangCo.push_back(anh);
		};
		chupLuc(s.xeKhong.GiayBatDauDi() + XE_KHONG_KC / XE_KHONG_TOC_DO, "dang vao"); // Chân vừa tới vết nứt
		chupLuc(s.xeKhong.GiayVao() + XE_KHONG_GIAY_CHO_RA + XE_KHONG_KHUAT / XE_KHONG_TOC_DO, "dang ra"); // Chân vừa ra khỏi vết nứt
		s.xeKhong = XeKhong();
	}
	s.sizeMultiplier = 1.0f;
	GhiBang(bangCo, 2, 600, ra / (nhan + "_xe_khong_co_khac_toi.png"), false);

	// Cùng một lệnh dịch chuyển: chưa tới bậc thì phép cũ, tới bậc thì xé không gian
	for (int cg : { 5, 6, 7, 8, 9 }) {
		chamDat(cg);
		s.DichChuyen();
		GHI("[dich chuyen cg " << cg << "] xe khong " << s.xeKhong.dangChay << " thi phap " << s.xeKhong.thiPhap);
		s.xeKhong = XeKhong(); s.SetState(IDLE);
	}

	// Ngự kiếm trên mặt đất thật
	chamDat(3);
	float xKiem = s.footX; s.aiMovingRight = true; s.SetState(WALKING); s.nguKiem = true;
	chay("ngu_kiem", 110, 2, [&]() { return s.state != WALKING; });
	GHI("[ngu_kiem] bay " << (int)(s.footX - xKiem) << " px; state " << (int)s.state);
	s.nguKiem = false;

	// Thuấn di
	chamDat(4);
	s.aiMovingRight = true; s.BatDauThuanDi();
	int tickThem = 0;
	chay("thuan_di", 120, 2, [&]() { return s.thuanDiCon <= 0 && ++tickThem > 40; });

	// Rơi nhẹ rồi đáp đất, so với lúc không có khinh thân
	chamDat(1);
	float san = s.footY; s.footY = san - 420.0f; s.velY = 0; s.SetState(FALLING);
	int tickRoi = 0;
	chay("roi_nhe", 150, 2, [&]() { if (s.state == FALLING) tickRoi++; return s.state != FALLING && s.songDat <= 0.0f; });
	GHI("[roi_nhe] roi 420 px mat " << tickRoi / 60.0f << " s; tat tu tien thi:");
	s.isCultivating = false; s.footY = san - 420.0f; s.velY = 0; s.SetState(FALLING); tickRoi = 0;
	for (int i = 0; i < 400 && s.state == FALLING; i++) { s.UpdatePhysics(env, 1.0f, be, font, lenh); tickRoi++; }
	GHI("[roi_nhe] khong khinh than: " << tickRoi / 60.0f << " s");
	s.isCultivating = true;
}

static void SoiBongBong(Shimeji& s, const map<ActionState, vector<sf::Texture>>& tex, const GlobalEnvironment& env, const sf::Font& font, const fs::path& ra, const std::string& nhan) {
	const float cuSize = s.sizeMultiplier;
	const float cuTl = Config::TI_LE_CHU;
	const bool cuSieu = Config::SIEU_THU_NHO;
	const float cuX = s.footX, cuY = s.footY;

	s.footX = 960.0f; s.footY = 980.0f;
	s.sizeMultiplier = 0.7f;
	Config::TI_LE_CHU = 1.3f;
	Config::SIEU_THU_NHO = false;
	s.isBreakingThrough = false;

	auto chup = [&](const char* tenMuc) {
		for (int i = 0; i < 4; i++) {
			Bom(s);
			s.bubble->update(0.25f);
			s.timerBubble->update(0.25f, s.bubble->timer > 0.0f, (float)s.bubble->bubbleWidth);
			s.needsRedraw = true;
			s.Render(tex, env, font);
			glFinish();
		}
		sf::Image anh = DocCuaSo(*s.window);
		GHI("[" << tenMuc << "] khung " << anh.getSize().x << "x" << anh.getSize().y
			<< " chat(" << (int)s.bubble->drawX << "," << (int)s.bubble->drawY << ")"
			<< " timer(" << (int)s.timerBubble->drawX << "," << (int)s.timerBubble->drawY << ")"
			<< " cham mep " << DemChamMep(anh));
		return anh;
	};

	std::vector<sf::Image> ds;

	// 1. Cảnh 6 + Thẻ Nhạc thường (giống ảnh Chủ nhân chụp)
	s.isCultivating = true; s.canhGioi = 6; s.SetState(IDLE, &env);
	s.moCanhCao = 1.0f; s.magicAuraAngle = 5.0f;
	s.bubble->timer = 0.0f;
	s.timerBubble->timers.clear();
	s.timerBubble->showMusic(u8"cầu thần bái phật");
	s.timerBubble->DatThuNho(false);
	ds.push_back(chup("bb_cg6_nhac_thuong"));

	// 2. Cảnh 6 + Thẻ Nhạc SIÊU THU NHỎ
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_cg6_nhac_sieu_thu_nho"));

	// 3. Cảnh 6 ngồi + Chat thường + Nhạc thường -> đẩy gọn sang CẠNH Tu Tiên
	s.SetState(SITTING, &env);
	s.moSenCao = 1.0f;
	s.bubble->DatThuNho(false);
	s.bubble->show(u8"Chủ nhân ơi! Em đang tu luyện Thiên Mạc mà nghe nhạc cực chill nè~", 60.0f);
	s.bubble->popAnimTimer = 1.0f;
	s.timerBubble->DatThuNho(false);
	ds.push_back(chup("bb_cg6_chat_va_nhac_canh_ben"));

	// 4. Cảnh 9 ngồi + Chat & Nhạc đều SIÊU THU NHỎ
	s.canhGioi = 9;
	s.haiDang = HaiDangDoKiep(); s.haiDang.p = 0.55f; s.haiDang.daiSen = 1.0f;
	s.bubble->DatThuNho(true);
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_cg9_ca_hai_sieu_thu_nho"));

	// 5. Tắt Tu Tiên + chỉ Nhạc SIÊU THU NHỎ (đối chiếu ảnh 1 của Chủ nhân)
	s.isCultivating = false; s.canhGioi = 0; s.SetState(IDLE, &env);
	s.bubble->timer = 0.0f;
	s.timerBubble->timers.clear();
	s.timerBubble->showMusic(u8"Mạc Vấn Quy Kỳ");
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_thuong_chi_nhac_sieu_thu_nho"));

	// 6. Tắt Tu Tiên ngồi thả chân + Nhạc thường (đối chiếu ảnh 2 của Chủ nhân)
	s.SetState(SITTING_DANGLE, &env);
	s.timerBubble->DatThuNho(false);
	ds.push_back(chup("bb_thuong_nhac_thuong_tha_chan"));

	// 7. Tắt Tu Tiên + Chat thường + Nhạc siêu thu nhỏ (đối chiếu ảnh 3 của Chủ nhân)
	s.SetState(IDLE, &env);
	s.bubble->DatThuNho(false);
	s.bubble->show(u8"Chủ nhân muốn dặn dò gì em ạ?", 60.0f);
	s.bubble->popAnimTimer = 1.0f;
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_thuong_chat_va_nhac_thu_nho"));

	// 8. Tắt Tu Tiên + Chat & Timer đều SIÊU THU NHỎ
	s.timerBubble->addTimer(125.0f, u8"Nghỉ ngơi");
	s.bubble->DatThuNho(true);
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_thuong_ca_hai_sieu_thu_nho"));

	// 9. Xé không gian (Cảnh 6) + Thẻ Nhạc siêu thu nhỏ
	s.isCultivating = true; s.canhGioi = 6; s.SetState(TELEPORT_OUT, &env);
	s.bubble->timer = 0.0f;
	s.xeKhong = XeKhong(); s.xeKhong.dangChay = true; s.xeKhong.daDatKhe = true;
	s.xeKhong.huong = 1.0f; s.xeKhong.kheX = s.footX + XE_KHONG_KC * s.sizeMultiplier;
	s.xeKhong.t = 1.6f; s.xeKhong.hat = 42;
	s.timerBubble->DatThuNho(true);
	ds.push_back(chup("bb_xekhong_va_nhac_thu_nho"));

	// 10. Ngự kiếm (Cảnh 2) + Chat thường + Nhạc thường
	s.xeKhong = XeKhong();
	s.canhGioi = 2; s.SetState(IDLE, &env); s.nguKiem = true; s.doNguKiem = 1.0f;
	s.bubble->DatThuNho(false);
	s.bubble->show(u8"Ngự kiếm phi hành nè Chủ nhân~ ✨", 60.0f);
	s.bubble->popAnimTimer = 1.0f;
	s.timerBubble->DatThuNho(false);
	ds.push_back(chup("bb_ngukiem_chat_va_nhac"));

	GhiBang(ds, 5, 520, ra / (nhan + "_bongbong_toi.png"), false);
	GhiBang(ds, 5, 520, ra / (nhan + "_bongbong_sang.png"), true);

	s.nguKiem = false; s.doNguKiem = 0.0f; s.xeKhong = XeKhong();

	s.bubble->timer = 0.0f;
	s.timerBubble->timers.clear();
	s.sizeMultiplier = cuSize;
	Config::TI_LE_CHU = cuTl;
	Config::SIEU_THU_NHO = cuSieu;
	s.footX = cuX; s.footY = cuY;
}

int main(int argc, char** argv) {
	std::string dau = GetExePath();
	if (dau.find("x64\\Release") != std::string::npos) { std::cout << "Tu choi chay trong x64\\Release\n"; return 2; }
	fs::path ra = fs::u8path(argc > 1 ? argv[1] : (dau + "\\ra"));
	std::string nhan = argc > 2 ? argv[2] : "thu";
	std::error_code ec; fs::create_directories(ra, ec);
	g_log.open(ra / (nhan + "_ketqua.txt"), std::ios::binary);

	std::locale::global(std::locale(".UTF-8"));
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	sf::Font font; font.loadFromFile("C:\\Windows\\Fonts\\segoeui.ttf");
	g_pAppFont = &font;
	map<ActionState, vector<sf::Texture>> tex; LoadAllTextures(tex);
	GHI("so bo khung nap: " << tex.size());
	GlobalEnvironment env; UpdateEnvironment(env, vector<HWND>());

	auto s = std::make_unique<Shimeji>(900.0f, 800.0f, font);
	ShowWindow(s->hwnd, SW_HIDE);

	if (argc > 3 && std::string(argv[3]) == "bongbong") {
		SoiBongBong(*s, tex, env, font, ra, nhan);
		g_log.flush();
		ExitProcess(0);
	}
	if (argc > 3 && std::string(argv[3]) == "tocdo") {
		DoTocDoCanhCao(*s, tex, env, font);
		g_log.flush();
		ExitProcess(0);
	}
	if (argc > 3 && std::string(argv[3]) == "canhcao") {
		SoiCanhCao(*s, tex, env, font, ra, nhan);
		SoiDotPha(*s, 6, tex, env, font, ra, nhan); s->bubble->timer = 0.0f;
		SoiDotPha(*s, 7, tex, env, font, ra, nhan); s->bubble->timer = 0.0f;
		SoiDotPha(*s, 8, tex, env, font, ra, nhan);
		g_log.flush();
		ExitProcess(0);
	}
	if (argc > 3 && std::string(argv[3]) == "thanthong") {
		SoiThanThong(*s, tex, env, font, ra, nhan);
		g_log.flush();
		ExitProcess(0);
	}
	if (argc > 3 && std::string(argv[3]) == "dokiep") {
		SoiLogicDoKiep(*s, tex, env, font);
		SoiDoKiep(*s, tex, env, font, ra, nhan);
		SoiDotPha(*s, 9, tex, env, font, ra, nhan);
		g_log.flush();
		ExitProcess(0);
	}
	if (argc > 3 && std::string(argv[3]) == "tungcanh") {
		SoiTungCanhGioi(*s, tex, env, font, ra, nhan);
		g_log.flush();
		ExitProcess(0);
	}
	SoiLogicCanhGioi9(*s, env, font);
	s->isBreakingThrough = false;
	s->bubble->timer = 0.0f; // Không chạy bubble->update nên phải tự tắt câu thoại vừa hiện
	SoiTungCanhGioi(*s, tex, env, font, ra, nhan);
	SoiRiChuot(*s, 5, tex, env, font, ra, nhan);
	SoiRiChuot(*s, 9, tex, env, font, ra, nhan);
	for (int dich : { 1, 3, 5, 7, 9 }) { SoiDotPha(*s, dich, tex, env, font, ra, nhan); s->bubble->timer = 0.0f; }
	if (argc > 3 && std::string(argv[3]) == "manhinh") SoiManHinhThat(*s, tex, env, font, ra, nhan);

	g_log.flush();
	ExitProcess(0);
}
