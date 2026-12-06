#include "desktop.h"
#include <wchar.h>

#define FIRST_INPUT 310
#define FORM_LIMIT 12

typedef struct {
    Desktop *ui;
    FormField *fields;
    size_t count;
    const wchar_t *button;
    FormSubmit submit;
    void *context;
    HWND inputs[FORM_LIMIT];
    bool done, accepted;
} Form;

static HWND child(Form *form, HWND parent, DWORD extended, const wchar_t *class_name,
                  const wchar_t *label, DWORD style, int id, int x, int y, int width, int height)
{
    Desktop *ui = form->ui;
    HWND handle = CreateWindowExW(extended, class_name, label, WS_CHILD | WS_VISIBLE | style,
                                  px(ui, x), px(ui, y), px(ui, width), px(ui, height),
                                  parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (handle) SendMessageW(handle, WM_SETFONT, (WPARAM)ui->regular, TRUE);
    return handle;
}

static void combo_items(HWND combo, const wchar_t *choices)
{
    const wchar_t *end;
    do {
        wchar_t label[80];
        end = wcschr(choices, L'|');
        size_t length = end ? (size_t)(end - choices) : wcslen(choices);
        if (length >= sizeof label / sizeof *label) return;
        wmemcpy(label, choices, length);
        label[length] = L'\0';
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)label);
        if (end) choices = end + 1;
    } while (end);
}

static bool make_controls(Form *form, HWND window)
{
    for (size_t i = 0; i < form->count; ++i) {
        int y = 16 + (int)i * 37;
        FormField *field = &form->fields[i];
        if (!child(form, window, 0, L"STATIC", field->label, SS_CENTERIMAGE, 0, 20, y, 175, 29))
            return false;
        if (field->choices) {
            HWND combo = child(form, window, 0, WC_COMBOBOXW, L"",
                               CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                               FIRST_INPUT + (int)i, 198, y, 325, 220);
            if (!combo) return false;
            combo_items(combo, field->choices);
            SendMessageW(combo, CB_SETCURSEL, (WPARAM)wcstol(field->value, NULL, 10), 0);
            form->inputs[i] = combo;
        } else {
            DWORD style = ES_AUTOHSCROLL | WS_TABSTOP | (form->submit ? 0 : ES_READONLY);
            HWND edit = child(form, window, WS_EX_CLIENTEDGE, L"EDIT", field->value, style,
                              FIRST_INPUT + (int)i, 198, y, 325, 29);
            if (!edit) return false;
            SendMessageW(edit, EM_SETLIMITTEXT, (WPARAM)field->limit, 0);
            form->inputs[i] = edit;
        }
    }
    int y = 23 + (int)form->count * 37;
    if (form->submit && !child(form, window, 0, L"BUTTON", L"Cancelar", BS_PUSHBUTTON | WS_TABSTOP,
                              IDCANCEL, 291, y, 105, 34)) return false;
    return child(form, window, 0, L"BUTTON", form->button, BS_DEFPUSHBUTTON | WS_TABSTOP,
                 IDOK, 406, y, 117, 34) != NULL;
}

static void collect_fields(Form *form)
{
    for (size_t i = 0; i < form->count; ++i) {
        FormField *field = &form->fields[i];
        if (field->choices) {
            LRESULT selection = SendMessageW(form->inputs[i], CB_GETCURSEL, 0, 0);
            swprintf(field->value, NOTE_SIZE, L"%d", (int)selection);
        } else {
            GetWindowTextW(form->inputs[i], field->value, NOTE_SIZE);
        }
    }
}

static LRESULT CALLBACK form_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Form *form = (Form *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        const CREATESTRUCTW *creation = (const CREATESTRUCTW *)lparam;
        form = creation->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)form);
    }
    if (!form) return DefWindowProcW(window, message, wparam, lparam);
    switch (message) {
    case WM_CREATE:
        return make_controls(form, window) ? 0 : -1;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK) {
            if (form->submit) {
                collect_fields(form);
                if (!form->submit(form->ui, form->fields, form->context)) return 0;
            }
            form->accepted = true;
            form->done = true;
            return 0;
        }
        if (LOWORD(wparam) == IDCANCEL) {
            form->done = true;
            return 0;
        }
        break;
    case WM_CLOSE:
        form->done = true;
        return 0;
    case WM_DESTROY:
        form->done = true;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

bool desktop_form(Desktop *ui, const wchar_t *title, FormField fields[], size_t count,
                  const wchar_t *button, FormSubmit submit, void *context)
{
    if (count > FORM_LIMIT) return false;
    HINSTANCE instance = GetModuleHandleW(NULL);
    static const wchar_t class_name[] = L"StockManagerForm";
    WNDCLASSEXW window_class = {
        .cbSize = sizeof window_class, .lpfnWndProc = form_proc, .hInstance = instance,
        .hCursor = LoadCursorW(NULL, IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1),
        .lpszClassName = class_name
    };
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        desktop_alert(ui, L"Não foi possível abrir o formulário.", MB_ICONERROR);
        return false;
    }
    Form form = {.ui = ui, .fields = fields, .count = count, .button = button,
                 .submit = submit, .context = context};
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP;
    RECT size = {0, 0, px(ui, 544), px(ui, 73 + (int)count * 37)}, parent;
    AdjustWindowRectEx(&size, style, FALSE, WS_EX_DLGMODALFRAME);
    GetWindowRect(ui->window, &parent);
    int width = size.right - size.left, height = size.bottom - size.top;
    RECT work;
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    if (GetMonitorInfoW(MonitorFromWindow(ui->window, MONITOR_DEFAULTTONEAREST), &monitor))
        work = monitor.rcWork;
    else work = parent;
    int x = max(work.left, min(work.right - width, parent.left + (parent.right - parent.left - width) / 2));
    int y = max(work.top, min(work.bottom - height, parent.top + (parent.bottom - parent.top - height) / 2));
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, class_name, title,
                                  style, x, y, width, height, ui->window, NULL, instance, &form);
    if (!window) {
        desktop_alert(ui, L"Não foi possível abrir o formulário.", MB_ICONERROR);
        return false;
    }
    SendMessageW(window, WM_SETICON, ICON_SMALL, SendMessageW(ui->window, WM_GETICON, ICON_SMALL, 0));
    HWND focus = GetFocus();
    EnableWindow(ui->window, FALSE);
    ShowWindow(window, SW_SHOW);
    SetFocus(count && submit ? form.inputs[0] : GetDlgItem(window, IDOK));
    MSG message;
    while (!form.done) {
        BOOL next = GetMessageW(&message, NULL, 0, 0);
        if (next <= 0) {
            if (next == 0) PostQuitMessage((int)message.wParam);
            break;
        }
        if (message.hwnd == window || IsChild(window, message.hwnd)) {
            if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
                form.done = true;
                continue;
            }
            if (message.message == WM_KEYDOWN && message.wParam == VK_RETURN &&
                !SendMessageW(message.hwnd, CB_GETDROPPEDSTATE, 0, 0)) {
                HWND button_handle = GetDlgItem(window, IDOK);
                SendMessageW(GetFocus() == GetDlgItem(window, IDCANCEL) ? GetFocus() : button_handle,
                             BM_CLICK, 0, 0);
                continue;
            }
            if (IsDialogMessageW(window, &message)) continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    EnableWindow(ui->window, TRUE);
    DestroyWindow(window);
    SetActiveWindow(ui->window);
    if (focus && IsWindowVisible(focus)) SetFocus(focus);
    return form.accepted;
}
