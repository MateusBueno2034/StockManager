#include "stock.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Storage *storage;
    Stock *stock;
    bool ended, color;
} Interface;

static void heading(const Interface *ui, const char *title)
{
    printf("\n%s%s%s\n", ui->color ? "\x1b[1;36m" : "", title, ui->color ? "\x1b[0m" : "");
}

static void outcome(bool ok, const char *success, const char *failure)
{
    printf("%s %s\n", ok ? "[OK]" : "[ERRO]", ok ? success : failure);
}

static bool prompt(Interface *ui, const char *label, char *value, size_t capacity, bool required)
{
    while (!ui->ended) {
        fputs(label, stdout);
        fflush(stdout);
        int status = read_line(stdin, value, capacity);
        if (status == 0) ui->ended = true;
        else if (status == 1 && valid_text(value, capacity, required)) return true;
        else printf("[AVISO] Informe texto UTF-8 válido com até %zu bytes.\n", capacity - 1);
    }
    return false;
}

static bool number(Interface *ui, const char *label, uint32_t limit, uint32_t *value)
{
    char line[32];
    while (prompt(ui, label, line, sizeof line, true)) {
        if (parse_uint(line, limit, value)) return true;
        printf("[AVISO] Informe um número inteiro entre 0 e %" PRIu32 ".\n", limit);
    }
    return false;
}

static bool money(Interface *ui, const char *label, uint32_t *value)
{
    char line[32];
    while (prompt(ui, label, line, sizeof line, true)) {
        if (parse_money(line, value)) return true;
        puts("[AVISO] Informe um valor entre 0 e 10000000,00 com até duas casas decimais.");
    }
    return false;
}

static bool confirm(Interface *ui, const char *label)
{
    char line[16];
    while (prompt(ui, label, line, sizeof line, true)) {
        if (compare_text(line, "s") == 0) return true;
        if (compare_text(line, "n") == 0) return false;
        puts("[AVISO] Responda s ou n.");
    }
    return false;
}

static void money_line(const char *label, uint64_t cents)
{
    char value[48];
    format_money(cents, value, sizeof value);
    printf("%s%s\n", label, value);
}

static void show_dashboard(const Interface *ui)
{
    Dashboard totals = dashboard(ui->stock);
    heading(ui, "StockManager 0.1.0 | Painel de estoque");
    printf("Produtos ativos       %zu\nUnidades em estoque   %" PRIu64
           "\nNo limite ou abaixo   %zu\nSem estoque           %zu\n",
           totals.active, totals.units, totals.low, totals.empty);
    money_line("Valor de custo        ", totals.cost);
    money_line("Potencial de venda    ", totals.sale);
}

static void product_detail(const Product *p)
{
    printf("#%" PRIu32 " %s [%s]\nSKU: %s | Categoria: %s\n"
           "Saldo: %" PRIu32 " | Mínimo: %" PRIu32 "\nCadastro: %s\nAtualização: %s\n",
           p->id, p->name, p->active ? "Ativo" : "Inativo", p->sku, p->category,
           p->quantity, p->minimum, p->created, p->updated);
    money_line("Custo: ", p->cost);
    money_line("Venda: ", p->price);
    if (p->description[0]) printf("Descrição: %s\n", p->description);
}

static void cell(const char *value, size_t width)
{
    size_t columns = 0;
    while (*value && columns < width) {
        const unsigned char *bytes = (const unsigned char *)value;
        unsigned first = bytes[0], code = first;
        size_t length = 1;
        if (first >= 192) {
            length = first < 224 ? 2u : first < 240 ? 3u : 4u;
            code = first & (63u >> length);
            for (size_t i = 1; i < length; ++i) code = (code << 6) | (bytes[i] & 63u);
        }
        size_t display = code >= 0x300u && code <= 0x36fu ? 0u :
            ((code >= 0x1100u && code <= 0x115fu) ||
             (code >= 0x2e80u && code <= 0xa4cfu) ||
             (code >= 0xac00u && code <= 0xd7a3u) ||
             (code >= 0xff01u && code <= 0xff60u) ||
             (code >= 0x1f300u && code <= 0x1faffu) ||
             (code >= 0x20000u && code <= 0x3ffffu)) ? 2u : 1u;
        if (columns + display > width) break;
        fwrite(value, 1, length, stdout);
        value += length;
        columns += display;
    }
    while (columns++ < width) putchar(' ');
}

static void product_table(const Product **items, size_t count)
{
    if (count == 0) {
        puts("Nenhum produto encontrado.");
        return;
    }
    size_t width = terminal_width();
    if (width < 76) {
        for (size_t i = 0; i < count; ++i) {
            if (i) putchar('\n');
            product_detail(items[i]);
        }
        return;
    }
    size_t name_width = width >= 92 ? 30u : width - 62u;
    printf("%10s  ", "ID");
    cell("SKU", 12);
    cell("Nome", name_width);
    printf(" %8s  %-17s %s\n", "Saldo", "Venda", "Situação");
    for (size_t i = 0; i < count; ++i) {
        const Product *p = items[i];
        char price[48];
        format_money(p->price, price, sizeof price);
        printf("%10" PRIu32 "  ", p->id);
        cell(p->sku, 12);
        cell(p->name, name_width);
        printf(" %8" PRIu32 "  %-17s %s\n", p->quantity, price, p->active ? "Ativo" : "Inativo");
    }
}

static void list_products(Interface *ui, Report report, const char *category,
                          Field sort, Field field, const char *query)
{
    size_t count = 0;
    const Product **items = NULL;
    if (ui->stock->product_count) {
        items = malloc(ui->stock->product_count * sizeof *items);
        if (!items) {
            puts("[ERRO] Memória insuficiente para listar os produtos.");
            return;
        }
    }
    for (size_t i = 0; i < ui->stock->product_count; ++i) {
        const Product *p = &ui->stock->products[i];
        if (report_matches(p, report, category) && (!query || product_matches(p, field, query)))
            items[count++] = p;
    }
    sort_products(items, count, sort);
    product_table(items, count);
    free(items);
}

static bool product_form(Interface *ui, Product *draft, bool editing)
{
    if (editing) puts("Informe os novos campos. O saldo é alterado no menu Movimentações.");
    for (;;) {
        if (!prompt(ui, "SKU: ", draft->sku, SKU_SIZE, true)) return false;
        if (!strchr(draft->sku, ' ')) break;
        puts("[AVISO] O SKU deve ser preenchido sem espaços.");
    }
    return prompt(ui, "Nome: ", draft->name, NAME_SIZE, true)
        && prompt(ui, "Categoria: ", draft->category, CATEGORY_SIZE, true)
        && prompt(ui, "Descrição (opcional): ", draft->description, NOTE_SIZE, false)
        && money(ui, "Preço de custo (R$): ", &draft->cost)
        && money(ui, "Preço de venda (R$): ", &draft->price)
        && (editing || number(ui, "Saldo inicial: ", MAX_QUANTITY, &draft->quantity))
        && number(ui, "Estoque mínimo: ", MAX_QUANTITY, &draft->minimum);
}

static void product_search(Interface *ui)
{
    uint32_t field;
    char query[NAME_SIZE];
    puts("0 Voltar | 1 ID | 2 SKU | 3 Nome | 4 Categoria");
    if (!number(ui, "Campo: ", 4, &field) || !field) return;
    if (field == 1) {
        uint32_t id;
        if (!number(ui, "ID: ", UINT32_MAX, &id)) return;
        Product *found = find_product(ui->stock, id);
        if (found) product_detail(found);
        else puts("Nenhum produto encontrado.");
    } else if (prompt(ui, "Busca: ", query, sizeof query, true)) {
        if (field == 2) {
            for (size_t i = 0; i < ui->stock->product_count; ++i) {
                const Product *p = &ui->stock->products[i];
                if (product_matches(p, FIELD_SKU, query)) {
                    product_detail(p);
                    return;
                }
            }
            puts("Nenhum produto encontrado.");
        } else list_products(ui, INVENTORY, NULL, FIELD_NAME, (Field)(field - 1), query);
    }
}

static void products_menu(Interface *ui)
{
    while (!ui->ended) {
        heading(ui, "Produtos");
        puts("1 Cadastrar\n2 Consultar\n3 Editar\n4 Listar\n5 Desativar\n0 Voltar");
        uint32_t choice;
        if (!number(ui, "Opção: ", 5, &choice) || !choice) return;
        Product draft = {0};
        if (choice == 1) {
            if (product_form(ui, &draft, false))
                outcome(add_product(ui->stock, ui->storage, &draft), "Produto cadastrado.",
                        "Cadastro recusado. Verifique se o SKU já existe, os limites e a gravação.");
        } else if (choice == 2) product_search(ui);
        else if (choice == 4) {
            static const Field fields[] = {FIELD_NAME, FIELD_QUANTITY, FIELD_PRICE, FIELD_CATEGORY};
            uint32_t order;
            puts("0 Voltar | 1 Nome | 2 Quantidade | 3 Preço de venda | 4 Categoria");
            if (number(ui, "Ordenar por: ", 4, &order) && order)
                list_products(ui, INVENTORY, NULL, fields[order - 1], FIELD_ID, NULL);
        } else {
            uint32_t id;
            if (!number(ui, "ID do produto: ", UINT32_MAX, &id)) return;
            Product *current = find_product(ui->stock, id);
            if (!current || !current->active) {
                puts("[AVISO] Produto ativo não encontrado.");
                continue;
            }
            product_detail(current);
            if (choice == 3 && product_form(ui, &draft, true))
                outcome(edit_product(ui->stock, ui->storage, id, &draft), "Produto atualizado.",
                        "Edição recusada. Verifique a disponibilidade do SKU e a gravação.");
            if (choice == 5 && confirm(ui, "Desativar este produto? (s/n): "))
                outcome(deactivate_product(ui->stock, ui->storage, id), "Produto desativado.",
                        "Falha ao gravar a desativação.");
        }
    }
}

static bool date_prompt(Interface *ui, const char *label, char value[11])
{
    while (prompt(ui, label, value, 11, false)) {
        if (!*value || valid_date(value)) return true;
        puts("[AVISO] Informe uma data válida no formato AAAA-MM-DD ou deixe em branco.");
    }
    return false;
}

static bool history_filter(Interface *ui, MovementFilter *filter)
{
    puts("Filtros do histórico");
    if (!number(ui, "ID do produto (0 para todos): ", UINT32_MAX, &filter->product_id) ||
        !number(ui, "Tipo (0 todos, 1 entrada, 2 saída, 3 ajuste): ", 3, &filter->type)) return false;
    while (date_prompt(ui, "De (AAAA-MM-DD, opcional): ", filter->from) &&
           date_prompt(ui, "Até (AAAA-MM-DD, opcional): ", filter->until)) {
        if (!*filter->from || !*filter->until || strcmp(filter->from, filter->until) <= 0) return true;
        puts("[AVISO] A data inicial deve ser anterior ou igual à data final.");
    }
    return false;
}

static void show_history(const Stock *stock, const MovementFilter *filter)
{
    bool found = false;
    bool table = terminal_width() >= 89;
    for (size_t i = 0; i < stock->movement_count; ++i) {
        const Movement *m = &stock->movements[i];
        if (!movement_matches(m, filter)) continue;
        if (!found && table)
            printf("%10s %10s  %-8s %10s %10s %10s  %s\n", "ID", "Produto", "Tipo",
                   "Quantidade", "Antes", "Depois", "Data e horário");
        found = true;
        if (table) {
            printf("%10" PRIu32 " %10" PRIu32 "  ", m->id, m->product_id);
            cell(movement_label(m->type), 8);
            printf(" %10" PRIu32 " %10" PRIu32 " %10" PRIu32 "  %s\n",
                   m->quantity, m->before, m->after, m->timestamp);
        } else {
            printf("#%" PRIu32 " | Produto #%" PRIu32 " | %s | %s\n"
                   "Quantidade: %" PRIu32 " | Saldo: %" PRIu32 " -> %" PRIu32 "\n",
                   m->id, m->product_id, movement_label(m->type), m->timestamp,
                   m->quantity, m->before, m->after);
        }
        if (*m->note) printf("Observação: %s\n", m->note);
    }
    if (!found) puts("Nenhuma movimentação encontrada.");
}

static void movements_menu(Interface *ui)
{
    while (!ui->ended) {
        heading(ui, "Movimentações");
        puts("1 Entrada\n2 Saída\n3 Ajuste de inventário\n4 Histórico\n0 Voltar");
        uint32_t choice;
        if (!number(ui, "Opção: ", 4, &choice) || !choice) return;
        if (choice == 4) {
            MovementFilter filter = {0};
            if (history_filter(ui, &filter)) show_history(ui->stock, &filter);
            continue;
        }
        uint32_t id, quantity;
        char note[NOTE_SIZE];
        if (!number(ui, "ID do produto: ", UINT32_MAX, &id)) return;
        const Product *p = find_product(ui->stock, id);
        if (!p || !p->active) {
            puts("[AVISO] Produto ativo não encontrado.");
            continue;
        }
        printf("Saldo atual de %s: %" PRIu32 "\n", p->name, p->quantity);
        if (!number(ui, choice == ADJUSTMENT ? "Novo saldo: " : "Quantidade: ",
                    MAX_QUANTITY, &quantity)
            || !prompt(ui, "Observação (opcional): ", note, sizeof note, false)) return;
        if ((choice == EXIT && quantity > p->quantity)
            || (choice == ENTRY && quantity > MAX_QUANTITY - p->quantity)) {
            puts("[AVISO] A operação deixaria o saldo fora dos limites.");
        } else if ((choice == ADJUSTMENT && quantity == p->quantity) ||
                   (choice != ADJUSTMENT && !quantity)) {
            puts("[AVISO] Informe uma operação que altere o saldo.");
        } else if (choice != ADJUSTMENT || confirm(ui, "Confirmar o ajuste? (s/n): ")) {
            outcome(move_stock(ui->stock, ui->storage, id, (MovementType)choice, quantity, note),
                    "Movimentação registrada.", "Falha ao gravar a movimentação.");
        }
    }
}

static void financial_report(const Stock *stock)
{
    for (size_t i = 0; i < stock->product_count; ++i) {
        const Product *p = &stock->products[i];
        if (!p->active) continue;
        char cost[48], sale[48];
        format_money((uint64_t)p->quantity * p->cost, cost, sizeof cost);
        format_money((uint64_t)p->quantity * p->price, sale, sizeof sale);
        printf("#%" PRIu32 " %s\n  Custo: %s | Venda: %s\n", p->id, p->name, cost, sale);
    }
    Dashboard total = dashboard(stock);
    money_line("Custo total: ", total.cost);
    money_line("Venda potencial total: ", total.sale);
}

static void reports_menu(Interface *ui)
{
    while (!ui->ended) {
        heading(ui, "Relatórios");
        puts("1 Estoque completo\n2 Estoque baixo\n3 Sem estoque\n4 Por categoria\n"
             "5 Valor financeiro\n6 Histórico\n0 Voltar");
        uint32_t choice;
        if (!number(ui, "Opção: ", 6, &choice) || !choice) return;
        Report report = (Report)choice;
        char category[CATEGORY_SIZE] = "";
        MovementFilter filter = {0};
        if (report == CATEGORY && !prompt(ui, "Categoria: ", category, sizeof category, true)) return;
        if (report == HISTORY) {
            if (!history_filter(ui, &filter)) return;
            show_history(ui->stock, &filter);
        } else if (report == FINANCIAL) financial_report(ui->stock);
        else list_products(ui, report, category, FIELD_NAME, FIELD_ID, NULL);
        if (confirm(ui, "Exportar CSV? (s/n): ")) {
            char path[PATH_SIZE];
            if (export_csv(ui->storage, ui->stock, report, category, &filter, path))
                printf("[OK] CSV gravado em %s\n", path);
            else puts("[ERRO] Falha ao exportar CSV.");
        }
    }
}

static void backups_menu(Interface *ui)
{
    while (!ui->ended) {
        heading(ui, "Backups");
        puts("1 Criar backup local\n2 Restaurar backup local\n0 Voltar");
        uint32_t choice;
        if (!number(ui, "Opção: ", 2, &choice) || !choice) return;
        if (choice == 1 && confirm(ui, "Gravar backup e substituir a cópia local anterior? (s/n): "))
            outcome(backup_create(ui->storage, ui->stock), "Backup local gravado.", "Falha ao gravar backup.");
        if (choice == 2 && confirm(ui, "Restaurar o backup e descartar alterações posteriores? (s/n): "))
            outcome(backup_restore(ui->storage, ui->stock), "Backup restaurado.",
                    "Backup ausente, inválido ou impossível de gravar.");
    }
}

int run_interface(Storage *storage, Stock *stock)
{
    Interface ui = {storage, stock, false, terminal_color()};
    while (!ui.ended) {
        show_dashboard(&ui);
        puts("\n1 Produtos\n2 Movimentações\n3 Relatórios\n4 Backups\n0 Sair");
        uint32_t choice;
        if (!number(&ui, "Opção: ", 4, &choice) || !choice) break;
        switch (choice) {
        case 1: products_menu(&ui); break;
        case 2: movements_menu(&ui); break;
        case 3: reports_menu(&ui); break;
        case 4: backups_menu(&ui); break;
        }
    }
    if (ferror(stdin)) {
        fputs("[ERRO] A leitura da entrada foi interrompida.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("StockManager encerrado.");
    return EXIT_SUCCESS;
}
