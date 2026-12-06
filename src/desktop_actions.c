#include "desktop.h"
#include <string.h>
#include <wchar.h>

static Product *selected_product(Desktop *ui)
{
    int row = ListView_GetNextItem(ui->table, -1, LVNI_SELECTED);
    if (!ui->products || row < 0 || (size_t)row >= ui->count) {
        desktop_alert(ui, L"Selecione um produto na tabela.", MB_ICONWARNING);
        return NULL;
    }
    return find_product(&ui->stock, ui->products[row]->id);
}

static const Movement *selected_movement(const Desktop *ui)
{
    int row = ListView_GetNextItem(ui->table, -1, LVNI_SELECTED);
    return ui->movements && row >= 0 && (size_t)row < ui->count ?
        &ui->stock.movements[ui->movements[row]] : NULL;
}

static bool text_value(FormField *field, char *output, size_t capacity, bool required)
{
    return to_utf8(field->value, output, capacity) && valid_text(output, capacity, required);
}

static bool uint_value(FormField *field, uint32_t maximum, uint32_t *value)
{
    char text[32];
    return to_utf8(field->value, text, sizeof text) && parse_uint(text, maximum, value);
}

static bool money_value(FormField *field, uint32_t *value)
{
    char text[32];
    return to_utf8(field->value, text, sizeof text) && parse_money(text, value);
}

static void field_uint(FormField *field, uint32_t value)
{
    swprintf(field->value, NOTE_SIZE, L"%lu", (unsigned long)value);
}

static void field_money(FormField *field, uint32_t value)
{
    swprintf(field->value, NOTE_SIZE, L"%lu,%02lu", (unsigned long)(value / 100),
             (unsigned long)(value % 100));
}

static bool submit_product(Desktop *ui, FormField fields[], void *context)
{
    uint32_t id = *(const uint32_t *)context;
    Product draft = {0};
    if (!text_value(&fields[0], draft.sku, SKU_SIZE, true) || strchr(draft.sku, ' ') ||
        !text_value(&fields[1], draft.name, NAME_SIZE, true) ||
        !text_value(&fields[2], draft.category, CATEGORY_SIZE, true) ||
        !text_value(&fields[3], draft.description, NOTE_SIZE, false)) {
        desktop_alert(ui, L"Informe SKU sem espaços, nome e categoria. Respeite os limites de texto.",
                      MB_ICONWARNING);
        return false;
    }
    if (!money_value(&fields[4], &draft.cost) || !money_value(&fields[5], &draft.price)) {
        desktop_alert(ui, L"Informe preços entre 0 e 10000000,00 com até duas casas decimais.",
                      MB_ICONWARNING);
        return false;
    }
    if (!uint_value(&fields[6], MAX_QUANTITY, &draft.minimum) ||
        (!id && !uint_value(&fields[7], MAX_QUANTITY, &draft.quantity))) {
        desktop_alert(ui, L"Informe quantidades inteiras entre 0 e 1000000.", MB_ICONWARNING);
        return false;
    }
    for (size_t i = 0; i < ui->stock.product_count; ++i) {
        const Product *existing = &ui->stock.products[i];
        if (existing->id != id && compare_text(existing->sku, draft.sku) == 0) {
            desktop_alert(ui, L"Este SKU já está cadastrado.", MB_ICONWARNING);
            return false;
        }
    }
    bool ok = id ? edit_product(&ui->stock, &ui->storage, id, &draft) :
                    add_product(&ui->stock, &ui->storage, &draft);
    desktop_refresh(ui);
    if (!ok) desktop_alert(ui, L"Não foi possível salvar o produto. Verifique os limites e o armazenamento.",
                           MB_ICONERROR);
    return ok;
}

static void product_form(Desktop *ui, const Product *p)
{
    FormField fields[] = {
        {.label = L"SKU", .limit = SKU_SIZE - 1}, {.label = L"Nome", .limit = NAME_SIZE - 1},
        {.label = L"Categoria", .limit = CATEGORY_SIZE - 1},
        {.label = L"Descrição (opcional)", .limit = NOTE_SIZE - 1},
        {.label = L"Custo (R$)", .value = L"0,00", .limit = 16},
        {.label = L"Venda (R$)", .value = L"0,00", .limit = 16},
        {.label = L"Estoque mínimo", .value = L"0", .limit = 10},
        {.label = L"Saldo inicial", .value = L"0", .limit = 10}
    };
    uint32_t id = 0;
    if (p) {
        if (!p->active) {
            desktop_alert(ui, L"Selecione um produto ativo para editar.", MB_ICONWARNING);
            return;
        }
        id = p->id;
        to_wide(p->sku, fields[0].value, NOTE_SIZE);
        to_wide(p->name, fields[1].value, NOTE_SIZE);
        to_wide(p->category, fields[2].value, NOTE_SIZE);
        to_wide(p->description, fields[3].value, NOTE_SIZE);
        field_money(&fields[4], p->cost);
        field_money(&fields[5], p->price);
        field_uint(&fields[6], p->minimum);
    }
    if (desktop_form(ui, id ? L"Editar produto" : L"Cadastrar produto", fields, id ? 7u : 8u,
                     L"Salvar", submit_product, &id))
        desktop_alert(ui, id ? L"Produto atualizado." : L"Produto cadastrado.", MB_ICONINFORMATION);
}

static void inspect_product(Desktop *ui, const Product *p)
{
    FormField fields[] = {
        {.label = L"Identificador"}, {.label = L"SKU"}, {.label = L"Nome"}, {.label = L"Categoria"},
        {.label = L"Descrição"}, {.label = L"Custo"}, {.label = L"Venda"}, {.label = L"Saldo"},
        {.label = L"Estoque mínimo"}, {.label = L"Cadastro"}, {.label = L"Última atualização"},
        {.label = L"Situação"}
    };
    field_uint(&fields[0], p->id);
    to_wide(p->sku, fields[1].value, NOTE_SIZE);
    to_wide(p->name, fields[2].value, NOTE_SIZE);
    to_wide(p->category, fields[3].value, NOTE_SIZE);
    to_wide(p->description, fields[4].value, NOTE_SIZE);
    money_wide(p->cost, fields[5].value);
    money_wide(p->price, fields[6].value);
    field_uint(&fields[7], p->quantity);
    field_uint(&fields[8], p->minimum);
    to_wide(p->created, fields[9].value, NOTE_SIZE);
    to_wide(p->updated, fields[10].value, NOTE_SIZE);
    wcscpy(fields[11].value, p->active ? L"Ativo" : L"Inativo");
    desktop_form(ui, L"Consultar produto", fields, sizeof fields / sizeof *fields, L"Fechar", NULL, NULL);
}

static void inspect_movement(Desktop *ui, const Movement *m)
{
    FormField fields[] = {
        {.label = L"Identificador"}, {.label = L"Produto ID"}, {.label = L"Tipo"}, {.label = L"Quantidade"},
        {.label = L"Saldo anterior"}, {.label = L"Saldo posterior"}, {.label = L"Data e horário"},
        {.label = L"Observação"}
    };
    field_uint(&fields[0], m->id);
    field_uint(&fields[1], m->product_id);
    to_wide(movement_label(m->type), fields[2].value, NOTE_SIZE);
    field_uint(&fields[3], m->quantity);
    field_uint(&fields[4], m->before);
    field_uint(&fields[5], m->after);
    to_wide(m->timestamp, fields[6].value, NOTE_SIZE);
    to_wide(m->note, fields[7].value, NOTE_SIZE);
    desktop_form(ui, L"Consultar movimentação", fields, sizeof fields / sizeof *fields, L"Fechar", NULL, NULL);
}

static bool submit_search(Desktop *ui, FormField fields[], void *context)
{
    (void)context;
    uint32_t choice;
    char value[NAME_SIZE];
    if (!uint_value(&fields[0], 3, &choice) || !text_value(&fields[1], value, sizeof value, true)) {
        desktop_alert(ui, L"Informe o campo e o texto da pesquisa.", MB_ICONWARNING);
        return false;
    }
    uint32_t id;
    if (choice == FIELD_ID && (!parse_uint(value, UINT32_MAX, &id) || !id)) {
        desktop_alert(ui, L"Informe um ID de produto válido.", MB_ICONWARNING);
        return false;
    }
    ui->search_field = (Field)choice;
    strcpy(ui->query, value);
    return true;
}

static void search_products(Desktop *ui)
{
    FormField fields[] = {
        {.label = L"Pesquisar por", .choices = L"Identificador|SKU|Nome|Categoria"},
        {.label = L"Texto da pesquisa", .limit = NAME_SIZE - 1}
    };
    field_uint(&fields[0], (uint32_t)ui->search_field);
    to_wide(ui->query, fields[1].value, NOTE_SIZE);
    if (desktop_form(ui, L"Pesquisar produtos", fields, 2, L"Pesquisar", submit_search, NULL)) {
        desktop_refresh(ui);
        desktop_layout(ui);
    }
}

static bool submit_movement(Desktop *ui, FormField fields[], void *context)
{
    MovementType type = *(const MovementType *)context;
    uint32_t id, quantity;
    char note[NOTE_SIZE];
    if (!uint_value(&fields[0], UINT32_MAX, &id) || !uint_value(&fields[1], MAX_QUANTITY, &quantity) ||
        !text_value(&fields[2], note, sizeof note, false)) {
        desktop_alert(ui, L"Informe um ID, uma quantidade entre 0 e 1000000 e uma observação válida.",
                      MB_ICONWARNING);
        return false;
    }
    const Product *p = find_product(&ui->stock, id);
    if (!p || !p->active) {
        desktop_alert(ui, L"Produto ativo não encontrado. Consulte o ID na seção Produtos.", MB_ICONWARNING);
        return false;
    }
    if ((type == ENTRY && quantity > MAX_QUANTITY - p->quantity) ||
        (type == EXIT && quantity > p->quantity)) {
        desktop_alert(ui, L"A movimentação deixaria o saldo fora dos limites.", MB_ICONWARNING);
        return false;
    }
    if ((type == ADJUSTMENT && quantity == p->quantity) || (type != ADJUSTMENT && !quantity)) {
        desktop_alert(ui, L"Informe uma movimentação que altere o saldo.", MB_ICONWARNING);
        return false;
    }
    if (type == ADJUSTMENT) {
        wchar_t message[160];
        swprintf(message, 160, L"Alterar o saldo do produto de %lu para %lu unidades?",
                 (unsigned long)p->quantity, (unsigned long)quantity);
        if (MessageBoxW(GetLastActivePopup(ui->window), message, L"Confirmar ajuste",
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return false;
    }
    bool ok = move_stock(&ui->stock, &ui->storage, id, type, quantity, note);
    if (!ok) desktop_alert(ui, L"Não foi possível gravar a movimentação.", MB_ICONERROR);
    return ok;
}

static void movement_form(Desktop *ui, MovementType type)
{
    FormField fields[] = {
        {.label = L"ID do produto", .limit = 10},
        {.label = type == ADJUSTMENT ? L"Novo saldo" : L"Quantidade", .limit = 10},
        {.label = L"Observação (opcional)", .limit = NOTE_SIZE - 1}
    };
    const Movement *selected = selected_movement(ui);
    if (selected) field_uint(&fields[0], selected->product_id);
    else if (ui->movement_filter.product_id) field_uint(&fields[0], ui->movement_filter.product_id);
    const wchar_t *title = type == ENTRY ? L"Nova entrada" : type == EXIT ? L"Nova saída" : L"Ajuste de inventário";
    if (desktop_form(ui, title, fields, 3, L"Registrar", submit_movement, &type)) {
        desktop_refresh(ui);
        desktop_alert(ui, L"Movimentação registrada.", MB_ICONINFORMATION);
    }
}

static bool submit_history_filter(Desktop *ui, FormField fields[], void *context)
{
    MovementFilter filter = {0};
    if ((fields[0].value[0] && !uint_value(&fields[0], UINT32_MAX, &filter.product_id)) ||
        !uint_value(&fields[1], ADJUSTMENT, &filter.type) ||
        !text_value(&fields[2], filter.from, sizeof filter.from, false) ||
        !text_value(&fields[3], filter.until, sizeof filter.until, false) ||
        (filter.from[0] && !valid_date(filter.from)) || (filter.until[0] && !valid_date(filter.until)) ||
        (filter.from[0] && filter.until[0] && strcmp(filter.from, filter.until) > 0)) {
        desktop_alert(ui, L"Confira o ID e o período. Use AAAA-MM-DD e informe a data inicial primeiro.",
                      MB_ICONWARNING);
        return false;
    }
    *(MovementFilter *)context = filter;
    return true;
}

static bool submit_category(Desktop *ui, FormField fields[], void *context)
{
    (void)context;
    char category[CATEGORY_SIZE];
    if (!text_value(&fields[0], category, sizeof category, true)) {
        desktop_alert(ui, L"Informe uma categoria válida.", MB_ICONWARNING);
        return false;
    }
    strcpy(ui->category, category);
    return true;
}

static bool filter_view(Desktop *ui)
{
    if (ui->page == PAGE_REPORTS && ui->report_type == CATEGORY) {
        FormField field = {.label = L"Categoria", .limit = CATEGORY_SIZE - 1};
        to_wide(ui->category, field.value, NOTE_SIZE);
        return desktop_form(ui, L"Produtos por categoria", &field, 1, L"Aplicar", submit_category, NULL);
    }
    MovementFilter *filter = ui->page == PAGE_REPORTS ? &ui->report_filter : &ui->movement_filter;
    FormField fields[] = {
        {.label = L"ID do produto (opcional)", .limit = 10},
        {.label = L"Tipo", .choices = L"Todos|Entrada|Saída|Ajuste"},
        {.label = L"De (AAAA-MM-DD)", .limit = 10}, {.label = L"Até (AAAA-MM-DD)", .limit = 10}
    };
    if (filter->product_id) field_uint(&fields[0], filter->product_id);
    field_uint(&fields[1], filter->type);
    to_wide(filter->from, fields[2].value, NOTE_SIZE);
    to_wide(filter->until, fields[3].value, NOTE_SIZE);
    return desktop_form(ui, L"Filtrar histórico", fields, 4, L"Aplicar", submit_history_filter, filter);
}

static void export_report(Desktop *ui)
{
    if (ui->report_type == CATEGORY && !ui->category[0]) {
        if (!filter_view(ui)) return;
        desktop_refresh(ui);
    }
    char path[PATH_SIZE];
    if (export_csv(&ui->storage, &ui->stock, ui->report_type, ui->category, &ui->report_filter, path)) {
        wchar_t filename[PATH_SIZE], message[PATH_SIZE + 64];
        to_wide(path, filename, PATH_SIZE);
        swprintf(message, PATH_SIZE + 64, L"CSV exportado para:\n%ls", filename);
        desktop_alert(ui, message, MB_ICONINFORMATION);
    } else desktop_alert(ui, L"Não foi possível exportar o CSV.", MB_ICONERROR);
}

static void backup_action(Desktop *ui, bool restore)
{
    if (!desktop_confirm(ui, restore ? L"Restaurar a cópia e descartar alterações posteriores?" :
                                       L"Criar uma cópia e substituir o backup local anterior?")) return;
    bool ok = restore ? backup_restore(&ui->storage, &ui->stock) : backup_create(&ui->storage, &ui->stock);
    if (ok) {
        desktop_refresh(ui);
        desktop_alert(ui, restore ? L"Backup restaurado." : L"Backup local gravado.", MB_ICONINFORMATION);
    } else desktop_alert(ui, restore ? L"Backup ausente, inválido ou impossível de gravar." :
                                       L"Não foi possível gravar o backup.", MB_ICONERROR);
}

void desktop_action(Desktop *ui, int id, int notification)
{
    if ((id == ID_SORT || id == ID_REPORT) && notification == CBN_SELCHANGE) {
        if (id == ID_SORT) {
            static const Field fields[] = {FIELD_NAME, FIELD_QUANTITY, FIELD_PRICE, FIELD_CATEGORY};
            LRESULT selection = SendMessageW(ui->sort, CB_GETCURSEL, 0, 0);
            if (selection >= 0 && selection < 4) ui->sort_field = fields[selection];
        } else {
            LRESULT selection = SendMessageW(ui->report, CB_GETCURSEL, 0, 0);
            if (selection >= 0 && selection < 6) ui->report_type = (Report)(selection + 1);
        }
        desktop_refresh(ui);
        desktop_layout(ui);
        return;
    }
    if (notification != BN_CLICKED) return;
    switch (id) {
    case ID_NEW: product_form(ui, NULL); break;
    case ID_VIEW: {
        const Movement *movement = selected_movement(ui);
        if (movement) inspect_movement(ui, movement);
        else if (ui->products) {
            const Product *p = selected_product(ui);
            if (p) inspect_product(ui, p);
        } else if (ui->page == PAGE_PRODUCTS)
            desktop_alert(ui, L"Nenhum produto disponível para consulta.", MB_ICONWARNING);
        break;
    }
    case ID_EDIT: {
        const Product *p = selected_product(ui);
        if (p) product_form(ui, p);
        break;
    }
    case ID_DISABLE: {
        const Product *p = selected_product(ui);
        if (!p) break;
        if (!p->active) desktop_alert(ui, L"Este produto já está inativo.", MB_ICONWARNING);
        else if (desktop_confirm(ui, L"Desativar este produto? O histórico será preservado.")) {
            bool ok = deactivate_product(&ui->stock, &ui->storage, p->id);
            desktop_refresh(ui);
            desktop_alert(ui, ok ? L"Produto desativado." : L"Não foi possível desativar o produto.",
                          ok ? MB_ICONINFORMATION : MB_ICONERROR);
        }
        break;
    }
    case ID_SEARCH: search_products(ui); break;
    case ID_ENTRY: movement_form(ui, ENTRY); break;
    case ID_EXIT: movement_form(ui, EXIT); break;
    case ID_ADJUST: movement_form(ui, ADJUSTMENT); break;
    case ID_FILTER:
        if (filter_view(ui)) {
            desktop_refresh(ui);
            desktop_layout(ui);
        }
        break;
    case ID_CLEAR:
        if (ui->page == PAGE_PRODUCTS) ui->query[0] = '\0';
        else ui->movement_filter = (MovementFilter){0};
        desktop_refresh(ui);
        desktop_layout(ui);
        break;
    case ID_EXPORT: export_report(ui); break;
    case ID_BACKUP: backup_action(ui, false); break;
    case ID_RESTORE: backup_action(ui, true); break;
    }
}
