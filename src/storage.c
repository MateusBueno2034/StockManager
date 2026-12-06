#include "stock.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define PRODUCT_BYTES (24u + SKU_SIZE + NAME_SIZE + CATEGORY_SIZE + NOTE_SIZE + 2u * STAMP_SIZE)
#define MOVEMENT_BYTES (24u + STAMP_SIZE + NOTE_SIZE)
#define HEADER_BYTES 28u
#define WIRE_VERSION 1u

static const unsigned char magic[] = {'S','T','O','C','K','M','G','R'};

static uint32_t checksum(uint32_t crc, const unsigned char *bytes, size_t size)
{
    while (size--) {
        crc ^= *bytes++;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & (0u - (crc & 1u)));
    }
    return crc;
}

static void encode_u32(unsigned char **bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) {
        *(*bytes)++ = (unsigned char)(value & 255u);
        value >>= 8;
    }
}

static uint32_t decode_u32(const unsigned char **bytes)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) value |= (uint32_t)*(*bytes)++ << (8u * i);
    return value;
}

static void encode_text(unsigned char **bytes, const char *value, size_t size)
{
    memset(*bytes, 0, size);
    memcpy(*bytes, value, strlen(value));
    *bytes += size;
}

static void decode_text(const unsigned char **bytes, char *value, size_t size)
{
    memcpy(value, *bytes, size);
    *bytes += size;
}

static void encode_product(unsigned char *bytes, const Product *p)
{
    encode_u32(&bytes, p->id);
    encode_u32(&bytes, p->cost);
    encode_u32(&bytes, p->price);
    encode_u32(&bytes, p->quantity);
    encode_u32(&bytes, p->minimum);
    encode_u32(&bytes, p->active);
    encode_text(&bytes, p->sku, SKU_SIZE);
    encode_text(&bytes, p->name, NAME_SIZE);
    encode_text(&bytes, p->category, CATEGORY_SIZE);
    encode_text(&bytes, p->description, NOTE_SIZE);
    encode_text(&bytes, p->created, STAMP_SIZE);
    encode_text(&bytes, p->updated, STAMP_SIZE);
}

static void decode_product(const unsigned char *bytes, Product *p)
{
    p->id = decode_u32(&bytes);
    p->cost = decode_u32(&bytes);
    p->price = decode_u32(&bytes);
    p->quantity = decode_u32(&bytes);
    p->minimum = decode_u32(&bytes);
    p->active = decode_u32(&bytes);
    decode_text(&bytes, p->sku, SKU_SIZE);
    decode_text(&bytes, p->name, NAME_SIZE);
    decode_text(&bytes, p->category, CATEGORY_SIZE);
    decode_text(&bytes, p->description, NOTE_SIZE);
    decode_text(&bytes, p->created, STAMP_SIZE);
    decode_text(&bytes, p->updated, STAMP_SIZE);
}

static void encode_movement(unsigned char *bytes, const Movement *m)
{
    encode_u32(&bytes, m->id);
    encode_u32(&bytes, m->product_id);
    encode_u32(&bytes, m->type);
    encode_u32(&bytes, m->quantity);
    encode_u32(&bytes, m->before);
    encode_u32(&bytes, m->after);
    encode_text(&bytes, m->timestamp, STAMP_SIZE);
    encode_text(&bytes, m->note, NOTE_SIZE);
}

static void decode_movement(const unsigned char *bytes, Movement *m)
{
    m->id = decode_u32(&bytes);
    m->product_id = decode_u32(&bytes);
    m->type = decode_u32(&bytes);
    m->quantity = decode_u32(&bytes);
    m->before = decode_u32(&bytes);
    m->after = decode_u32(&bytes);
    decode_text(&bytes, m->timestamp, STAMP_SIZE);
    decode_text(&bytes, m->note, NOTE_SIZE);
}

static bool read_bytes(FILE *file, unsigned char *bytes, size_t size, uint32_t *crc)
{
    if (fread(bytes, 1, size, file) != size) return false;
    *crc = checksum(*crc, bytes, size);
    return true;
}

static bool write_bytes(FILE *file, const unsigned char *bytes, size_t size, uint32_t *crc)
{
    *crc = checksum(*crc, bytes, size);
    return fwrite(bytes, 1, size, file) == size;
}

static int compare_sku(const void *left, const void *right)
{
    const Product *a = *(const Product *const *)left;
    const Product *b = *(const Product *const *)right;
    return compare_text(a->sku, b->sku);
}

static bool validate_snapshot(Stock *stock)
{
    uint32_t last_id = 0;
    for (size_t i = 0; i < stock->product_count; ++i) {
        const Product *p = &stock->products[i];
        if (p->id <= last_id || p->id >= stock->next_product || !product_fields_valid(p)
            || !valid_stamp(p->created) || !valid_stamp(p->updated)) return false;
        last_id = p->id;
    }
    if (!stock->product_count) return stock->movement_count == 0;
    const Product **skus = malloc(stock->product_count * sizeof *skus);
    uint32_t *balances = calloc(stock->product_count, sizeof *balances);
    bool ok = skus && balances;
    if (ok) {
        for (size_t i = 0; i < stock->product_count; ++i) skus[i] = &stock->products[i];
        qsort(skus, stock->product_count, sizeof *skus, compare_sku);
        for (size_t i = 1; ok && i < stock->product_count; ++i)
            ok = compare_text(skus[i - 1]->sku, skus[i]->sku) != 0;
        last_id = 0;
        for (size_t i = 0; ok && i < stock->movement_count; ++i) {
            const Movement *m = &stock->movements[i];
            const Product *p = find_product(stock, m->product_id);
            if (m->id <= last_id || m->id >= stock->next_movement || !p || !movement_valid(m)) {
                ok = false;
            } else {
                size_t index = (size_t)(p - stock->products);
                ok = balances[index] == m->before;
                balances[index] = m->after;
            }
            last_id = m->id;
        }
        for (size_t i = 0; ok && i < stock->product_count; ++i)
            ok = balances[i] == stock->products[i].quantity;
    }
    free(skus);
    free(balances);
    return ok;
}

bool storage_open(Storage *storage, const char *directory)
{
    if (strlen(directory) >= sizeof storage->directory || !mkdir_tree(directory)) return false;
    strcpy(storage->directory, directory);
    return platform_lock(storage);
}

static bool read_snapshot(FILE *file, Stock *stock)
{
    unsigned char bytes[PRODUCT_BYTES];
    uint32_t crc = UINT32_MAX;
    if (fseek(file, 0, SEEK_END) != 0) return false;
    long length = ftell(file);
    if (length < (long)(HEADER_BYTES + 4u) || fseek(file, 0, SEEK_SET) != 0 ||
        !read_bytes(file, bytes, HEADER_BYTES, &crc) || memcmp(bytes, magic, sizeof magic) != 0)
        return false;
    const unsigned char *cursor = bytes + sizeof magic;
    uint32_t version = decode_u32(&cursor);
    uint32_t products = decode_u32(&cursor), movements = decode_u32(&cursor);
    stock->next_product = decode_u32(&cursor);
    stock->next_movement = decode_u32(&cursor);
    uint64_t expected = HEADER_BYTES + UINT64_C(4)
        + (uint64_t)products * PRODUCT_BYTES + (uint64_t)movements * MOVEMENT_BYTES;
    if (version != WIRE_VERSION || expected != (uint64_t)length
        || !stock->next_product || !stock->next_movement
        || !reserve_products(stock, products) || !reserve_movements(stock, movements)) return false;
    stock->product_count = products;
    stock->movement_count = movements;
    for (size_t i = 0; i < products; ++i) {
        if (!read_bytes(file, bytes, PRODUCT_BYTES, &crc)) return false;
        decode_product(bytes, &stock->products[i]);
    }
    for (size_t i = 0; i < movements; ++i) {
        if (!read_bytes(file, bytes, MOVEMENT_BYTES, &crc)) return false;
        decode_movement(bytes, &stock->movements[i]);
    }
    cursor = bytes;
    return fread(bytes, 1, 4, file) == 4 && decode_u32(&cursor) == (crc ^ UINT32_MAX)
        && fgetc(file) == EOF && !ferror(file) && validate_snapshot(stock);
}

int storage_read(const Storage *storage, const char *name, Stock *stock)
{
    char path[PATH_SIZE];
    if (!path_join(path, storage->directory, name)) return -1;
    FILE *file = platform_open(path, "rb");
    if (!file) return errno == ENOENT ? 0 : -1;
    Stock loaded = {0};
    bool ok = read_snapshot(file, &loaded);
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        stock_free(&loaded);
        return -1;
    }
    stock_free(stock);
    *stock = loaded;
    return 1;
}

bool storage_write(const Storage *storage, const char *name, const Stock *stock)
{
    char destination[PATH_SIZE], temporary[PATH_SIZE];
    if (!path_join(destination, storage->directory, name)
        || !path_join(temporary, storage->directory, "snapshot.tmp")) return false;
    FILE *file = platform_open(temporary, "wb");
    if (!file) return false;
    unsigned char bytes[PRODUCT_BYTES], *cursor = bytes + sizeof magic;
    uint32_t crc = UINT32_MAX;
    memcpy(bytes, magic, sizeof magic);
    encode_u32(&cursor, WIRE_VERSION);
    encode_u32(&cursor, (uint32_t)stock->product_count);
    encode_u32(&cursor, (uint32_t)stock->movement_count);
    encode_u32(&cursor, stock->next_product);
    encode_u32(&cursor, stock->next_movement);
    bool ok = write_bytes(file, bytes, HEADER_BYTES, &crc);
    for (size_t i = 0; ok && i < stock->product_count; ++i) {
        encode_product(bytes, &stock->products[i]);
        ok = write_bytes(file, bytes, PRODUCT_BYTES, &crc);
    }
    for (size_t i = 0; ok && i < stock->movement_count; ++i) {
        encode_movement(bytes, &stock->movements[i]);
        ok = write_bytes(file, bytes, MOVEMENT_BYTES, &crc);
    }
    cursor = bytes;
    encode_u32(&cursor, crc ^ UINT32_MAX);
    if (ok) ok = fwrite(bytes, 1, 4, file) == 4 && platform_sync(file);
    if (fclose(file) != 0) ok = false;
    if (ok) ok = platform_replace(temporary, destination);
    if (!ok) (void)platform_remove(temporary);
    return ok;
}
