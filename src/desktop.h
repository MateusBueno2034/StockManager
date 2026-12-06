#ifndef STOCK_DESKTOP_H
#define STOCK_DESKTOP_H

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include "stock.h"

#define STOCK_ICON 101
#define STOCK_WINDOW L"StockManagerDesktop"
#define COLOR_BG RGB(242, 245, 249)
#define COLOR_NAV RGB(18, 31, 50)
#define COLOR_INK RGB(24, 41, 62)
#define COLOR_MUTED RGB(83, 101, 122)
#define COLOR_ACCENT RGB(12, 111, 96)

enum {
    PAGE_DASHBOARD, PAGE_PRODUCTS, PAGE_MOVEMENTS, PAGE_REPORTS, PAGE_BACKUPS, PAGE_COUNT
};

enum {
    ID_NAV = 100, ID_NEW = 200, ID_VIEW, ID_EDIT, ID_DISABLE, ID_SEARCH, ID_SORT,
    ID_ENTRY, ID_EXIT, ID_ADJUST, ID_FILTER, ID_CLEAR, ID_REPORT, ID_EXPORT,
    ID_BACKUP, ID_RESTORE, ID_TABLE
};

typedef struct {
    HWND window, nav[PAGE_COUNT], table, footer;
    HWND new_item, view, edit, disable, search, sort;
    HWND entry, exit, adjust, filter, clear, report, export_csv, backup, restore;
    Stock stock;
    Storage storage;
    HFONT regular, heading, subheading, metric, small;
    HBRUSH background, white;
    int dpi, page;
    Field sort_field, search_field;
    Report report_type;
    char query[NAME_SIZE], category[CATEGORY_SIZE];
    MovementFilter movement_filter, report_filter;
    const Product **products;
    size_t *movements;
    size_t count;
} Desktop;

typedef struct {
    const wchar_t *label;
    wchar_t value[NOTE_SIZE];
    int limit;
    const wchar_t *choices;
} FormField;

typedef bool (*FormSubmit)(Desktop *ui, FormField fields[], void *context);

int px(const Desktop *ui, int value);
HWND desktop_control(Desktop *ui, DWORD extended, const wchar_t *class_name,
                     const wchar_t *label, DWORD style, int id);
void desktop_place(const Desktop *ui, HWND control, int x, int y, int w, int h);
void desktop_layout(Desktop *ui);
void desktop_refresh(Desktop *ui);
void desktop_views_create(Desktop *ui);
void desktop_action(Desktop *ui, int id, int notification);
LRESULT desktop_notify(Desktop *ui, NMHDR *header);
bool desktop_form(Desktop *ui, const wchar_t *title, FormField fields[], size_t count,
                  const wchar_t *button, FormSubmit submit, void *context);
bool to_utf8(const wchar_t *value, char *output, size_t capacity);
void to_wide(const char *value, wchar_t *output, int capacity);
void money_wide(uint64_t cents, wchar_t output[48]);
void desktop_alert(Desktop *ui, const wchar_t *message, UINT icon);
bool desktop_confirm(Desktop *ui, const wchar_t *message);
#endif
