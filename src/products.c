#include "stock.h"
#include <stdlib.h>
#include <string.h>

static void *grow(void *items, size_t *capacity, size_t count, size_t size, size_t limit)
{
    if (count > limit) return NULL;
    if (count <= *capacity) return items;
    size_t next = *capacity ? *capacity * 2 : 16;
    if (next < count) next = count;
    if (next > limit) next = limit;
    if (next > SIZE_MAX / size) return NULL;
    void *buffer = realloc(items, next * size);
    if (buffer) *capacity = next;
    return buffer;
}

bool reserve_products(Stock *stock, size_t count)
{
    if (!count) return true;
    Product *items = grow(stock->products, &stock->product_capacity, count,
                          sizeof *items, MAX_PRODUCTS);
    if (!items) return false;
    stock->products = items;
    return true;
}

bool reserve_movements(Stock *stock, size_t count)
{
    if (!count) return true;
    Movement *items = grow(stock->movements, &stock->movement_capacity, count,
                           sizeof *items, MAX_MOVEMENTS);
    if (!items) return false;
    stock->movements = items;
    return true;
}

void stock_free(Stock *stock)
{
    free(stock->products);
    free(stock->movements);
    *stock = (Stock){0};
}

bool product_fields_valid(const Product *product)
{
    if (!valid_text(product->sku, SKU_SIZE, true) ||
        !valid_text(product->name, NAME_SIZE, true) ||
        !valid_text(product->category, CATEGORY_SIZE, true) ||
        !valid_text(product->description, NOTE_SIZE, false)) return false;
    if (strchr(product->sku, ' ')) return false;
    return product->cost <= MAX_PRICE && product->price <= MAX_PRICE
        && product->quantity <= MAX_QUANTITY && product->minimum <= MAX_QUANTITY
        && product->active <= 1;
}

Product *find_product(Stock *stock, uint32_t id)
{
    size_t low = 0, high = stock->product_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        Product *product = &stock->products[middle];
        if (product->id == id) return product;
        if (product->id < id) low = middle + 1;
        else high = middle;
    }
    return NULL;
}

bool product_matches(const Product *product, Field field, const char *query)
{
    uint32_t id;
    switch (field) {
    case FIELD_ID: return parse_uint(query, UINT32_MAX, &id) && id == product->id;
    case FIELD_SKU: return compare_text(product->sku, query) == 0;
    case FIELD_NAME: return contains_text(product->name, query);
    case FIELD_CATEGORY: return contains_text(product->category, query);
    default: return false;
    }
}

static int compare_number(uint32_t a, uint32_t b)
{
    return (a > b) - (a < b);
}

#define COMPARATOR(name, expression) \
    static int name(const void *left, const void *right) \
    { \
        const Product *a = *(const Product *const *)left; \
        const Product *b = *(const Product *const *)right; \
        int order = (expression); \
        return order ? order : compare_number(a->id, b->id); \
    }
COMPARATOR(by_name, compare_text(a->name, b->name))
COMPARATOR(by_category, compare_text(a->category, b->category))
COMPARATOR(by_quantity, compare_number(a->quantity, b->quantity))
COMPARATOR(by_price, compare_number(a->price, b->price))

void sort_products(const Product **products, size_t count, Field field)
{
    int (*compare)(const void *, const void *) = by_name;
    switch (field) {
    case FIELD_CATEGORY: compare = by_category; break;
    case FIELD_QUANTITY: compare = by_quantity; break;
    case FIELD_PRICE: compare = by_price; break;
    default: break;
    }
    if (count > 1) qsort(products, count, sizeof *products, compare);
}

static bool available_sku(const Stock *stock, const Product *draft, uint32_t id)
{
    for (size_t i = 0; i < stock->product_count; ++i) {
        const Product *current = &stock->products[i];
        if (current->id != id && compare_text(current->sku, draft->sku) == 0) return false;
    }
    return true;
}

bool add_product(Stock *stock, const Storage *storage, const Product *draft)
{
    Product product = *draft;
    if (!product_fields_valid(&product) || !available_sku(stock, &product, 0)
        || stock->next_product == UINT32_MAX || !timestamp_now(product.created)
        || (product.quantity && (stock->next_movement == UINT32_MAX ||
            !reserve_movements(stock, stock->movement_count + 1)))
        || !reserve_products(stock, stock->product_count + 1)) return false;
    product.id = stock->next_product++;
    product.active = 1;
    memcpy(product.updated, product.created, STAMP_SIZE);
    stock->products[stock->product_count++] = product;
    if (product.quantity) {
        Movement opening = {0};
        opening.id = stock->next_movement++;
        opening.product_id = product.id;
        opening.type = ENTRY;
        opening.quantity = opening.after = product.quantity;
        memcpy(opening.timestamp, product.created, STAMP_SIZE);
        strcpy(opening.note, "Estoque inicial");
        stock->movements[stock->movement_count++] = opening;
    }
    if (storage_write(storage, "stock.bin", stock)) return true;
    --stock->product_count;
    --stock->next_product;
    if (product.quantity) {
        --stock->movement_count;
        --stock->next_movement;
    }
    return false;
}

bool edit_product(Stock *stock, const Storage *storage, uint32_t id, const Product *draft)
{
    Product *current = find_product(stock, id);
    if (!current || !current->active) return false;
    Product original = *current, edited = *draft;
    edited.id = id;
    edited.active = original.active;
    edited.quantity = original.quantity;
    memcpy(edited.created, original.created, STAMP_SIZE);
    if (!product_fields_valid(&edited) || !available_sku(stock, &edited, id)
        || !timestamp_now(edited.updated)) return false;
    *current = edited;
    if (storage_write(storage, "stock.bin", stock)) return true;
    *current = original;
    return false;
}

bool deactivate_product(Stock *stock, const Storage *storage, uint32_t id)
{
    Product *current = find_product(stock, id);
    if (!current || !current->active) return false;
    Product original = *current;
    if (!timestamp_now(current->updated)) {
        *current = original;
        return false;
    }
    current->active = 0;
    if (storage_write(storage, "stock.bin", stock)) return true;
    *current = original;
    return false;
}
