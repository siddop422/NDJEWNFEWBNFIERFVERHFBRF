#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <clocale>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr int kMargin = 22;
constexpr int kColumns = 4;
constexpr int kRows = 8;
constexpr int kGridGap = 9;

struct Button {
    std::wstring label;
    std::string action;
    int style = 0; // 0 number, 1 scientific, 2 operator, 3 control, 4 equals
    RECT rect{};
};

std::vector<Button> g_buttons;
int g_hovered = -1;
int g_pressed = -1;
bool g_trackingMouse = false;
std::string g_expression;
std::string g_lastExpression;
std::string g_result;
bool g_justEvaluated = false;
bool g_hasError = false;
HWND g_window = nullptr;
HFONT g_fontTitle = nullptr;
HFONT g_fontSubtitle = nullptr;
HFONT g_fontDisplay = nullptr;
HFONT g_fontSmall = nullptr;
HFONT g_fontButton = nullptr;

COLORREF rgb(int r, int g, int b) { return RGB(r, g, b); }

COLORREF blend(COLORREF a, COLORREF b, int amount) {
    const int t = std::clamp(amount, 0, 100);
    return RGB(
        (GetRValue(a) * (100 - t) + GetRValue(b) * t) / 100,
        (GetGValue(a) * (100 - t) + GetGValue(b) * t) / 100,
        (GetBValue(a) * (100 - t) + GetBValue(b) * t) / 100
    );
}

void fillRect(HDC dc, const RECT& r, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}

void roundRect(HDC dc, const RECT& r, COLORREF fill, COLORREF outline, int radius = 12) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void drawText(HDC dc, const std::wstring& text, RECT rect, HFONT font,
              COLORREF color, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ oldFont = SelectObject(dc, font);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, flags);
    SelectObject(dc, oldFont);
}

std::wstring widenAscii(const std::string& text) {
    std::wstring result;
    result.reserve(text.size());
    for (unsigned char c : text) result.push_back(static_cast<wchar_t>(c));
    return result;
}

std::string formatNumber(double value) {
    if (!std::isfinite(value)) throw std::runtime_error("Math error");
    if (std::fabs(value) < 1e-13) value = 0.0;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(12) << std::defaultfloat << value;
    return out.str();
}

class ExpressionParser {
public:
    explicit ExpressionParser(const std::string& input) : input_(input) {}

    double evaluate() {
        const double value = parseExpression();
        skipSpaces();
        if (pos_ != input_.size()) throw std::runtime_error("Unexpected input");
        if (!std::isfinite(value)) throw std::runtime_error("Math error");
        return value;
    }

private:
    const std::string& input_;
    size_t pos_ = 0;

    void skipSpaces() {
        while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_]))) ++pos_;
    }

    bool eat(char c) {
        skipSpaces();
        if (pos_ < input_.size() && input_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    void require(char c) {
        if (!eat(c)) throw std::runtime_error("Missing bracket");
    }

    double parseExpression() {
        double value = parseTerm();
        for (;;) {
            if (eat('+')) value += parseTerm();
            else if (eat('-')) value -= parseTerm();
            else break;
        }
        return value;
    }

    double parseTerm() {
        double value = parseUnary();
        for (;;) {
            if (eat('*')) {
                value *= parseUnary();
            } else if (eat('/')) {
                const double divisor = parseUnary();
                if (std::fabs(divisor) < 1e-15) throw std::runtime_error("Cannot divide by zero");
                value /= divisor;
            } else {
                break;
            }
        }
        return value;
    }

    double parseUnary() {
        if (eat('+')) return parseUnary();
        if (eat('-')) return -parseUnary();
        return parsePower();
    }

    double parsePower() {
        double value = parsePrimary();
        if (eat('^')) value = std::pow(value, parseUnary());
        if (!std::isfinite(value)) throw std::runtime_error("Math error");
        return value;
    }

    double parsePrimary() {
        skipSpaces();
        if (eat('(')) {
            const double value = parseExpression();
            require(')');
            return applyPercent(value);
        }

        if (pos_ < input_.size() &&
            (std::isdigit(static_cast<unsigned char>(input_[pos_])) || input_[pos_] == '.')) {
            const char* start = input_.c_str() + pos_;
            char* end = nullptr;
            const double value = std::strtod(start, &end);
            if (end == start) throw std::runtime_error("Invalid number");
            pos_ = static_cast<size_t>(end - input_.c_str());
            return applyPercent(value);
        }

        if (pos_ < input_.size() && std::isalpha(static_cast<unsigned char>(input_[pos_]))) {
            const size_t start = pos_;
            while (pos_ < input_.size() && std::isalpha(static_cast<unsigned char>(input_[pos_]))) ++pos_;
            std::string name = input_.substr(start, pos_ - start);
            std::transform(name.begin(), name.end(), name.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

            if (name == "pi") return 3.14159265358979323846;
            if (name == "e") return 2.71828182845904523536;

            require('(');
            const double argument = parseExpression();
            require(')');

            if (name == "sin") return std::sin(argument);
            if (name == "cos") return std::cos(argument);
            if (name == "tan") return std::tan(argument);
            if (name == "sqrt") {
                if (argument < 0) throw std::runtime_error("Invalid square root");
                return std::sqrt(argument);
            }
            if (name == "ln") {
                if (argument <= 0) throw std::runtime_error("Invalid logarithm");
                return std::log(argument);
            }
            if (name == "log") {
                if (argument <= 0) throw std::runtime_error("Invalid logarithm");
                return std::log10(argument);
            }
            throw std::runtime_error("Unknown function");
        }

        throw std::runtime_error("Expected a number");
    }

    double applyPercent(double value) {
        if (eat('%')) value /= 100.0;
        return value;
    }
};

void createButtons() {
    g_buttons = {
        {L"sin", "sin", 1}, {L"cos", "cos", 1}, {L"tan", "tan", 1}, {L"√", "sqrt", 1},
        {L"x²", "square", 1}, {L"1/x", "inverse", 1}, {L"ln", "ln", 1}, {L"log", "log", 1},
        {L"π", "pi", 1}, {L"(", "open", 1}, {L")", "close", 1}, {L"^", "power", 2},
        {L"%", "percent", 2}, {L"CE", "ce", 3}, {L"C", "clear", 3}, {L"⌫", "backspace", 3},
        {L"7", "7", 0}, {L"8", "8", 0}, {L"9", "9", 0}, {L"÷", "divide", 2},
        {L"4", "4", 0}, {L"5", "5", 0}, {L"6", "6", 0}, {L"×", "multiply", 2},
        {L"1", "1", 0}, {L"2", "2", 0}, {L"3", "3", 0}, {L"−", "subtract", 2},
        {L"±", "sign", 2}, {L"0", "0", 0}, {L".", "dot", 0}, {L"+", "add", 2}
    };
}

void layoutButtons(int width, int height) {
    const int contentWidth = std::max(100, width - kMargin * 2);
    const int gridTop = 198;
    const int equalHeight = 54;
    const int equalTop = height - 78;
    const int gridBottom = equalTop - 12;
    const int gridHeight = std::max(120, gridBottom - gridTop);
    const int cellWidth = (contentWidth - kGridGap * (kColumns - 1)) / kColumns;
    const int cellHeight = (gridHeight - kGridGap * (kRows - 1)) / kRows;

    for (size_t i = 0; i < g_buttons.size(); ++i) {
        const int row = static_cast<int>(i) / kColumns;
        const int col = static_cast<int>(i) % kColumns;
        const int left = kMargin + col * (cellWidth + kGridGap);
        const int top = gridTop + row * (cellHeight + kGridGap);
        g_buttons[i].rect = {left, top, left + cellWidth, top + cellHeight};
    }

    (void)equalHeight;
}

int buttonAt(int x, int y) {
    for (size_t i = 0; i < g_buttons.size(); ++i) {
        const RECT& r = g_buttons[i].rect;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return static_cast<int>(i);
    }
    return -1;
}

void appendText(const std::string& text, bool startsNewNumber = false) {
    if (g_justEvaluated && startsNewNumber) {
        g_expression.clear();
    } else if (g_justEvaluated && g_hasError) {
        g_expression.clear();
    }
    g_justEvaluated = false;
    g_hasError = false;
    g_result.clear();
    g_expression += text;
}

void clearEntry() {
    if (g_justEvaluated) {
        g_expression.clear();
    } else if (!g_expression.empty()) {
        size_t end = g_expression.size();
        if (g_expression[end - 1] == ')') {
            int depth = 0;
            size_t start = end;
            do {
                --start;
                if (g_expression[start] == ')') ++depth;
                else if (g_expression[start] == '(') --depth;
            } while (start > 0 && depth > 0);
            if (depth == 0) {
                while (start > 0 && std::isalpha(static_cast<unsigned char>(g_expression[start - 1]))) --start;
                g_expression.erase(start);
            } else {
                g_expression.pop_back();
            }
        } else {
            while (!g_expression.empty()) {
                const char c = g_expression.back();
                if (!std::isdigit(static_cast<unsigned char>(c)) && c != '.' &&
                    !std::isalpha(static_cast<unsigned char>(c))) break;
                g_expression.pop_back();
            }
        }
    }
    g_justEvaluated = false;
    g_hasError = false;
    g_result.clear();
}

void backspace() {
    if (g_justEvaluated || g_hasError) {
        g_expression.clear();
        g_justEvaluated = false;
        g_hasError = false;
        g_result.clear();
        return;
    }
    if (!g_expression.empty()) g_expression.pop_back();
}

void applyFunction(const std::string& function) {
    if (g_justEvaluated && !g_hasError) g_justEvaluated = false;
    g_hasError = false;
    g_result.clear();
    if (g_expression.empty()) g_expression = function + "(";
    else g_expression = function + "(" + g_expression + ")";
}

void processAction(const std::string& action) {
    if (action.size() == 1 && action[0] >= '0' && action[0] <= '9') {
        appendText(action, true);
    } else if (action == "dot") {
        appendText(".", true);
    } else if (action == "add") {
        appendText("+");
    } else if (action == "subtract") {
        appendText("-");
    } else if (action == "multiply") {
        appendText("*");
    } else if (action == "divide") {
        appendText("/");
    } else if (action == "power") {
        appendText("^");
    } else if (action == "open") {
        appendText("(");
    } else if (action == "close") {
        appendText(")");
    } else if (action == "percent") {
        appendText("%");
    } else if (action == "pi") {
        appendText("pi", true);
    } else if (action == "sin" || action == "cos" || action == "tan" ||
               action == "sqrt" || action == "ln" || action == "log") {
        applyFunction(action);
    } else if (action == "square") {
        appendText("^2");
    } else if (action == "inverse") {
        if (g_justEvaluated) g_justEvaluated = false;
        g_hasError = false;
        g_result.clear();
        g_expression = "1/(" + g_expression + ")";
    } else if (action == "sign") {
        if (g_justEvaluated) g_justEvaluated = false;
        g_hasError = false;
        g_result.clear();
        if (g_expression.empty()) g_expression = "-";
        else g_expression += "*(-1)";
    } else if (action == "ce") {
        clearEntry();
    } else if (action == "clear") {
        g_expression.clear();
        g_lastExpression.clear();
        g_result.clear();
        g_justEvaluated = false;
        g_hasError = false;
    } else if (action == "backspace") {
        backspace();
    } else if (action == "equals") {
        if (!g_expression.empty()) {
            try {
                const double value = ExpressionParser(g_expression).evaluate();
                g_lastExpression = g_expression;
                g_result = formatNumber(value);
                g_expression = g_result;
                g_justEvaluated = true;
                g_hasError = false;
            } catch (...) {
                g_result = "Math error";
                g_lastExpression = g_expression;
                g_justEvaluated = true;
                g_hasError = true;
            }
        }
    }
    InvalidateRect(g_window, nullptr, FALSE);
}

void drawButton(HDC dc, const Button& button, bool hovered, bool pressed) {
    RECT r = button.rect;
    if (pressed) OffsetRect(&r, 0, 2);

    COLORREF base = rgb(39, 52, 74);
    COLORREF border = rgb(62, 80, 108);
    COLORREF text = rgb(234, 241, 252);

    if (button.style == 1) {
        base = rgb(36, 48, 74);
        border = rgb(69, 88, 133);
        text = rgb(158, 190, 255);
    } else if (button.style == 2) {
        base = rgb(39, 53, 78);
        border = rgb(77, 105, 145);
        text = rgb(110, 224, 237);
    } else if (button.style == 3) {
        base = rgb(48, 50, 68);
        border = rgb(83, 86, 112);
        text = rgb(255, 174, 185);
    }

    if (hovered) {
        base = blend(base, rgb(101, 132, 173), 22);
        border = rgb(111, 159, 201);
    }
    if (pressed) {
        base = blend(base, rgb(5, 10, 19), 25);
    }

    RECT shadow = button.rect;
    OffsetRect(&shadow, 0, 4);
    roundRect(dc, shadow, rgb(5, 9, 16), rgb(5, 9, 16), 10);
    roundRect(dc, r, base, border, 10);

    HPEN highlight = CreatePen(PS_SOLID, 1, pressed ? blend(base, rgb(0, 0, 0), 35) : blend(base, rgb(255, 255, 255), 22));
    HGDIOBJ oldPen = SelectObject(dc, highlight);
    MoveToEx(dc, r.left + 11, r.top + 2, nullptr);
    LineTo(dc, r.right - 11, r.top + 2);
    SelectObject(dc, oldPen);
    DeleteObject(highlight);

    RECT textRect = r;
    drawText(dc, button.label, textRect, g_fontButton, text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void drawEqualsButton(HDC dc, int width, int height, bool hovered, bool pressed) {
    RECT r{kMargin, height - 76, width - kMargin, height - 22};
    RECT shadow = r;
    OffsetRect(&shadow, 0, 4);
    roundRect(dc, shadow, rgb(3, 12, 20), rgb(3, 12, 20), 13);

    COLORREF base = hovered ? rgb(34, 178, 190) : rgb(22, 145, 165);
    if (pressed) base = rgb(13, 105, 128);
    roundRect(dc, r, base, rgb(83, 221, 225), 13);

    HPEN glow = CreatePen(PS_SOLID, 1, blend(base, rgb(255, 255, 255), 42));
    HGDIOBJ oldPen = SelectObject(dc, glow);
    MoveToEx(dc, r.left + 14, r.top + 2, nullptr);
    LineTo(dc, r.right - 14, r.top + 2);
    SelectObject(dc, oldPen);
    DeleteObject(glow);

    drawText(dc, L"=", r, g_fontButton, rgb(245, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void drawSphere(HDC dc, int x, int y) {
    HBRUSH outer = CreateSolidBrush(rgb(17, 153, 176));
    HBRUSH inner = CreateSolidBrush(rgb(48, 216, 224));
    HBRUSH shine = CreateSolidBrush(rgb(195, 255, 255));
    HPEN noPen = CreatePen(PS_NULL, 0, 0);
    HGDIOBJ oldPen = SelectObject(dc, noPen);
    HGDIOBJ oldBrush = SelectObject(dc, outer);
    Ellipse(dc, x, y, x + 34, y + 34);
    SelectObject(dc, inner);
    Ellipse(dc, x + 4, y + 4, x + 28, y + 29);
    SelectObject(dc, shine);
    Ellipse(dc, x + 7, y + 6, x + 15, y + 12);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(outer);
    DeleteObject(inner);
    DeleteObject(shine);
    DeleteObject(noPen);
}

void paintScene(HDC dc, int width, int height) {
    RECT whole{0, 0, width, height};
    fillRect(dc, whole, rgb(12, 18, 29));

    // Subtle ambient panels and the outer calculator chassis.
    RECT chassis{9, 9, width - 9, height - 9};
    roundRect(dc, chassis, rgb(17, 25, 39), rgb(38, 52, 75), 22);

    drawSphere(dc, 24, 20);
    RECT titleRect{68, 18, width - 22, 46};
    drawText(dc, L"ORBIT 3D CALCULATOR", titleRect, g_fontTitle, rgb(238, 246, 255));
    RECT subtitleRect{69, 44, width - 20, 62};
    drawText(dc, L"PRECISION • SCIENTIFIC • OFFLINE", subtitleRect, g_fontSubtitle, rgb(112, 137, 168));

    RECT displayShadow{21, 73, width - 21, 187};
    OffsetRect(&displayShadow, 0, 4);
    roundRect(dc, displayShadow, rgb(5, 9, 16), rgb(5, 9, 16), 16);
    RECT display{21, 69, width - 21, 183};
    roundRect(dc, display, rgb(7, 13, 23), rgb(43, 61, 86), 16);

    RECT topLine{39, 82, width - 39, 108};
    std::wstring topText = L"READY";
    if (g_justEvaluated && !g_lastExpression.empty()) topText = widenAscii(g_lastExpression + " =");
    else if (!g_expression.empty()) topText = widenAscii(g_expression);
    drawText(dc, topText, topLine, g_fontSmall, rgb(118, 148, 181), DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT resultLine{36, 111, width - 37, 168};
    std::wstring resultText = L"0";
    if (g_hasError) resultText = L"Math error";
    else if (g_justEvaluated && !g_result.empty()) resultText = widenAscii(g_result);
    else if (!g_expression.empty()) resultText = widenAscii(g_expression);
    drawText(dc, resultText, resultLine, g_fontDisplay,
             g_hasError ? rgb(255, 126, 143) : rgb(240, 248, 255),
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT status{25, height - 19, width - 25, height - 8};
    drawText(dc, L"ENTER  =  CALCULATE     •     ESC  =  CLEAR",
             status, g_fontSubtitle, rgb(89, 111, 140), DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    for (size_t i = 0; i < g_buttons.size(); ++i) {
        drawButton(dc, g_buttons[i], static_cast<int>(i) == g_hovered,
                   static_cast<int>(i) == g_pressed);
    }
    drawEqualsButton(dc, width, height, g_hovered == static_cast<int>(g_buttons.size()),
                     g_pressed == static_cast<int>(g_buttons.size()));
}

void resizeFonts(int dpi = 96) {
    auto px = [dpi](int value) { return -MulDiv(value, dpi, 96); };
    if (g_fontTitle) DeleteObject(g_fontTitle);
    if (g_fontSubtitle) DeleteObject(g_fontSubtitle);
    if (g_fontDisplay) DeleteObject(g_fontDisplay);
    if (g_fontSmall) DeleteObject(g_fontSmall);
    if (g_fontButton) DeleteObject(g_fontButton);

    g_fontTitle = CreateFontW(px(17), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontSubtitle = CreateFontW(px(8), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontDisplay = CreateFontW(px(30), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontSmall = CreateFontW(px(10), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fontButton = CreateFontW(px(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

void handleCharacter(wchar_t c) {
    if (c >= L'0' && c <= L'9') processAction(std::string(1, static_cast<char>(c)));
    else if (c == L'.') processAction("dot");
    else if (c == L'+') processAction("add");
    else if (c == L'-') processAction("subtract");
    else if (c == L'*' || c == L'x' || c == L'X') processAction("multiply");
    else if (c == L'/') processAction("divide");
    else if (c == L'^') processAction("power");
    else if (c == L'(') processAction("open");
    else if (c == L')') processAction("close");
    else if (c == L'%') processAction("percent");
    else if (c == L'\b') processAction("backspace");
    else if (c == L'\r' || c == L'\n') processAction("equals");
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: {
        RECT client{};
        GetClientRect(hwnd, &client);
        layoutButtons(client.right, client.bottom);
        return 0;
    }
    case WM_SIZE: {
        layoutButtons(LOWORD(lParam), HIWORD(lParam));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize.x = 420;
        info->ptMinTrackSize.y = 670;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC target = BeginPaint(hwnd, &ps);
        RECT client{};
        GetClientRect(hwnd, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        HDC buffer = CreateCompatibleDC(target);
        HBITMAP bitmap = CreateCompatibleBitmap(target, width, height);
        HGDIOBJ oldBitmap = SelectObject(buffer, bitmap);
        paintScene(buffer, width, height);
        BitBlt(target, 0, 0, width, height, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(buffer);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_trackingMouse) {
            TRACKMOUSEEVENT event{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&event);
            g_trackingMouse = true;
        }
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        const int next = buttonAt(x, y);
        RECT client{};
        GetClientRect(hwnd, &client);
        const bool overEquals = y >= client.bottom - 76 && y < client.bottom - 22 &&
                                x >= kMargin && x < client.right - kMargin;
        const int actual = overEquals ? static_cast<int>(g_buttons.size()) : next;
        if (actual != g_hovered) {
            g_hovered = actual;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_trackingMouse = false;
        g_hovered = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        g_pressed = buttonAt(x, y);
        RECT client{};
        GetClientRect(hwnd, &client);
        if (y >= client.bottom - 76 && y < client.bottom - 22 &&
            x >= kMargin && x < client.right - kMargin) {
            g_pressed = static_cast<int>(g_buttons.size());
        }
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        const int released = buttonAt(x, y);
        RECT client{};
        GetClientRect(hwnd, &client);
        int clicked = released;
        if (y >= client.bottom - 76 && y < client.bottom - 22 &&
            x >= kMargin && x < client.right - kMargin) {
            clicked = static_cast<int>(g_buttons.size());
        }
        if (clicked == g_pressed) {
            if (clicked == static_cast<int>(g_buttons.size())) processAction("equals");
            else if (clicked >= 0 && clicked < static_cast<int>(g_buttons.size()))
                processAction(g_buttons[static_cast<size_t>(clicked)].action);
        }
        g_pressed = -1;
        ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            processAction("clear");
            return 0;
        }
        if (wParam == VK_RETURN || wParam == VK_SEPARATOR) {
            processAction("equals");
            return 0;
        }
        if (wParam == VK_BACK) {
            processAction("backspace");
            return 0;
        }
        if (wParam == VK_DELETE) {
            processAction("clear");
            return 0;
        }
        break;
    case WM_CHAR:
        handleCharacter(static_cast<wchar_t>(wParam));
        return 0;
    case WM_DPICHANGED: {
        const UINT dpi = HIWORD(wParam);
        resizeFonts(dpi);
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        if (g_fontTitle) DeleteObject(g_fontTitle);
        if (g_fontSubtitle) DeleteObject(g_fontSubtitle);
        if (g_fontDisplay) DeleteObject(g_fontDisplay);
        if (g_fontSmall) DeleteObject(g_fontSmall);
        if (g_fontButton) DeleteObject(g_fontButton);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::setlocale(LC_NUMERIC, "C");

    createButtons();
    resizeFonts();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"Orbit3DCalculatorWindow";
    if (!RegisterClassExW(&wc)) return 1;

    RECT desired{0, 0, 480, 740};
    AdjustWindowRect(&desired, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"Orbit 3D Calculator",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        desired.right - desired.left, desired.bottom - desired.top,
        nullptr, nullptr, instance, nullptr
    );
    if (!hwnd) return 1;
    g_window = hwnd;

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
