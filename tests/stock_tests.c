#include "stock.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { \
    if (!(test)) { fprintf(stderr, "Linha %d: %s\n", __LINE__, #test); return false; } \
} while (0)

static bool input_tests(const Storage *storage)
{
    uint32_t number;
    char text[48];
    CHECK(parse_uint("4294967295", UINT32_MAX, &number) && number == UINT32_MAX);
    CHECK(!parse_uint("4294967296", UINT32_MAX, &number));
    CHECK(!parse_uint("9", 1, &number));
    CHECK(!parse_uint("-1", 10, &number));
    CHECK(!parse_uint(" 1", 10, &number));
    CHECK(!parse_uint("", 10, &number));
    CHECK(parse_money("23,4", &number) && number == 2340);
    CHECK(parse_money("10000000.00", &number) && number == MAX_PRICE);
    CHECK(!parse_money("10000000.01", &number));
    CHECK(!parse_money("1,234", &number));
    CHECK(!parse_money("-0.01", &number));
    CHECK(!parse_money("1.", &number));
    CHECK(valid_date("2024-02-29") && !valid_date("2100-02-29"));
    CHECK(!valid_date("2026-04-31") && !valid_stamp("2026-12-06 24:00:00"));
    CHECK(valid_text("Açúcar", sizeof "Açúcar", true));
    CHECK(!valid_text("\xc0\x80", 3, true));
    CHECK(!valid_text("\x1b[31m", 6, true));
    format_money(UINT64_C(123456789), text, sizeof text);
    CHECK(strcmp(text, "R$ 1.234.567,89") == 0);
    char path[PATH_SIZE];
    CHECK(path_join(path, storage->directory, "input.tmp"));
    FILE *input = platform_open(path, "w+b");
    CHECK(input);
    CHECK(fwrite("123456789\nOK\nx\0y\nEOF", 1, 20, input) == 20);
    rewind(input);
    CHECK(read_line(input, text, 5) == -1);
    CHECK(read_line(input, text, 5) == 1 && strcmp(text, "OK") == 0);
    CHECK(read_line(input, text, 5) == -1);
    CHECK(read_line(input, text, 5) == 1 && strcmp(text, "EOF") == 0);
    CHECK(read_line(input, text, 5) == 0);
    CHECK(fclose(input) == 0);
    return true;
}

static bool verify_csv(const Storage *storage, const Stock *stock, Report report,
                       const MovementFilter *filter, const char *expected)
{
    char path[PATH_SIZE], bytes[2048] = {0};
    CHECK(export_csv(storage, stock, report, "Mantimentos", filter, path));
    FILE *file = platform_open(path, "rb");
    CHECK(file);
    size_t length = fread(bytes, 1, sizeof bytes - 1, file);
    bool ok = !ferror(file);
    CHECK(fclose(file) == 0 && ok);
    CHECK(length > 3 && memcmp(bytes, "\xef\xbb\xbf", 3) == 0);
    CHECK(strstr(bytes, expected));
    CHECK(strstr(bytes, "\r\n"));
    return true;
}

static bool damage_file(const Storage *storage)
{
    char path[PATH_SIZE];
    CHECK(path_join(path, storage->directory, "stock.bin"));
    FILE *file = platform_open(path, "r+b");
    CHECK(file);
    CHECK(fseek(file, 60, SEEK_SET) == 0);
    int byte = fgetc(file);
    CHECK(byte != EOF && fseek(file, -1, SEEK_CUR) == 0);
    CHECK(fputc(byte ^ 1, file) != EOF);
    CHECK(fclose(file) == 0);
    return true;
}

static bool stock_tests(Storage *storage, Stock *stock)
{
    Storage second;
    CHECK(!storage_open(&second, storage->directory));
    CHECK(storage_read(storage, "stock.bin", stock) == 0);
    stock->next_product = stock->next_movement = 1;
    CHECK(storage_write(storage, "stock.bin", stock));
    Product item = {.sku = "AC-001", .name = "Açúcar; \"especial\"", .category = "Mantimentos",
                    .description = "  =1+2", .cost = 440, .price = 825, .quantity = 10, .minimum = 4};
    CHECK(add_product(stock, storage, &item));
    CHECK(stock->product_count == 1 && stock->movement_count == 1);
    Product duplicate = item;
    strcpy(duplicate.sku, "ac-001");
    CHECK(!add_product(stock, storage, &duplicate));
    Product invalid = item;
    memset(invalid.name, 'a', sizeof invalid.name);
    CHECK(!add_product(stock, storage, &invalid));
    CHECK(product_matches(&stock->products[0], FIELD_ID, "1"));
    CHECK(product_matches(&stock->products[0], FIELD_SKU, "ac-001"));
    CHECK(product_matches(&stock->products[0], FIELD_NAME, "Açúcar"));
    CHECK(product_matches(&stock->products[0], FIELD_CATEGORY, "mento"));
    item.price = 900;
    CHECK(edit_product(stock, storage, 1, &item));
    CHECK(stock->products[0].price == 900 && stock->products[0].quantity == 10);
    CHECK(move_stock(stock, storage, 1, ENTRY, 5, "Recebimento"));
    CHECK(move_stock(stock, storage, 1, EXIT, 12, "Separação"));
    CHECK(!move_stock(stock, storage, 1, EXIT, 4, ""));
    CHECK(!move_stock(stock, storage, 1, ENTRY, MAX_QUANTITY, ""));
    CHECK(!move_stock(stock, storage, 1, ADJUSTMENT, 3, ""));
    CHECK(move_stock(stock, storage, 1, ADJUSTMENT, 4, "Contagem"));
    CHECK(stock->movement_count == 4 && stock->movements[3].quantity == 1);
    const char *date = stock->movements[3].timestamp;
    MovementFilter filter = {.product_id = 1, .type = ADJUSTMENT};
    memcpy(filter.from, date, 10);
    memcpy(filter.until, date, 10);
    CHECK(movement_matches(&stock->movements[3], &filter));
    CHECK(!movement_matches(&stock->movements[2], &filter));
    CHECK(!movement_matches(&stock->movements[3], &(MovementFilter){.until = "1900-01-01"}));
    Dashboard totals = dashboard(stock);
    CHECK(totals.active == 1 && totals.low == 1 && totals.empty == 0);
    CHECK(totals.units == 4 && totals.cost == 1760 && totals.sale == 3600);
    CHECK(verify_csv(storage, stock, INVENTORY, NULL, "\"Açúcar; \"\"especial\"\"\""));
    CHECK(verify_csv(storage, stock, INVENTORY, NULL, "\"'  =1+2\""));
    CHECK(verify_csv(storage, stock, LOW, NULL, "AC-001"));
    CHECK(verify_csv(storage, stock, CATEGORY, NULL, "AC-001"));
    CHECK(verify_csv(storage, stock, EMPTY, NULL, "Descrição\r\n"));
    CHECK(verify_csv(storage, stock, FINANCIAL, NULL, "TOTAL;;;;4;;;17,60;36,00"));
    CHECK(verify_csv(storage, stock, HISTORY, &filter, "4;1;Ajuste;1;3;4;"));
    CHECK(backup_create(storage, stock));

    char temporary[PATH_SIZE];
    CHECK(path_join(temporary, storage->directory, "snapshot.tmp"));
    CHECK(mkdir_tree(temporary));
    bool rejected = !move_stock(stock, storage, 1, ENTRY, 8, "Falha simulada");
    CHECK(platform_rmdir(temporary));
    CHECK(rejected && stock->products[0].quantity == 4 && stock->movement_count == 4);
    stock_free(stock);
    CHECK(storage_read(storage, "stock.bin", stock) == 1);
    CHECK(stock->product_count == 1 && stock->products[0].quantity == 4 && stock->movement_count == 4);
    CHECK(deactivate_product(stock, storage, 1));
    CHECK(!stock->products[0].active && stock->movement_count == 4);
    CHECK(!add_product(stock, storage, &duplicate));
    CHECK(!move_stock(stock, storage, 1, ENTRY, 1, ""));
    strcpy(item.sku, "OUTRO");
    item.quantity = 0;
    CHECK(add_product(stock, storage, &item));
    CHECK(dashboard(stock).empty == 1 && stock->next_product == 3);
    CHECK(backup_restore(storage, stock));
    CHECK(stock->products[0].active && stock->product_count == 1 && stock->next_product == 3);
    CHECK(add_product(stock, storage, &item) && stock->products[1].id == 3);
    const Product *ordered[] = {&stock->products[0], &stock->products[1]};
    sort_products(ordered, 2, FIELD_QUANTITY);
    CHECK(ordered[0]->id == 3);

    CHECK(damage_file(storage));
    CHECK(storage_read(storage, "stock.bin", stock) == -1 && stock->product_count == 2);
    CHECK(storage_read(storage, "stock.bin", stock) == -1);
    CHECK(backup_restore(storage, stock));
    CHECK(storage_read(storage, "stock.bin", stock) == 1 && stock->products[0].quantity == 4);

    stock->products[0].quantity = 5;
    CHECK(storage_write(storage, "invalid.bin", stock));
    CHECK(storage_read(storage, "invalid.bin", stock) == -1);
    return true;
}

static void cleanup(const Storage *storage)
{
    static const char *const files[] = {
        "stock.bin", "backup.bin", "stock.lock", "invalid.bin", "snapshot.tmp", "input.tmp",
        "relatorios/estoque.csv", "relatorios/estoque-baixo.csv", "relatorios/sem-estoque.csv",
        "relatorios/categoria.csv", "relatorios/financeiro.csv", "relatorios/movimentacoes.csv"
    };
    char path[PATH_SIZE];
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i)
        if (path_join(path, storage->directory, files[i])) (void)platform_remove(path);
    if (path_join(path, storage->directory, "relatorios")) (void)platform_rmdir(path);
    (void)platform_rmdir(storage->directory);
}

int main(void)
{
    char directory[PATH_SIZE];
    if (!temporary_directory(directory)) return EXIT_FAILURE;
    Storage storage;
    if (!storage_open(&storage, directory)) {
        (void)platform_rmdir(directory);
        return EXIT_FAILURE;
    }
    Stock stock = {0};
    bool passed = input_tests(&storage) && stock_tests(&storage, &stock);
    stock_free(&stock);
    platform_unlock(&storage);
    cleanup(&storage);
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
