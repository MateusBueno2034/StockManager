#include "desktop.h"
#include <stdlib.h>
#include <wchar.h>

static HWND button(Desktop *ui, const wchar_t *label, int id)
{
    return desktop_control(ui, 0, L"BUTTON", label, BS_OWNERDRAW | WS_TABSTOP, id);
}

static HWND dropdown(Desktop *ui, const wchar_t *const *labels, size_t count, int id)
{
    HWND control = desktop_control(ui, 0, WC_COMBOBOXW, L"",
                                    CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, id);
    for (size_t i = 0; i < count; ++i)
        SendMessageW(control, CB_ADDSTRING, 0, (LPARAM)labels[i]);
    SendMessageW(control, CB_SETCURSEL, 0, 0);
    return control;
}

void desktop_views_create(Desktop *ui)
{
    static const wchar_t *const sorting[] = {L"Ordenar por nome", L"Ordenar por quantidade",
                                             L"Ordenar por preço de venda", L"Ordenar por categoria"};
    static const wchar_t *const reports[] = {L"Estoque completo", L"Estoque baixo", L"Sem estoque",
                                            L"Produtos por categoria", L"Valor financeiro",
                                            L"Histórico de movimentações"};
    ui->new_item = button(ui, L"Novo produto", ID_NEW);
    ui->view = button(ui, L"Consultar", ID_VIEW);
    ui->edit = button(ui, L"Editar", ID_EDIT);
    ui->disable = button(ui, L"Desativar", ID_DISABLE);
    ui->search = button(ui, L"Pesquisar", ID_SEARCH);
    ui->sort = dropdown(ui, sorting, sizeof sorting / sizeof *sorting, ID_SORT);
    ui->entry = button(ui, L"Nova entrada", ID_ENTRY);
    ui->exit = button(ui, L"Nova saída", ID_EXIT);
    ui->adjust = button(ui, L"Ajustar saldo", ID_ADJUST);
    ui->filter = button(ui, L"Filtrar", ID_FILTER);
    ui->clear = button(ui, L"Limpar filtro", ID_CLEAR);
    ui->report = dropdown(ui, reports, sizeof reports / sizeof *reports, ID_REPORT);
    ui->export_csv = button(ui, L"Exportar CSV", ID_EXPORT);
    ui->backup = button(ui, L"Criar backup", ID_BACKUP);
    ui->restore = button(ui, L"Restaurar backup", ID_RESTORE);
    ui->footer = desktop_control(ui, 0, L"STATIC", L"", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS, 0);
    ui->table = desktop_control(ui, WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
        ID_TABLE);
    ListView_SetExtendedListViewStyle(ui->table, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    ListView_SetBkColor(ui->table, RGB(255, 255, 255));
    ListView_SetTextBkColor(ui->table, CLR_NONE);
    ListView_SetTextColor(ui->table, COLOR_INK);
}

static bool show_history(const Desktop *ui)
{
    return ui->page == PAGE_MOVEMENTS || (ui->page == PAGE_REPORTS && ui->report_type == HISTORY);
}

static bool show_financial(const Desktop *ui)
{
    return ui->page == PAGE_REPORTS && ui->report_type == FINANCIAL;
}

static bool has_table(const Desktop *ui)
{
    return ui->page == PAGE_PRODUCTS || ui->page == PAGE_MOVEMENTS || ui->page == PAGE_REPORTS;
}

typedef struct {
    const wchar_t *name;
    int minimum, weight;
} Column;

static const Column product_columns[] = {
    {L"ID", 49, 0}, {L"SKU", 81, 1}, {L"Nome", 119, 3}, {L"Categoria", 91, 2},
    {L"Saldo", 55, 0}, {L"Mínimo", 60, 0}, {L"Venda", 84, 1}, {L"Situação", 73, 0}
};

static const Column history_columns[] = {
    {L"ID", 47, 0}, {L"Produto ID", 77, 0}, {L"Tipo", 65, 0}, {L"Qtd.", 47, 0},
    {L"Antes", 55, 0}, {L"Depois", 56, 0}, {L"Data e horário", 157, 1}, {L"Observação", 108, 3}
};

static const Column financial_columns[] = {
    {L"ID", 49, 0}, {L"SKU", 80, 1}, {L"Nome", 120, 3}, {L"Categoria", 90, 2},
    {L"Saldo", 55, 0}, {L"Custo total", 109, 1}, {L"Venda total", 109, 1}
};

static void set_columns(Desktop *ui, bool rebuild)
{
    const Column *columns = product_columns;
    int count = (int)(sizeof product_columns / sizeof *product_columns);
    if (show_history(ui)) columns = history_columns;
    else if (show_financial(ui)) {
        columns = financial_columns;
        count = (int)(sizeof financial_columns / sizeof *financial_columns);
    }
    RECT table;
    GetClientRect(ui->table, &table);
    int minimum = 0, weight = 0;
    for (int i = 0; i < count; ++i) {
        minimum += columns[i].minimum;
        weight += columns[i].weight;
    }
    int remaining = max(0, table.right - px(ui, minimum) - GetSystemMetrics(SM_CXVSCROLL));
    if (rebuild) while (ListView_DeleteColumn(ui->table, 0)) {}
    for (int i = 0; i < count; ++i) {
        int width = px(ui, columns[i].minimum) + remaining * columns[i].weight / weight;
        if (rebuild) {
            LVCOLUMNW column = {.mask = LVCF_TEXT | LVCF_WIDTH, .cx = width,
                               .pszText = (wchar_t *)columns[i].name};
            ListView_InsertColumn(ui->table, i, &column);
        } else ListView_SetColumnWidth(ui->table, i, width);
    }
}

static void place(Desktop *ui, HWND control, bool visible, int x, int y, int width, int height)
{
    if (visible) desktop_place(ui, control, x, y, width, height);
    ShowWindow(control, visible ? SW_SHOWNA : SW_HIDE);
}

void desktop_layout(Desktop *ui)
{
    RECT client;
    GetClientRect(ui->window, &client);
    int width = MulDiv(client.right, 96, ui->dpi);
    int height = MulDiv(client.bottom, 96, ui->dpi);
    for (int i = 0; i < PAGE_COUNT; ++i)
        desktop_place(ui, ui->nav[i], 14, 91 + i * 48, 162, 41);
    bool products = ui->page == PAGE_PRODUCTS, movements = ui->page == PAGE_MOVEMENTS;
    bool reports = ui->page == PAGE_REPORTS, backups = ui->page == PAGE_BACKUPS;
    int x = 222, y = 122, content = width - x - 30;
    place(ui, ui->new_item, products, x, y, 122, 36);
    place(ui, ui->view, products, x + 132, y, 100, 36);
    place(ui, ui->edit, products, x + 242, y, 77, 36);
    place(ui, ui->disable, products, x + 329, y, 100, 36);
    place(ui, ui->search, products, x, y + 46, 110, 35);
    place(ui, ui->sort, products, x + 244, y + 49, 240, 230);
    place(ui, ui->entry, movements, x, y, 123, 36);
    place(ui, ui->exit, movements, x + 133, y, 112, 36);
    place(ui, ui->adjust, movements, x + 255, y, 125, 36);
    bool report_filter = reports && (ui->report_type == CATEGORY || ui->report_type == HISTORY);
    place(ui, ui->filter, movements || report_filter, movements ? x : x + 277,
          movements ? y + 46 : y, 110, 35);
    place(ui, ui->clear, movements ? (ui->movement_filter.product_id || ui->movement_filter.type ||
          ui->movement_filter.from[0] || ui->movement_filter.until[0]) : products && ui->query[0],
          x + 120, y + 46, 114, 35);
    place(ui, ui->report, reports, x, y + 4, 265, 230);
    place(ui, ui->export_csv, reports, width - 160, y, 130, 36);
    place(ui, ui->backup, backups, x + 22, 257, 130, 37);
    place(ui, ui->restore, backups, x + 164, 257, 150, 37);
    int top = reports ? 178 : 220;
    place(ui, ui->table, has_table(ui), x, top, content, max(100, height - top - 49));
    place(ui, ui->footer, has_table(ui), x, height - 38, content, 26);
    if (has_table(ui)) set_columns(ui, false);
    InvalidateRect(ui->window, NULL, FALSE);
}

static void collect_rows(Desktop *ui)
{
    if (show_history(ui)) {
        size_t capacity = ui->stock.movement_count;
        ui->movements = capacity ? malloc(capacity * sizeof *ui->movements) : NULL;
        if (capacity && !ui->movements) {
            desktop_alert(ui, L"Memória insuficiente para listar as movimentações.", MB_ICONERROR);
            return;
        }
        const MovementFilter *filter = ui->page == PAGE_REPORTS ? &ui->report_filter : &ui->movement_filter;
        for (size_t i = 0; i < capacity; ++i) {
            if (movement_matches(&ui->stock.movements[i], filter)) ui->movements[ui->count++] = i;
        }
    } else {
        size_t capacity = ui->stock.product_count;
        ui->products = capacity ? malloc(capacity * sizeof *ui->products) : NULL;
        if (capacity && !ui->products) {
            desktop_alert(ui, L"Memória insuficiente para listar os produtos.", MB_ICONERROR);
            return;
        }
        Report report = ui->page == PAGE_REPORTS ? ui->report_type : INVENTORY;
        for (size_t i = 0; i < capacity; ++i) {
            const Product *item = &ui->stock.products[i];
            if (report_matches(item, report, ui->category) &&
                (ui->page != PAGE_PRODUCTS || !ui->query[0] ||
                 product_matches(item, ui->search_field, ui->query)))
                ui->products[ui->count++] = item;
        }
        sort_products(ui->products, ui->count, ui->page == PAGE_PRODUCTS ? ui->sort_field : FIELD_NAME);
    }
}

static void update_footer(Desktop *ui)
{
    wchar_t text[NOTE_SIZE];
    if (show_financial(ui)) {
        Dashboard totals = dashboard(&ui->stock);
        wchar_t cost[48], sale[48];
        money_wide(totals.cost, cost);
        money_wide(totals.sale, sale);
        swprintf(text, NOTE_SIZE, L"%zu produtos   |   Custo total: %ls   |   Venda potencial: %ls",
                 ui->count, cost, sale);
    } else if (ui->page == PAGE_REPORTS && ui->report_type == CATEGORY && !ui->category[0]) {
        wcscpy(text, L"Escolha Filtrar para informar a categoria.");
    } else if (ui->page == PAGE_PRODUCTS && ui->query[0]) {
        wchar_t query[NAME_SIZE];
        to_wide(ui->query, query, NAME_SIZE);
        swprintf(text, NOTE_SIZE, L"%zu resultados   |   Busca: %ls", ui->count, query);
    } else {
        swprintf(text, NOTE_SIZE, show_history(ui) ? L"%zu movimentações" : L"%zu produtos", ui->count);
    }
    SetWindowTextW(ui->footer, text);
}

void desktop_refresh(Desktop *ui)
{
    SendMessageW(ui->table, WM_SETREDRAW, FALSE, 0);
    ListView_SetItemCount(ui->table, 0);
    free(ui->products);
    free(ui->movements);
    ui->products = NULL;
    ui->movements = NULL;
    ui->count = 0;
    if (has_table(ui)) {
        collect_rows(ui);
        set_columns(ui, true);
        ListView_SetItemCount(ui->table, (int)ui->count);
        update_footer(ui);
    }
    SendMessageW(ui->table, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(ui->table, NULL, TRUE);
    InvalidateRect(ui->window, NULL, FALSE);
}

static void product_cell(const Product *p, bool financial, int column, wchar_t output[NOTE_SIZE])
{
    switch (column) {
    case 0: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)p->id); break;
    case 1: to_wide(p->sku, output, NOTE_SIZE); break;
    case 2: to_wide(p->name, output, NOTE_SIZE); break;
    case 3: to_wide(p->category, output, NOTE_SIZE); break;
    case 4: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)p->quantity); break;
    case 5:
        if (financial) money_wide((uint64_t)p->cost * p->quantity, output);
        else swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)p->minimum);
        break;
    case 6: money_wide(financial ? (uint64_t)p->price * p->quantity : p->price, output); break;
    case 7: wcscpy(output, p->active ? L"Ativo" : L"Inativo"); break;
    }
}

static void history_cell(const Movement *m, int column, wchar_t output[NOTE_SIZE])
{
    switch (column) {
    case 0: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)m->id); break;
    case 1: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)m->product_id); break;
    case 2: to_wide(movement_label(m->type), output, NOTE_SIZE); break;
    case 3: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)m->quantity); break;
    case 4: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)m->before); break;
    case 5: swprintf(output, NOTE_SIZE, L"%lu", (unsigned long)m->after); break;
    case 6: to_wide(m->timestamp, output, NOTE_SIZE); break;
    case 7: to_wide(m->note, output, NOTE_SIZE); break;
    }
}

LRESULT desktop_notify(Desktop *ui, NMHDR *header)
{
    if (header->idFrom != ID_TABLE) return 0;
    if (header->code == LVN_GETDISPINFOW) {
        LVITEMW *item = &((NMLVDISPINFOW *)header)->item;
        if ((item->mask & LVIF_TEXT) && item->pszText && item->cchTextMax > 0) {
            wchar_t text[NOTE_SIZE] = L"";
            if (item->iItem >= 0 && (size_t)item->iItem < ui->count) {
                if (show_history(ui))
                    history_cell(&ui->stock.movements[ui->movements[item->iItem]], item->iSubItem, text);
                else product_cell(ui->products[item->iItem], show_financial(ui), item->iSubItem, text);
            }
            lstrcpynW(item->pszText, text, item->cchTextMax);
        }
    } else if (header->code == NM_CUSTOMDRAW) {
        NMLVCUSTOMDRAW *draw = (NMLVCUSTOMDRAW *)header;
        if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
            draw->clrTextBk = draw->nmcd.dwItemSpec % 2 ? RGB(246, 249, 252) : RGB(255, 255, 255);
            draw->clrText = COLOR_INK;
        }
    } else if (header->code == NM_DBLCLK && ((NMITEMACTIVATE *)header)->iItem >= 0) {
        desktop_action(ui, ID_VIEW, BN_CLICKED);
    }
    return 0;
}
