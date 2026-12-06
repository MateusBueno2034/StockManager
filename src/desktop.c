#include "desktop.h"
#include <shellapi.h>
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>

static const wchar_t *const pages[] = {
    L"Dashboard", L"Produtos", L"Movimentações", L"Relatórios", L"Backups"
};

static const wchar_t *const subtitles[] = {
    L"Acompanhe os saldos e o valor do seu estoque.",
    L"Consulte, cadastre e atualize os produtos do catálogo.",
    L"Registre alterações de saldo e consulte o histórico.",
    L"Consulte os dados do estoque e exporte em CSV.",
    L"Crie ou restaure uma cópia local dos seus dados."
};

int px(const Desktop *ui, int value)
{
    return MulDiv(value, ui->dpi, 96);
}

bool to_utf8(const wchar_t *value, char *output, size_t capacity)
{
    return capacity <= INT32_MAX &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, output,
                            (int)capacity, NULL, NULL) != 0;
}

void to_wide(const char *value, wchar_t *output, int capacity)
{
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, output, capacity))
        output[0] = L'\0';
}

void money_wide(uint64_t cents, wchar_t output[48])
{
    char text[48];
    format_money(cents, text, sizeof text);
    to_wide(text, output, 48);
}

void desktop_alert(Desktop *ui, const wchar_t *message, UINT icon)
{
    MessageBoxW(GetLastActivePopup(ui->window), message, L"StockManager", MB_OK | icon);
}

bool desktop_confirm(Desktop *ui, const wchar_t *message)
{
    return MessageBoxW(ui->window, message, L"StockManager",
                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
}

static HFONT font(const Desktop *ui, int size, int weight)
{
    return CreateFontW(-px(ui, size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, L"Segoe UI");
}

HWND desktop_control(Desktop *ui, DWORD extended, const wchar_t *class_name,
                     const wchar_t *label, DWORD style, int id)
{
    HWND control = CreateWindowExW(extended, class_name, label, WS_CHILD | style, 0, 0, 0, 0,
                                   ui->window, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)ui->regular, FALSE);
    return control;
}

void desktop_place(const Desktop *ui, HWND control, int x, int y, int w, int h)
{
    SetWindowPos(control, NULL, px(ui, x), px(ui, y), px(ui, w), px(ui, h),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

static void text_at(HDC dc, HFONT font_handle, COLORREF color, const wchar_t *text, RECT box, UINT flags)
{
    HGDIOBJ previous = SelectObject(dc, font_handle);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text, -1, &box, flags | DT_NOPREFIX);
    SelectObject(dc, previous);
}

static RECT box(const Desktop *ui, int left, int top, int right, int bottom)
{
    return (RECT){px(ui, left), px(ui, top), px(ui, right), px(ui, bottom)};
}

static void fill(HDC dc, const RECT *area, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) return;
    FillRect(dc, area, brush);
    DeleteObject(brush);
}

static void card(HDC dc, const Desktop *ui, int x, int y, int width,
                 const wchar_t *label, const wchar_t *value, COLORREF accent)
{
    RECT boundary = box(ui, x, y, x + width, y + 116);
    fill(dc, &boundary, RGB(218, 226, 235));
    InflateRect(&boundary, -px(ui, 1), -px(ui, 1));
    FillRect(dc, &boundary, ui->white);
    RECT bar = box(ui, x + 1, y + 1, x + 5, y + 115);
    fill(dc, &bar, accent);
    text_at(dc, ui->small, COLOR_MUTED, label, box(ui, x + 19, y + 20, x + width - 10, y + 48),
            DT_SINGLELINE | DT_END_ELLIPSIS);
    text_at(dc, ui->metric, COLOR_INK, value, box(ui, x + 19, y + 54, x + width - 12, y + 105),
            DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void paint_dashboard(Desktop *ui, HDC dc, int width)
{
    Dashboard totals = dashboard(&ui->stock);
    wchar_t values[6][48];
    swprintf(values[0], 48, L"%zu", totals.active);
    swprintf(values[1], 48, L"%llu", (unsigned long long)totals.units);
    swprintf(values[2], 48, L"%zu", totals.low);
    swprintf(values[3], 48, L"%zu", totals.empty);
    money_wide(totals.cost, values[4]);
    money_wide(totals.sale, values[5]);
    int card_width = (width - 222 - 30 - 16) / 2;
    card(dc, ui, 222, 122, card_width, L"Produtos ativos", values[0], COLOR_ACCENT);
    card(dc, ui, 238 + card_width, 122, card_width, L"Unidades em estoque", values[1], COLOR_ACCENT);
    card(dc, ui, 222, 254, card_width, L"No limite ou abaixo do mínimo", values[2], RGB(181, 109, 33));
    card(dc, ui, 238 + card_width, 254, card_width, L"Produtos sem estoque", values[3], RGB(170, 65, 80));
    card(dc, ui, 222, 386, card_width, L"Valor total de custo", values[4], RGB(58, 101, 170));
    card(dc, ui, 238 + card_width, 386, card_width, L"Valor potencial de venda", values[5], COLOR_ACCENT);
}

static void paint_window(Desktop *ui, HDC dc, const RECT *clip)
{
    RECT client;
    GetClientRect(ui->window, &client);
    int width = MulDiv(client.right, 96, ui->dpi);
    FillRect(dc, clip, ui->background);
    RECT sidebar = {0, 0, px(ui, 190), client.bottom};
    fill(dc, &sidebar, COLOR_NAV);
    HICON logo = (HICON)SendMessageW(ui->window, WM_GETICON, ICON_SMALL, 0);
    if (logo) DrawIconEx(dc, px(ui, 18), px(ui, 23), logo, px(ui, 34), px(ui, 34), 0, NULL, DI_NORMAL);
    text_at(dc, ui->subheading, RGB(246, 249, 255), L"StockManager",
            box(ui, 59, 26, 185, 51), DT_SINGLELINE);
    text_at(dc, ui->small, RGB(157, 176, 200), L"Versão 0.1.0",
            (RECT){px(ui, 22), client.bottom - px(ui, 43), px(ui, 180), client.bottom - px(ui, 15)},
            DT_SINGLELINE);
    text_at(dc, ui->heading, COLOR_INK, pages[ui->page],
            box(ui, 222, 26, width - 28, 70), DT_SINGLELINE | DT_END_ELLIPSIS);
    text_at(dc, ui->regular, COLOR_MUTED, subtitles[ui->page],
            box(ui, 222, 77, width - 28, 108), DT_SINGLELINE | DT_END_ELLIPSIS);
    if (ui->page == PAGE_DASHBOARD) paint_dashboard(ui, dc, width);
    if (ui->page == PAGE_BACKUPS) {
        int card_right = width - 30;
        RECT panel = box(ui, 222, 122, card_right, 325);
        FillRect(dc, &panel, ui->white);
        text_at(dc, ui->subheading, COLOR_INK, L"Cópia de segurança",
                box(ui, 244, 139, card_right - 20, 169), DT_SINGLELINE);
        text_at(dc, ui->regular, COLOR_MUTED,
                L"A cópia contém os produtos e todo o histórico no momento em que é criada.",
                box(ui, 244, 179, card_right - 20, 207), DT_SINGLELINE | DT_END_ELLIPSIS);
        text_at(dc, ui->regular, COLOR_MUTED,
                L"A restauração substitui os dados atuais pelo conteúdo da cópia.",
                box(ui, 244, 207, card_right - 20, 237), DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

static void paint_button(Desktop *ui, DRAWITEMSTRUCT *item)
{
    int id = (int)item->CtlID;
    bool navigation = id >= ID_NAV && id < ID_NAV + PAGE_COUNT;
    bool active = navigation && id - ID_NAV == ui->page;
    bool primary = id == ID_NEW || id == ID_ENTRY || id == ID_EXPORT || id == ID_BACKUP;
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    COLORREF background = navigation ? (active ? RGB(37, 61, 82) : COLOR_NAV) :
        (primary ? COLOR_ACCENT : RGB(255, 255, 255));
    if (pressed) background = navigation ? RGB(45, 72, 97) : RGB(214, 231, 229);
    fill(item->hDC, &item->rcItem, background);
    RECT label = item->rcItem;
    if (navigation) {
        if (active) {
            RECT marker = label;
            marker.right = marker.left + px(ui, 3);
            fill(item->hDC, &marker, RGB(79, 218, 181));
        }
        label.left += px(ui, 15);
    } else if (!primary && !pressed) {
        HBRUSH border = CreateSolidBrush(RGB(204, 216, 228));
        if (border) {
            FrameRect(item->hDC, &item->rcItem, border);
            DeleteObject(border);
        }
    }
    wchar_t title[80];
    GetWindowTextW(item->hwndItem, title, 80);
    COLORREF foreground = navigation || (primary && !pressed) ? RGB(245, 250, 255) : COLOR_INK;
    if (item->itemState & ODS_DISABLED) foreground = COLOR_MUTED;
    text_at(item->hDC, ui->regular, foreground, title, label,
            DT_SINGLELINE | DT_VCENTER | (navigation ? DT_LEFT : DT_CENTER));
    if (item->itemState & ODS_FOCUS) {
        RECT focus = item->rcItem;
        InflateRect(&focus, -px(ui, 4), -px(ui, 4));
        DrawFocusRect(item->hDC, &focus);
    }
}

static LRESULT CALLBACK desktop_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Desktop *ui = (Desktop *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        const CREATESTRUCTW *creation = (const CREATESTRUCTW *)lparam;
        ui = creation->lpCreateParams;
        ui->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)ui);
    }
    if (!ui) return DefWindowProcW(window, message, wparam, lparam);
    switch (message) {
    case WM_CREATE:
        ui->regular = font(ui, 15, FW_NORMAL);
        ui->small = font(ui, 14, FW_NORMAL);
        ui->heading = font(ui, 34, FW_SEMIBOLD);
        ui->subheading = font(ui, 17, FW_SEMIBOLD);
        ui->metric = font(ui, 26, FW_SEMIBOLD);
        ui->background = CreateSolidBrush(COLOR_BG);
        ui->white = CreateSolidBrush(RGB(255, 255, 255));
        for (int i = 0; i < PAGE_COUNT; ++i)
            ui->nav[i] = desktop_control(ui, 0, L"BUTTON", pages[i],
                WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, ID_NAV + i);
        desktop_views_create(ui);
        return 0;
    case WM_SIZE:
        if (ui->table && wparam != SIZE_MINIMIZED) desktop_layout(ui);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize = (POINT){px(ui, 900), px(ui, 590)};
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        paint_window(ui, dc, &paint.rcPaint);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        paint_button(ui, (DRAWITEMSTRUCT *)lparam);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wparam;
        SetTextColor(dc, COLOR_MUTED);
        SetBkColor(dc, COLOR_BG);
        return (LRESULT)ui->background;
    }
    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id >= ID_NAV && id < ID_NAV + PAGE_COUNT) {
            ui->page = id - ID_NAV;
            desktop_refresh(ui);
            desktop_layout(ui);
            for (int i = 0; i < PAGE_COUNT; ++i) InvalidateRect(ui->nav[i], NULL, TRUE);
        } else desktop_action(ui, id, HIWORD(wparam));
        return 0;
    }
    case WM_NOTIFY:
        return desktop_notify(ui, (NMHDR *)lparam);
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

static int open_stock(Desktop *ui, const char *directory)
{
    if (!storage_open(&ui->storage, directory)) return 0;
    int status = storage_read(&ui->storage, "stock.bin", &ui->stock);
    if (status == 0) {
        ui->stock.next_product = ui->stock.next_movement = 1;
        status = storage_write(&ui->storage, "stock.bin", &ui->stock) ? 1 : -1;
    }
    if (status != 1) platform_unlock(&ui->storage);
    return status;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command, int show)
{
    (void)previous;
    (void)command;
    char directory[PATH_SIZE];
    int count = 0;
    wchar_t **arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments) return EXIT_FAILURE;
    bool version = count == 2 && wcscmp(arguments[1], L"--versao") == 0;
    bool usable = count == 1 ? default_directory(directory) :
        count == 3 && wcscmp(arguments[1], L"--dados") == 0 &&
        to_utf8(arguments[2], directory, sizeof directory);
    LocalFree(arguments);
    if (version) {
        MessageBoxW(NULL, L"StockManager 0.1.0", L"Sobre o StockManager", MB_ICONINFORMATION);
        return EXIT_SUCCESS;
    }
    if (!usable) {
        MessageBoxW(NULL, L"Diretório indisponível ou argumentos inválidos.\n"
                    L"Uso: StockManager [--dados DIRETÓRIO | --versao]",
                    L"StockManager", MB_ICONERROR);
        return EXIT_FAILURE;
    }
    Desktop ui = {.sort_field = FIELD_NAME, .search_field = FIELD_NAME, .report_type = INVENTORY};
    int status = open_stock(&ui, directory);
    if (status != 1) {
        MessageBoxW(NULL, status == 0
            ? L"Não foi possível acessar o diretório. Verifique as permissões e se já existe uma sessão aberta."
            : L"Falha ao abrir ou inicializar stock.bin. Consulte a recuperação no README.",
            L"StockManager", MB_ICONERROR);
        stock_free(&ui.stock);
        return EXIT_FAILURE;
    }

    INITCOMMONCONTROLSEX controls = {sizeof controls, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    HDC screen = GetDC(NULL);
    ui.dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    if (ui.dpi <= 0) ui.dpi = 96;
    HICON icon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(STOCK_ICON), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON small = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(STOCK_ICON), IMAGE_ICON,
                                    px(&ui, 32), px(&ui, 32), LR_SHARED);
    WNDCLASSEXW window_class = {
        .cbSize = sizeof window_class, .lpfnWndProc = desktop_proc, .hInstance = instance,
        .hIcon = icon, .hIconSm = small, .hCursor = LoadCursorW(NULL, IDC_ARROW),
        .lpszClassName = STOCK_WINDOW
    };
    RECT work = {0, 0, px(&ui, 1120), px(&ui, 690)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int width = min(px(&ui, 1120), work.right - work.left);
    int height = min(px(&ui, 660), work.bottom - work.top);
    HWND window = RegisterClassExW(&window_class)
        ? CreateWindowExW(0, STOCK_WINDOW, L"StockManager", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                          work.left + (work.right - work.left - width) / 2,
                          work.top + (work.bottom - work.top - height) / 2,
                          width, height, NULL, NULL, instance, &ui)
        : NULL;

    int result = EXIT_FAILURE;
    if (window) {
        SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)icon);
        SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)small);
        ShowWindow(window, show);
        desktop_layout(&ui);
        MSG message;
        BOOL next;
        while ((next = GetMessageW(&message, NULL, 0, 0)) > 0) {
            if (!IsDialogMessageW(window, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        if (next == 0) result = (int)message.wParam;
        if (IsWindow(window)) DestroyWindow(window);
    } else {
        MessageBoxW(NULL, L"Não foi possível iniciar a interface.", L"StockManager", MB_ICONERROR);
    }
    DeleteObject(ui.regular);
    DeleteObject(ui.small);
    DeleteObject(ui.heading);
    DeleteObject(ui.subheading);
    DeleteObject(ui.metric);
    DeleteObject(ui.background);
    DeleteObject(ui.white);
    free(ui.products);
    free(ui.movements);
    stock_free(&ui.stock);
    platform_unlock(&ui.storage);
    return result;
}
