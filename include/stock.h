#ifndef STOCK_H
#define STOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define SKU_SIZE 32
#define NAME_SIZE 80
#define CATEGORY_SIZE 48
#define NOTE_SIZE 192
#define STAMP_SIZE 20
#define PATH_SIZE 4096
#define MAX_QUANTITY UINT32_C(1000000)
#define MAX_PRICE UINT32_C(1000000000)
#define MAX_PRODUCTS UINT32_C(10000)
#define MAX_MOVEMENTS UINT32_C(1000000)

typedef struct {
    uint32_t id, cost, price, quantity, minimum, active;
    char sku[SKU_SIZE], name[NAME_SIZE], category[CATEGORY_SIZE], description[NOTE_SIZE];
    char created[STAMP_SIZE], updated[STAMP_SIZE];
} Product;

typedef enum { ENTRY = 1, EXIT, ADJUSTMENT } MovementType;

typedef struct {
    uint32_t id, product_id, type, quantity, before, after;
    char timestamp[STAMP_SIZE], note[NOTE_SIZE];
} Movement;

typedef struct {
    Product *products;
    Movement *movements;
    size_t product_count, product_capacity, movement_count, movement_capacity;
    uint32_t next_product, next_movement;
} Stock;

typedef struct {
    char directory[PATH_SIZE];
    intptr_t lock;
} Storage;

typedef enum { FIELD_ID, FIELD_SKU, FIELD_NAME, FIELD_CATEGORY, FIELD_QUANTITY, FIELD_PRICE } Field;
typedef enum { INVENTORY = 1, LOW, EMPTY, CATEGORY, FINANCIAL, HISTORY } Report;
typedef struct {
    uint32_t product_id, type;
    char from[11], until[11];
} MovementFilter;
typedef struct {
    size_t active, low, empty;
    uint64_t units, cost, sale;
} Dashboard;

bool valid_text(const char *value, size_t capacity, bool required);
bool valid_date(const char *value);
bool valid_stamp(const char *value);
bool parse_uint(const char *value, uint32_t limit, uint32_t *result);
bool parse_money(const char *value, uint32_t *result);
void format_money(uint64_t cents, char *output, size_t capacity);
bool timestamp_now(char output[STAMP_SIZE]);
int read_line(FILE *input, char *output, size_t capacity);
int compare_text(const char *left, const char *right);
bool contains_text(const char *text, const char *query);

bool reserve_products(Stock *stock, size_t count);
bool reserve_movements(Stock *stock, size_t count);
void stock_free(Stock *stock);
bool product_fields_valid(const Product *product);
Product *find_product(Stock *stock, uint32_t id);
bool product_matches(const Product *product, Field field, const char *query);
void sort_products(const Product **products, size_t count, Field field);
bool add_product(Stock *stock, const Storage *storage, const Product *draft);
bool edit_product(Stock *stock, const Storage *storage, uint32_t id, const Product *draft);
bool deactivate_product(Stock *stock, const Storage *storage, uint32_t id);
bool move_stock(Stock *stock, const Storage *storage, uint32_t id,
                MovementType type, uint32_t quantity, const char *note);
bool movement_valid(const Movement *movement);
bool movement_matches(const Movement *movement, const MovementFilter *filter);
const char *movement_label(uint32_t type);

bool path_join(char output[PATH_SIZE], const char *directory, const char *name);
bool mkdir_tree(const char *path);
bool default_directory(char output[PATH_SIZE]);
bool temporary_directory(char output[PATH_SIZE]);
bool platform_lock(Storage *storage);
void platform_unlock(Storage *storage);
FILE *platform_open(const char *path, const char *mode);
bool platform_remove(const char *path);
bool platform_rmdir(const char *path);
bool platform_sync(FILE *file);
bool platform_replace(const char *source, const char *destination);
void terminal_setup(void);
size_t terminal_width(void);
bool terminal_color(void);

bool storage_open(Storage *storage, const char *directory);
int storage_read(const Storage *storage, const char *name, Stock *stock);
bool storage_write(const Storage *storage, const char *name, const Stock *stock);
bool backup_create(const Storage *storage, const Stock *stock);
bool backup_restore(const Storage *storage, Stock *stock);

Dashboard dashboard(const Stock *stock);
bool report_matches(const Product *product, Report report, const char *category);
bool export_csv(const Storage *storage, const Stock *stock, Report report,
                const char *category, const MovementFilter *filter, char output[PATH_SIZE]);
int run_interface(Storage *storage, Stock *stock);
#endif
