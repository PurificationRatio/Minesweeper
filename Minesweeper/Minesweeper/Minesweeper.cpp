#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "app_resource.h"   

#pragma comment(linker, "/SUBSYSTEM:WINDOWS")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")


static const int MARGIN = 12;   
static const int HEADER = 88;   
static const int MIN_GAME_W = 300;  
static const int MENU_W = 520;  
static const int MAX_RECORDS = 5;    


static const int CUSTOM_MIN_W = 8, CUSTOM_MAX_W = 50;
static const int CUSTOM_MIN_H = 8, CUSTOM_MAX_H = 30;

enum Diff { D_NOVICE = 0, D_AMATEUR = 1, D_EXPERT = 2, D_CUSTOM = 3 };
enum class ScreenId { Menu, Game, Custom, Records, Settings };


enum BtnId {
    B_NOVICE = 1, B_AMATEUR, B_EXPERT, B_CUSTOM, B_RECORDS, B_SETTINGS, B_EXIT,
    B_BACK, B_START, B_MENU, B_FACE, B_RESET, B_SETDEF,
    B_ADJ = 100,   
    B_SET = 200    
};

template <class T> static T Clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }


struct Preset {
    int w, h, m;
    void Normalize() {   
        w = Clamp(w, CUSTOM_MIN_W, CUSTOM_MAX_W);
        h = Clamp(h, CUSTOM_MIN_H, CUSTOM_MAX_H);
        m = Clamp(m, 1, (w - 1) * (h - 1));   
    }
};
static const Preset PRESETS[3] = { {9, 9, 10}, {16, 16, 40}, {30, 16, 99} };
static const wchar_t* const DIFF_NAMES[4] = { L"Новичок", L"Любитель", L"Эксперт", L"Особый" };

static const COLORREF WHITE = RGB(255, 255, 255), BLACK = RGB(0, 0, 0);

static COLORREF Mix(COLORREF a, COLORREF b, float t) {   
    return RGB((int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
        (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
        (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}

struct Pal {
    COLORREF bgTop, bgBot, panel, panelBorder, text, dim, faint;
    COLORREF btnFill, btnHover, btnPress, btnBorder, btnHoverBorder, btnSub;
};
static const Pal PAL_DARK = {
    RGB(30, 41, 59), RGB(15, 23, 42), RGB(51, 65, 85), RGB(100, 116, 139),
    RGB(248, 250, 252), RGB(148, 163, 184), RGB(100, 116, 139),
    RGB(51, 65, 85), RGB(71, 85, 105), RGB(30, 41, 59), RGB(100, 116, 139), RGB(148, 163, 184), RGB(148, 163, 184)
};
static const Pal PAL_LIGHT = {
    RGB(241, 245, 249), RGB(214, 222, 234), RGB(255, 255, 255), RGB(203, 213, 225),
    RGB(15, 23, 42), RGB(71, 85, 105), RGB(100, 116, 139),
    RGB(255, 255, 255), RGB(226, 232, 240), RGB(203, 213, 225), RGB(148, 163, 184), RGB(100, 116, 139), RGB(100, 116, 139)
};

static std::wstring ExeDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring s = p;
    size_t k = s.find_last_of(L"\\/");
    return s.substr(0, k + 1);
}


struct Cell {
    bool mine = false;   
    bool open = false;   
    bool flag = false;   
    int  n = 0;       
};


class Board {
public:
    enum class OpenResult { None, Opened, Mine };   


    void Reset(int cols, int rows, int mines) {
        cols_ = cols; rows_ = rows; mines_ = mines;
        cells_.assign((size_t)cols * rows, Cell());
        opened_ = 0; flags_ = 0; hitMine_ = -1; placed_ = false;
    }

    int  Cols() const { return cols_; }
    int  Rows() const { return rows_; }
    int  Mines() const { return mines_; }
    int  Size() const { return cols_ * rows_; }
    int  Index(int x, int y) const { return y * cols_ + x; }
    int  X(int index) const { return index % cols_; }
    int  Y(int index) const { return index / cols_; }
    bool Inside(int x, int y) const { return x >= 0 && y >= 0 && x < cols_ && y < rows_; }
    const Cell& At(int x, int y) const { return cells_[Index(x, y)]; }

    bool MinesPlaced() const { return placed_; }
    int  FlagCount() const { return flags_; }
    int  OpenedCount() const { return opened_; }
    int  HitMine() const { return hitMine_; }   
    bool AllSafeOpened() const { return opened_ == Size() - mines_; }


    void PlaceMines(int safeX, int safeY) {
        std::vector<int> pool;
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < cols_; ++x)
                if (!(std::abs(x - safeX) <= 1 && std::abs(y - safeY) <= 1))
                    pool.push_back(Index(x, y));

        std::shuffle(pool.begin(), pool.end(), rng_);          
        int count = std::min<int>(mines_, (int)pool.size());
        for (int i = 0; i < count; ++i) cells_[pool[i]].mine = true;

        CountNeighbours();
        placed_ = true;
    }


    OpenResult Open(int x, int y) {
        Cell& c = cells_[Index(x, y)];
        if (c.open || c.flag) return OpenResult::None;
        if (c.mine) { hitMine_ = Index(x, y); return OpenResult::Mine; }
        FloodOpen(Index(x, y));
        return OpenResult::Opened;
    }


    OpenResult Chord(int x, int y) {
        const Cell& c = At(x, y);
        if (!c.open || c.n == 0) return OpenResult::None;
        if (CountFlagsAround(x, y) != c.n) return OpenResult::None;

        OpenResult total = OpenResult::None;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                int nx = x + dx, ny = y + dy;
                if ((dx || dy) && Inside(nx, ny)) {
                    OpenResult r = Open(nx, ny);
                    if (r == OpenResult::Mine) return r;      
                    if (r == OpenResult::Opened) total = r;
                }
            }
        return total;
    }


    bool ToggleFlag(int x, int y) {
        Cell& c = cells_[Index(x, y)];
        if (c.open) return false;
        c.flag = !c.flag;
        flags_ += c.flag ? 1 : -1;
        return true;
    }

    void FlagAllMines() {
        for (Cell& c : cells_) if (c.mine) c.flag = true;
        flags_ = mines_;
    }

private:
    void CountNeighbours() {
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < cols_; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if ((dx || dy) && Inside(x + dx, y + dy) && At(x + dx, y + dy).mine) ++n;
                cells_[Index(x, y)].n = n;
            }
    }

    int CountFlagsAround(int x, int y) const {
        int n = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && Inside(x + dx, y + dy) && At(x + dx, y + dy).flag) ++n;
        return n;
    }


    void FloodOpen(int start) {
        std::vector<int> st{ start };
        while (!st.empty()) {
            int cur = st.back(); st.pop_back();
            Cell& c = cells_[cur];
            if (c.open || c.flag || c.mine) continue;
            c.open = true;
            ++opened_;
            if (c.n == 0) {
                int cx = X(cur), cy = Y(cur);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = cx + dx, ny = cy + dy;
                        if ((dx || dy) && Inside(nx, ny) && !At(nx, ny).open)
                            st.push_back(Index(nx, ny));
                    }
            }
        }
    }

    std::vector<Cell> cells_;
    int  cols_ = 0, rows_ = 0, mines_ = 0;
    int  opened_ = 0, flags_ = 0, hitMine_ = -1;
    bool placed_ = false;
    std::mt19937 rng_{ std::random_device{}() };
};


class Stopwatch {
public:
    void Start() { t0_ = GetTickCount64(); frozen_ = 0; running_ = true; }
    void Stop() { if (running_) { frozen_ = (long long)(GetTickCount64() - t0_); running_ = false; } }
    void Reset() { t0_ = 0; frozen_ = 0; running_ = false; }
    long long ElapsedMs() const { return running_ ? (long long)(GetTickCount64() - t0_) : frozen_; }
private:
    ULONGLONG t0_ = 0;
    long long frozen_ = 0;
    bool running_ = false;
};


class ScoreBoard {
public:
    struct Entry { long long ms; std::string date; };

    explicit ScoreBoard(std::wstring path) : path_(std::move(path)) {}

    void Load() {
        for (auto& v : data_) v.clear();
        std::ifstream f(path_);
        if (!f) return;
        int d; long long ms; std::string date;
        while (f >> d >> ms >> date)
            if (d >= 0 && d < 3 && (int)data_[d].size() < MAX_RECORDS)
                data_[d].push_back({ ms, date });
        for (auto& v : data_)
            std::sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.ms < b.ms; });
    }

    void Save() const {
        std::ofstream f(path_);
        if (!f) return;
        for (int d = 0; d < 3; ++d)
            for (const Entry& e : data_[d])
                f << d << ' ' << e.ms << ' ' << e.date << '\n';
    }


    int Add(int diff, long long ms) {
        Entry e{ ms, Today() };
        auto& v = data_[diff];
        auto it = std::upper_bound(v.begin(), v.end(), e,
            [](const Entry& a, const Entry& b) { return a.ms < b.ms; });
        int rank = (int)(it - v.begin());
        if (rank >= MAX_RECORDS) return -1;
        v.insert(it, e);
        if ((int)v.size() > MAX_RECORDS) v.resize(MAX_RECORDS);
        Save();
        return rank;
    }

    const std::vector<Entry>& Entries(int diff) const { return data_[diff]; }

    void Clear() { for (auto& v : data_) v.clear(); Save(); }

private:
    static std::string Today() {
        time_t t = time(nullptr);
        tm lt{};
        localtime_s(&lt, &t);
        char buf[32];
        strftime(buf, sizeof(buf), "%d.%m.%y", &lt);
        return buf;
    }

    std::wstring path_;
    std::vector<Entry> data_[3];   
};


enum class Phase { Ready, Playing, Won, Lost };


class Game {
public:
    explicit Game(ScoreBoard& scores) : scores_(scores) { Configure(D_NOVICE, 9, 9, 10); }


    void Configure(int diff, int cols, int rows, int mines) {
        diff_ = diff;
        board_.Reset(cols, rows, mines);
        ResetState();
    }

    void NewGame() { board_.Reset(board_.Cols(), board_.Rows(), board_.Mines()); ResetState(); }

    void LeftClick(int x, int y) {
        if (!InProgress()) return;
        const Cell& c = board_.At(x, y);
        if (c.flag) return;
        if (c.open) { if (c.n > 0) ChordClick(x, y); return; }

        if (phase_ == Phase::Ready) {          
            board_.PlaceMines(x, y);
            phase_ = Phase::Playing;
            clock_.Start();
        }
        Apply(board_.Open(x, y));
    }

    void ChordClick(int x, int y) {
        if (phase_ != Phase::Playing) return;
        Apply(board_.Chord(x, y));
    }

    void ToggleFlag(int x, int y) {
        if (InProgress()) board_.ToggleFlag(x, y);
    }

    Phase GetPhase() const { return phase_; }
    bool  InProgress() const { return phase_ == Phase::Ready || phase_ == Phase::Playing; }
    const Board& GetBoard() const { return board_; }
    int   Diff() const { return diff_; }
    int   MinesLeft() const { return board_.Mines() - board_.FlagCount(); }
    long long ElapsedMs() const { return clock_.ElapsedMs(); }
    int   NewRank() const { return newRank_; }   

private:
    void ResetState() { phase_ = Phase::Ready; clock_.Reset(); newRank_ = -1; }

    void Apply(Board::OpenResult r) {
        if (r == Board::OpenResult::Mine) { phase_ = Phase::Lost; clock_.Stop(); }
        else CheckWin();
    }

    void CheckWin() {
        if (phase_ == Phase::Playing && board_.AllSafeOpened()) {
            phase_ = Phase::Won;
            clock_.Stop();
            board_.FlagAllMines();
            if (diff_ != D_CUSTOM) newRank_ = scores_.Add(diff_, clock_.ElapsedMs());
        }
    }

    ScoreBoard& scores_;
    Board       board_;
    Stopwatch   clock_;
    Phase       phase_ = Phase::Ready;
    int         diff_ = D_NOVICE;
    int         newRank_ = -1;
};


static const wchar_t* const OPT_THEME[2] = { L"Тёмная", L"Светлая" };
static const wchar_t* const OPT_STYLE[3] = { L"Современный", L"Классический", L"Аркадный" };
static const wchar_t* const OPT_ACCENT[6] = { L"Серо-синий", L"Синий", L"Зелёный", L"Розовый", L"Оранжевый", L"Фиолетовый" };
static const wchar_t* const OPT_NUMPAL[3] = { L"Мягкая", L"Классическая", L"Контрастная" };
static const wchar_t* const FONT_FACES[6] = { L"Segoe UI", L"Tahoma", L"Verdana", L"Georgia", L"Consolas", L"Courier New" };
static const wchar_t* const OPT_SIZE[3] = { L"Малый", L"Средний", L"Крупный" };
static const wchar_t* const OPT_HOVER[2] = { L"Включена", L"Выключена" };
static const int SIZE_PX[3] = { 24, 30, 36 };

static const COLORREF ACCENTS[6] = {
    RGB(148, 163, 184), RGB(96, 165, 250), RGB(74, 222, 128),
    RGB(244, 114, 182), RGB(251, 146, 60), RGB(167, 139, 250)
};

static const COLORREF NUMPAL[3][9] = {
    { 0, RGB(25, 118, 210), RGB(46, 125, 50), RGB(211, 47, 47), RGB(40, 53, 147),
         RGB(141, 30, 30), RGB(0, 131, 143), RGB(33, 33, 33), RGB(117, 117, 117) },      
    { 0, RGB(0, 0, 255), RGB(0, 128, 0), RGB(255, 0, 0), RGB(0, 0, 128),
         RGB(128, 0, 0), RGB(0, 128, 128), RGB(0, 0, 0), RGB(128, 128, 128) },           
    { 0, RGB(0, 114, 178), RGB(0, 158, 115), RGB(213, 94, 0), RGB(120, 70, 200),
         RGB(150, 90, 30), RGB(0, 160, 190), RGB(20, 20, 20), RGB(110, 110, 110) }       
};

static const wchar_t* const ROW_LABELS[7] = {
    L"Тема интерфейса", L"Стиль поля", L"Цвет клеток", L"Цвета цифр",
    L"Шрифт", L"Размер клетки", L"Подсветка клетки"
};
static const wchar_t* const* const ROW_OPTIONS[7] = {
    OPT_THEME, OPT_STYLE, OPT_ACCENT, OPT_NUMPAL, FONT_FACES, OPT_SIZE, OPT_HOVER
};
static const int ROW_COUNTS[7] = { 2, 3, 6, 3, 6, 3, 2 };


class Settings {
public:
    enum Row { ROW_THEME, ROW_STYLE, ROW_ACCENT, ROW_PALETTE, ROW_FONT, ROW_SIZE, ROW_HOVER, ROW_TOTAL };

    explicit Settings(std::wstring path) : path_(std::move(path)) { Reset(); }

    void Reset() {
        static const int defaults[ROW_TOTAL] = { 0, 0, 0, 0, 0, 1, 0 };
        for (int i = 0; i < ROW_TOTAL; ++i) v_[i] = defaults[i];
    }

    void Load() {
        std::ifstream f(path_);
        if (!f) return;
        int tmp[ROW_TOTAL];
        for (int i = 0; i < ROW_TOTAL; ++i) if (!(f >> tmp[i])) return;
        for (int i = 0; i < ROW_TOTAL; ++i) v_[i] = Clamp(tmp[i], 0, ROW_COUNTS[i] - 1);
    }

    void Save() const {
        std::ofstream f(path_);
        if (!f) return;
        for (int i = 0; i < ROW_TOTAL; ++i) f << v_[i] << ' ';
        f << '\n';
    }


    void Step(int row, int dir) { v_[row] = (v_[row] + (dir > 0 ? 1 : ROW_COUNTS[row] - 1)) % ROW_COUNTS[row]; }

    int  Value(int row) const { return v_[row]; }
    static int Count(int row) { return ROW_COUNTS[row]; }
    static const wchar_t* Label(int row) { return ROW_LABELS[row]; }
    static const wchar_t* OptionName(int row, int i) { return ROW_OPTIONS[row][i]; }


    bool DarkTheme() const { return v_[ROW_THEME] == 0; }
    int  StyleIndex() const { return v_[ROW_STYLE]; }
    COLORREF Accent() const { return ACCENTS[v_[ROW_ACCENT]]; }
    const COLORREF* NumberPalette() const { return NUMPAL[v_[ROW_PALETTE]]; }
    const wchar_t* FontFace() const { return FONT_FACES[v_[ROW_FONT]]; }
    int  CellPx() const { return SIZE_PX[v_[ROW_SIZE]]; }
    bool HoverEnabled() const { return v_[ROW_HOVER] == 0; }

private:
    std::wstring path_;
    int v_[ROW_TOTAL];
};


template <class H> class ScopedGdi {
public:
    explicit ScopedGdi(H h) : h_(h) {}
    ~ScopedGdi() { if (h_) DeleteObject(h_); }
    ScopedGdi(const ScopedGdi&) = delete;
    ScopedGdi& operator=(const ScopedGdi&) = delete;
    H get() const { return h_; }
private:
    H h_;
};


class Canvas {
public:
    explicit Canvas(HDC dc) : dc_(dc) { SetBkMode(dc_, TRANSPARENT); }

    void Fill(int l, int t, int r, int b, COLORREF c) const {
        RECT rc = { l, t, r, b };
        ScopedGdi<HBRUSH> br(CreateSolidBrush(c));
        FillRect(dc_, &rc, br.get());
    }
    void Fill(const RECT& rc, COLORREF c) const { Fill(rc.left, rc.top, rc.right, rc.bottom, c); }


    void Shape(int l, int t, int r, int b, COLORREF fill, COLORREF border, int round, bool circle) const {
        ScopedGdi<HPEN> pen(CreatePen(PS_SOLID, 1, border));
        ScopedGdi<HBRUSH> br(CreateSolidBrush(fill));
        HGDIOBJ op = SelectObject(dc_, pen.get());
        HGDIOBJ ob = SelectObject(dc_, br.get());
        if (circle) Ellipse(dc_, l, t, r, b);
        else        RoundRect(dc_, l, t, r, b, round, round);
        SelectObject(dc_, op);
        SelectObject(dc_, ob);
    }

    void Line(int x1, int y1, int x2, int y2, COLORREF c, int w) const {
        ScopedGdi<HPEN> pen(CreatePen(PS_SOLID, w, c));
        HGDIOBJ op = SelectObject(dc_, pen.get());
        MoveToEx(dc_, x1, y1, nullptr);
        LineTo(dc_, x2, y2);
        SelectObject(dc_, op);
    }

    void Arc(int l, int t, int r, int b, int xs, int ys, int xe, int ye, COLORREF c, int w) const {
        ScopedGdi<HPEN> pen(CreatePen(PS_SOLID, w, c));
        HGDIOBJ op = SelectObject(dc_, pen.get());
        ::Arc(dc_, l, t, r, b, xs, ys, xe, ye);
        SelectObject(dc_, op);
    }

    void Poly(const POINT* pts, int n, COLORREF c) const {
        ScopedGdi<HPEN> pen(CreatePen(PS_SOLID, 1, c));
        ScopedGdi<HBRUSH> br(CreateSolidBrush(c));
        HGDIOBJ op = SelectObject(dc_, pen.get());
        HGDIOBJ ob = SelectObject(dc_, br.get());
        Polygon(dc_, pts, n);
        SelectObject(dc_, op);
        SelectObject(dc_, ob);
    }

    void Text(const std::wstring& s, RECT rc, HFONT font, COLORREF c, UINT fmt) const {
        HGDIOBJ of = SelectObject(dc_, font);
        SetTextColor(dc_, c);
        DrawTextW(dc_, s.c_str(), -1, &rc, fmt | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc_, of);
    }


    void Mine(int cx, int cy, int r, COLORREF col, COLORREF highlight) const {
        int s = (int)(r * 1.55), d = (int)(r * 1.1);
        Line(cx - s, cy, cx + s + 1, cy, col, 2);
        Line(cx, cy - s, cx, cy + s + 1, col, 2);
        Line(cx - d, cy - d, cx + d + 1, cy + d + 1, col, 2);
        Line(cx - d, cy + d, cx + d + 1, cy - d - 1, col, 2);
        Shape(cx - r, cy - r, cx + r, cy + r, col, col, 0, true);
        int h = std::max(2, r / 3);
        Fill(cx - r / 2, cy - r / 2, cx - r / 2 + h, cy - r / 2 + h, highlight);
    }

private:
    HDC dc_;
};


class BackBuffer {
public:
    BackBuffer(HDC target, int w, int h)
        : w_(w), h_(h),
        mem_(CreateCompatibleDC(target)),
        bmp_(CreateCompatibleBitmap(target, w, h)),
        old_((HBITMAP)SelectObject(mem_, bmp_)),
        canvas_(mem_) {}
    ~BackBuffer() {
        SelectObject(mem_, old_);
        DeleteObject(bmp_);
        DeleteDC(mem_);
    }
    BackBuffer(const BackBuffer&) = delete;
    BackBuffer& operator=(const BackBuffer&) = delete;

    const Canvas& GetCanvas() const { return canvas_; }
    void Present(HDC target) const { BitBlt(target, 0, 0, w_, h_, mem_, 0, 0, SRCCOPY); }

private:
    int w_, h_;
    HDC mem_;
    HBITMAP bmp_, old_;
    Canvas canvas_;
};


class FontSet {
public:
    FontSet() {}
    ~FontSet() { Release(); }
    FontSet(const FontSet&) = delete;
    FontSet& operator=(const FontSet&) = delete;

    static HFONT Make(int px, int weight, const wchar_t* face) {
        return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, face);
    }

    void Build(const wchar_t* face, int cellPx) {
        Release();
        title_ = Make(48, FW_BOLD, face);
        sub_ = Make(18, FW_NORMAL, face);
        btn_ = Make(19, FW_SEMIBOLD, face);
        small_ = Make(15, FW_SEMIBOLD, face);
        num_ = Make(std::max(12, cellPx * 7 / 10), FW_BOLD, face);
        led_ = Make(28, FW_BOLD, L"Consolas");
        val_ = Make(30, FW_BOLD, face);
    }

    HFONT Title() const { return title_; }
    HFONT Sub()   const { return sub_; }
    HFONT Btn()   const { return btn_; }
    HFONT Small() const { return small_; }
    HFONT Num()   const { return num_; }
    HFONT Led()   const { return led_; }
    HFONT Val()   const { return val_; }

private:
    void Release() {
        HFONT* all[] = { &title_, &sub_, &btn_, &small_, &num_, &led_, &val_ };
        for (HFONT* f : all) { if (*f) DeleteObject(*f); *f = nullptr; }
    }
    HFONT title_ = nullptr, sub_ = nullptr, btn_ = nullptr, small_ = nullptr;
    HFONT num_ = nullptr, led_ = nullptr, val_ = nullptr;
};


static const char* const SPR_MINE[9] = {
    "....#....", ".#..#..#.", "..#####..", "..#W###..", "#########",
    "..#####..", "..#####..", ".#..#..#.", "....#...."
};
static const char* const SPR_FLAG[9] = {
    "...RRR#..", "..RRRR#..", ".RRRRR#..", "..RRRR#..", "...RRR#..",
    "......#..", "......#..", "....#####", "..#######"
};
static const char* const PIX_DIGITS[11][7] = {
    { " ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### " },
    { "  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### " },
    { " ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####" },
    { " ### ", "#   #", "    #", "  ## ", "    #", "#   #", " ### " },
    { "   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # " },
    { "#####", "#    ", "#### ", "    #", "    #", "#   #", " ### " },
    { " ### ", "#    ", "#    ", "#### ", "#   #", "#   #", " ### " },
    { "#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   " },
    { " ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### " },
    { " ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  " },
    { "     ", "     ", "     ", "#####", "     ", "     ", "     " }
};


class PixelArt {
public:
    static int SpritePx(int cell) { return (cell - 4) / 9; }

    static void Sprite(const Canvas& cv, int cx, int cy, const char* const* spr, int px,
        COLORREF body, COLORREF highlight) {
        int x0 = cx - (9 * px) / 2, y0 = cy - (9 * px) / 2;
        for (int r = 0; r < 9; ++r)
            for (int c = 0; c < 9; ++c) {
                char ch = spr[r][c];
                if (ch == '.') continue;
                COLORREF col = (ch == '#') ? body : (ch == 'R') ? RGB(255, 70, 70) : highlight;
                cv.Fill(x0 + c * px, y0 + r * px, x0 + (c + 1) * px, y0 + (r + 1) * px, col);
            }
    }

    static void Digit(const Canvas& cv, int x, int y, int idx, int px, COLORREF col) {
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c)
                if (PIX_DIGITS[idx][r][c] == '#')
                    cv.Fill(x + c * px, y + r * px, x + (c + 1) * px, y + (r + 1) * px, col);
    }
};




enum class Vis { Closed, Hover, Flag, Pressed, Open, Mine, Boom, Wrong };

enum class Face { Normal, Scared, Won, Lost };

struct CellColors {
    COLORREF base, hi, lo, hover, openBg, openLine, boom;
};

class FieldStyle {
public:
    FieldStyle(const Settings& cfg, const FontSet& fonts) : cfg_(cfg), fonts_(fonts) {}
    virtual ~FieldStyle() {}


    static std::unique_ptr<FieldStyle> Create(int index, const Settings& cfg, const FontSet& fonts);

    void SetCellSize(int px) { cell_ = px; }
    int  CellSize() const { return cell_; }


    virtual COLORREF Background() const = 0;     
    virtual bool DarkCells() const = 0;          
    virtual void DrawLed(const Canvas& cv, const RECT& r, int value) const = 0;
    virtual void DrawBoardFrame(const Canvas& cv, int l, int t, int r, int b) const = 0;


    void DrawCell(const Canvas& cv, int x, int y, Vis v, int num, COLORREF backdrop) const {
        const int s = cell_, cx = x + s / 2, cy = y + s / 2;
        const CellColors c = Colors();
        const bool dark = DarkCells();
        const bool closed = (v == Vis::Closed || v == Vis::Hover || v == Vis::Flag);

        if (closed) {
            DrawClosedCell(cv, x, y, v == Vis::Hover, backdrop);
        }
        else {
            cv.Fill(x, y, x + s, y + s, c.openLine);
            cv.Fill(x + 1, y + 1, x + s, y + s, v == Vis::Boom ? c.boom : c.openBg);
        }

        const COLORREF mineCol = (dark && v != Vis::Boom) ? RGB(232, 236, 246) : RGB(20, 20, 20);
        const COLORREF mineHl = (dark && v != Vis::Boom) ? RGB(90, 100, 130) : WHITE;

        switch (v) {
        case Vis::Flag:
            DrawFlagGlyph(cv, cx, cy, dark ? RGB(232, 236, 246) : RGB(30, 30, 30));
            break;
        case Vis::Mine:
        case Vis::Boom:
        case Vis::Wrong:
            DrawMineGlyph(cv, cx, cy, mineCol, mineHl);
            if (v == Vis::Wrong) {                       
                int m = std::max(3, s / 6);
                cv.Line(x + m, y + m, x + s - m, y + s - m, RGB(220, 38, 38), 3);
                cv.Line(x + s - m, y + m, x + m, y + s - m, RGB(220, 38, 38), 3);
            }
            break;
        case Vis::Open:
            if (num > 0) DrawNumber(cv, x, y, num);
            break;
        default:
            break;
        }
    }


    void DrawFace(const Canvas& cv, const RECT& r, bool pressed, Face expr) const {
        DrawFaceBackground(cv, r, pressed);
        DrawFaceGlyph(cv, r, pressed, expr);
    }

    COLORREF NumberColor(int n) const {
        COLORREF c = cfg_.NumberPalette()[Clamp(n, 1, 8)];
        return DarkCells() ? Mix(c, WHITE, 0.45f) : c;     
    }

protected:
    virtual CellColors Colors() const = 0;
    virtual void DrawFaceBackground(const Canvas& cv, const RECT& r, bool pressed) const = 0;


    virtual void DrawClosedCell(const Canvas& cv, int x, int y, bool hover, COLORREF /*backdrop*/) const {
        const CellColors c = Colors();
        const int s = cell_, bw = std::max(2, s / 10);
        cv.Fill(x, y, x + s, y + s, hover ? c.hover : c.base);
        cv.Fill(x, y, x + s, y + bw, c.hi);
        cv.Fill(x, y, x + bw, y + s, c.hi);
        cv.Fill(x, y + s - bw, x + s, y + s, c.lo);
        cv.Fill(x + s - bw, y, x + s, y + s, c.lo);
    }


    virtual void DrawNumber(const Canvas& cv, int x, int y, int num) const {
        RECT rc = { x, y, x + cell_, y + cell_ };
        cv.Text(std::to_wstring(num), rc, fonts_.Num(), NumberColor(num), DT_CENTER | DT_VCENTER);
    }

    virtual void DrawMineGlyph(const Canvas& cv, int cx, int cy, COLORREF col, COLORREF hl) const {
        cv.Mine(cx, cy, std::max(3, cell_ / 5), col, hl);
    }

    virtual void DrawFlagGlyph(const Canvas& cv, int cx, int cy, COLORREF pole) const {
        cv.Fill(cx - Sc(6), cy + Sc(7), cx + Sc(8), cy + Sc(10), pole);
        cv.Fill(cx, cy - Sc(9), cx + std::max(2, Sc(2)), cy + Sc(8), pole);
        POINT tri[3] = { { cx, cy - Sc(9) }, { cx, cy + Sc(1) }, { cx - Sc(10), cy - Sc(4) } };
        cv.Poly(tri, 3, RGB(220, 38, 38));
    }

    
    void DrawFaceGlyph(const Canvas& cv, const RECT& r, bool pressed, Face expr) const {
        int cx = (r.left + r.right) / 2 + (pressed ? 1 : 0);
        int cy = (r.top + r.bottom) / 2 + (pressed ? 1 : 0);
        const COLORREF dark = RGB(40, 40, 40);
        cv.Shape(cx - 14, cy - 14, cx + 14, cy + 14, RGB(255, 205, 40), dark, 0, true);

        if (expr == Face::Won) {                          
            cv.Fill(cx - 10, cy - 7, cx - 1, cy - 1, dark);
            cv.Fill(cx + 1, cy - 7, cx + 10, cy - 1, dark);
            cv.Line(cx - 1, cy - 5, cx + 1, cy - 5, dark, 2);
        }
        else if (expr == Face::Lost) {                  
            for (int s = -1; s <= 1; s += 2) {
                int ex = cx + s * 5, ey = cy - 4;
                cv.Line(ex - 3, ey - 3, ex + 4, ey + 4, dark, 2);
                cv.Line(ex - 3, ey + 3, ex + 4, ey - 4, dark, 2);
            }
        }
        else {
            cv.Shape(cx - 7, cy - 6, cx - 3, cy - 1, dark, dark, 0, true);
            cv.Shape(cx + 3, cy - 6, cx + 7, cy - 1, dark, dark, 0, true);
        }

        if (expr == Face::Lost)                           
            cv.Arc(cx - 7, cy + 4, cx + 7, cy + 16, cx + 7, cy + 10, cx - 7, cy + 10, dark, 2);
        else if (expr == Face::Scared)                    
            cv.Shape(cx - 3, cy + 4, cx + 3, cy + 10, dark, dark, 0, true);
        else                                              
            cv.Arc(cx - 8, cy - 6, cx + 8, cy + 9, cx - 8, cy + 2, cx + 8, cy + 2, dark, 2);
    }

 
    static void FormatLed(int value, wchar_t(&s)[8]) {
        if (value < 0) swprintf(s, 8, L"-%02d", std::min(-value, 99));
        else           swprintf(s, 8, L"%03d", std::min(value, 999));
    }
    static int GlyphIndex(wchar_t ch) { return ch == L'-' ? 10 : (ch - L'0'); }

    int Sc(int v) const { return (int)std::lround(v * cell_ / 30.0); }   

    const Settings& cfg_;
    const FontSet& fonts_;
    int cell_ = 30;
};


class ModernStyle : public FieldStyle {
public:
    using FieldStyle::FieldStyle;

    COLORREF Background() const override { return cfg_.DarkTheme() ? RGB(22, 30, 45) : RGB(226, 230, 238); }
    bool DarkCells() const override { return cfg_.DarkTheme(); }

    void DrawLed(const Canvas& cv, const RECT& r, int value) const override {
        wchar_t s[8];
        FormatLed(value, s);
        cv.Shape(r.left, r.top, r.right, r.bottom, RGB(20, 20, 26), RGB(71, 85, 105), 8, false);
        cv.Text(s, r, fonts_.Led(), RGB(255, 60, 50), DT_CENTER | DT_VCENTER);
    }

    void DrawBoardFrame(const Canvas& cv, int l, int t, int r, int b) const override {
        cv.Fill(l - 2, t - 2, r + 2, b + 2, cfg_.DarkTheme() ? RGB(8, 12, 20) : RGB(100, 108, 122));
    }

protected:
    CellColors Colors() const override {
        const COLORREF A = cfg_.Accent();
        CellColors c;
        if (cfg_.DarkTheme()) {
            c.base = Mix(A, BLACK, 0.35f); c.hi = Mix(A, WHITE, 0.20f); c.lo = Mix(A, BLACK, 0.70f);
            c.hover = Mix(A, BLACK, 0.20f); c.openBg = Mix(A, BLACK, 0.82f); c.openLine = Mix(A, BLACK, 0.70f);
        }
        else {
            c.base = Mix(A, WHITE, 0.55f); c.hi = Mix(A, WHITE, 0.88f); c.lo = Mix(A, BLACK, 0.30f);
            c.hover = Mix(A, WHITE, 0.70f); c.openBg = Mix(A, WHITE, 0.70f); c.openLine = Mix(A, WHITE, 0.25f);
        }
        c.boom = RGB(239, 68, 68);
        return c;
    }

    void DrawFaceBackground(const Canvas& cv, const RECT& r, bool pressed) const override {
        if (cfg_.DarkTheme())
            cv.Shape(r.left, r.top, r.right, r.bottom, pressed ? RGB(30, 41, 59) : RGB(51, 65, 85), RGB(100, 116, 139), 8, false);
        else
            cv.Shape(r.left, r.top, r.right, r.bottom, pressed ? RGB(205, 211, 222) : RGB(248, 250, 252), RGB(120, 128, 142), 8, false);
    }
};


class ClassicStyle : public FieldStyle {
public:
    using FieldStyle::FieldStyle;

    COLORREF Background() const override { return RGB(192, 192, 192); }
    bool DarkCells() const override { return false; }


    void DrawLed(const Canvas& cv, const RECT& r, int value) const override {
        wchar_t s[8];
        FormatLed(value, s);
        const int w = r.right - r.left, h = r.bottom - r.top;
        cv.Fill(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2, WHITE);
        cv.Fill(r.left - 2, r.top - 2, r.right + 1, r.bottom + 1, RGB(128, 128, 128));
        cv.Fill(r.left, r.top, r.right, r.bottom, BLACK);
        const int dh = h - 12, dw = dh * 5 / 9, t = 3, gap = 6;
        const int total = 3 * dw + 2 * gap, x0 = r.left + (w - total) / 2, y0 = r.top + 6;
        for (int i = 0; i < 3; ++i)
            Segment(cv, x0 + i * (dw + gap), y0, dw, dh, t, GlyphIndex(s[i]), RGB(255, 60, 50), RGB(62, 8, 8));
    }

    void DrawBoardFrame(const Canvas& cv, int l, int t, int r, int b) const override {
        cv.Fill(l - 3, t - 3, r + 3, b + 3, WHITE);
        cv.Fill(l - 3, t - 3, r + 2, b + 2, RGB(128, 128, 128));
    }

protected:
    CellColors Colors() const override {
        CellColors c;
        c.base = RGB(192, 192, 192); c.hi = WHITE; c.lo = RGB(128, 128, 128); c.hover = RGB(205, 205, 205);
        c.openBg = RGB(192, 192, 192); c.openLine = RGB(128, 128, 128); c.boom = RGB(255, 0, 0);
        return c;
    }

    void DrawFaceBackground(const Canvas& cv, const RECT& r, bool pressed) const override {
        cv.Fill(r.left, r.top, r.right, r.bottom, RGB(128, 128, 128));
        if (!pressed) {
            cv.Fill(r.left, r.top, r.right - 2, r.bottom - 2, WHITE);
            cv.Fill(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, RGB(192, 192, 192));
        }
        else {
            cv.Fill(r.left + 1, r.top + 1, r.right, r.bottom, RGB(192, 192, 192));
        }
    }

private:
    static void Segment(const Canvas& cv, int x, int y, int w, int h, int t, int idx, COLORREF on, COLORREF off) {
        static const unsigned char SEG[11] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40 };
        const unsigned m = SEG[idx];
        const int mid = y + h / 2;
        auto seg = [&](int bit, int l, int tp, int r, int b) { cv.Fill(l, tp, r, b, ((m >> bit) & 1) ? on : off); };
        seg(0, x + t, y, x + w - t, y + t);                       
        seg(1, x + w - t, y + t, x + w, mid);                     
        seg(2, x + w - t, mid, x + w, y + h - t);                 
        seg(3, x + t, y + h - t, x + w - t, y + h);               
        seg(4, x, mid, x + t, y + h - t);                         
        seg(5, x, y + t, x + t, mid);                             
        seg(6, x + t, mid - t / 2, x + w - t, mid - t / 2 + t);   
    }
};


class ArcadeStyle : public FieldStyle {
public:
    using FieldStyle::FieldStyle;

    COLORREF Background() const override { return RGB(6, 8, 20); }
    bool DarkCells() const override { return true; }


    void DrawLed(const Canvas& cv, const RECT& r, int value) const override {
        wchar_t s[8];
        FormatLed(value, s);
        const int w = r.right - r.left, h = r.bottom - r.top;
        cv.Fill(r.left, r.top, r.right, r.bottom, cfg_.Accent());
        cv.Fill(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, RGB(4, 4, 10));
        const int px = std::max(2, (h - 12) / 7);
        const int dw = 5 * px, gap = 2 * px;
        const int total = 3 * dw + 2 * gap, x0 = r.left + (w - total) / 2, y0 = r.top + (h - 7 * px) / 2;
        for (int i = 0; i < 3; ++i) {
            PixelArt::Digit(cv, x0 + i * (dw + gap), y0, 8, px, RGB(48, 8, 8));
            PixelArt::Digit(cv, x0 + i * (dw + gap), y0, GlyphIndex(s[i]), px, RGB(255, 60, 50));
        }
    }

    void DrawBoardFrame(const Canvas& cv, int l, int t, int r, int b) const override {
        cv.Fill(l - 3, t - 3, r + 3, b + 3, cfg_.Accent());
        cv.Fill(l - 1, t - 1, r + 1, b + 1, RGB(6, 8, 20));
    }

protected:
    CellColors Colors() const override {
        const COLORREF A = cfg_.Accent();
        CellColors c;
        c.base = Mix(A, BLACK, 0.60f); c.hi = A; c.lo = Mix(A, BLACK, 0.85f); c.hover = Mix(A, BLACK, 0.40f);
        c.openBg = RGB(8, 10, 24); c.openLine = Mix(A, BLACK, 0.80f); c.boom = RGB(239, 68, 68);
        return c;
    }


    void DrawClosedCell(const Canvas& cv, int x, int y, bool hover, COLORREF backdrop) const override {
        const COLORREF A = cfg_.Accent();
        const CellColors c = Colors();
        const int s = cell_;
        const COLORREF base = hover ? c.hover : c.base;
        const COLORREF border = hover ? Mix(A, WHITE, 0.4f) : A;
        cv.Fill(x, y, x + s, y + s, border);
        cv.Fill(x + 2, y + 2, x + s - 2, y + s - 2, base);
        cv.Fill(x + 4, y + 4, x + s - 4, y + 6, Mix(base, WHITE, 0.25f));
        cv.Fill(x + 4, y + 4, x + 6, y + s - 4, Mix(base, WHITE, 0.25f));
        cv.Fill(x, y, x + 2, y + 2, backdrop);
        cv.Fill(x + s - 2, y, x + s, y + 2, backdrop);
        cv.Fill(x, y + s - 2, x + 2, y + s, backdrop);
        cv.Fill(x + s - 2, y + s - 2, x + s, y + s, backdrop);
    }

    void DrawNumber(const Canvas& cv, int x, int y, int num) const override {
        const int px = std::max(1, (cell_ - 6) / 8);
        PixelArt::Digit(cv, x + cell_ / 2 - (5 * px) / 2, y + cell_ / 2 - (7 * px) / 2, num, px, NumberColor(num));
    }

    void DrawMineGlyph(const Canvas& cv, int cx, int cy, COLORREF col, COLORREF hl) const override {
        const int px = PixelArt::SpritePx(cell_);
        if (px >= 2) PixelArt::Sprite(cv, cx, cy, SPR_MINE, px, col, hl);
        else         FieldStyle::DrawMineGlyph(cv, cx, cy, col, hl);     
    }

    void DrawFlagGlyph(const Canvas& cv, int cx, int cy, COLORREF pole) const override {
        const int px = PixelArt::SpritePx(cell_);
        if (px >= 2) PixelArt::Sprite(cv, cx, cy, SPR_FLAG, px, pole, WHITE);
        else         FieldStyle::DrawFlagGlyph(cv, cx, cy, pole);
    }

    void DrawFaceBackground(const Canvas& cv, const RECT& r, bool pressed) const override {
        const COLORREF A = cfg_.Accent(), bg = Background();
        cv.Fill(r.left, r.top, r.right, r.bottom, A);
        cv.Fill(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, pressed ? Mix(A, BLACK, 0.5f) : RGB(10, 12, 28));
        cv.Fill(r.left, r.top, r.left + 2, r.top + 2, bg);
        cv.Fill(r.right - 2, r.top, r.right, r.top + 2, bg);
        cv.Fill(r.left, r.bottom - 2, r.left + 2, r.bottom, bg);
        cv.Fill(r.right - 2, r.bottom - 2, r.right, r.bottom, bg);
    }
};

std::unique_ptr<FieldStyle> FieldStyle::Create(int index, const Settings& cfg, const FontSet& fonts) {
    switch (index) {
    case 1:  return std::unique_ptr<FieldStyle>(new ClassicStyle(cfg, fonts));
    case 2:  return std::unique_ptr<FieldStyle>(new ArcadeStyle(cfg, fonts));
    default: return std::unique_ptr<FieldStyle>(new ModernStyle(cfg, fonts));
    }
}


class ScreenBase;

class App {
public:
    explicit App(HINSTANCE inst);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int Run(int nShow);

    Settings& Cfg() { return cfg_; }
    ScoreBoard& Scores() { return scores_; }
    Game& GetGame() { return game_; }
    Preset& Custom() { return custom_; }
    const FontSet& Fonts() const { return fonts_; }
    const FieldStyle& Style() const { return *style_; }
    int               CellPx() const { return cellPx_; }

    void Navigate(ScreenId id);           
    void StartGame(int diff);             
    void SetCellSize(int px);             
    void ApplySettingsChange();           
    void Invalidate(const RECT* r = nullptr) { InvalidateRect(hwnd_, r, FALSE); }
    void Quit() { DestroyWindow(hwnd_); }
    bool Confirm(const wchar_t* text) const;
    RECT WorkArea() const;

private:
    static LRESULT CALLBACK WndProcThunk(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    std::unique_ptr<ScreenBase> MakeScreen(ScreenId id);
    void ApplyNavigation();
    void ResizeWindow(const SIZE& client);
    void RecreateStyle();

    HINSTANCE inst_;
    HWND hwnd_ = nullptr;
    Settings   cfg_;
    ScoreBoard scores_;
    Game       game_;
    FontSet    fonts_;
    Preset     custom_ = { 16, 16, 40 };
    int        cellPx_ = 30;
    std::unique_ptr<FieldStyle>  style_;
    std::unique_ptr<ScreenBase>  screen_;
    ScreenId   pending_ = ScreenId::Menu;
    bool       hasPending_ = false;
    bool       tracking_ = false;
};


struct UiButton {
    RECT         r;
    std::wstring text, sub;
    int          id;
};


class ScreenBase {
public:
    explicit ScreenBase(App& app) : app_(app) {}
    virtual ~ScreenBase() {}

    virtual SIZE ClientSize() const = 0;                              
    virtual void Paint(const Canvas& cv, int w, int h) = 0;           
    virtual void OnEnter() { BuildButtons(); }                        

    virtual void OnMouseMove(int x, int y) {
        int hb = HitButton(x, y);
        if (hb != hoverBtn_) { hoverBtn_ = hb; app_.Invalidate(); }
    }
    virtual void OnMouseLeave() { hoverBtn_ = -1; app_.Invalidate(); }
    virtual void OnLButtonDown(int x, int y) {
        lbDown_ = true;
        pressBtn_ = HitButton(x, y);
        app_.Invalidate();
    }
    virtual void OnLButtonUp(int x, int y) {
        if (!lbDown_) return;
        lbDown_ = false;
        const int pb = pressBtn_;
        pressBtn_ = -1;
        hoverBtn_ = HitButton(x, y);
        if (pb >= 0 && hoverBtn_ == pb) OnButton(buttons_[pb].id);
        app_.Invalidate();
    }
    virtual void OnRButtonDown(int, int) {}
    virtual void OnMButtonDown(int, int) {}
    virtual void OnKeyDown(WPARAM vk) { if (vk == VK_ESCAPE) app_.Navigate(ScreenId::Menu); }
    virtual void OnTimer() {}

protected:
    virtual void BuildButtons() = 0;
    virtual void OnButton(int id) = 0;
    virtual bool DarkUi() const { return app_.Cfg().DarkTheme(); }
    virtual HFONT ButtonFont() const { return app_.Fonts().Btn(); }


    virtual void DrawButton(const Canvas& cv, const UiButton& b, bool hover, bool pressed) const {
        const Pal& p = Ui();
        COLORREF fill = pressed ? p.btnPress : hover ? p.btnHover : p.btnFill;
        COLORREF border = hover ? p.btnHoverBorder : p.btnBorder;
        COLORREF tcol = p.text, scol = p.btnSub;
        if (b.id == B_START) {
            fill = pressed ? RGB(21, 128, 61) : hover ? RGB(34, 197, 94) : RGB(22, 163, 74);
            border = RGB(74, 222, 128); tcol = WHITE; scol = RGB(220, 252, 231);
        }
        cv.Shape(b.r.left, b.r.top, b.r.right, b.r.bottom, fill, border, 12, false);

        if (b.sub.empty()) {
            cv.Text(b.text, b.r, ButtonFont(), tcol, DT_CENTER | DT_VCENTER);
        }
        else {
            RECT l = b.r; l.left += 20;
            RECT r = b.r; r.right -= 20;
            cv.Text(b.text, l, ButtonFont(), tcol, DT_LEFT | DT_VCENTER);
            cv.Text(b.sub, r, app_.Fonts().Small(), scol, DT_RIGHT | DT_VCENTER);
        }
    }

    void DrawButtons(const Canvas& cv) const {
        for (int i = 0; i < (int)buttons_.size(); ++i) {
            const bool hover = (i == hoverBtn_);
            DrawButton(cv, buttons_[i], hover, hover && pressBtn_ == i && lbDown_);
        }
    }

    void DrawBackground(const Canvas& cv, int w, int h) const {
        const Pal& p = Ui();
        for (int y = 0; y < h; y += 4)
            cv.Fill(0, y, w, std::min(h, y + 4), Mix(p.bgTop, p.bgBot, (float)y / (float)h));
    }

    const Pal& Ui() const { return DarkUi() ? PAL_DARK : PAL_LIGHT; }
    COLORREF UiAccent() const {
        const COLORREF a = app_.Cfg().Accent();
        return DarkUi() ? a : Mix(a, BLACK, 0.45f);
    }

    void AddButton(int x, int y, int w, int h, const wchar_t* text, const wchar_t* sub, int id) {
        UiButton b;
        b.r = { x, y, x + w, y + h };
        b.text = text;
        b.sub = sub;
        b.id = id;
        buttons_.push_back(b);
    }

    int HitButton(int x, int y) const {
        POINT p = { x, y };
        for (int i = (int)buttons_.size() - 1; i >= 0; --i)
            if (PtInRect(&buttons_[i].r, p)) return i;
        return -1;
    }

    App& app_;
    std::vector<UiButton> buttons_;
    int  hoverBtn_ = -1, pressBtn_ = -1;
    bool lbDown_ = false;
};


class MenuScreen : public ScreenBase {
public:
    using ScreenBase::ScreenBase;

    SIZE ClientSize() const override { SIZE s = { MENU_W, 600 }; return s; }

    void Paint(const Canvas& cv, int w, int h) override {
        const Pal& p = Ui();
        DrawBackground(cv, w, h);
        cv.Mine(w / 2, 52, 18, UiAccent(), WHITE);
        RECT t = { 0, 82, w, 142 };
        cv.Text(L"САПЁР", t, app_.Fonts().Title(), p.text, DT_CENTER | DT_VCENTER);
        RECT s = { 0, 142, w, 170 };
        cv.Text(L"Выберите режим игры", s, app_.Fonts().Sub(), p.dim, DT_CENTER | DT_VCENTER);
        RECT f = { 0, h - 40, w, h - 12 };
        cv.Text(L"ЛКМ — открыть  ·  ПКМ — флажок  ·  F2 — заново  ·  Esc — меню",
            f, app_.Fonts().Small(), p.faint, DT_CENTER | DT_VCENTER);
        DrawButtons(cv);
    }

    void OnKeyDown(WPARAM) override {}      

protected:
    void BuildButtons() override {
        buttons_.clear();
        const int bx = (MENU_W - 340) / 2, h = 44, step = 54;
        int y = 180;
        AddButton(bx, y, 340, h, L"Новичок", L"9×9 · 10 мин", B_NOVICE);      y += step;
        AddButton(bx, y, 340, h, L"Любитель", L"16×16 · 40 мин", B_AMATEUR);  y += step;
        AddButton(bx, y, 340, h, L"Эксперт", L"30×16 · 99 мин", B_EXPERT);    y += step;
        AddButton(bx, y, 340, h, L"Особый режим", L"свои параметры", B_CUSTOM); y += step;
        AddButton(bx, y, 340, h, L"Рекорды", L"", B_RECORDS);                 y += step;
        AddButton(bx, y, 340, h, L"Настройки", L"оформление", B_SETTINGS);    y += step;
        AddButton(bx, y, 340, h, L"Выход", L"", B_EXIT);
    }

    void OnButton(int id) override {
        switch (id) {
        case B_NOVICE: case B_AMATEUR: case B_EXPERT: app_.StartGame(id - B_NOVICE); break;
        case B_CUSTOM:   app_.Navigate(ScreenId::Custom);   break;
        case B_RECORDS:  app_.Navigate(ScreenId::Records);  break;
        case B_SETTINGS: app_.Navigate(ScreenId::Settings); break;
        case B_EXIT:     app_.Quit();                       break;
        }
    }
};


class CustomScreen : public ScreenBase {
public:
    using ScreenBase::ScreenBase;

    SIZE ClientSize() const override { SIZE s = { MENU_W, 560 }; return s; }

    void Paint(const Canvas& cv, int w, int h) override {
        const Pal& p = Ui();
        DrawBackground(cv, w, h);
        RECT t = { 0, 40, w, 100 };
        cv.Text(L"Особый режим", t, app_.Fonts().Title(), p.text, DT_CENTER | DT_VCENTER);
        RECT s = { 0, 100, w, 128 };
        cv.Text(L"Настройте размеры поля и число мин", s, app_.Fonts().Sub(), p.dim, DT_CENTER | DT_VCENTER);

        const Preset& c = app_.Custom();
        const wchar_t* labels[3] = { L"Ширина", L"Высота", L"Мины" };
        const int vals[3] = { c.w, c.h, c.m };
        for (int row = 0; row < 3; ++row) {
            int y = 150 + row * 64;
            RECT l = { 40, y, 150, y + 40 };
            cv.Text(labels[row], l, app_.Fonts().Btn(), p.text, DT_LEFT | DT_VCENTER);
            RECT v = { 246, y, 326, y + 40 };
            cv.Text(std::to_wstring(vals[row]), v, app_.Fonts().Val(), UiAccent(), DT_CENTER | DT_VCENTER);
        }
        wchar_t info[160];
        swprintf(info, 160, L"Ширина %d–%d, высота %d–%d, мин от 1 до %d",
            CUSTOM_MIN_W, CUSTOM_MAX_W, CUSTOM_MIN_H, CUSTOM_MAX_H, (c.w - 1) * (c.h - 1));
        RECT i = { 0, 350, w, 380 };
        cv.Text(info, i, app_.Fonts().Small(), p.faint, DT_CENTER | DT_VCENTER);
        DrawButtons(cv);
    }

protected:
    void BuildButtons() override {
        buttons_.clear();
        const wchar_t* big[4] = { L"−5",  L"−", L"+", L"+5" };
        const wchar_t* mines[4] = { L"−10", L"−", L"+", L"+10" };
        const int xs[4] = { 150, 198, 330, 378 };
        for (int row = 0; row < 3; ++row)
            for (int k = 0; k < 4; ++k)
                AddButton(xs[k], 150 + row * 64, 44, 40, row == 2 ? mines[k] : big[k], L"", B_ADJ + row * 10 + k);
        AddButton((MENU_W - 340) / 2, 400, 340, 48, L"Начать игру", L"", B_START);
        AddButton((MENU_W - 340) / 2, 460, 340, 48, L"Назад", L"", B_BACK);
    }

    void OnButton(int id) override {
        if (id >= B_ADJ) {
            const int row = (id - B_ADJ) / 10, k = (id - B_ADJ) % 10;
            static const int dSmall[4] = { -5, -1, 1, 5 };
            static const int dMines[4] = { -10, -1, 1, 10 };
            Preset& c = app_.Custom();
            int* vals[3] = { &c.w, &c.h, &c.m };
            *vals[row] += (row == 2) ? dMines[k] : dSmall[k];
            c.Normalize();
            return;
        }
        if (id == B_START) app_.StartGame(D_CUSTOM);
        else if (id == B_BACK) app_.Navigate(ScreenId::Menu);
    }
};


class RecordsScreen : public ScreenBase {
public:
    using ScreenBase::ScreenBase;

    SIZE ClientSize() const override { SIZE s = { MENU_W, 560 }; return s; }

    void Paint(const Canvas& cv, int w, int h) override {
        const Pal& p = Ui();
        DrawBackground(cv, w, h);
        RECT t = { 0, 24, w, 84 };
        cv.Text(L"Рекорды", t, app_.Fonts().Title(), p.text, DT_CENTER | DT_VCENTER);

        for (int d = 0; d < 3; ++d) {
            const int x = 10 + d * 170, y = 100;
            cv.Shape(x, y, x + 160, y + 360, p.panel, p.panelBorder, 14, false);

            RECT hd = { x, y + 10, x + 160, y + 40 };
            cv.Text(DIFF_NAMES[d], hd, app_.Fonts().Btn(), UiAccent(), DT_CENTER | DT_VCENTER);
            wchar_t sz[40];
            swprintf(sz, 40, L"%d×%d · %d мин", PRESETS[d].w, PRESETS[d].h, PRESETS[d].m);
            RECT sb = { x, y + 40, x + 160, y + 62 };
            cv.Text(sz, sb, app_.Fonts().Small(), p.dim, DT_CENTER | DT_VCENTER);
            cv.Fill(x + 16, y + 70, x + 144, y + 71, p.panelBorder);

            const std::vector<ScoreBoard::Entry>& list = app_.Scores().Entries(d);
            for (int k = 0; k < MAX_RECORDS; ++k) {
                const int ly = y + 84 + k * 54;
                RECT a = { x + 10, ly, x + 156, ly + 28 };
                RECT b = { x + 10, ly + 26, x + 156, ly + 46 };
                if (k < (int)list.size()) {
                    std::wstring line = std::to_wstring(k + 1) + L".  " + FormatTime(list[k].ms);
                    std::wstring date(list[k].date.begin(), list[k].date.end());
                    cv.Text(line, a, app_.Fonts().Btn(), p.text, DT_LEFT | DT_VCENTER);
                    cv.Text(date, b, app_.Fonts().Small(), p.dim, DT_LEFT | DT_VCENTER);
                }
                else {
                    cv.Text(std::to_wstring(k + 1) + L".  —", a, app_.Fonts().Btn(), p.faint, DT_LEFT | DT_VCENTER);
                }
            }
        }
        DrawButtons(cv);
    }

    static std::wstring FormatTime(long long ms) {
        wchar_t buf[48];
        swprintf(buf, 48, L"%lld.%02lld с", ms / 1000, (ms % 1000) / 10);
        return buf;
    }

protected:
    void BuildButtons() override {
        buttons_.clear();
        AddButton(30, 480, 225, 46, L"Назад", L"", B_BACK);
        AddButton(265, 480, 225, 46, L"Сбросить рекорды", L"", B_RESET);
    }

    void OnButton(int id) override {
        if (id == B_BACK) app_.Navigate(ScreenId::Menu);
        else if (id == B_RESET && app_.Confirm(L"Удалить все рекорды?")) app_.Scores().Clear();
    }
};


class SettingsScreen : public ScreenBase {
public:
    using ScreenBase::ScreenBase;

    SIZE ClientSize() const override { SIZE s = { MENU_W, 620 }; return s; }

    void OnEnter() override {
        app_.SetCellSize(app_.Cfg().CellPx());     
        ScreenBase::OnEnter();
    }

    void Paint(const Canvas& cv, int w, int h) override {
        const Pal& p = Ui();
        const Settings& cfg = app_.Cfg();
        DrawBackground(cv, w, h);
        RECT t = { 0, 24, w, 84 };
        cv.Text(L"Настройки", t, app_.Fonts().Title(), p.text, DT_CENTER | DT_VCENTER);

        for (int row = 0; row < Settings::ROW_TOTAL; ++row) {
            const int y = 96 + row * 46;
            RECT l = { 30, y, 236, y + 40 };
            cv.Text(Settings::Label(row), l, app_.Fonts().Btn(), p.text, DT_LEFT | DT_VCENTER);

            RECT v = { 284, y, 440, y + 40 };
            const wchar_t* val = Settings::OptionName(row, cfg.Value(row));
            if (row == Settings::ROW_FONT) {                  
                ScopedGdi<HFONT> f(FontSet::Make(19, FW_SEMIBOLD, val));
                cv.Text(val, v, f.get(), UiAccent(), DT_CENTER | DT_VCENTER);
            }
            else {
                cv.Text(val, v, app_.Fonts().Btn(), UiAccent(), DT_CENTER | DT_VCENTER);
            }
        }


        const FieldStyle& st = app_.Style();
        const int s = st.CellSize(), py = 430, ph = 96;
        cv.Shape(20, py, w - 20, py + ph, p.panel, p.panelBorder, 14, false);
        RECT pl = { 34, py + 6, 200, py + 28 };
        cv.Text(L"Предпросмотр", pl, app_.Fonts().Small(), p.dim, DT_LEFT | DT_VCENTER);
        if (cfg.StyleIndex() == 1) {
            RECT note = { 200, py + 6, w - 34, py + 28 };
            cv.Text(L"классический стиль использует свои цвета клеток", note,
                app_.Fonts().Small(), p.faint, DT_RIGHT | DT_VCENTER);
        }
        const Vis seq[7] = { Vis::Closed, Vis::Flag, Vis::Open, Vis::Open, Vis::Open, Vis::Open, Vis::Mine };
        const int nums[7] = { 0, 0, 0, 1, 2, 3, 0 };
        const int cy0 = py + 36 + (36 - s) / 2;
        for (int i = 0; i < 7; ++i)
            st.DrawCell(cv, 36 + i * (s + 6), cy0, seq[i], nums[i], p.panel);
        RECT led = { w - 20 - 16 - 76, py + 36, w - 20 - 16, py + 72 };
        st.DrawLed(cv, led, 42);

        DrawButtons(cv);
    }

protected:
    void BuildButtons() override {
        buttons_.clear();
        for (int row = 0; row < Settings::ROW_TOTAL; ++row) {
            const int y = 96 + row * 46;
            AddButton(240, y + 1, 40, 38, L"<", L"", B_SET + row * 10 + 0);
            AddButton(444, y + 1, 40, 38, L">", L"", B_SET + row * 10 + 1);
        }
        AddButton(30, 540, 225, 46, L"По умолчанию", L"", B_SETDEF);
        AddButton(265, 540, 225, 46, L"Назад", L"", B_BACK);
    }

    void OnButton(int id) override {
        if (id >= B_SET) {
            const int row = (id - B_SET) / 10, dir = (id - B_SET) % 10;
            app_.Cfg().Step(row, dir ? +1 : -1);
        }
        else if (id == B_SETDEF) {
            app_.Cfg().Reset();
        }
        else if (id == B_BACK) {
            app_.Navigate(ScreenId::Menu);
            return;
        }
        app_.ApplySettingsChange();
        app_.SetCellSize(app_.Cfg().CellPx());
    }
};


class GameScreen : public ScreenBase {
public:
    using ScreenBase::ScreenBase;

    SIZE ClientSize() const override {
        const Board& b = Brd();
        SIZE s = { std::max(b.Cols() * cell_ + 2 * MARGIN, MIN_GAME_W), HEADER + b.Rows() * cell_ + MARGIN };
        return s;
    }

    void OnEnter() override {
        cell_ = ComputeCell();
        app_.SetCellSize(cell_);
        ScreenBase::OnEnter();
    }

    void Paint(const Canvas& cv, int w, int h) override {
        const FieldStyle& st = app_.Style();
        const Game& g = app_.GetGame();
        const Board& b = g.GetBoard();
        const Pal& p = Ui();

        cv.Fill(0, 0, w, h, st.Background());


        std::wstring status;
        COLORREF scol = p.dim;
        if (g.GetPhase() == Phase::Won) {
            status = L"Победа!  " + RecordsScreen::FormatTime(g.ElapsedMs());
            if (g.NewRank() >= 0) status += L"  — рекорд!";
            scol = DarkUi() ? RGB(74, 222, 128) : RGB(21, 128, 61);
        }
        else if (g.GetPhase() == Phase::Lost) {
            status = L"Поражение";
            scol = DarkUi() ? RGB(248, 113, 113) : RGB(185, 28, 28);
        }
        else {
            wchar_t buf[96];
            swprintf(buf, 96, L"%s · %d×%d · %d мин", DIFF_NAMES[g.Diff()], b.Cols(), b.Rows(), b.Mines());
            status = buf;
        }
        RECT sr = { MARGIN + 88, 8, w - MARGIN, 36 };
        cv.Text(status, sr, app_.Fonts().Small(), scol, DT_RIGHT | DT_VCENTER);


        RECT lm = { MARGIN + 2, 48, MARGIN + 78, 84 };
        RECT lt = { w - MARGIN - 78, 48, w - MARGIN - 2, 84 };
        st.DrawLed(cv, lm, g.MinesLeft());
        st.DrawLed(cv, lt, (int)(g.ElapsedMs() / 1000));


        const int bx = BoardX(), by = BoardY();
        st.DrawBoardFrame(cv, bx, by, bx + b.Cols() * cell_, by + b.Rows() * cell_);
        for (int y = 0; y < b.Rows(); ++y)
            for (int x = 0; x < b.Cols(); ++x) {
                const Cell& c = b.At(x, y);
                st.DrawCell(cv, bx + x * cell_, by + y * cell_, VisOf(x, y), c.open ? c.n : 0, st.Background());
            }

        DrawButtons(cv);
    }

    void OnMouseMove(int x, int y) override {
        ScreenBase::OnMouseMove(x, y);
        const int hc = CellAt(x, y);
        bool changed = (hc != hoverCell_);
        hoverCell_ = hc;
        if (lbDown_ && pressBtn_ < 0 && pressCell_ != hc) { pressCell_ = hc; changed = true; }
        if (changed) app_.Invalidate();
    }

    void OnMouseLeave() override {
        ScreenBase::OnMouseLeave();
        hoverCell_ = -1;
    }

    void OnLButtonDown(int x, int y) override {
        ScreenBase::OnLButtonDown(x, y);
        pressCell_ = (pressBtn_ < 0) ? CellAt(x, y) : -1;
    }

    void OnLButtonUp(int x, int y) override {
        if (!lbDown_) return;
        const bool onButton = (pressBtn_ >= 0);
        const int pc = pressCell_;
        pressCell_ = -1;
        ScreenBase::OnLButtonUp(x, y);
        if (!onButton && pc >= 0) {
            const Board& b = Brd();
            app_.GetGame().LeftClick(b.X(pc), b.Y(pc));
        }
        hoverCell_ = CellAt(x, y);
        app_.Invalidate();
    }

    void OnRButtonDown(int x, int y) override {
        const int i = CellAt(x, y);
        if (i >= 0) { app_.GetGame().ToggleFlag(Brd().X(i), Brd().Y(i)); app_.Invalidate(); }
    }

    void OnMButtonDown(int x, int y) override {
        const int i = CellAt(x, y);
        if (i >= 0) { app_.GetGame().ChordClick(Brd().X(i), Brd().Y(i)); app_.Invalidate(); }
    }

    void OnKeyDown(WPARAM vk) override {
        if (vk == VK_F2) { app_.GetGame().NewGame(); app_.Invalidate(); }
        else ScreenBase::OnKeyDown(vk);
    }

    void OnTimer() override {
        if (app_.GetGame().GetPhase() == Phase::Playing) {
            RECT r = { 0, 0, ClientSize().cx, HEADER };
            app_.Invalidate(&r);
        }
    }

protected:
    bool DarkUi() const override { return app_.Style().DarkCells(); }
    HFONT ButtonFont() const override { return app_.Fonts().Small(); }

    void BuildButtons() override {
        buttons_.clear();
        const int w = ClientSize().cx;
        AddButton(MARGIN, 8, 76, 28, L"Меню", L"", B_MENU);
        AddButton((w - 36) / 2, 46, 36, 36, L"", L"", B_FACE);
    }

    void OnButton(int id) override {
        if (id == B_MENU) app_.Navigate(ScreenId::Menu);
        else if (id == B_FACE) app_.GetGame().NewGame();
    }
    void DrawButton(const Canvas& cv, const UiButton& b, bool hover, bool pressed) const override {
        if (b.id == B_FACE) app_.Style().DrawFace(cv, b.r, pressed, CurrentFace());
        else ScreenBase::DrawButton(cv, b, hover, pressed);
    }

private:
    const Board& Brd() const { return app_.GetGame().GetBoard(); }

    int BoardX() const { return (ClientSize().cx - Brd().Cols() * cell_) / 2; }
    int BoardY() const { return HEADER; }


    int ComputeCell() const {
        const int pref = app_.Cfg().CellPx();
        const RECT wa = app_.WorkArea();
        const Board& b = Brd();
        const int maxW = (wa.right - wa.left) - 30 - 2 * MARGIN;
        const int maxH = (wa.bottom - wa.top) - 90 - HEADER - MARGIN;
        const int fit = std::min(maxW / b.Cols(), maxH / b.Rows());
        return Clamp(std::min(pref, fit), 14, pref);
    }

    int CellAt(int x, int y) const {
        const Board& b = Brd();
        const int dx = x - BoardX(), dy = y - BoardY();
        if (dx < 0 || dy < 0) return -1;
        const int cx = dx / cell_, cy = dy / cell_;
        if (cx >= b.Cols() || cy >= b.Rows()) return -1;
        return b.Index(cx, cy);
    }

    Face CurrentFace() const {
        const Game& g = app_.GetGame();
        if (g.GetPhase() == Phase::Won)  return Face::Won;
        if (g.GetPhase() == Phase::Lost) return Face::Lost;
        if (lbDown_ && pressCell_ >= 0 && g.InProgress()) return Face::Scared;
        return Face::Normal;
    }


    Vis VisOf(int x, int y) const {
        const Game& g = app_.GetGame();
        const Board& b = g.GetBoard();
        const Cell& c = b.At(x, y);
        const int i = b.Index(x, y);
        const bool over = (g.GetPhase() == Phase::Lost);
        const bool active = g.InProgress();

        if (c.open) return Vis::Open;
        if (over && c.mine && !c.flag) return (i == b.HitMine()) ? Vis::Boom : Vis::Mine;
        if (over && c.flag && !c.mine) return Vis::Wrong;
        if (!c.flag && active && lbDown_ && i == pressCell_) return Vis::Pressed;
        if (c.flag) return Vis::Flag;
        return (active && app_.Cfg().HoverEnabled() && i == hoverCell_) ? Vis::Hover : Vis::Closed;
    }

    int cell_ = 30;
    int hoverCell_ = -1, pressCell_ = -1;
};


App::App(HINSTANCE inst)
    : inst_(inst),
    cfg_(ExeDir() + L"settings.txt"),
    scores_(ExeDir() + L"records.txt"),
    game_(scores_) {
    cfg_.Load();
    scores_.Load();
    cellPx_ = cfg_.CellPx();
    fonts_.Build(cfg_.FontFace(), cellPx_);
    RecreateStyle();
}

App::~App() {}

void App::RecreateStyle() {
    style_ = FieldStyle::Create(cfg_.StyleIndex(), cfg_, fonts_);
    style_->SetCellSize(cellPx_);
}

void App::SetCellSize(int px) {
    if (px == cellPx_) return;
    cellPx_ = px;
    fonts_.Build(cfg_.FontFace(), cellPx_);
    style_->SetCellSize(cellPx_);
}

void App::ApplySettingsChange() {
    cfg_.Save();
    fonts_.Build(cfg_.FontFace(), cellPx_);
    RecreateStyle();
}

void App::StartGame(int diff) {
    if (diff == D_CUSTOM) {
        custom_.Normalize();
        game_.Configure(diff, custom_.w, custom_.h, custom_.m);
    }
    else {
        const Preset& p = PRESETS[diff];
        game_.Configure(diff, p.w, p.h, p.m);
    }
    Navigate(ScreenId::Game);
}

void App::Navigate(ScreenId id) {
    pending_ = id;
    hasPending_ = true;
}

std::unique_ptr<ScreenBase> App::MakeScreen(ScreenId id) {
    switch (id) {
    case ScreenId::Game:     return std::unique_ptr<ScreenBase>(new GameScreen(*this));
    case ScreenId::Custom:   return std::unique_ptr<ScreenBase>(new CustomScreen(*this));
    case ScreenId::Records:  return std::unique_ptr<ScreenBase>(new RecordsScreen(*this));
    case ScreenId::Settings: return std::unique_ptr<ScreenBase>(new SettingsScreen(*this));
    default:                 return std::unique_ptr<ScreenBase>(new MenuScreen(*this));
    }
}

void App::ApplyNavigation() {
    if (!hasPending_) return;
    hasPending_ = false;
    screen_ = MakeScreen(pending_);
    screen_->OnEnter();
    ResizeWindow(screen_->ClientSize());
    Invalidate();
}

RECT App::WorkArea() const {
    RECT wa;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    return wa;
}

bool App::Confirm(const wchar_t* text) const {
    return MessageBoxW(hwnd_, text, L"Сапёр", MB_YESNO | MB_ICONQUESTION) == IDYES;
}


void App::ResizeWindow(const SIZE& client) {
    RECT rc = { 0, 0, client.cx, client.cy };
    DWORD style = (DWORD)GetWindowLongPtr(hwnd_, GWL_STYLE);
    AdjustWindowRect(&rc, style, FALSE);
    const int ww = rc.right - rc.left, wh = rc.bottom - rc.top;

    const RECT wa = WorkArea();
    const int x = wa.left + ((wa.right - wa.left) - ww) / 2;
    const int y = wa.top + ((wa.bottom - wa.top) - wh) / 2;
    SetWindowPos(hwnd_, nullptr, std::max<int>(wa.left, x), std::max<int>(wa.top, y), ww, wh,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT CALLBACK App::WndProcThunk(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App* self = nullptr;
    if (msg == WM_NCCREATE) {                        
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        self = (App*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        self->hwnd_ = hwnd;
    }
    else {
        self = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    }
    if (self) return self->HandleMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT App::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        if (screen_) {
            BackBuffer buf(hdc, rc.right, rc.bottom);
            screen_->Paint(buf.GetCanvas(), rc.right, rc.bottom);
            buf.Present(hdc);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }

    if (!screen_) return DefWindowProcW(hwnd, msg, wp, lp);


    const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    switch (msg) {
    case WM_TIMER:
        screen_->OnTimer();
        break;
    case WM_MOUSEMOVE:
        if (!tracking_) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            tracking_ = true;
        }
        screen_->OnMouseMove(x, y);
        break;
    case WM_MOUSELEAVE:
        tracking_ = false;
        screen_->OnMouseLeave();
        break;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        screen_->OnLButtonDown(x, y);
        break;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) ReleaseCapture();
        screen_->OnLButtonUp(x, y);
        break;
    case WM_RBUTTONDOWN:
        screen_->OnRButtonDown(x, y);
        break;
    case WM_MBUTTONDOWN:
        screen_->OnMButtonDown(x, y);
        break;
    case WM_KEYDOWN:
        screen_->OnKeyDown(wp);
        break;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    ApplyNavigation();      
    return 0;
}

int App::Run(int nShow) {
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProcThunk;
    wc.hInstance = inst_;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(inst_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    wc.hIconSm = (HICON)LoadImageW(inst_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if (!wc.hIcon)   wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);   
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"MinesweeperWnd";
    RegisterClassExW(&wc);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"Сапёр", style,
        CW_USEDEFAULT, CW_USEDEFAULT, MENU_W, 600,
        nullptr, nullptr, inst_, this);
    if (!hwnd_) return 0;


    SendMessageW(hwnd_, WM_SETICON, ICON_BIG, (LPARAM)wc.hIcon);
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, (LPARAM)wc.hIconSm);

    SetTimer(hwnd_, 1, 100, nullptr);

    Navigate(ScreenId::Menu);
    ApplyNavigation();
    ShowWindow(hwnd_, nShow);
    UpdateWindow(hwnd_);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}


int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nShow) {
    App app(hInst);
    return app.Run(nShow);
}
