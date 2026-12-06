#include "stock.h"
#include <inttypes.h>
#include <string.h>

Dashboard dashboard(const Stock *stock)
{
    Dashboard result = {0};
    for (size_t i = 0; i < stock->product_count; ++i) {
        const Product *p = &stock->products[i];
        if (!p->active) continue;
        ++result.active;
        result.low += p->quantity <= p->minimum;
        result.empty += p->quantity == 0;
        result.units += p->quantity;
        result.cost += (uint64_t)p->quantity * p->cost;
        result.sale += (uint64_t)p->quantity * p->price;
    }
    return result;
}

bool report_matches(const Product *p, Report report, const char *category)
{
    if (report == INVENTORY) return true;
    if (!p->active) return false;
    switch (report) {
    case LOW: return p->quantity <= p->minimum;
    case EMPTY: return p->quantity == 0;
    case CATEGORY: return compare_text(p->category, category) == 0;
    case FINANCIAL: return true;
    default: return false;
    }
}

static bool csv_text(FILE *file, const char *value)
{
    if (fputc('"', file) == EOF) return false;
    const char *trimmed = value + strspn(value, " ");
    if (*trimmed && strchr("=+-@", *trimmed) && fputc('\'', file) == EOF) return false;
    for (; *value; ++value) {
        if (*value == '"' && fputc('"', file) == EOF) return false;
        if (fputc((unsigned char)*value, file) == EOF) return false;
    }
    return fputc('"', file) != EOF;
}

static bool csv_money(FILE *file, uint64_t cents)
{
    return fprintf(file, ";%" PRIu64 ",%02" PRIu64, cents / 100, cents % 100) >= 0;
}

static bool product_row(FILE *file, const Product *p, bool financial)
{
    if (fprintf(file, "%" PRIu32 ";", p->id) < 0 || !csv_text(file, p->sku)
        || fputc(';', file) == EOF || !csv_text(file, p->name)
        || fputc(';', file) == EOF || !csv_text(file, p->category)
        || fprintf(file, ";%" PRIu32, p->quantity) < 0) return false;
    if (!financial && fprintf(file, ";%" PRIu32, p->minimum) < 0) return false;
    if (!csv_money(file, p->cost) || !csv_money(file, p->price)) return false;
    if (financial) return csv_money(file, (uint64_t)p->quantity * p->cost)
        && csv_money(file, (uint64_t)p->quantity * p->price) && fputs("\r\n", file) != EOF;
    return fprintf(file, ";%s;%s;%s;", p->active ? "Ativo" : "Inativo", p->created, p->updated) >= 0
        && csv_text(file, p->description) && fputs("\r\n", file) != EOF;
}

static bool history_rows(FILE *file, const Stock *stock, const MovementFilter *filter)
{
    if (fputs("ID;Produto ID;Tipo;Quantidade;Saldo anterior;Saldo posterior;Data;Horário;Observação\r\n",
              file) == EOF) return false;
    for (size_t i = 0; i < stock->movement_count; ++i) {
        const Movement *m = &stock->movements[i];
        if (!movement_matches(m, filter)) continue;
        if (fprintf(file, "%" PRIu32 ";%" PRIu32 ";%s;%" PRIu32 ";%" PRIu32 ";%" PRIu32
                    ";%.10s;%s;", m->id, m->product_id, movement_label(m->type), m->quantity,
                    m->before, m->after, m->timestamp, m->timestamp + 11) < 0
            || !csv_text(file, m->note) || fputs("\r\n", file) == EOF) return false;
    }
    return true;
}

static bool report_rows(FILE *file, const Stock *stock, Report report, const char *category)
{
    static const char inventory_header[] =
        "ID;SKU;Nome;Categoria;Quantidade;Mínimo;Custo unitário;Venda unitária;Situação;Cadastro;Atualização;Descrição\r\n";
    static const char financial_header[] =
        "ID;SKU;Nome;Categoria;Quantidade;Custo unitário;Venda unitária;Custo total;Venda total\r\n";
    bool financial = report == FINANCIAL;
    if (fputs(financial ? financial_header : inventory_header, file) == EOF) return false;
    for (size_t i = 0; i < stock->product_count; ++i) {
        const Product *p = &stock->products[i];
        if (report_matches(p, report, category) && !product_row(file, p, financial)) return false;
    }
    if (!financial) return true;
    Dashboard totals = dashboard(stock);
    return fprintf(file, "TOTAL;;;;%" PRIu64 ";;", totals.units) >= 0
        && csv_money(file, totals.cost) && csv_money(file, totals.sale) && fputs("\r\n", file) != EOF;
}

bool export_csv(const Storage *storage, const Stock *stock, Report report,
                const char *category, const MovementFilter *filter, char output[PATH_SIZE])
{
    static const char *const names[] = {
        "estoque.csv", "estoque-baixo.csv", "sem-estoque.csv", "categoria.csv",
        "financeiro.csv", "movimentacoes.csv"
    };
    char directory[PATH_SIZE], temporary[PATH_SIZE];
    if (report < INVENTORY || report > HISTORY ||
        !path_join(directory, storage->directory, "relatorios") || !mkdir_tree(directory)
        || !path_join(output, directory, names[report - INVENTORY])
        || !path_join(temporary, directory, "export.tmp")) return false;
    FILE *file = platform_open(temporary, "wb");
    if (!file) return false;
    bool ok = fputs("\xef\xbb\xbf", file) != EOF &&
        (report == HISTORY ? history_rows(file, stock, filter) : report_rows(file, stock, report, category));
    if (ok) ok = platform_sync(file);
    if (fclose(file) != 0) ok = false;
    if (ok) ok = platform_replace(temporary, output);
    if (!ok) (void)platform_remove(temporary);
    return ok;
}
